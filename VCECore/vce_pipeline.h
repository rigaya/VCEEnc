// -----------------------------------------------------------------------------------------
//     VCEEnc by rigaya
// -----------------------------------------------------------------------------------------
// The MIT License
//
// Copyright (c) 2014-2017 rigaya
//
// Permission is hereby granted, free of charge, to any person obtaining a copy
// of this software and associated documentation files (the "Software"), to deal
// in the Software without restriction, including without limitation the rights
// to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
// copies of the Software, and to permit persons to whom the Software is
// furnished to do so, subject to the following conditions:
//
// The above copyright notice and this permission notice shall be included in
// all copies or substantial portions of the Software.
//
// THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
// IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
// FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
// AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
// IABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
// OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
// THE SOFTWARE.
//
// ------------------------------------------------------------------------------------------

#pragma once
#ifndef __VCE_PIPELINE_H__
#define __VCE_PIPELINE_H__

#include <thread>
#include <future>
#include <atomic>
#include <deque>
#include <mutex>
#include <set>
#include <unordered_map>
#pragma warning(push)
#pragma warning(disable:4100)
#include "VideoEncoderVCE.h"
#include "Component.h"
#include "Factory.h"
#include "Trace.h"

#include "rgy_version.h"
#if ENABLE_PROBE_BUILD
#include "rgy_probe_cli.h"
#endif
#include "rgy_event.h"
#include "rgy_err.h"
#include "rgy_util.h"
#include "rgy_log.h"
#include "rgy_input.h"
#include "rgy_input_avcodec.h"
#include "rgy_input_sm.h"
#include "rgy_output.h"
#include "rgy_output_avcodec.h"
#include "rgy_opencl.h"
#include "rgy_filter.h"
#include "rgy_filter_resize.h"
#include "rgy_filter_ssim.h"
#include "rgy_thread.h"
#include "rgy_timecode.h"
#include "rgy_device.h"
#include "vce_device.h"
#include "vce_param.h"
#if ENABLE_VAAPI
#include "vce_vaapi.h"
#endif
#include "vce_filter.h"
#include "rgy_parallel_enc.h"

static const int RGY_WAIT_INTERVAL = 60000;

enum RGYRunState {
    RGY_STATE_STOPPED,
    RGY_STATE_RUNNING,
    RGY_STATE_ERROR,
    RGY_STATE_ABORT,
    RGY_STATE_EOF
};

struct VppVilterBlock {
    VppFilterType type;
    std::unique_ptr<AMFFilter> vppamf;
    std::vector<std::unique_ptr<RGYFilter>> vppcl;

    VppVilterBlock(std::unique_ptr<AMFFilter>& filter) : type(VppFilterType::FILTER_AMF), vppamf(std::move(filter)), vppcl() {};
    VppVilterBlock(std::vector<std::unique_ptr<RGYFilter>>& filter) : type(VppFilterType::FILTER_OPENCL), vppamf(), vppcl(std::move(filter)) {};
};

static bool hasFilterForStreams(const std::vector<VppVilterBlock>& vpFilters) {
    for (const auto& filterBlock : vpFilters) {
        if (filterBlock.type == VppFilterType::FILTER_OPENCL) {
            for (const auto& filter : filterBlock.vppcl) {
                if (filter->targetTrackIdx() != 0) {
                    return true;
                }
            }
        }
    }
    return false;
}

enum class PipelineTaskOutputType {
    UNKNOWN,
    SURFACE,
    BITSTREAM
};

enum class PipelineTaskSurfaceType {
    UNKNOWN,
    CL,
    AMF,
    SYS
};

class PipelineTaskStopWatch {
    std::array<std::vector<std::pair<tstring, int64_t>>, 2> m_ticks;
    std::array<std::chrono::high_resolution_clock::time_point, 2> m_prevTimepoints;
public:
    PipelineTaskStopWatch(const std::vector<tstring>& tickSend, const std::vector<tstring>& tickGet) : m_ticks(), m_prevTimepoints() {
        for (size_t i = 0; i < tickSend.size(); i++) {
            m_ticks[0].push_back({ tickSend[i], 0 });
        }
        for (size_t i = 0; i < tickGet.size(); i++) {
            m_ticks[1].push_back({ tickGet[i], 0 });
        }
    };
    void set(const int type) {
        m_prevTimepoints[type] = std::chrono::high_resolution_clock::now();
    }
    void add(const int type, const int idx) {
        auto now = std::chrono::high_resolution_clock::now();
        m_ticks[type][idx].second += std::chrono::duration_cast<std::chrono::nanoseconds>(now - m_prevTimepoints[type]).count();
        m_prevTimepoints[type] = now;
    }
    int64_t totalTicks() const {
        int64_t total = 0;
        for (int itype = 0; itype < 2; itype++) {
            for (int i = 0; i < (int)m_ticks[itype].size(); i++) {
                total += m_ticks[itype][i].second;
            }
        }
        return total;
    }
    size_t maxWorkStrLen() const {
        size_t maxLen = 0;
        for (size_t itype = 0; itype < m_ticks.size(); itype++) {
            for (int i = 0; i < (int)m_ticks[itype].size(); i++) {
                maxLen = (std::max)(maxLen, m_ticks[itype][i].first.length());
            }
        }
        return maxLen;
    }
    tstring print(const int64_t totalTicks, const size_t maxLen) {
        const TCHAR *type[] = {_T("send"), _T("get ")};
        tstring str;
        for (size_t itype = 0; itype < m_ticks.size(); itype++) {
            int64_t total = 0;
            for (int i = 0; i < (int)m_ticks[itype].size(); i++) {
                str += type[itype] + tstring(_T(":"));
                str += m_ticks[itype][i].first;
                str += tstring(maxLen - m_ticks[itype][i].first.length(), _T(' '));
                str += strsprintf(_T(" : %8d ms [%5.1f]\n"), ((m_ticks[itype][i].second + 500000) / 1000000), m_ticks[itype][i].second * 100.0 / totalTicks);
                total += m_ticks[itype][i].second;
            }
            if (m_ticks[itype].size() > 1) {
                str += type[itype] + tstring(_T(":"));
                str += _T("total");
                str += tstring(maxLen - _tcslen(_T("total")), _T(' '));
                str += strsprintf(_T(" : %8d ms [%5.1f]\n"), ((total + 500000) / 1000000), total * 100.0 / totalTicks);
            }
        }
        return str;
    }
};

class PipelineTaskSurface {
private:
    RGYFrame *surf;
    std::atomic<int> *ref;
    // 先読みスロットのコピー間で空イベントの格納領域を共有しない。
    std::optional<RGYOpenCLEvent> m_readyEvent;
public:
    PipelineTaskSurface() : surf(nullptr), ref(nullptr), m_readyEvent() {};
    PipelineTaskSurface(std::pair<RGYFrame *, std::atomic<int> *> surf_) : PipelineTaskSurface(surf_.first, surf_.second) {};
    PipelineTaskSurface(RGYFrame *surf_, std::atomic<int> *ref_) : surf(surf_), ref(ref_), m_readyEvent() { if (surf) (*ref)++; };
    PipelineTaskSurface(const PipelineTaskSurface& obj) : surf(obj.surf), ref(obj.ref), m_readyEvent(obj.m_readyEvent) { if (surf) (*ref)++; }
    PipelineTaskSurface &operator=(const PipelineTaskSurface &obj) {
        if (this != &obj) { // 自身の代入チェック
            surf = obj.surf;
            ref = obj.ref;
            m_readyEvent = obj.m_readyEvent;
            if (surf) (*ref)++;
        }
        return *this;
    }
    ~PipelineTaskSurface() { reset(); }
    void reset() { if (surf) (*ref)--; surf = nullptr; ref = nullptr; m_readyEvent.reset(); }
    void setReadyEvent(const RGYOpenCLEvent& ev) { m_readyEvent = ev; }
    const std::optional<RGYOpenCLEvent>& readyEvent() const { return m_readyEvent; }
    void clearReadyEvent() { m_readyEvent.reset(); }
    bool operator !() const {
        return frame() == nullptr;
    }
    bool operator !=(const PipelineTaskSurface& obj) const { return frame() != obj.frame(); }
    bool operator ==(const PipelineTaskSurface& obj) const { return frame() == obj.frame(); }
    bool operator !=(std::nullptr_t) const { return frame() != nullptr; }
    bool operator ==(std::nullptr_t) const { return frame() == nullptr; }
    const RGYFrameAMF *amf() const { return dynamic_cast<const RGYFrameAMF*>(surf); }
    RGYFrameAMF *amf() { return dynamic_cast<RGYFrameAMF*>(surf); }
    const RGYSysFrame *sys() const { return dynamic_cast<const RGYSysFrame*>(surf); }
    RGYSysFrame *sys() { return dynamic_cast<RGYSysFrame*>(surf); }
    const RGYCLFrame *cl() const { return dynamic_cast<const RGYCLFrame*>(surf); }
    RGYCLFrame *cl() { return dynamic_cast<RGYCLFrame*>(surf); }
    const RGYFrame *frame() const { return surf; }
    RGYFrame *frame() { return surf; }
};

// アプリ用の独自参照カウンタと組み合わせたクラス
class PipelineTaskSurfaces {
private:
    class PipelineTaskSurfacesPair {
    private:
        std::unique_ptr<RGYFrame> surf_;
        std::atomic<int> ref;
    public:
        PipelineTaskSurfacesPair(std::unique_ptr<RGYFrame> s) : surf_(std::move(s)), ref(0) {};
        
        bool isFree() const { return ref == 0; } // 使用されていないフレームかを返す
        PipelineTaskSurface getRef() { return PipelineTaskSurface(surf_.get(), &ref); };
        const RGYFrame *surf() const { return surf_.get(); }
        RGYFrame *surf() { return surf_.get(); }
        PipelineTaskSurfaceType type() const {
            if (!surf_) return PipelineTaskSurfaceType::UNKNOWN;
            if (dynamic_cast<const RGYCLFrame*>(surf_.get())) return PipelineTaskSurfaceType::CL;
            if (dynamic_cast<const RGYFrameAMF*>(surf_.get())) return PipelineTaskSurfaceType::AMF;
            if (dynamic_cast<const RGYSysFrame*>(surf_.get())) return PipelineTaskSurfaceType::SYS;
            return PipelineTaskSurfaceType::UNKNOWN;
        }
    };
    std::vector<std::unique_ptr<PipelineTaskSurfacesPair>> m_surfaces; // フレームと参照カウンタ
public:
    PipelineTaskSurfaces() : m_surfaces() {};
    ~PipelineTaskSurfaces() {}

    void clear() {
        m_surfaces.clear();
    }
    void setSurfaces(std::vector<amf::AMFSurfacePtr>& surfs) {
        clear();
        m_surfaces.resize(surfs.size());
        for (size_t i = 0; i < m_surfaces.size(); i++) {
            m_surfaces[i] = std::make_unique<PipelineTaskSurfacesPair>(std::make_unique<RGYFrameAMF>(surfs[i]));
        }
    }
    void setSurfaces(std::vector<std::unique_ptr<RGYCLFrame>>& frames) {
        clear();
        m_surfaces.resize(frames.size());
        for (size_t i = 0; i < m_surfaces.size(); i++) {
            m_surfaces[i] = std::make_unique<PipelineTaskSurfacesPair>(std::move(frames[i]));
        }
    }
    void setSurfaces(std::vector<std::unique_ptr<RGYSysFrame>>& frames) {
        clear();
        m_surfaces.resize(frames.size());
        for (size_t i = 0; i < m_surfaces.size(); i++) {
            m_surfaces[i] = std::make_unique<PipelineTaskSurfacesPair>(std::move(frames[i]));
        }
    }
    PipelineTaskSurface addSurface(std::unique_ptr<RGYFrameAMF>& surf) {
        deleteFreedSurface();
        m_surfaces.push_back(std::move(std::unique_ptr<PipelineTaskSurfacesPair>(new PipelineTaskSurfacesPair(std::move(surf)))));
        return m_surfaces.back()->getRef();
    }

    PipelineTaskSurface getFreeSurf() {
        for (auto& s : m_surfaces) {
            if (s->isFree()) {
                return s->getRef();
            }
        }
        return PipelineTaskSurface();
    }
    PipelineTaskSurface get(amf::AMFSurface *surf) {
        for (auto& s : m_surfaces) {
            if (auto amf = dynamic_cast<RGYFrameAMF*>(s->surf()); amf != nullptr) {
                if (amf->surf() == surf) {
                    return s->getRef();
                }
            }
        }
        return PipelineTaskSurface();
    }
    PipelineTaskSurface get(RGYCLFrame *frame) {
        auto s = findSurf(frame);
        if (s != nullptr) {
            return s->getRef();
        }
        return PipelineTaskSurface();
    }
    size_t bufCount() const { return m_surfaces.size(); }

    bool isAllFree() const {
        for (const auto& s : m_surfaces) {
            if (!s->isFree()) {
                return false;
            }
        }
        return true;
    }
    PipelineTaskSurfaceType type() const {
        if (m_surfaces.size() == 0) return PipelineTaskSurfaceType::UNKNOWN;
        return m_surfaces.front()->type();
    }
protected:
    void deleteFreedSurface() {
        for (auto it = m_surfaces.begin(); it != m_surfaces.end();) {
            if ((*it)->isFree()) {
                it = m_surfaces.erase(it);
            } else {
                it++;
            }
        }
    }
    PipelineTaskSurfacesPair *findSurf(RGYFrame *surf) {
        for (auto& s : m_surfaces) {
            if (s->surf() == surf) {
                return s.get();
            }
        }
        return nullptr;
    }
};

class PipelineTaskOutputDataCustom {
    int type;
public:
    PipelineTaskOutputDataCustom() {};
    virtual ~PipelineTaskOutputDataCustom() {};
};

class PipelineTaskOutputDataCheckPts : public PipelineTaskOutputDataCustom {
private:
    int64_t timestamp;
public:
    PipelineTaskOutputDataCheckPts() : PipelineTaskOutputDataCustom() {};
    PipelineTaskOutputDataCheckPts(int64_t timestampOverride) : PipelineTaskOutputDataCustom(), timestamp(timestampOverride) {};
    virtual ~PipelineTaskOutputDataCheckPts() {};
    int64_t timestampOverride() const { return timestamp; }
};

class PipelineTaskOutput {
protected:
    PipelineTaskOutputType m_type;
    std::unique_ptr<PipelineTaskOutputDataCustom> m_customData;
public:
    PipelineTaskOutput() : m_type(PipelineTaskOutputType::UNKNOWN), m_customData() {};
    PipelineTaskOutput(PipelineTaskOutputType type) : m_type(type), m_customData() {};
    PipelineTaskOutput(PipelineTaskOutputType type, std::unique_ptr<PipelineTaskOutputDataCustom>& customData) : m_type(type), m_customData(std::move(customData)) {};
    RGY_ERR waitsync(uint32_t wait = RGY_WAIT_INTERVAL) {
        return RGY_ERR_NONE;
    }
    virtual void depend_clear() {};
    virtual RGY_ERR isDependReady(bool& ready) const { ready = true; return RGY_ERR_NONE; }
    PipelineTaskOutputType type() const { return m_type; }
    const PipelineTaskOutputDataCustom *customdata() const { return m_customData.get(); }
    virtual RGY_ERR write([[maybe_unused]] RGYOutput *writer, [[maybe_unused]] RGYOpenCLQueue *clqueue, [[maybe_unused]] RGYFilterSsim *videoQualityMetric) {
        return RGY_ERR_UNSUPPORTED;
    }
    virtual ~PipelineTaskOutput() {};
};

class PipelineTaskOutputSurf : public PipelineTaskOutput {
protected:
    PipelineTaskSurface m_surf;
    std::unique_ptr<PipelineTaskOutput> m_dependencyFrame;
    std::vector<RGYOpenCLEvent> m_clevents;
    bool m_rawMapPending = false;
public:
    PipelineTaskOutputSurf(PipelineTaskSurface surf) :
        PipelineTaskOutput(PipelineTaskOutputType::SURFACE), m_surf(surf), m_dependencyFrame(), m_clevents() {
    };
    PipelineTaskOutputSurf(PipelineTaskSurface surf, std::unique_ptr<PipelineTaskOutputDataCustom>& customData) :
        PipelineTaskOutput(PipelineTaskOutputType::SURFACE, customData), m_surf(surf), m_dependencyFrame(), m_clevents() {
    };
    PipelineTaskOutputSurf(PipelineTaskSurface surf, std::unique_ptr<PipelineTaskOutput>& dependencyFrame, RGYOpenCLEvent& clevent) :
        PipelineTaskOutput(PipelineTaskOutputType::SURFACE),
        m_surf(surf), m_dependencyFrame(std::move(dependencyFrame)), m_clevents() {
        m_clevents.push_back(clevent);
    };
    virtual ~PipelineTaskOutputSurf() {
        // 書き込み中断時もダウンロード用キューが有効なうちに先行mapを解放する。
        if (m_rawMapPending) {
            m_surf.cl()->resetMappedFrame();
        }
        depend_clear();
        m_surf.reset();
    };

    PipelineTaskSurface& surf() { return m_surf; }

    void addClEvent(RGYOpenCLEvent& clevent) {
        m_clevents.push_back(clevent);
    }

    // raw出力用のDtoHを先行投入する。実際にCPUから参照するまで待たないことで、
    // 後続フレームのOpenCL処理と転送をオーバーラップさせる。
    RGY_ERR queueMapCL(RGYOpenCLQueue *clqueue) {
        if (clqueue == nullptr) {
            return RGY_ERR_NULL_PTR;
        }
        auto clframe = m_surf.cl();
        if (clframe == nullptr) {
            return RGY_ERR_INVALID_OPERATION;
        }
        if (clframe->isMapped()) {
            return RGY_ERR_NONE;
        }
        m_rawMapPending = true;
        auto err = clframe->queueMapBuffer(*clqueue, CL_MAP_READ, m_clevents);
        if (err != RGY_ERR_NONE) {
            return err;
        }
        return clqueue->flush();
    }

    RGY_ERR waitDependencies() {
        const auto err = RGYOpenCLEvent::wait(m_clevents);
        m_clevents.clear();
        m_dependencyFrame.reset();
        return err;
    }
    virtual void depend_clear() override {
        waitDependencies();
    }
    virtual RGY_ERR isDependReady(bool& ready) const override {
        ready = true;
        for (const auto& event : m_clevents) {
            bool complete = false;
            auto err = event.isComplete(complete);
            if (err != RGY_ERR_NONE) return err;
            if (!complete) {
                ready = false;
                return RGY_ERR_NONE;
            }
        }
        if (m_dependencyFrame) return m_dependencyFrame->isDependReady(ready);
        return RGY_ERR_NONE;
    }

    RGY_ERR writeAMF(RGYOutput *writer) {
        auto amfsurf = m_surf.amf();
        amfsurf->amf()->Convert(amf::AMF_MEMORY_HOST);
        auto err = writer->WriteNextFrame(m_surf.frame());
        return err;
    }

    RGY_ERR writeCL(RGYOutput *writer, RGYOpenCLQueue *clqueue) {
        auto clframe = m_surf.cl();
        auto err = queueMapCL(clqueue);
        if (err != RGY_ERR_NONE) {
            return err;
        }
        err = clframe->mapWait();
        if (err != RGY_ERR_NONE) {
            return err;
        }
        auto mappedframe = clframe->mappedHost();
        err = writer->WriteNextFrame(mappedframe);
        const auto unmapErr = clframe->unmapBuffer();
        // unmapBuffer()はmapオブジェクト自体を保持するため、そのままだとサーフェス再利用時に
        // isMapped()がtrueのままとなり、unmap済みのnullポインタを出力してしまう。
        clframe->resetMappedFrame();
        m_rawMapPending = false;
        return (err != RGY_ERR_NONE) ? err : unmapErr;
    }

    RGY_ERR writeSYS(RGYOutput *writer) {
        auto sysframe = m_surf.sys();
        const auto& info = sysframe->frameInfo();
        // VAサーフェスを参照するSYSオブジェクトは、ホスト画素として出力できない。
        if (info.mem_type != RGY_MEM_TYPE_CPU || info.ptr[0] == nullptr) {
            _ftprintf(stderr, _T("SYSサーフェスをraw出力できません: CPUメモリ上の画素が必要です。\n"));
            return RGY_ERR_INVALID_OPERATION;
        }
        if (info.csp <= RGY_CSP_NA || info.csp >= RGY_CSP_COUNT || info.width <= 0 || info.height <= 0) {
            _ftprintf(stderr, _T("SYSサーフェスをraw出力できません: フレーム形式または解像度が無効です。\n"));
            return RGY_ERR_INVALID_OPERATION;
        }
        for (int i = 0; i < RGY_CSP_PLANES[info.csp]; i++) {
            const auto plane = getPlane(&info, (RGY_PLANE)i);
            if (plane.ptr[0] == nullptr || plane.pitch[0] <= 0) {
                _ftprintf(stderr, _T("SYSサーフェスをraw出力できません: プレーン%dのホスト画素またはピッチが無効です。\n"), i);
                return RGY_ERR_INVALID_OPERATION;
            }
        }
        // 上流処理の完了を待ってから、マップ不要のホストフレームを渡す。
        const auto err = RGYOpenCLEvent::wait(m_clevents);
        if (err != RGY_ERR_NONE) return err;
        return writer->WriteNextFrame(sysframe);
    }

    virtual RGY_ERR write([[maybe_unused]] RGYOutput *writer, [[maybe_unused]] RGYOpenCLQueue *clqueue, [[maybe_unused]] RGYFilterSsim *videoQualityMetric) override {
        if (!writer || writer->getOutType() == OUT_TYPE_NONE) {
            return RGY_ERR_NOT_INITIALIZED;
        }
        if (writer->getOutType() != OUT_TYPE_SURFACE) {
            return RGY_ERR_INVALID_OPERATION;
        }
        if (m_surf.amf() != nullptr) return writeAMF(writer);
        if (m_surf.cl() != nullptr) return writeCL(writer, clqueue);
        if (m_surf.sys() != nullptr) return writeSYS(writer);
        return RGY_ERR_INVALID_OPERATION;
    }
};

class PipelineTaskOutputBitstream : public PipelineTaskOutput {
protected:
    std::shared_ptr<RGYBitstream> m_bs;
public:
    PipelineTaskOutputBitstream(std::shared_ptr<RGYBitstream> bs) : PipelineTaskOutput(PipelineTaskOutputType::BITSTREAM), m_bs(bs) {};
    virtual ~PipelineTaskOutputBitstream() {};

    std::shared_ptr<RGYBitstream>& bitstream() { return m_bs; }

    virtual RGY_ERR write([[maybe_unused]] RGYOutput *writer, [[maybe_unused]] RGYOpenCLQueue *clqueue, [[maybe_unused]] RGYFilterSsim *videoQualityMetric) override {
        if (!writer || writer->getOutType() == OUT_TYPE_NONE) {
            return RGY_ERR_NOT_INITIALIZED;
        }
        if (writer->getOutType() != OUT_TYPE_BITSTREAM) {
            return RGY_ERR_INVALID_OPERATION;
        }
        if (videoQualityMetric) {
            if (!videoQualityMetric->decodeStarted()) {
                const auto err = videoQualityMetric->initDecode(m_bs.get());
                if (err != RGY_ERR_NONE) {
                    return err;
                }
            }
            {
                const auto err = videoQualityMetric->addBitstream(m_bs.get());
                if (err != RGY_ERR_NONE) {
                    return err;
                }
            }
            {
                const auto err = videoQualityMetric->metricStatus();
                if (err != RGY_ERR_NONE) {
                    return err;
                }
            }
        }
        return writer->WriteNextFrame(m_bs.get());
    }
};

enum class PipelineTaskType {
    UNKNOWN,
    AMFDEC,
    AMFVPP,
    AMFENC,
    VAAPIENC,
    INPUT,
    INPUTCL,
    CHECKPTS,
    TRIM,
    AUDIO,
    OUTPUTRAW,
    OPENCL,
    VIDEOMETRIC,
    PECOLLECT,
};

static const TCHAR *getPipelineTaskTypeName(PipelineTaskType type) {
    switch (type) {
    case PipelineTaskType::AMFVPP:      return _T("AMFVPP");
    case PipelineTaskType::AMFDEC:      return _T("AMFDEC");
    case PipelineTaskType::AMFENC:      return _T("AMFENC");
    case PipelineTaskType::VAAPIENC:    return _T("VAAPIENC");
    case PipelineTaskType::INPUT:       return _T("INPUT");
    case PipelineTaskType::INPUTCL:     return _T("INPUTCL");
    case PipelineTaskType::CHECKPTS:    return _T("CHECKPTS");
    case PipelineTaskType::TRIM:        return _T("TRIM");
    case PipelineTaskType::OPENCL:      return _T("OPENCL");
    case PipelineTaskType::AUDIO:       return _T("AUDIO");
    case PipelineTaskType::VIDEOMETRIC: return _T("VIDEOMETRIC");
    case PipelineTaskType::OUTPUTRAW:   return _T("OUTRAW");
    case PipelineTaskType::PECOLLECT:   return _T("PECOLLECT");
    default: return _T("UNKNOWN");
    }
}

// Alllocするときの優先度 値が高い方が優先
static const int getPipelineTaskAllocPriority(PipelineTaskType type) {
    switch (type) {
    case PipelineTaskType::AMFENC:    return 3;
    case PipelineTaskType::VAAPIENC:  return 3;
    case PipelineTaskType::AMFDEC:    return 2;
    case PipelineTaskType::AMFVPP:    return 1;
    case PipelineTaskType::INPUT:
    case PipelineTaskType::INPUTCL:
    case PipelineTaskType::CHECKPTS:
    case PipelineTaskType::TRIM:
    case PipelineTaskType::OPENCL:
    case PipelineTaskType::AUDIO:
    case PipelineTaskType::OUTPUTRAW:
    case PipelineTaskType::VIDEOMETRIC:
    case PipelineTaskType::PECOLLECT:
    default: return 0;
    }
}

class PipelineTask {
protected:
    PipelineTaskType m_type;
    amf::AMFContextPtr m_context;
    std::deque<std::unique_ptr<PipelineTaskOutput>> m_outQeueue;
    PipelineTaskSurfaces m_workSurfs;
    int m_inFrames;
    int m_outFrames;
    int m_outMaxQueueSize;
    std::shared_ptr<RGYLog> m_log;
    std::unique_ptr<PipelineTaskStopWatch> m_stopwatch;
    // ワークサーフェス確保時の解像度。入力途中の解像度変更でサーフェスの解像度(frame.width/height)を書き換えるため、確保時のサイズを別に覚えておく必要がある
    // 注意: PipelineTaskInput::requiredSurfOut()はcrop適用前のサイズで要求するので、この値は「crop適用後の初期解像度」とは一致しない(cropの分だけ大きい)
    //       確保サイズと論理解像度は必ず別管理すること。混同するとmap範囲外書き込み(LoadNextFrameCL()のコメント参照)を招く
    int m_workSurfAllocWidth;
    int m_workSurfAllocHeight;
    RGYFrameInfo m_workSurfAllocInfo;
public:
    PipelineTask() : m_type(PipelineTaskType::UNKNOWN), m_context(), m_outQeueue(), m_workSurfs(), m_inFrames(0), m_outFrames(0), m_outMaxQueueSize(0), m_log(), m_workSurfAllocWidth(0), m_workSurfAllocHeight(0), m_workSurfAllocInfo() {};
    PipelineTask(PipelineTaskType type, amf::AMFContextPtr conetxt, int outMaxQueueSize, std::shared_ptr<RGYLog> log) :
        m_type(type), m_context(conetxt), m_outQeueue(), m_workSurfs(), m_inFrames(0), m_outFrames(0), m_outMaxQueueSize(outMaxQueueSize), m_log(log), m_stopwatch(), m_workSurfAllocWidth(0), m_workSurfAllocHeight(0), m_workSurfAllocInfo() {
    };
    virtual ~PipelineTask() {
        // 出力キューはワークサーフェスへの参照を持つため、プールより先に解放する。
        m_outQeueue.clear();
        m_workSurfs.clear();
    }
    virtual void setStopWatch() {};
    virtual void printStopWatch(const int64_t totalTicks, const size_t maxLen) {
        if (m_stopwatch) {
            const auto strlines = split(m_stopwatch->print(totalTicks, maxLen), _T("\n"));
            for (auto& str : strlines) {
                if (str.length() > 0) {
                    PrintMes(RGY_LOG_INFO, _T("%s\n"), str.c_str());
                }
            }
        }
    }
    virtual int64_t getStopWatchTotal() const {
        return (m_stopwatch) ? m_stopwatch->totalTicks() : 0ll;
    }
    virtual size_t getStopWatchMaxWorkStrLen() const {
        return (m_stopwatch) ? m_stopwatch->maxWorkStrLen() : 0u;
    }
    virtual bool isPassThrough() const { return false; }
    virtual tstring print() const { return getPipelineTaskTypeName(m_type); }
    virtual std::optional<std::pair<RGYFrameInfo, int>> requiredSurfIn() = 0;
    virtual std::optional<std::pair<RGYFrameInfo, int>> requiredSurfOut() = 0;
    virtual RGY_ERR sendFrame(std::unique_ptr<PipelineTaskOutput>& frame) = 0;
    virtual RGY_ERR getOutputFrameInfo(RGYFrameInfo& info) { info = RGYFrameInfo(); return RGY_ERR_NONE; }
    virtual int additionalOutputSurfaces() const { return 0; }
    virtual std::vector<std::unique_ptr<PipelineTaskOutput>> getOutput(const bool sync) {
        if (m_stopwatch) m_stopwatch->set(1);
        std::vector<std::unique_ptr<PipelineTaskOutput>> output;
        while ((int)m_outQeueue.size() > m_outMaxQueueSize) {
            auto out = std::move(m_outQeueue.front());
            m_outQeueue.pop_front();
            // 非同期のVA経路では、完了イベントと入力フレームの参照を次のタスクへ渡す。
            if (sync) {
                out->waitsync();
                out->depend_clear();
            }
            m_outFrames++;
            output.push_back(std::move(out));
        }
        if (m_stopwatch) m_stopwatch->add(1, 0);
        return output;
    }
    bool isAMFTask() const { return isAMFTask(m_type); }
    bool isAMFTask(const PipelineTaskType task) const {
        return task == PipelineTaskType::AMFDEC
            || task == PipelineTaskType::AMFVPP
            || task == PipelineTaskType::AMFENC;
    }
    // mfx関連とそうでないtaskのやり取りでロックが必要
    bool requireSync(const PipelineTaskType nextTaskType) const {
        // OPENCL->AMFENCのサーフェス投入で完了待ちとSubmitInputを入力スレッドへ移し、
        // メインスレッドの次フレーム処理(デコード・フィルタ投入)と並列化する。
        if (m_type == PipelineTaskType::OPENCL && nextTaskType == PipelineTaskType::AMFENC) {
            return false;
        }
        return isAMFTask(m_type) != isAMFTask(nextTaskType);
    }
    int workSurfacesAllocPriority() const {
        return getPipelineTaskAllocPriority(m_type);
    }
    size_t workSurfacesCount() const {
        return m_workSurfs.bufCount();
    }

    void PrintMes(RGYLogLevel log_level, const TCHAR *format, ...) {
        if (m_log.get() == nullptr) {
            if (log_level <= RGY_LOG_INFO) {
                return;
            }
        } else if (log_level < m_log->getLogLevel(RGY_LOGT_CORE)) {
            return;
        }

        va_list args;
        va_start(args, format);

        int len = _vsctprintf(format, args) + 1; // _vscprintf doesn't count terminating '\0'
        vector<TCHAR> buffer(len, 0);
        _vstprintf_s(buffer.data(), len, format, args);
        va_end(args);

        tstring mes = getPipelineTaskTypeName(m_type) + tstring(_T(": ")) + buffer.data();

        if (m_log.get() != nullptr) {
            m_log->write(log_level, RGY_LOGT_CORE, mes.c_str());
        } else {
            _ftprintf(stderr, _T("%s"), mes.c_str());
        }
    }
protected:
    RGY_ERR workSurfacesClear() {
        if (m_outQeueue.size() != 0) {
            return RGY_ERR_UNSUPPORTED;
        }
        if (!m_workSurfs.isAllFree()) {
            return RGY_ERR_UNSUPPORTED;
        }
        return RGY_ERR_NONE;
    }
public:
    virtual cl_mem_flags workSurfaceCLMemFlags() const {
        return CL_MEM_READ_WRITE | CL_MEM_ALLOC_HOST_PTR;
    }
    RGY_ERR workSurfacesAllocCL(const int numFrames, const RGYFrameInfo &frame, RGYOpenCLContext *cl) {
        auto sts = workSurfacesClear();
        if (sts != RGY_ERR_NONE) {
            PrintMes(RGY_LOG_ERROR, _T("allocWorkSurfaces:   Failed to clear old surfaces: %s.\n"), get_err_mes(sts));
            return sts;
        }
        PrintMes(RGY_LOG_DEBUG, _T("allocWorkSurfaces:   cleared old surfaces: %s.\n"), get_err_mes(sts));

        // OpenCLフレームの確保
        const cl_mem_flags memFlags = workSurfaceCLMemFlags();
        std::vector<std::unique_ptr<RGYCLFrame>> frames(numFrames);
        for (size_t i = 0; i < frames.size(); i++) {
            //CPUとのやり取りが効率化できるよう、既定ではCL_MEM_ALLOC_HOST_PTRを指定する
            //dGPUの非同期ステージング時はVRAM直確保(CL_MEM_READ_WRITE)とする
            frames[i] = cl->createFrameBuffer(frame, memFlags);
        }
        m_workSurfs.setSurfaces(frames);
        m_workSurfAllocWidth = frame.width;   // 実際に確保したサイズを記録する。requiredSurfOut()の戻り値ではなく必ずここの実引数から取ること
        m_workSurfAllocHeight = frame.height;
        m_workSurfAllocInfo = frame;
        return RGY_ERR_NONE;
    }
    RGY_ERR workSurfacesAllocSys(const int numFrames, const RGYFrameInfo& frame, bool passHWFrame = false) {
        auto sts = workSurfacesClear();
        if (sts != RGY_ERR_NONE) return sts;
        std::vector<std::unique_ptr<RGYSysFrame>> frames(numFrames);
        for (auto& sys : frames) {
            if (passHWFrame) {
                sys = std::make_unique<RGYFrameHWAVFrame>(frame);
                continue;
            }
            sys = std::make_unique<RGYSysFrame>();
            sts = sys->allocate(frame);
            if (sts != RGY_ERR_NONE) return sts;
        }
        m_workSurfs.setSurfaces(frames);
        m_workSurfAllocWidth = frame.width;
        m_workSurfAllocHeight = frame.height;
        return RGY_ERR_NONE;
    }
    PipelineTaskSurfaceType workSurfaceType() const {
        if (m_workSurfs.bufCount() == 0) {
            return PipelineTaskSurfaceType::UNKNOWN;
        }
        return m_workSurfs.type();
    }
    // 使用中でないフレームを探してきて、参照カウンタを加算したものを返す
    // 破棄時にアプリ側の参照カウンタを減算するようにshared_ptrで設定してある
    PipelineTaskSurface getWorkSurf() {
        if (m_workSurfs.bufCount() == 0) {
            PrintMes(RGY_LOG_ERROR, _T("getWorkSurf:   No buffer allocated!\n"));
            return PipelineTaskSurface();
        }
        for (int i = 0; i < RGY_WAIT_INTERVAL; i++) {
            PipelineTaskSurface s = m_workSurfs.getFreeSurf();
            if (s != nullptr) {
                return s;
            }
            sleep_hybrid(i);
        }
        PrintMes(RGY_LOG_ERROR, _T("getWorkSurf:   Failed to get work surface, all %d frames used.\n"), m_workSurfs.bufCount());
        return PipelineTaskSurface();
    }

    void setOutputMaxQueueSize(int size) { m_outMaxQueueSize = size; }

    PipelineTaskType taskType() const { return m_type; }
    int inputFrames() const { return m_inFrames; }
    int outputFrames() const { return m_outFrames; }
    int outputMaxQueueSize() const { return m_outMaxQueueSize; }
};

class PipelineTaskInput : public PipelineTask {
    RGYInput *m_input;
    std::shared_ptr<RGYOpenCLContext> m_cl;
    int64_t m_endPts; // 並列処理時用の終了時刻 (この時刻は含まないようにする) -1の場合は制限なし(最後まで)
    // 前回リーダーから受け取ったフレームの解像度(crop適用後)。解像度変更のログを変化時のみ出すために保持する
    int m_lastInputWidth;
    int m_lastInputHeight;
    // adapt-resolutionの値は「実フレームの論理解像度」ではなく、再利用するOpenCL入力面の確保上限として別管理する。
    // GetInputFrameInfo()を最大値に書き換えると、初期フィルタ構成やエンコーダ出力解像度まで最大値として初期化されてしまう。
    int m_adaptResolutionMaxWidth;
    int m_adaptResolutionMaxHeight;
    std::unique_ptr<RGYOpenCLQueue> m_uploadQueue;
    // OpenCL入力向け: メインスレッドのGPU投入とSWデコード+CPU色空間変換を並列化するための先読みスレッド。
    // OpenCLのmap/unmapとworkSurfs操作はメインスレッドのみで行い、ワーカースレッドはmap済みバッファへのLoadNextFrameのみを行う。
    static constexpr size_t PREFETCH_DEPTH = 3;
    struct StagingSlot {
        std::unique_ptr<RGYCLFrame> frame;
        RGYOpenCLEvent uploadEvent;
    };
    struct PrefetchSlot {
        PipelineTaskSurface surfWork;
        size_t stagingIdx = 0;
        int surfaceWidth = 0;
        int surfaceHeight = 0;
        RGY_ERR err = RGY_ERR_NONE;
        int readerWidth = 0;
        int readerHeight = 0;
        RGYInput::PrefetchProgress progress;
    };
    bool m_enableAsyncPrefetch;
    bool m_useDeviceStaging;
    std::vector<StagingSlot> m_stagingSlots;
    std::deque<size_t> m_freeStagingSlots;
    std::thread m_prefetchThread;
    std::mutex m_prefetchMutex;
    unique_event m_prefetchEmpty;
    unique_event m_prefetchFilled;
    std::deque<PrefetchSlot> m_emptyPrefetchQueue;
    std::deque<PrefetchSlot> m_filledPrefetchQueue;
    size_t m_prefetchInFlight;
    bool m_prefetchStop;
    bool m_prefetchWorkerEof;
    static bool isDiscreteCLDevice(const std::shared_ptr<RGYOpenCLContext>& cl) {
        if (!cl || cl->queue().devid() == nullptr) return false;
        cl_bool unified = CL_TRUE;
        if (clGetDeviceInfo(cl->queue().devid(), CL_DEVICE_HOST_UNIFIED_MEMORY, sizeof(unified), &unified, nullptr) != CL_SUCCESS) {
            return false;
        }
        return unified == CL_FALSE;
    }
public:
    PipelineTaskInput(amf::AMFContextPtr context, int64_t endPts, int outMaxQueueSize, RGYInput *input, std::shared_ptr<RGYOpenCLContext> cl,
        int adaptResolutionMaxWidth, int adaptResolutionMaxHeight, std::shared_ptr<RGYLog> log, bool enableAsyncPrefetch = false)
        : PipelineTask(PipelineTaskType::INPUT, context, outMaxQueueSize, log), m_input(input), m_cl(cl), m_endPts(endPts),
        m_lastInputWidth(0), m_lastInputHeight(0),
        m_adaptResolutionMaxWidth(adaptResolutionMaxWidth), m_adaptResolutionMaxHeight(adaptResolutionMaxHeight), m_uploadQueue(),
        m_enableAsyncPrefetch(enableAsyncPrefetch), m_useDeviceStaging(enableAsyncPrefetch && isDiscreteCLDevice(cl)),
        m_stagingSlots(), m_freeStagingSlots(), m_prefetchThread(), m_prefetchMutex(),
        m_prefetchEmpty(CreateEventUnique(nullptr, false, false)), m_prefetchFilled(CreateEventUnique(nullptr, false, false)),
        m_emptyPrefetchQueue(), m_filledPrefetchQueue(), m_prefetchInFlight(0), m_prefetchStop(false), m_prefetchWorkerEof(false)
    {
    };
    virtual cl_mem_flags workSurfaceCLMemFlags() const override {
        return m_useDeviceStaging ? CL_MEM_READ_WRITE : (CL_MEM_READ_WRITE | CL_MEM_ALLOC_HOST_PTR);
    }
    // リーダーが出力するフレームの解像度を得る (avsw入力の解像度変更追従で使用)
    // GetInputFrameInfo()のsrcWidth/srcHeightはcrop適用前の値だが、このタスクは getInputCodec() == RGY_CODEC_UNKNOWN のときのみ生成される
    // = リーダー側でcrop適用済みなので、cropを差し引いた値がサーフェスに載る解像度となる (initFilters()のcropRequiredがfalseになるのと同じ条件)
    std::pair<int, int> getReaderOutputResolution() {
        const auto inputFrameInfo = m_input->GetInputFrameInfo();
        return std::make_pair(
            inputFrameInfo.srcWidth  - inputFrameInfo.crop.e.left - inputFrameInfo.crop.e.right,
            inputFrameInfo.srcHeight - inputFrameInfo.crop.e.up   - inputFrameInfo.crop.e.bottom);
    }
    // 解像度変更を検出した場合にログを出す(変化した最初のフレームのみ)
    void printInputResolutionChange(const int newWidth, const int newHeight) {
        if (m_lastInputWidth != newWidth || m_lastInputHeight != newHeight) {
            if (m_lastInputWidth > 0) {
                PrintMes(RGY_LOG_DEBUG, _T("input frame surface resolution updated from %dx%d to %dx%d.\n"),
                    m_lastInputWidth, m_lastInputHeight, newWidth, newHeight);
            }
            m_lastInputWidth = newWidth;
            m_lastInputHeight = newHeight;
        }
    }
    virtual ~PipelineTaskInput() {
        stopPrefetchThread();
        if (m_uploadQueue) {
            // 異常終了時に残ったmapも、専用キューが有効な間に解放して完了させる。
            m_outQeueue.clear();
            m_workSurfs.clear();
            m_uploadQueue->finish();
        }
    };
    virtual int additionalOutputSurfaces() const override {
        return m_enableAsyncPrefetch ? (int)PREFETCH_DEPTH : 0;
    }
    virtual void setStopWatch() override {
        m_stopwatch = std::make_unique<PipelineTaskStopWatch>(
            std::vector<tstring>{ _T("getWorkSurf"), _T("queueMapBuffer"), _T("LoadNextFrame"), _T("unmapBuffer") },
            std::vector<tstring>{_T("")}
        );
    }
    virtual std::optional<std::pair<RGYFrameInfo, int>> requiredSurfIn() override { return std::nullopt; };
    virtual std::optional<std::pair<RGYFrameInfo, int>> requiredSurfOut() override {
        const auto inputFrameInfo = m_input->GetInputFrameInfo();
        RGYFrameInfo info(inputFrameInfo.srcWidth, inputFrameInfo.srcHeight, inputFrameInfo.csp, inputFrameInfo.bitdepth, inputFrameInfo.picstruct, RGY_MEM_TYPE_GPU);
        // requiredSurfOut()の戻り値はallocatePiplelineFrames()でのみ確保寸法として使われる。ここだけを最大値へ広げ、
        // LoadNextFrameCL()がunmap後に設定するframe.width/heightは各フレームの実解像度のまま下流へ伝える。
        // この分離を崩すと、先頭から最大解像度の映像として処理されるか、拡大時にmap範囲外書き込みになる。
        info.width = std::max(info.width, m_adaptResolutionMaxWidth);
        info.height = std::max(info.height, m_adaptResolutionMaxHeight);
        return std::make_pair(info, m_outMaxQueueSize);
    };
    void startPrefetchThread() {
        if (m_prefetchThread.joinable()) return;
        m_prefetchStop = false;
        m_prefetchWorkerEof = false;
        m_prefetchThread = std::thread([this, frameIn = m_input->inputFrameCount()]() mutable {
            for (;;) {
                PrefetchSlot slot;
                {
                    std::unique_lock<std::mutex> lock(m_prefetchMutex);
                    // 自動リセットイベントは通知がまとまるため、必ずキューを先に確認する。
                    while (!m_prefetchStop && m_emptyPrefetchQueue.empty()) {
                        lock.unlock();
                        WaitForSingleObject(m_prefetchEmpty.get(), INFINITE);
                        lock.lock();
                    }
                    if (m_prefetchStop) break;
                    slot = std::move(m_emptyPrefetchQueue.front());
                    m_emptyPrefetchQueue.pop_front();
                }
                auto mappedframe = m_useDeviceStaging
                    ? m_stagingSlots[slot.stagingIdx].frame->mappedHost()
                    : slot.surfWork.cl()->mappedHost();
                slot.progress.frameIn = frameIn;
                auto err = m_input->loadPrefetchedFrame(mappedframe, slot.progress);
                frameIn = slot.progress.frameIn;
                if (err != RGY_ERR_NONE) {
                    if (err == RGY_ERR_MORE_DATA) {
                        err = RGY_ERR_MORE_BITSTREAM;
                    } else {
                        PrintMes(RGY_LOG_ERROR, _T("Error in reader: %s.\n"), get_err_mes(err));
                    }
                    slot.err = err;
                } else {
                    const auto [rw, rh] = getReaderOutputResolution();
                    slot.readerWidth = rw;
                    slot.readerHeight = rh;
                    slot.err = RGY_ERR_NONE;
                }
                const bool reachedEnd = (slot.err != RGY_ERR_NONE);
                {
                    std::lock_guard<std::mutex> lock(m_prefetchMutex);
                    m_filledPrefetchQueue.push_back(std::move(slot));
                    if (reachedEnd) {
                        m_prefetchWorkerEof = true;
                    }
                }
                SetEvent(m_prefetchFilled.get());
                if (reachedEnd) break;
            }
        });
    }

    void stopPrefetchThread() {
        {
            std::lock_guard<std::mutex> lock(m_prefetchMutex);
            m_prefetchStop = true;
        }
        SetEvent(m_prefetchEmpty.get());
        if (m_prefetchThread.joinable()) {
            m_prefetchThread.join();
        }
        auto unmapRemaining = [&](std::deque<PrefetchSlot>& q) {
            while (!q.empty()) {
                auto slot = std::move(q.front());
                q.pop_front();
                if (m_useDeviceStaging) {
                    m_freeStagingSlots.push_back(slot.stagingIdx);
                } else if (slot.surfWork != nullptr && slot.surfWork.cl() != nullptr && m_uploadQueue) {
                    auto clframe = slot.surfWork.cl();
                    clframe->unmapBuffer(*m_uploadQueue);
                    m_uploadQueue->flush();
                    clframe->mapWait();
                    clframe->frame.width = slot.surfaceWidth;
                    clframe->frame.height = slot.surfaceHeight;
                }
            }
        };
        unmapRemaining(m_emptyPrefetchQueue);
        unmapRemaining(m_filledPrefetchQueue);
        if (m_useDeviceStaging && !m_stagingSlots.empty()) {
            for (auto& st : m_stagingSlots) {
                if (st.uploadEvent() != nullptr) {
                    st.uploadEvent.wait();
                    st.uploadEvent.reset();
                }
                if (st.frame && st.frame->isMapped() && m_uploadQueue) {
                    st.frame->unmapBuffer(*m_uploadQueue);
                    m_uploadQueue->flush();
                    st.frame->mapWait();
                }
            }
            m_stagingSlots.clear();
            m_freeStagingSlots.clear();
        }
        m_prefetchInFlight = 0;
    }

    RGY_ERR initStagingSlots() {
        if (!m_useDeviceStaging || !m_stagingSlots.empty()) {
            return RGY_ERR_NONE;
        }
        const size_t numSlots = PREFETCH_DEPTH + 1;
        m_stagingSlots.resize(numSlots);
        m_freeStagingSlots.clear();
        for (size_t i = 0; i < numSlots; i++) {
            auto frame = m_cl->createFrameBuffer(m_workSurfAllocInfo, CL_MEM_READ_ONLY | CL_MEM_ALLOC_HOST_PTR);
            if (!frame) {
                return RGY_ERR_MEMORY_ALLOC;
            }
            auto err = frame->queueMapBuffer(*m_uploadQueue, CL_MAP_WRITE);
            if (err == RGY_ERR_NONE) err = m_uploadQueue->flush();
            if (err == RGY_ERR_NONE) err = frame->mapWait();
            if (err != RGY_ERR_NONE) {
                PrintMes(RGY_LOG_ERROR, _T("Failed to map staging buffer: %s.\n"), get_err_mes(err));
                return err;
            }
            m_stagingSlots[i].frame = std::move(frame);
            m_freeStagingSlots.push_back(i);
        }
        return RGY_ERR_NONE;
    }

    RGY_ERR refillPrefetchSlots(const size_t targetDepth) {
        while (m_prefetchInFlight < targetDepth) {
            {
                std::lock_guard<std::mutex> lock(m_prefetchMutex);
                if (m_prefetchWorkerEof) break;
            }
            if (m_useDeviceStaging) {
                if (m_freeStagingSlots.empty()) {
                    if (m_prefetchInFlight == 0) return RGY_ERR_NOT_ENOUGH_BUFFER;
                    break;
                }
                const size_t stagingIdx = m_freeStagingSlots.front();
                m_freeStagingSlots.pop_front();
                if (m_stagingSlots[stagingIdx].uploadEvent() != nullptr) {
                    auto err = m_stagingSlots[stagingIdx].uploadEvent.wait();
                    m_stagingSlots[stagingIdx].uploadEvent.reset();
                    if (err != RGY_ERR_NONE) {
                        m_freeStagingSlots.push_front(stagingIdx);
                        return err;
                    }
                }
                PrefetchSlot slot;
                slot.stagingIdx = stagingIdx;
                {
                    std::lock_guard<std::mutex> lock(m_prefetchMutex);
                    m_emptyPrefetchQueue.push_back(std::move(slot));
                    m_prefetchInFlight++;
                }
                SetEvent(m_prefetchEmpty.get());
                continue;
            }
            PipelineTaskSurface surfWork = (m_prefetchInFlight == 0) ? getWorkSurf() : m_workSurfs.getFreeSurf();
            if (surfWork == nullptr) {
                // 進行中の処理がなければ、ワーカーも空きスロットを待ったままになる。
                if (m_prefetchInFlight == 0) return RGY_ERR_NOT_ENOUGH_BUFFER;
                break;
            }
            auto clframe = surfWork.cl();
            const int surfaceWidth = clframe->frame.width;
            const int surfaceHeight = clframe->frame.height;
            if (m_workSurfAllocHeight > 0
                && (clframe->frame.width != m_workSurfAllocWidth || clframe->frame.height != m_workSurfAllocHeight)) {
                clframe->frame.width = m_workSurfAllocWidth;
                clframe->frame.height = m_workSurfAllocHeight;
            }
            auto err = clframe->queueMapBuffer(*m_uploadQueue, CL_MAP_WRITE);
            if (err == RGY_ERR_NONE) err = m_uploadQueue->flush();
            if (err == RGY_ERR_NONE) err = clframe->mapWait();
            if (err != RGY_ERR_NONE) {
                // 途中までmapされた面も、キューへの登録前なのでここで解放する。
                clframe->unmapBuffer(*m_uploadQueue);
                m_uploadQueue->finish();
                clframe->frame.width = surfaceWidth;
                clframe->frame.height = surfaceHeight;
                PrintMes(RGY_LOG_ERROR, _T("Failed to map buffer: %s.\n"), get_err_mes(err));
                return err;
            }
            PrefetchSlot slot;
            slot.surfWork = std::move(surfWork);
            slot.surfaceWidth = surfaceWidth;
            slot.surfaceHeight = surfaceHeight;
            {
                std::lock_guard<std::mutex> lock(m_prefetchMutex);
                m_emptyPrefetchQueue.push_back(std::move(slot));
                m_prefetchInFlight++;
            }
            SetEvent(m_prefetchEmpty.get());
        }
        return RGY_ERR_NONE;
    }

    RGY_ERR LoadNextFrameCLPrefetch() {
        if (!m_uploadQueue) {
            m_uploadQueue = std::make_unique<RGYOpenCLQueue>(m_cl->createQueue(
                m_cl->queue().devid(), m_cl->queue().getProperties() & CL_QUEUE_PROFILING_ENABLE));
            if (m_uploadQueue->get() == nullptr) return RGY_ERR_DEVICE_FAILED;
        }
        if (m_useDeviceStaging) {
            auto stErr = initStagingSlots();
            if (stErr != RGY_ERR_NONE) {
                stopPrefetchThread();
                return stErr;
            }
        }
        startPrefetchThread();
        auto refillErr = refillPrefetchSlots(PREFETCH_DEPTH);
        if (refillErr != RGY_ERR_NONE) {
            stopPrefetchThread();
            return refillErr;
        }
        PrefetchSlot slot;
        {
            std::unique_lock<std::mutex> lock(m_prefetchMutex);
            while (m_filledPrefetchQueue.empty() && !m_prefetchStop && !m_prefetchWorkerEof) {
                lock.unlock();
                WaitForSingleObject(m_prefetchFilled.get(), INFINITE);
                lock.lock();
            }
            if (m_filledPrefetchQueue.empty()) {
                return m_prefetchWorkerEof ? RGY_ERR_MORE_BITSTREAM : RGY_ERR_ABORTED;
            }
            slot = std::move(m_filledPrefetchQueue.front());
            m_filledPrefetchQueue.pop_front();
            if (m_prefetchInFlight > 0) {
                m_prefetchInFlight--;
            }
        }
        if (m_useDeviceStaging) {
            auto mappedframe = m_stagingSlots[slot.stagingIdx].frame->mappedHost();
            auto err = slot.err;
            if (err == RGY_ERR_NONE) {
                err = m_input->publishPrefetchProgress(slot.progress);
            }
            if (m_endPts >= 0
                && (int64_t)mappedframe->timestamp() != AV_NOPTS_VALUE
                && (int64_t)mappedframe->timestamp() >= m_endPts) {
                m_freeStagingSlots.push_back(slot.stagingIdx);
                stopPrefetchThread();
                return RGY_ERR_MORE_BITSTREAM;
            }
            if (err != RGY_ERR_NONE) {
                m_freeStagingSlots.push_back(slot.stagingIdx);
                stopPrefetchThread();
                return err;
            }
            auto surfWork = getWorkSurf();
            if (surfWork == nullptr) {
                m_freeStagingSlots.push_back(slot.stagingIdx);
                stopPrefetchThread();
                PrintMes(RGY_LOG_ERROR, _T("failed to get work surface for input.\n"));
                return RGY_ERR_NOT_ENOUGH_BUFFER;
            }
            auto devFrame = surfWork.cl();
            devFrame->setPropertyFrom(mappedframe);
            printInputResolutionChange(slot.readerWidth, slot.readerHeight);
            devFrame->frame.width = slot.readerWidth;
            devFrame->frame.height = slot.readerHeight;
            RGYFrameInfo srcInfo = mappedframe->frame;
            srcInfo.width = slot.readerWidth;
            srcInfo.height = slot.readerHeight;
            srcInfo.mem_type = RGY_MEM_TYPE_CPU;
            RGYOpenCLEvent uploadEvent;
            // dGPU向け: 常駐ピン留めステージングから専用転送キューでVRAMへ非同期HtoD転送する。
            auto clerr = m_cl->copyFrame(&devFrame->frame, &srcInfo, nullptr, *m_uploadQueue, {}, &uploadEvent);
            if (clerr == RGY_ERR_NONE) {
                clerr = m_uploadQueue->flush();
            }
            m_stagingSlots[slot.stagingIdx].uploadEvent = uploadEvent;
            m_freeStagingSlots.push_back(slot.stagingIdx);
            if (clerr != RGY_ERR_NONE) {
                PrintMes(RGY_LOG_ERROR, _T("Failed to upload staged input frame: %s.\n"), get_err_mes(clerr));
                stopPrefetchThread();
                return clerr;
            }
            surfWork.frame()->setDuration(mappedframe->duration());
            surfWork.frame()->setTimestamp(mappedframe->timestamp());
            surfWork.frame()->setPicstruct(mappedframe->picstruct());
            surfWork.frame()->setFlags(mappedframe->flags());
            surfWork.frame()->setDataList(mappedframe->dataList());
            surfWork.frame()->setInputFrameId(m_inFrames++);
            surfWork.setReadyEvent(uploadEvent);
            m_outQeueue.push_back(std::make_unique<PipelineTaskOutputSurf>(surfWork));
            refillErr = refillPrefetchSlots(PREFETCH_DEPTH);
            if (refillErr != RGY_ERR_NONE) stopPrefetchThread();
            return refillErr;
        }
        auto clframe = slot.surfWork.cl();
        auto mappedframe = clframe->mappedHost();
        auto err = slot.err;
        clframe->setPropertyFrom(mappedframe);
        auto clerr = clframe->unmapBuffer(*m_uploadQueue);
        if (clerr != RGY_ERR_NONE) {
            PrintMes(RGY_LOG_ERROR, _T("Failed to unmap buffer: %s.\n"), get_err_mes(clerr));
            if (err == RGY_ERR_NONE) {
                err = clerr;
            }
        }
        if (clerr == RGY_ERR_NONE) {
            clerr = m_uploadQueue->flush();
            if (clerr == RGY_ERR_NONE) clerr = clframe->mapWait();
            if (err == RGY_ERR_NONE && clerr != RGY_ERR_NONE) err = clerr;
        }
        if (err == RGY_ERR_NONE) {
            err = m_input->publishPrefetchProgress(slot.progress);
        }
        if (err == RGY_ERR_NONE) {
            printInputResolutionChange(slot.readerWidth, slot.readerHeight);
            clframe->frame.width = slot.readerWidth;
            clframe->frame.height = slot.readerHeight;
        } else {
            clframe->frame.width = slot.surfaceWidth;
            clframe->frame.height = slot.surfaceHeight;
        }
        if (m_endPts >= 0
            && (int64_t)mappedframe->timestamp() != AV_NOPTS_VALUE
            && (int64_t)mappedframe->timestamp() >= m_endPts) {
            stopPrefetchThread();
            return RGY_ERR_MORE_BITSTREAM;
        }
        if (err != RGY_ERR_NONE) {
            stopPrefetchThread();
            return err;
        }
        slot.surfWork.frame()->setDuration(mappedframe->duration());
        slot.surfWork.frame()->setTimestamp(mappedframe->timestamp());
        slot.surfWork.frame()->setInputFrameId(mappedframe->inputFrameId());
        slot.surfWork.frame()->setPicstruct(mappedframe->picstruct());
        slot.surfWork.frame()->setFlags(mappedframe->flags());
        slot.surfWork.frame()->setDataList(mappedframe->dataList());
        slot.surfWork.frame()->setInputFrameId(m_inFrames++);
        m_outQeueue.push_back(std::make_unique<PipelineTaskOutputSurf>(slot.surfWork));
        // 次フレームを即座にワーカーへ補充し、後段のGPU処理と並列デコードを継続する。
        refillErr = refillPrefetchSlots(PREFETCH_DEPTH);
        if (refillErr != RGY_ERR_NONE) stopPrefetchThread();
        return refillErr;
    }
    RGY_ERR LoadNextFrameCL() {
        if (m_enableAsyncPrefetch && m_workSurfs.bufCount() >= PREFETCH_DEPTH + 2) {
            return LoadNextFrameCLPrefetch();
        }
        auto surfWork = getWorkSurf();
        if (surfWork == nullptr) {
            PrintMes(RGY_LOG_ERROR, _T("failed to get work surface for input.\n"));
            return RGY_ERR_NOT_ENOUGH_BUFFER;
        }
        if (m_stopwatch) m_stopwatch->add(0, 0);
        auto clframe = surfWork.cl();
        const int surfaceWidth = clframe->frame.width;
        const int surfaceHeight = clframe->frame.height;
        // 【重要】mapするサイズは pitch * frame.height から計算されるため(RGYCLFrameMap::map)、解像度変更で縮めたままの解像度でmapすると、
        // その後解像度が元に戻ったときにreaderがmap範囲外へ書き込むことになる。map前に確保時の解像度へ戻しておく。
        // 厄介なのはCL_MEM_ALLOC_HOST_PTRでバッファ自体は初期解像度で確保されているため、範囲外書き込みでもクラッシュせず静かにデータが壊れること。
        // 根本原因はgetWorkSurf()に解像度チェックが無いことだが、ここでは対症療法を採っている(NVEnc/QSVEncも同様)
        if (m_workSurfAllocHeight > 0
            && (clframe->frame.width != m_workSurfAllocWidth || clframe->frame.height != m_workSurfAllocHeight)) {
            clframe->frame.width = m_workSurfAllocWidth;
            clframe->frame.height = m_workSurfAllocHeight;
        }
        if (!m_uploadQueue) {
            m_uploadQueue = std::make_unique<RGYOpenCLQueue>(m_cl->createQueue(
                m_cl->queue().devid(), m_cl->queue().getProperties() & CL_QUEUE_PROFILING_ENABLE));
            if (m_uploadQueue->get() == nullptr) return RGY_ERR_DEVICE_FAILED;
        }
        auto& uploadQueue = *m_uploadQueue;
        // 先頭CspCropの完了まで下流が参照を保持するため、再取得時には前回の読み込みが終わっている。
        // ROCmの別キューmapの待機漏れを避け、mapには他キューのイベントを渡さない。
        auto err = clframe->queueMapBuffer(uploadQueue, CL_MAP_WRITE);
        if (err != RGY_ERR_NONE) {
            clframe->frame.width = surfaceWidth;
            clframe->frame.height = surfaceHeight;
            PrintMes(RGY_LOG_ERROR, _T("Failed to map buffer: %s.\n"), get_err_mes(err));
            return err;
        }
        if (m_uploadQueue) {
            err = uploadQueue.flush();
            if (err != RGY_ERR_NONE) return err;
        }
        err = clframe->mapWait();
        if (err != RGY_ERR_NONE) return err;
        if (m_stopwatch) m_stopwatch->add(0, 1);
        auto mappedframe = clframe->mappedHost();
        err = m_input->LoadNextFrame(mappedframe);
        if (err != RGY_ERR_NONE) {
            //Unlockする必要があるので、ここに入ってもすぐにreturnしてはいけない
            if (err == RGY_ERR_MORE_DATA) { // EOF
                err = RGY_ERR_MORE_BITSTREAM; // EOF を PipelineTaskMFXDecode のreturnコードに合わせる
            } else {
                PrintMes(RGY_LOG_ERROR, _T("Error in reader: %s.\n"), get_err_mes(err));
            }
        }
        if (m_stopwatch) m_stopwatch->add(0, 2);
        clframe->setPropertyFrom(mappedframe);
        auto clerr = clframe->unmapBuffer(uploadQueue);
        if (clerr != RGY_ERR_NONE) {
            PrintMes(RGY_LOG_ERROR, _T("Failed to unmap buffer: %s.\n"), get_err_mes(err));
            if (err == RGY_ERR_NONE) {
                err = clerr;
            }
        }
        if (m_uploadQueue && clerr == RGY_ERR_NONE) {
            // map完了後のunmapには待機依存がない。各面のunmap完了をホストで待ってから下流へ渡す。
            // mapEventsはunmap時に更新されるため、mapWaitでunmapの完了も待てる。
            clerr = uploadQueue.flush();
            if (clerr == RGY_ERR_NONE) clerr = clframe->mapWait();
            if (err == RGY_ERR_NONE && clerr != RGY_ERR_NONE) err = clerr;
        }
        // 新解像度の反映はunmapの「後」に行う。map/unmapを確保時の解像度で揃えるため、この順序は動かしてはいけない
        // 下流(PipelineTaskOpenCL)はここで書いたframe.width/heightを見て解像度変更を検出するので、m_endPtsによる早期returnより手前に置く必要もある
        if (err == RGY_ERR_NONE) {
            const auto [readerWidth, readerHeight] = getReaderOutputResolution();
            printInputResolutionChange(readerWidth, readerHeight);
            clframe->frame.width = readerWidth;
            clframe->frame.height = readerHeight;
        } else {
            clframe->frame.width = surfaceWidth;  // エラー時はmap前の値へ戻す(次回のmap時にどのみち確保時解像度へ戻される)
            clframe->frame.height = surfaceHeight;
        }
        if (m_endPts >= 0
            && (int64_t)mappedframe->timestamp() != AV_NOPTS_VALUE // timestampが設定されていない場合は無視
            && (int64_t)mappedframe->timestamp() >= m_endPts) { // m_endPtsは含まないようにする(重要)
            return RGY_ERR_MORE_BITSTREAM; //入力ビットストリームは終了
        }
        if (err == RGY_ERR_NONE) {
            surfWork.frame()->setDuration(mappedframe->duration());
            surfWork.frame()->setTimestamp(mappedframe->timestamp());
            surfWork.frame()->setInputFrameId(mappedframe->inputFrameId());
            surfWork.frame()->setPicstruct(mappedframe->picstruct());
            surfWork.frame()->setFlags(mappedframe->flags());
            surfWork.frame()->setDataList(mappedframe->dataList());
            surfWork.frame()->setInputFrameId(m_inFrames++);
            m_outQeueue.push_back(std::make_unique<PipelineTaskOutputSurf>(surfWork));
        }
        if (m_stopwatch) m_stopwatch->add(0, 3);
        return err;
    }
    RGY_ERR LoadNextFrameAMF() {
        const auto inputFrameInfo = m_input->GetInputFrameInfo();
        amf::AMFSurfacePtr pSurface;
        auto ar = m_context->AllocSurface(amf::AMF_MEMORY_HOST, csp_rgy_to_enc(inputFrameInfo.csp),
            inputFrameInfo.srcWidth - inputFrameInfo.crop.e.left - inputFrameInfo.crop.e.right,
            inputFrameInfo.srcHeight - inputFrameInfo.crop.e.bottom - inputFrameInfo.crop.e.up,
            &pSurface);
        if (ar != AMF_OK) {
            PrintMes(RGY_LOG_ERROR, _T("Failed to allocate surface: %s.\n"), get_err_mes(err_to_rgy(ar)));
            return err_to_rgy(ar);
        }
        // AMF経路は毎フレームGetInputFrameInfo()の現在値でAllocSurface()するため、解像度変更には素で追従する(CL経路のようなプール使い回しの補正は不要)
        // ここではログを出すだけ。なお確保するのはAMF_MEMORY_HOSTなので、下流のOpenCLフィルタへ渡すにはConvertが必要(PipelineTaskOpenCL::sendFrame()参照)
        const auto [readerWidth, readerHeight] = getReaderOutputResolution();
        printInputResolutionChange(readerWidth, readerHeight);
        if (m_stopwatch) m_stopwatch->add(0, 0);
        pSurface->SetFrameType(frametype_rgy_to_enc(inputFrameInfo.picstruct));
        auto inputFrame = std::make_unique<RGYFrameAMF>(pSurface);
        auto err = m_input->LoadNextFrame(inputFrame.get());
        if (err == RGY_ERR_MORE_DATA) {// EOF
            err = RGY_ERR_MORE_BITSTREAM; // EOF を PipelineTaskMFXDecode のreturnコードに合わせる
        } else if (err != RGY_ERR_NONE) {
            PrintMes(RGY_LOG_ERROR, _T("Error in reader: %s.\n"), get_err_mes(err));
        } else {
            if (m_endPts >= 0
                && (int64_t)inputFrame->timestamp() != AV_NOPTS_VALUE // timestampが設定されていない場合は無視
                && (int64_t)inputFrame->timestamp() >= m_endPts) { // m_endPtsは含まないようにする(重要)
                return RGY_ERR_MORE_BITSTREAM; //入力ビットストリームは終了
            }
            inputFrame->setInputFrameId(m_inFrames++);
            m_outQeueue.push_back(std::make_unique<PipelineTaskOutputSurf>(m_workSurfs.addSurface(inputFrame)));
        }
        if (m_stopwatch) m_stopwatch->add(0, 2);
        return err;
    }
    RGY_ERR LoadNextFrameSys() {
        auto surfWork = getWorkSurf();
        if (!surfWork || surfWork.sys() == nullptr) return RGY_ERR_NOT_ENOUGH_BUFFER;
        auto *sys = surfWork.sys();
        auto err = m_input->LoadNextFrame(sys);
        if (err == RGY_ERR_MORE_DATA) return RGY_ERR_MORE_BITSTREAM;
        if (err != RGY_ERR_NONE) {
            PrintMes(RGY_LOG_ERROR, _T("Error in reader: %s.\n"), get_err_mes(err));
            return err;
        }
        const auto [readerWidth, readerHeight] = getReaderOutputResolution();
        if (m_lastInputWidth > 0 && (readerWidth != m_lastInputWidth || readerHeight != m_lastInputHeight)) {
            if (!m_cl) {
                PrintMes(RGY_LOG_ERROR, _T("Input resolution changed from %dx%d to %dx%d, but OpenCL is unavailable for VA-API resolution normalization.\n"),
                    m_lastInputWidth, m_lastInputHeight, readerWidth, readerHeight);
                return RGY_ERR_UNSUPPORTED;
            }
        }
        printInputResolutionChange(readerWidth, readerHeight);
        // reader は最大確保面の pitch を使って現在解像度の画素だけを書き込む。
        // 下流へは実際の幅・高さを伝え、プレーンポインタと pitch は割り当て時のまま保つ。
        sys->setResolution(readerWidth, readerHeight);
        if (m_endPts >= 0 && sys->timestamp() != AV_NOPTS_VALUE && sys->timestamp() >= m_endPts) return RGY_ERR_MORE_BITSTREAM;
        sys->setInputFrameId(m_inFrames);
        m_outQeueue.push_back(std::make_unique<PipelineTaskOutputSurf>(surfWork));
        m_inFrames++;
        return RGY_ERR_NONE;
    }
    virtual RGY_ERR sendFrame([[maybe_unused]] std::unique_ptr<PipelineTaskOutput>& frame) override {
        if (m_stopwatch) m_stopwatch->set(0);
        if (workSurfaceType() == PipelineTaskSurfaceType::CL) {
            return LoadNextFrameCL();
        }
        if (workSurfaceType() == PipelineTaskSurfaceType::SYS) {
            return LoadNextFrameSys();
        }
        return LoadNextFrameAMF();
    }
};

class PipelineTaskAMFDecode : public PipelineTask {
protected:
    struct FrameFlags {
        int64_t timestamp;
        RGY_FRAME_FLAGS flags;

        FrameFlags() : timestamp(AV_NOPTS_VALUE), flags(RGY_FRAME_FLAG_NONE) {};
        FrameFlags(int64_t pts, RGY_FRAME_FLAGS f) : timestamp(pts), flags(f) {};
    };
    amf::AMFComponentPtr m_dec;
    RGYInput *m_input;
    RGYQueueMPMP<RGYFrameDataMetadata*> m_queueHDR10plusMetadata;
    RGYQueueMPMP<FrameFlags> m_dataFlag;
    std::atomic<RGYRunState> m_state;
    bool m_gotFrameFirstKeyPts;
    std::atomic<bool> m_reachedEndPts;
    int64_t m_firstKeyPts;
    int64_t m_endPts; // 並列処理時用の終了時刻 (この時刻は含まないようにする) -1の場合は制限なし(最後まで)
    int m_decOutFrames;
    int m_prevOutputWidth;   // デコーダ出力解像度の変化検出用 (0: 未取得)
    int m_prevOutputHeight;
#if THREAD_DEC_USE_FUTURE
    std::future m_thDecoder;
#else
    std::thread m_thDecoder;
#endif //#if THREAD_DEC_USE_FUTURE
public:
    PipelineTaskAMFDecode(amf::AMFComponentPtr dec, amf::AMFContextPtr context, int64_t endPts, int outMaxQueueSize, RGYInput *input, std::shared_ptr<RGYLog> log)
        : PipelineTask(PipelineTaskType::AMFDEC, context, outMaxQueueSize, log), m_dec(dec), m_input(input),
        m_queueHDR10plusMetadata(), m_dataFlag(),
        m_state(RGY_STATE_STOPPED), m_gotFrameFirstKeyPts(false), m_reachedEndPts(false), m_firstKeyPts(AV_NOPTS_VALUE), m_endPts(endPts), m_decOutFrames(0), m_prevOutputWidth(0), m_prevOutputHeight(0), m_thDecoder() {
        m_queueHDR10plusMetadata.init(256);
        m_dataFlag.init();
    };
    virtual ~PipelineTaskAMFDecode() {
        m_state = RGY_STATE_ABORT;
        closeThread();
        m_queueHDR10plusMetadata.close([](RGYFrameDataMetadata **ptr) { if (*ptr) { delete *ptr; *ptr = nullptr; }; });
    };
    virtual void setStopWatch() override {
        m_stopwatch = std::make_unique<PipelineTaskStopWatch>(
            std::vector<tstring>{ _T("QueryOutput"), _T("Duplicate") },
            std::vector<tstring>{_T("")}
        );
    }
    void setDec(amf::AMFComponentPtr dec) { m_dec = dec; };

    virtual std::optional<std::pair<RGYFrameInfo, int>> requiredSurfIn() override { return std::nullopt; };
    virtual std::optional<std::pair<RGYFrameInfo, int>> requiredSurfOut() override {
        const auto inputFrameInfo = m_input->GetInputFrameInfo();
        RGYFrameInfo info(inputFrameInfo.srcWidth, inputFrameInfo.srcHeight, inputFrameInfo.csp, inputFrameInfo.bitdepth, inputFrameInfo.picstruct, RGY_MEM_TYPE_GPU);
        return std::make_pair(info, 0);
    };

    void closeThread() {
#if THREAD_DEC_USE_FUTURE
        if (m_thDecoder.valid()) {
            while (m_thDecoder.wait_for(std::chrono::milliseconds(0)) != std::future_status::ready) {
                std::this_thread::sleep_for(std::chrono::milliseconds(5));
            }
        }
#else
        if (m_thDecoder.joinable()) {
#if defined(_WIN32) || defined(_WIN64)
            while (RGYThreadStillActive(m_thDecoder.native_handle())) {
                std::this_thread::sleep_for(std::chrono::milliseconds(5));
            }
#endif
            m_thDecoder.join();
        }
#endif
    }
    RGY_ERR startThread() {
        m_state = RGY_STATE_RUNNING;
#if THREAD_DEC_USE_FUTURE
        m_thDecoder = std::async(std::launch::async, [this]() {
#else
        m_thDecoder = std::thread([this]() {
#endif //#if THREAD_DEC_USE_FUTURE
            const auto VCE_TIMEBASE = rgy_rational<int>(1, AMF_SECOND); // In 100 NanoSeconds
            RGYBitstream bitstream = RGYBitstreamInit();
            RGY_ERR sts = RGY_ERR_NONE;
            for (int i = 0; sts == RGY_ERR_NONE && m_state == RGY_STATE_RUNNING; i++) {
                if (((  sts = m_input->LoadNextFrame(nullptr)) != RGY_ERR_NONE //進捗表示のため
                    || (sts = m_input->GetNextBitstream(&bitstream)) != RGY_ERR_NONE)
                    && sts != RGY_ERR_MORE_DATA) {
                    m_state = RGY_STATE_ERROR;
                    break;
                }

                amf::AMFBufferPtr pictureBuffer;
                if (m_reachedEndPts) { // endPtsに到達したらファイル読み込み終了と同じ動作をさせる
                    sts = RGY_ERR_MORE_BITSTREAM;
                } else if (sts == RGY_ERR_NONE) {
                    m_inFrames++;

                    auto ar = m_context->AllocBuffer(amf::AMF_MEMORY_HOST, bitstream.size(), &pictureBuffer);
                    if (ar != AMF_OK) {
                        return err_to_rgy(ar);
                    }
                    memcpy(pictureBuffer->GetNative(), bitstream.data(), bitstream.size());

                    //const auto duration = rgy_change_scale(bitstream.duration(), to_rgy(inTimebase), VCE_TIMEBASE);
                    //const auto pts = rgy_change_scale(bitstream.pts(), to_rgy(inTimebase), VCE_TIMEBASE);
                    pictureBuffer->SetDuration(bitstream.duration());
                    pictureBuffer->SetPts(bitstream.pts());
                    if (m_firstKeyPts == AV_NOPTS_VALUE) {
                        m_firstKeyPts = bitstream.pts();
                    }

                    for (auto& frameData : bitstream.getFrameDataList()) {
                        if (frameData->dataType() == RGY_FRAME_DATA_HDR10PLUS) {
                            auto ptr = dynamic_cast<RGYFrameDataHDR10plus*>(frameData);
                            if (ptr) {
                                m_queueHDR10plusMetadata.push(new RGYFrameDataHDR10plus(*ptr));
                            }
                        } else if (frameData->dataType() == RGY_FRAME_DATA_DOVIRPU) {
                            auto ptr = dynamic_cast<RGYFrameDataDOVIRpu*>(frameData);
                            if (ptr) {
                                m_queueHDR10plusMetadata.push(new RGYFrameDataDOVIRpu(*ptr));
                            }
                        }
                    }
                    const auto flags = FrameFlags(bitstream.pts(), (RGY_FRAME_FLAGS)bitstream.dataflag());
                    m_dataFlag.push(flags);
                }
                bitstream.setSize(0);
                bitstream.setOffset(0);
                if (pictureBuffer || sts == RGY_ERR_MORE_BITSTREAM /*EOFの場合はDrainを送る*/) {
                    auto ar = AMF_OK;
                    do {
                        if (sts == RGY_ERR_MORE_BITSTREAM) {
                            ar = m_dec->Drain();
                        } else {
                            try {
                                ar = m_dec->SubmitInput(pictureBuffer);
                            } catch (...) {
                                PrintMes(RGY_LOG_ERROR, _T("ERROR: Unexpected error while submitting bitstream to decoder.\n"));
                                ar = AMF_UNEXPECTED;
                            }
                        }
                        if (ar == AMF_NEED_MORE_INPUT) {
                            break;
                        } else if (ar == AMF_RESOLUTION_CHANGED || ar == AMF_RESOLUTION_UPDATED) {
                            PrintMes(RGY_LOG_ERROR, _T("ERROR: Resolution changed during decoding.\n"));
                            break;
                        } else if (ar == AMF_INPUT_FULL || ar == AMF_DECODER_NO_FREE_SURFACES) {
                            std::this_thread::sleep_for(std::chrono::milliseconds(1));
                        } else if (ar == AMF_REPEAT) {
                            continue; // データはまだ使用されていないので、再度呼び出し
                        } else {
                            break;
                        }
                    } while (m_state == RGY_STATE_RUNNING);
                    if (ar != AMF_OK && ar != AMF_NEED_MORE_INPUT) {
                        m_state = RGY_STATE_ERROR;
                        PrintMes(RGY_LOG_ERROR, _T("ERROR: Unexpected error while submitting bitstream to decoder: %s.\n"), get_err_mes(err_to_rgy(ar)));
                        return err_to_rgy(ar);
                    }
                }
            }
            m_dec->Drain();
            bitstream.clear();
            return sts;
        });
        PrintMes(RGY_LOG_DEBUG, _T("Started Decode thread.\n"));
        return RGY_ERR_NONE;
    }

    //データを使用すると、bitstreamのsizeを0にする
    //これを確認すること
    RGY_ERR sendFrame(RGYBitstream *bitstream) {
        return getOutput();
    }
    virtual RGY_ERR sendFrame([[maybe_unused]] std::unique_ptr<PipelineTaskOutput>& frame) override {
        return getOutput();
    }
protected:
    RGY_ERR getOutput() {
        if (m_stopwatch) m_stopwatch->set(0);
        auto ret = RGY_ERR_NONE;
        amf::AMFSurfacePtr surfDecOut;
        auto ar = AMF_REPEAT;
        auto timeS = std::chrono::system_clock::now();
        if (m_state == RGY_STATE_STOPPED) {
            m_state = RGY_STATE_RUNNING;
            startThread();
        }
        while (m_state == RGY_STATE_RUNNING) {
            amf::AMFDataPtr data;
            try {
                ar = m_dec->QueryOutput(&data);
            } catch (...) {
                PrintMes(RGY_LOG_ERROR, _T("ERROR: Unexpected error while getting frame from decoder.\n"));
                ar = AMF_UNEXPECTED;
            }
            if (ar == AMF_EOF) {
                break;
            }
            if (ar == AMF_REPEAT) {
                ar = AMF_OK; //これ重要...ここが欠けると最後の数フレームが欠落する
            }
            if (ar == AMF_OK && data != nullptr) {
                surfDecOut = amf::AMFSurfacePtr(data);
                break;
            }
            if (ar != AMF_OK) break;
            if (false && (std::chrono::system_clock::now() - timeS) > std::chrono::seconds(10)) {
                PrintMes(RGY_LOG_ERROR, _T("10 sec has passed after getting last frame from decoder.\n"));
                PrintMes(RGY_LOG_ERROR, _T("Decoder seems to have crushed.\n"));
                ar = AMF_FAIL;
                break;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        if (m_stopwatch) m_stopwatch->add(0, 0);
        if (ar == AMF_EOF || m_state == RGY_STATE_EOF) {
            ret = RGY_ERR_MORE_BITSTREAM;
        } else if (ar != AMF_OK) {
            ret = err_to_rgy(ar); m_state = RGY_STATE_ERROR;
            PrintMes(RGY_LOG_ERROR, _T("Failed to load input frame: %s.\n"), get_err_mes(ret));
            return ret;
        }
        const int64_t surfDecOutPts = (surfDecOut != nullptr) ? (int64_t)surfDecOut->GetPts() : AV_NOPTS_VALUE;
        if (!m_gotFrameFirstKeyPts && surfDecOut != nullptr && surfDecOutPts < m_firstKeyPts) {
            return RGY_ERR_NONE;
        }
        m_gotFrameFirstKeyPts = true;
        if (m_endPts >= 0
            && surfDecOut != nullptr
            && surfDecOutPts >= m_endPts) { // m_endPtsは含まないようにする(重要)
            m_reachedEndPts = true; // 読み込みスレッドに終了を通知
            return RGY_ERR_MORE_BITSTREAM; //入力ビットストリームは終了
        }
        if (surfDecOut != nullptr) {
            // --avhw の安全網: デコーダ出力の解像度変化を検出して明示エラーで止める
            // avsw経路(PipelineTaskInput)と違いこちらは追従未対応で、無検査で流すと下流が旧解像度のまま処理して無言で壊れる(左上に原寸貼り付き)ため
            // なおDEBUGログの各値はAMFデコーダが解像度変更時にどう振る舞うかの実測用(この挙動が分かれば追従対応の設計が起こせる)
            // 解像度はAMFSurfaceに直接のGetWidth()が無いのでplane0経由で取る(RGYFrameAMF::getInfo()と同じ取り方)
            if (auto plane0 = surfDecOut->GetPlaneAt(0); plane0 != nullptr) {
                const int outputWidth = plane0->GetWidth();
                const int outputHeight = plane0->GetHeight();
                if (m_prevOutputWidth == 0) {
                    PrintMes(RGY_LOG_DEBUG, _T("decoder output resolution: %dx%d, planes=%d, plane0: hpitch=%d, vpitch=%d, frame=%d.\n"),
                        outputWidth, outputHeight, (int)surfDecOut->GetPlanesCount(),
                        plane0->GetHPitch(), plane0->GetVPitch(), m_decOutFrames);
                    m_prevOutputWidth = outputWidth;
                    m_prevOutputHeight = outputHeight;
                } else if (outputWidth != m_prevOutputWidth || outputHeight != m_prevOutputHeight) {
                    PrintMes(RGY_LOG_DEBUG, _T("decoder output surface changed: planes=%d, plane0: width=%d, height=%d, hpitch=%d, vpitch=%d, frame=%d.\n"),
                        (int)surfDecOut->GetPlanesCount(), outputWidth, outputHeight,
                        plane0->GetHPitch(), plane0->GetVPitch(), m_decOutFrames);
                    PrintMes(RGY_LOG_ERROR, _T("decoder output resolution changed: %dx%d -> %dx%d.\n"),
                        m_prevOutputWidth, m_prevOutputHeight, outputWidth, outputHeight);
                    PrintMes(RGY_LOG_ERROR, _T("  --avhw does not support resolution change in the middle of the input. Please use --avsw.\n"));
                    m_state = RGY_STATE_ERROR;
                    return RGY_ERR_UNSUPPORTED;
                }
            }
            // Pre-analysis併用時も、デコーダの出力サーフェスを下流が保持し続けないよう独立したコピーを渡す。
            // SurfaceCopyもAV1の停止対策として有効だが、従来の明示的なDuplicateも維持する。
            amf::AMFDataPtr dataCopy;
            ar = surfDecOut->Duplicate(surfDecOut->GetMemoryType(), &dataCopy);
            if (ar != AMF_OK) {
                ret = err_to_rgy(ar); m_state = RGY_STATE_ERROR;
                PrintMes(RGY_LOG_ERROR, _T("Faield to copy decoded frame: %s.\n"), get_err_mes(ret));
                return ret;
            }
            if (auto surfCopy = amf::AMFSurfacePtr(dataCopy); surfCopy != nullptr) {
                auto surfDecOutCopy = std::make_unique<RGYFrameAMF>(surfCopy);
                surfDecOutCopy->setInputFrameId(m_decOutFrames++);

                const int64_t surfDecOutCopyTimestamp = (int64_t)surfDecOutCopy->timestamp();
                auto flags = RGY_FRAME_FLAG_NONE;
                if (getDataFlag(surfDecOutCopyTimestamp) & RGY_FRAME_FLAG_RFF) {
                    flags |= RGY_FRAME_FLAG_RFF;
                }
                surfDecOutCopy->setFlags(flags);

                surfDecOutCopy->clearDataList();
                if (auto data = getMetadata(RGY_FRAME_DATA_HDR10PLUS, surfDecOutCopyTimestamp); data) {
                    surfDecOutCopy->dataList().push_back(data);
                }
                if (auto data = getMetadata(RGY_FRAME_DATA_DOVIRPU, surfDecOutCopyTimestamp); data) {
                    surfDecOutCopy->dataList().push_back(data);
                }
                m_outQeueue.push_back(std::make_unique<PipelineTaskOutputSurf>(m_workSurfs.addSurface(surfDecOutCopy)));
            }
        }
        if (m_stopwatch) m_stopwatch->add(0, 1);
        return ret;
    }
    RGY_FRAME_FLAGS getDataFlag(const int64_t timestamp) {
        FrameFlags pts_flag;
        while (m_dataFlag.front_copy_no_lock(&pts_flag)) {
            if (pts_flag.timestamp < timestamp || pts_flag.timestamp == AV_NOPTS_VALUE) {
                m_dataFlag.pop();
            } else {
                break;
            }
        }
        size_t queueSize = m_dataFlag.size();
        for (uint32_t i = 0; i < queueSize; i++) {
            if (m_dataFlag.copy(&pts_flag, i, &queueSize)) {
                if (pts_flag.timestamp == timestamp) {
                    return pts_flag.flags;
                }
            }
        }
        return RGY_FRAME_FLAG_NONE;
    }
    std::shared_ptr<RGYFrameData> getMetadata(const RGYFrameDataType datatype, const int64_t timestamp) {
        std::shared_ptr<RGYFrameData> frameData;
        RGYFrameDataMetadata *frameDataPtr = nullptr;
        while (m_queueHDR10plusMetadata.front_copy_no_lock(&frameDataPtr)) {
            if (frameDataPtr->timestamp() < timestamp) {
                m_queueHDR10plusMetadata.pop();
                delete frameDataPtr;
            } else {
                break;
            }
        }
        size_t queueSize = m_queueHDR10plusMetadata.size();
        for (uint32_t i = 0; i < queueSize; i++) {
            if (m_queueHDR10plusMetadata.copy(&frameDataPtr, i, &queueSize)) {
                if (frameDataPtr->timestamp() == timestamp && frameDataPtr->dataType() == datatype) {
                    if (frameDataPtr->dataType() == RGY_FRAME_DATA_HDR10PLUS) {
                        auto ptr = dynamic_cast<RGYFrameDataHDR10plus*>(frameDataPtr);
                        if (ptr) {
                            frameData = std::make_shared<RGYFrameDataHDR10plus>(*ptr);
                        }
                    } else if (frameDataPtr->dataType() == RGY_FRAME_DATA_DOVIRPU) {
                        auto ptr = dynamic_cast<RGYFrameDataDOVIRpu*>(frameDataPtr);
                        if (ptr) {
                            frameData = std::make_shared<RGYFrameDataDOVIRpu>(*ptr);
                        }
                    }
                    break;
                }
            }
        }
        return frameData;
    };
};

class PipelineTaskCheckPTS : public PipelineTask {
protected:
    rgy_rational<int> m_srcTimebase;
    rgy_rational<int> m_streamTimebase;
    rgy_rational<int> m_outputTimebase;
    RGYAVSync m_avsync;
    bool m_timestampPassThrough;
    bool m_vpp_rff;
    bool m_vpp_afs_rff_aware;
    int64_t m_outFrameDuration; //(m_outputTimebase基準)
    int64_t m_tsOutFirst;     //(m_outputTimebase基準)
    int64_t m_tsOutEstimated; //(m_outputTimebase基準)
    int64_t m_tsPrev;         //(m_outputTimebase基準)
    uint32_t m_inputFramePosIdx;
    FramePosList *m_framePosList;
    static const int64_t INVALID_PTS = AV_NOPTS_VALUE;
public:
    PipelineTaskCheckPTS(amf::AMFContextPtr context, rgy_rational<int> srcTimebase, rgy_rational<int> streamTimebase, rgy_rational<int> outputTimebase, int64_t outFrameDuration, RGYAVSync avsync, bool timestampPassThrough, bool vpp_afs_rff_aware, FramePosList *framePosList, std::shared_ptr<RGYLog> log) :
        PipelineTask(PipelineTaskType::CHECKPTS, context, /*outMaxQueueSize = */ 0 /*常に0である必要がある*/, log),
        m_srcTimebase(srcTimebase), m_streamTimebase(streamTimebase), m_outputTimebase(outputTimebase), m_avsync(avsync), m_timestampPassThrough(timestampPassThrough), m_vpp_rff(false), m_vpp_afs_rff_aware(vpp_afs_rff_aware), m_outFrameDuration(outFrameDuration),
        m_tsOutFirst(AV_NOPTS_VALUE), m_tsOutEstimated(0), m_tsPrev(-1), m_inputFramePosIdx(std::numeric_limits<decltype(m_inputFramePosIdx)>::max()), m_framePosList(framePosList) {
    };
    virtual ~PipelineTaskCheckPTS() {};

    virtual void setStopWatch() override {
        m_stopwatch = std::make_unique<PipelineTaskStopWatch>(
            std::vector<tstring>{ _T("") },
            std::vector<tstring>{_T("")}
        );
    }

    virtual bool isPassThrough() const override {
        // そのまま渡すのでpaththrough
        return true;
    }
    static const int MAX_FORCECFR_INSERT_FRAMES = 1024; //事実上の無制限
public:
    virtual std::optional<std::pair<RGYFrameInfo, int>> requiredSurfIn() override { return std::nullopt; };
    virtual std::optional<std::pair<RGYFrameInfo, int>> requiredSurfOut() override { return std::nullopt; };

    virtual RGY_ERR sendFrame(std::unique_ptr<PipelineTaskOutput>& frame) override {
        if (m_stopwatch) m_stopwatch->set(0);
        if (!frame) {
            //PipelineTaskCheckPTSは、getOutputで1フレームずつしか取り出さない
            //そのためm_outQeueueにまだフレームが残っている可能性がある
            return (m_outQeueue.size() > 0) ? RGY_ERR_MORE_SURFACE : RGY_ERR_MORE_DATA;
        }
        int64_t outPtsSource = m_tsOutEstimated; //(m_outputTimebase基準)
        int64_t outDuration = m_outFrameDuration; //入力fpsに従ったduration
        int64_t srcTimestamp = AV_NOPTS_VALUE;

        PipelineTaskOutputSurf *taskSurf = dynamic_cast<PipelineTaskOutputSurf *>(frame.get());
        if (taskSurf == nullptr) {
            PrintMes(RGY_LOG_ERROR, _T("Invalid frame type: failed to cast to PipelineTaskOutputSurf.\n"));
            return RGY_ERR_UNSUPPORTED;
        }
        srcTimestamp = (int64_t)taskSurf->surf().frame()->timestamp();

        if ((m_srcTimebase.n() > 0 && m_srcTimebase.is_valid())
            && ((m_avsync & (RGY_AVSYNC_VFR | RGY_AVSYNC_FORCE_CFR)) || m_vpp_rff || m_vpp_afs_rff_aware || m_timestampPassThrough)) {
            //CFR仮定ではなく、オリジナルの時間を見る
            if (srcTimestamp == AV_NOPTS_VALUE) {
                outPtsSource = m_tsPrev + m_outFrameDuration + m_tsOutFirst/*あとでm_tsOutFirstが引かれるので*/;
            } else {
                outPtsSource = rational_rescale(srcTimestamp, m_srcTimebase, m_outputTimebase);
            }
            if (taskSurf->surf().frame()->duration() > 0) {
                outDuration = rational_rescale(taskSurf->surf().frame()->duration(), m_srcTimebase, m_outputTimebase);
                taskSurf->surf().frame()->setDuration(outDuration);
            }
        }
        PrintMes(RGY_LOG_TRACE, _T("check_pts(%d/%d): nOutEstimatedPts %lld, outPtsSource %lld, outDuration %d\n"), taskSurf->surf().frame()->inputFrameId(), m_inFrames, m_tsOutEstimated, outPtsSource, outDuration);
        if (m_tsOutFirst == INVALID_PTS) {
            m_tsOutFirst = outPtsSource; //最初のpts
            PrintMes(RGY_LOG_TRACE, _T("check_pts: m_tsOutFirst %lld\n"), outPtsSource);
        }
        //最初のptsを0に修正
        if (!m_timestampPassThrough) {
            //最初のptsを0に修正
            outPtsSource -= m_tsOutFirst;
        }

        if ((m_avsync & RGY_AVSYNC_VFR) || m_vpp_rff || m_vpp_afs_rff_aware) {
            if (m_vpp_rff || m_vpp_afs_rff_aware) {
                if (std::abs(outPtsSource - m_tsOutEstimated) >= 32 * m_outFrameDuration) {
                    PrintMes(RGY_LOG_TRACE, _T("check_pts: detected gap %lld, changing offset.\n"), outPtsSource, std::abs(outPtsSource - m_tsOutEstimated));
                    //timestampに一定以上の差があればそれを無視する
                    m_tsOutFirst += (outPtsSource - m_tsOutEstimated); //今後の位置合わせのための補正
                    outPtsSource = m_tsOutEstimated;
                    PrintMes(RGY_LOG_TRACE, _T("check_pts:   changed to m_tsOutFirst %lld, outPtsSource %lld.\n"), m_tsOutFirst, outPtsSource);
                }
                auto ptsDiff = outPtsSource - m_tsOutEstimated;
                if (ptsDiff <= std::min<int64_t>(-1, -1 * m_outFrameDuration * 7 / 8)) {
                    //間引きが必要
                    PrintMes(RGY_LOG_TRACE, _T("check_pts(%d):   skipping frame (vfr)\n"), taskSurf->surf().frame()->inputFrameId());
                    return RGY_ERR_MORE_SURFACE;
                }
                // 少しのずれはrffによるものとみなし、基準値を修正する
                m_tsOutEstimated = outPtsSource;
            }
            if (ENCODER_VCEENC && m_framePosList) {
                //cuvidデコード時は、timebaseの分子はかならず1なので、streamIn->time_baseとズレているかもしれないのでオリジナルを計算
                const auto orig_pts = rational_rescale(srcTimestamp, m_srcTimebase, m_streamTimebase);
                //ptsからフレーム情報を取得する
                const auto framePos = m_framePosList->findpts(orig_pts, &m_inputFramePosIdx);
                PrintMes(RGY_LOG_TRACE, _T("check_pts(%d):   estimetaed orig_pts %lld, framePos %d\n"), taskSurf->surf().frame()->inputFrameId(), orig_pts, framePos.poc);
                if (framePos.poc != FRAMEPOS_POC_INVALID && framePos.duration > 0) {
                    //有効な値ならオリジナルのdurationを使用する
                    outDuration = rational_rescale(framePos.duration, m_streamTimebase, m_outputTimebase);
                    PrintMes(RGY_LOG_TRACE, _T("check_pts(%d):   changing duration to original: %d\n"), taskSurf->surf().frame()->inputFrameId(), outDuration);
                }
            }
        }
        if (m_avsync & RGY_AVSYNC_FORCE_CFR) {
            if (std::abs(outPtsSource - m_tsOutEstimated) >= CHECK_PTS_MAX_INSERT_FRAMES * m_outFrameDuration) {
                //timestampに一定以上の差があればそれを無視する
                m_tsOutFirst += (outPtsSource - m_tsOutEstimated); //今後の位置合わせのための補正
                outPtsSource = m_tsOutEstimated;
                PrintMes(RGY_LOG_WARN, _T("Big Gap was found between 2 frames, avsync might be corrupted.\n"));
                PrintMes(RGY_LOG_TRACE, _T("check_pts:   changed to m_tsOutFirst %lld, outPtsSource %lld.\n"), m_tsOutFirst, outPtsSource);
            }
            auto ptsDiff = outPtsSource - m_tsOutEstimated;
            if (ptsDiff <= std::min<int64_t>(-1, -1 * m_outFrameDuration * 7 / 8)) {
                //間引きが必要
                PrintMes(RGY_LOG_DEBUG, _T("Drop frame: framepts %lld, estimated next %lld, diff %lld [%.1f]\n"), outPtsSource, m_tsOutEstimated, ptsDiff, ptsDiff / (double)m_outFrameDuration);
                return RGY_ERR_MORE_SURFACE;
            }
            while (ptsDiff >= std::max<int64_t>(1, m_outFrameDuration * 7 / 8)) {
                PrintMes(RGY_LOG_DEBUG, _T("Insert frame: framepts %lld, estimated next %lld, diff %lld [%.1f]\n"), outPtsSource, m_tsOutEstimated, ptsDiff, ptsDiff / (double)m_outFrameDuration);
                //水増しが必要
                if (auto surf = taskSurf->surf().amf(); surf != nullptr) {
                    //AMFのsurfaceの場合はコピーを作成する
                    amf::AMFDataPtr dataCopy;
                    auto ar = surf->amf()->Duplicate(surf->amf()->GetMemoryType(), &dataCopy);
                    if (ar != AMF_OK) {
                        PrintMes(RGY_LOG_ERROR, _T("Failed to copy frame: %s.\n"), get_err_mes(err_to_rgy(ar)));
                        return err_to_rgy(ar);
                    }
                    auto surfCopy = amf::AMFSurfacePtr(dataCopy);
                    auto surfOutCopy = std::make_unique<RGYFrameAMF>(surfCopy);
                    surfOutCopy->setDataList(taskSurf->surf().frame()->dataList());
                    surfOutCopy->setInputFrameId(taskSurf->surf().frame()->inputFrameId());
                    surfOutCopy->setTimestamp(m_tsOutEstimated);
                    if (ENCODER_VCEENC) {
                        surfOutCopy->setDuration(outDuration);
                    }
                    m_outQeueue.push_back(std::make_unique<PipelineTaskOutputSurf>(m_workSurfs.addSurface(surfOutCopy)));
                } else {
                    PipelineTaskSurface surfVppOut = taskSurf->surf();
                    surfVppOut.frame()->setInputFrameId(taskSurf->surf().frame()->inputFrameId());
                    surfVppOut.frame()->setTimestamp(m_tsOutEstimated);
                    if (ENCODER_VCEENC) {
                        surfVppOut.frame()->setDuration(outDuration);
                    }
                    //timestampの上書き情報
                    //surfVppOut内部のmfxSurface1自体は同じデータを指すため、複数のタイムスタンプを持つことができない
                    //この問題をm_outQeueueのPipelineTaskOutput(これは個別)に与えるPipelineTaskOutputDataCheckPtsの値で、
                    //PipelineTaskCheckPTS::getOutput時にtimestampを変更するようにする
                    //そのため、checkptsからgetOutputしたフレームは
                    //(次にPipelineTaskCheckPTS::getOutputを呼ぶより前に)直ちに後続タスクに投入するよう制御する必要がある
                    std::unique_ptr<PipelineTaskOutputDataCustom> timestampOverride(new PipelineTaskOutputDataCheckPts(m_tsOutEstimated));
                    m_outQeueue.push_back(std::make_unique<PipelineTaskOutputSurf>(surfVppOut, timestampOverride));
                }
                m_tsOutEstimated += m_outFrameDuration;
                ptsDiff = outPtsSource - m_tsOutEstimated;
            }
            outPtsSource = m_tsOutEstimated;
        }
        if (m_tsPrev >= outPtsSource) {
            if (m_tsPrev - outPtsSource >= MAX_FORCECFR_INSERT_FRAMES * m_outFrameDuration) {
                PrintMes(RGY_LOG_DEBUG, _T("check_pts: previous pts %lld, current pts %lld, estimated pts %lld, m_tsOutFirst %lld, changing offset.\n"), m_tsPrev, outPtsSource, m_tsOutEstimated, m_tsOutFirst);
                //m_tsOutEstimatedはCFR仮定でoutDurationを積み上げた値のため、vfrや長尺では
                //実際の出力pts(m_tsPrev)から徐々にずれていく(長尺TSで数十フレーム分遅れる例あり)。
                //そのままm_tsOutEstimatedを採用すると出力ptsが直前のフレームより前に戻ってしまい、
                //muxerに "non monotonically increasing dts" で拒否されて出力が破綻するため、
                //必ず直前のフレームより後になる位置を選ぶ
                const auto tsOutNext = std::max(m_tsOutEstimated, m_tsPrev + m_outFrameDuration);
                m_tsOutFirst += (outPtsSource - tsOutNext); //今後の位置合わせのための補正
                outPtsSource = tsOutNext;
                m_tsOutEstimated = tsOutNext; //ずれをここで解消しておかないと、以降のフレームでも同じ逆行が起こる
                PrintMes(RGY_LOG_DEBUG, _T("check_pts:   changed to m_tsOutFirst %lld, outPtsSource %lld.\n"), m_tsOutFirst, outPtsSource);
            } else {
                if (m_avsync & RGY_AVSYNC_FORCE_CFR) {
                    //間引きが必要
                    PrintMes(RGY_LOG_WARN, _T("check_pts(%d/%d): timestamp of video frame is smaller than previous frame, skipping frame: previous pts %lld, current pts %lld.\n"),
                        taskSurf->surf().frame()->inputFrameId(), m_inFrames, m_tsPrev, outPtsSource);
                    return RGY_ERR_MORE_SURFACE;
                } else {
                    const auto origPts = outPtsSource;
                    outPtsSource = m_tsPrev + std::max<int64_t>(1, m_outFrameDuration / 4);
                    PrintMes(RGY_LOG_WARN, _T("check_pts(%d/%d): timestamp of video frame is smaller than previous frame, changing pts: %lld -> %lld (previous pts %lld).\n"),
                        taskSurf->surf().frame()->inputFrameId(), m_inFrames, origPts, outPtsSource, m_tsPrev);
                }
            }
        }

        //次のフレームのptsの予想
        m_inFrames++;
        m_tsOutEstimated += outDuration;
        m_tsPrev = outPtsSource;
        PipelineTaskSurface outSurf = taskSurf->surf();
        outSurf.frame()->setInputFrameId(taskSurf->surf().frame()->inputFrameId());
        outSurf.frame()->setTimestamp(outPtsSource);
        if (ENCODER_VCEENC) {
            outSurf.frame()->setDuration(outDuration);
        }
        std::unique_ptr<PipelineTaskOutputDataCustom> timestampOverride(new PipelineTaskOutputDataCheckPts(outPtsSource));
        m_outQeueue.push_back(std::make_unique<PipelineTaskOutputSurf>(outSurf, timestampOverride));
        if (m_stopwatch) m_stopwatch->add(0, 0);
        return RGY_ERR_NONE;
    }
    //checkptsではtimestampを上書きするため特別に常に1フレームしか取り出さない
    //これは--avsync frocecfrでフレームを参照コピーする際、
    //mfxSurface1自体は同じデータを指すため、複数のタイムスタンプを持つことができないため、
    //1フレームずつgetOutputし、都度タイムスタンプを上書きしてすぐに後続のタスクに投入してタイムスタンプを反映させる必要があるため
    virtual std::vector<std::unique_ptr<PipelineTaskOutput>> getOutput(const bool sync) override {
        if (m_stopwatch) m_stopwatch->set(1);
        std::vector<std::unique_ptr<PipelineTaskOutput>> output;
        if ((int)m_outQeueue.size() > m_outMaxQueueSize) {
            auto out = std::move(m_outQeueue.front());
            m_outQeueue.pop_front();
            if (sync) {
                out->waitsync();
            }
            out->depend_clear();
            if (out->customdata() != nullptr) {
                const auto dataCheckPts = dynamic_cast<const PipelineTaskOutputDataCheckPts *>(out->customdata());
                if (dataCheckPts == nullptr) {
                    PrintMes(RGY_LOG_ERROR, _T("Failed to get timestamp data, timestamp might be inaccurate!\n"));
                } else {
                    PipelineTaskOutputSurf *outSurf = dynamic_cast<PipelineTaskOutputSurf *>(out.get());
                    outSurf->surf().frame()->setTimestamp(dataCheckPts->timestampOverride());
                }
            }
            m_outFrames++;
            output.push_back(std::move(out));
        }
        if (output.size() > 1) {
            PrintMes(RGY_LOG_ERROR, _T("output queue more than 1, invalid!\n"));
        }
        if (m_stopwatch) m_stopwatch->add(1, 0);
        return output;
    }
};

class PipelineTaskAudio : public PipelineTask {
protected:
    RGYInput *m_input;
    std::map<int, std::shared_ptr<RGYOutputAvcodec>> m_pWriterForAudioStreams;
    std::map<int, RGYFilter *> m_filterForStreams;
    std::vector<std::shared_ptr<RGYInput>> m_audioReaders;
public:
    PipelineTaskAudio(amf::AMFContextPtr context, RGYInput *input, std::vector<std::shared_ptr<RGYInput>>& audioReaders, std::vector<std::shared_ptr<RGYOutput>>& fileWriterListAudio, std::vector<VppVilterBlock>& vpFilters, int outMaxQueueSize, std::shared_ptr<RGYLog> log) :
        PipelineTask(PipelineTaskType::AUDIO, context, outMaxQueueSize, log),
        m_input(input), m_audioReaders(audioReaders) {
        //streamのindexから必要なwriteへのポインタを返すテーブルを作成
        for (auto writer : fileWriterListAudio) {
            auto pAVCodecWriter = std::dynamic_pointer_cast<RGYOutputAvcodec>(writer);
            if (pAVCodecWriter) {
                auto trackIdList = pAVCodecWriter->GetStreamTrackIdList();
                for (auto trackID : trackIdList) {
                    m_pWriterForAudioStreams[trackID] = pAVCodecWriter;
                }
            }
        }
        //streamのtrackIdからパケットを送信するvppフィルタへのポインタを返すテーブルを作成
        for (auto& filterBlock : vpFilters) {
            if (filterBlock.type == VppFilterType::FILTER_OPENCL) {
                for (auto& filter : filterBlock.vppcl) {
                    const auto targetTrackId = filter->targetTrackIdx();
                    if (targetTrackId != 0) {
                        m_filterForStreams[targetTrackId] = filter.get();
                    }
                }
            }
        }
    };
    virtual ~PipelineTaskAudio() {};

    virtual void setStopWatch() override {
        m_stopwatch = std::make_unique<PipelineTaskStopWatch>(
            std::vector<tstring>{ _T("") },
            std::vector<tstring>{_T("")}
        );
    }

    virtual bool isPassThrough() const override { return true; }

    virtual std::optional<std::pair<RGYFrameInfo, int>> requiredSurfIn() override { return std::nullopt; };
    virtual std::optional<std::pair<RGYFrameInfo, int>> requiredSurfOut() override { return std::nullopt; };


    void flushAudio() {
        PrintMes(RGY_LOG_DEBUG, _T("Clear packets in writer...\n"));
        std::set<RGYOutputAvcodec*> writers;
        for (const auto& [ streamid, writer ] : m_pWriterForAudioStreams) {
            auto pWriter = std::dynamic_pointer_cast<RGYOutputAvcodec>(writer);
            if (pWriter != nullptr) {
                writers.insert(pWriter.get());
            }
        }
        for (const auto& writer : writers) {
            //エンコーダなどにキャッシュされたパケットを書き出す
            writer->WriteNextPacket(nullptr);
        }
    }

    RGY_ERR extractAudio(int inputFrames) {
        RGY_ERR ret = RGY_ERR_NONE;
#if ENABLE_AVSW_READER
        if ((m_pWriterForAudioStreams.size() + m_filterForStreams.size()) > 0) {
#if ENABLE_SM_READER
            RGYInputSM *pReaderSM = dynamic_cast<RGYInputSM *>(m_input);
            const int droppedInAviutl = (pReaderSM != nullptr) ? pReaderSM->droppedFrames() : 0;
#else
            const int droppedInAviutl = 0;
#endif

            auto packetList = m_input->GetStreamDataPackets(inputFrames + droppedInAviutl);

            //音声ファイルリーダーからのトラックを結合する
            for (const auto& reader : m_audioReaders) {
                vector_cat(packetList, reader->GetStreamDataPackets(inputFrames + droppedInAviutl));
            }
            //パケットを各Writerに分配する
            for (uint32_t i = 0; i < packetList.size(); i++) {
                AVPacket *pkt = packetList[i];
                const int nTrackId = pktFlagGetTrackID(pkt);
                const bool sendToFilter = m_filterForStreams.count(nTrackId) > 0;
                const bool sendToWriter = m_pWriterForAudioStreams.count(nTrackId) > 0;
                if (sendToFilter) {
                    AVPacket *pktToFilter = nullptr;
                    if (sendToWriter) {
                        pktToFilter = av_packet_clone(pkt);
                    } else {
                        std::swap(pktToFilter, pkt);
                    }
                    auto err = m_filterForStreams[nTrackId]->addStreamPacket(pktToFilter);
                    if (err != RGY_ERR_NONE) {
                        return err;
                    }
                }
                if (sendToWriter) {
                    auto pWriter = m_pWriterForAudioStreams[nTrackId];
                    if (pWriter == nullptr) {
                        PrintMes(RGY_LOG_ERROR, _T("Invalid writer found for %s track #%d\n"), char_to_tstring(trackMediaTypeStr(nTrackId)).c_str(), trackID(nTrackId));
                        return RGY_ERR_NOT_FOUND;
                    }
                    auto err = pWriter->WriteNextPacket(pkt);
                    if (err != RGY_ERR_NONE) {
                        return err;
                    }
                    pkt = nullptr;
                }
                if (pkt != nullptr) {
                    PrintMes(RGY_LOG_ERROR, _T("Failed to find writer for %s track #%d\n"), char_to_tstring(trackMediaTypeStr(nTrackId)).c_str(), trackID(nTrackId));
                    return RGY_ERR_NOT_FOUND;
                }
            }
        }
#endif //ENABLE_AVSW_READER
        return ret;
    };

    virtual RGY_ERR sendFrame(std::unique_ptr<PipelineTaskOutput>& frame) override {
        if (m_stopwatch) m_stopwatch->set(0);
        m_inFrames++;
        auto err = extractAudio(m_inFrames);
        if (err != RGY_ERR_NONE) {
            return err;
        }
        if (!frame) {
            flushAudio();
            return RGY_ERR_MORE_DATA;
        }
        PipelineTaskOutputSurf *taskSurf = dynamic_cast<PipelineTaskOutputSurf *>(frame.get());
        m_outQeueue.push_back(std::make_unique<PipelineTaskOutputSurf>(taskSurf->surf()));
        if (m_stopwatch) m_stopwatch->add(0, 0);
        return RGY_ERR_NONE;
    }
};

class PipelineTaskParallelEncBitstream : public PipelineTask {
protected:
    RGYInput *m_input;
    int m_currentChunk; // いま並列処理の何番目を処理中か
    RGYTimestamp *m_encTimestamp;
    RGYTimecode *m_timecode;
    RGYParallelEnc *m_parallelEnc;
    EncodeStatus *m_encStatus;
    rgy_rational<int> m_encFps;
    rgy_rational<int> m_outputTimebase;
    std::unique_ptr<PipelineTaskAudio> m_taskAudio;
    std::unique_ptr<FILE, fp_deleter> m_fReader;
    int64_t m_firstPts; //最初のpts
    int64_t m_maxPts; // 最後のpts
    int64_t m_ptsOffset; // 分割出力間の(2分割目以降の)ptsのオフセット
    int64_t m_encFrameOffset; // 分割出力間の(2分割目以降の)エンコードフレームのオフセット
    int64_t m_inputFrameOffset; // 分割出力間の(2分割目以降の)エンコードフレームのオフセット
    int64_t m_maxEncFrameIdx; // 最後にエンコードしたフレームのindex
    int64_t m_maxInputFrameIdx; // 最後にエンコードしたフレームのindex
    RGYBitstream m_decInputBitstream; // 映像読み込み (ダミー)
    bool m_inputBitstreamEOF; // 映像側の読み込み終了フラグ (音声処理の終了も確認する必要があるため)
    RGYListRef<RGYBitstream> m_bitStreamOut;
    RGYDurationCheck m_durationCheck;
    bool m_tsDebug;
public:
    PipelineTaskParallelEncBitstream(amf::AMFContextPtr context, RGYInput *input, RGYTimestamp *encTimestamp, RGYTimecode *timecode, RGYParallelEnc *parallelEnc, EncodeStatus *encStatus,
        rgy_rational<int> encFps, rgy_rational<int> outputTimebase,
        std::unique_ptr<PipelineTaskAudio>& taskAudio, int outMaxQueueSize, std::shared_ptr<RGYLog> log) :
        PipelineTask(PipelineTaskType::PECOLLECT, context, outMaxQueueSize, log),
        m_input(input), m_currentChunk(-1), m_encTimestamp(encTimestamp), m_timecode(timecode),
        m_parallelEnc(parallelEnc), m_encStatus(encStatus), m_encFps(encFps), m_outputTimebase(outputTimebase),
        m_taskAudio(std::move(taskAudio)), m_fReader(std::unique_ptr<FILE, fp_deleter>(nullptr, fp_deleter())),
        m_firstPts(AV_NOPTS_VALUE), m_maxPts(AV_NOPTS_VALUE), m_ptsOffset(0), m_encFrameOffset(0), m_inputFrameOffset(0), m_maxEncFrameIdx(-1), m_maxInputFrameIdx(-1),
        m_decInputBitstream(), m_inputBitstreamEOF(false), m_bitStreamOut(), m_durationCheck(), m_tsDebug(false) {
        m_decInputBitstream.init(AVCODEC_READER_INPUT_BUF_SIZE);
        auto reader = dynamic_cast<RGYInputAvcodec*>(input);
        if (reader) {
            // 親側で不要なデコーダを終了させる、こうしないとavsw使用時に映像が無駄にデコードされてしまう
            reader->CloseVideoDecoder();
        }
    };
    virtual ~PipelineTaskParallelEncBitstream() {
        m_decInputBitstream.clear();
    };

    virtual bool isPassThrough() const override { return true; }

    virtual std::optional<std::pair<RGYFrameInfo, int>> requiredSurfIn() override { return std::nullopt; };
    virtual std::optional<std::pair<RGYFrameInfo, int>> requiredSurfOut() override { return std::nullopt; };
protected:
    RGY_ERR checkEncodeResult() {
        // まずそのエンコーダの終了を待機
        while (m_parallelEnc->waitProcessFinished(m_currentChunk, UPDATE_INTERVAL) != WAIT_OBJECT_0) {
            // 進捗表示の更新
            auto currentData = m_encStatus->GetEncodeData();
            m_encStatus->UpdateDisplay(currentData.progressPercent);
        }
        // 戻り値を確認
        auto procsts = m_parallelEnc->processReturnCode(m_currentChunk);
        if (!procsts.has_value()) { // そんなはずはないのだが、一応
            PrintMes(RGY_LOG_ERROR, _T("Unknown error in parallel enc: %d.\n"), m_currentChunk);
            return RGY_ERR_UNKNOWN;
        }
        if (procsts.value() != RGY_ERR_NONE) {
            PrintMes(RGY_LOG_ERROR, _T("Error in parallel enc %d: %s\n"), m_currentChunk, get_err_mes(procsts.value()));
            return procsts.value();
        }
        return RGY_ERR_NONE;
    }

    RGY_ERR openNextFile() {
        if (m_currentChunk >= 0 && m_parallelEnc->cacheMode(m_currentChunk) == RGYParamParallelEncCache::Mem) {
            // メモリモードの場合は、まだそのエンコーダの戻り値をチェックしていないので、ここでチェック
            auto procsts = checkEncodeResult();
            if (procsts != RGY_ERR_NONE) {
                PrintMes(RGY_LOG_ERROR, _T("Error in parallel enc %d: %s\n"), m_currentChunk, get_err_mes(procsts));
                return procsts;
            }
        }

        m_currentChunk++;
        if (m_currentChunk >= (int)m_parallelEnc->parallelCount()) {
            return RGY_ERR_MORE_BITSTREAM;
        }
        
        if (m_parallelEnc->cacheMode(m_currentChunk) == RGYParamParallelEncCache::File) {
            // 戻り値を確認
            auto procsts = checkEncodeResult();
            if (procsts != RGY_ERR_NONE) {
                PrintMes(RGY_LOG_ERROR, _T("Error in parallel enc %d: %s\n"), m_currentChunk, get_err_mes(procsts));
                return procsts;
            }
            // ファイルを開く
            auto tmpPath = m_parallelEnc->tmpPath(m_currentChunk);
            if (tmpPath.empty()) {
                PrintMes(RGY_LOG_ERROR, _T("Failed to get tmp path for parallel enc %d.\n"), m_currentChunk);
                return RGY_ERR_UNKNOWN;
            }
            m_fReader = std::unique_ptr<FILE, fp_deleter>(_tfopen(tmpPath.c_str(), _T("rb")), fp_deleter());
            if (m_fReader == nullptr) {
                PrintMes(RGY_LOG_ERROR, _T("Failed to open file: %s\n"), tmpPath.c_str());
                return RGY_ERR_FILE_OPEN;
            }
        }
        //最初のファイルに対するptsの差を取り、それをtimebaseを変換して適用する
        const auto inputFrameInfo = m_input->GetInputFrameInfo();
        const auto inputFpsTimebase = rgy_rational<int>((int)inputFrameInfo.fpsD, (int)inputFrameInfo.fpsN);
        const auto srcTimebase = (m_input->getInputTimebase().n() > 0 && m_input->getInputTimebase().is_valid()) ? m_input->getInputTimebase() : inputFpsTimebase;
        // seek結果による入力ptsを用いて計算した本来のpts offset
        // 33bit wrap後の負timestampは正当値なので、未初期化判定はAV_NOPTS_VALUEで行う。
        const bool gotFirstPts = m_firstPts != AV_NOPTS_VALUE;
        const bool gotMaxPts = m_maxPts != AV_NOPTS_VALUE;
        const auto ptsOffsetOrig = (!gotFirstPts) ? 0 : rational_rescale(m_parallelEnc->getVideofirstKeyPts(m_currentChunk), srcTimebase, m_outputTimebase) - m_firstPts;
        // 直前のフレームから計算したpts offset(-1フレーム分) 最低でもこれ以上のoffsetがないといけない
        const auto ptsOffsetMax = (!gotFirstPts || !gotMaxPts) ? 0 : m_maxPts - m_firstPts;
        // フレームの長さを決める
        int64_t lastDuration = 0;
        const auto frameDuration = m_durationCheck.getDuration(lastDuration);
        // frameDuration のうち、登場回数が最も多いものを探す
        int mostFrequentDuration = 0;
        int64_t mostFrequentDurationCount = 0;
        int64_t totalFrameCount = 0;
        for (const auto& [duration, count] : frameDuration) {
            if (count > mostFrequentDurationCount) {
                mostFrequentDuration = duration;
                mostFrequentDurationCount = count;
            }
            totalFrameCount += count;
        }
        // フレーム長が1つしかない場合、あるいは登場頻度の高いフレーム長がある場合、そのフレーム長を採用する
        if (frameDuration.size() == 1 || ((totalFrameCount * 9 / 10) < mostFrequentDurationCount)) {
            m_ptsOffset = ptsOffsetMax + mostFrequentDuration;
        } else if (frameDuration.size() == 2) {
            if ((totalFrameCount * 7 / 10) < mostFrequentDurationCount || lastDuration != mostFrequentDuration) {
                m_ptsOffset = ptsOffsetMax + mostFrequentDuration;
            } else {
                int otherDuration = mostFrequentDuration;
                for (auto itr = frameDuration.begin(); itr != frameDuration.end(); itr++) {
                    if (itr->first != mostFrequentDuration) {
                        otherDuration = itr->first;
                        break;
                    }
                }
                m_ptsOffset = ptsOffsetMax + otherDuration;
            }
        } else {
            // ptsOffsetOrigが必要offsetの最小値(ptsOffsetMax)より大きく、そのずれが2フレーム以内ならそれを採用する
            // そうでなければ、ptsOffsetMaxに1フレーム分の時間を足した時刻にする
            m_ptsOffset = (!gotFirstPts) ? 0 :
                ((ptsOffsetOrig - ptsOffsetMax > 0 && ptsOffsetOrig - ptsOffsetMax <= rational_rescale(2, m_encFps.inv(), m_outputTimebase))
                    ? ptsOffsetOrig : (ptsOffsetMax + rational_rescale(1, m_encFps.inv(), m_outputTimebase)));
        }
        m_encFrameOffset = (m_currentChunk > 0) ? m_maxEncFrameIdx + 1 : 0;
        m_inputFrameOffset = (m_currentChunk > 0) ? m_maxInputFrameIdx + 1 : 0;
        PrintMes(m_tsDebug ? RGY_LOG_ERROR : RGY_LOG_TRACE, _T("Switch to next file: pts offset %lld, frame offset %d.\n")
            _T("  firstKeyPts 0: % lld, %d : % lld.\n")
            _T("  ptsOffsetOrig: %lld, ptsOffsetMax: %lld, m_maxPts: %lld\n"),
            m_ptsOffset, m_encFrameOffset,
            m_firstPts, m_currentChunk, rational_rescale(m_parallelEnc->getVideofirstKeyPts(m_currentChunk), srcTimebase, m_outputTimebase),
            ptsOffsetOrig, ptsOffsetMax, m_maxPts);
        return RGY_ERR_NONE;
    }

    void updateAndSetHeaderProperties(RGYBitstream *bsOut, RGYOutputRawPEExtHeader *header) {
        header->pts += m_ptsOffset;
        header->dts += m_ptsOffset;
        header->encodeFrameIdx += m_encFrameOffset;
        header->inputFrameIdx += m_inputFrameOffset;
        bsOut->setPts(header->pts);
        bsOut->setDts(header->dts);
        bsOut->setDuration(header->duration);
        bsOut->setFrametype(header->frameType);
        bsOut->setPicstruct(header->picstruct);
        bsOut->setFrameIdx((int)header->encodeFrameIdx);
        bsOut->setDataflag((RGY_FRAME_FLAGS)header->flags);
    }

    RGY_ERR getBitstreamOneFrameFromQueue(RGYBitstream *bsOut, RGYOutputRawPEExtHeader& header) {
        RGYOutputRawPEExtHeader *packet = nullptr;
        auto err = m_parallelEnc->getNextPacket(m_currentChunk, &packet);
        if (err != RGY_ERR_NONE) {
            return err;
        }
        if (packet == nullptr) {
            return RGY_ERR_UNDEFINED_BEHAVIOR;
        }
        updateAndSetHeaderProperties(bsOut, packet);
        if (packet->size <= 0) {
            return RGY_ERR_UNDEFINED_BEHAVIOR;
        } else {
            bsOut->resize(packet->size);
            memcpy(&header, packet, sizeof(header));
            memcpy(bsOut->data(), (void *)(packet + 1), packet->size);
        }
        // メモリを使いまわすため、使い終わったパケットを回収する
        m_parallelEnc->putFreePacket(m_currentChunk, packet);
        PrintMes(RGY_LOG_TRACE, _T("Q: pts %08lld, dts %08lld, size %d.\n"), bsOut->pts(), bsOut->dts(), bsOut->size());
        return RGY_ERR_NONE;
    }

    RGY_ERR getBitstreamOneFrameFromFile(FILE *fp, RGYBitstream *bsOut, RGYOutputRawPEExtHeader& header) {
        if (fread(&header, 1, sizeof(header), fp) != sizeof(header)) {
            return RGY_ERR_MORE_BITSTREAM;
        }
        if (header.size <= 0) {
            return RGY_ERR_UNDEFINED_BEHAVIOR;
        }
        updateAndSetHeaderProperties(bsOut, &header);
        bsOut->resize(header.size);
        PrintMes(RGY_LOG_TRACE, _T("F: pts %08lld, dts %08lld, size %d.\n"), bsOut->pts(), bsOut->dts(), bsOut->size());

        if (fread(bsOut->data(), 1, bsOut->size(), fp) != bsOut->size()) {
            return RGY_ERR_UNDEFINED_BEHAVIOR;
        }
        return RGY_ERR_NONE;
    }

    RGY_ERR getBitstreamOneFrame(RGYBitstream *bsOut, RGYOutputRawPEExtHeader& header) {
        return (m_parallelEnc->cacheMode(m_currentChunk) == RGYParamParallelEncCache::File)
            ? getBitstreamOneFrameFromFile(m_fReader.get(), bsOut, header)
            : getBitstreamOneFrameFromQueue(bsOut, header);
    }

    virtual RGY_ERR getBitstream(RGYBitstream *bsOut, RGYOutputRawPEExtHeader& header) {
        if (m_currentChunk < 0) {
            if (auto err = openNextFile(); err != RGY_ERR_NONE) {
                return err;
            }
        } else if (m_currentChunk >= (int)m_parallelEnc->parallelCount()) {
            return RGY_ERR_MORE_BITSTREAM;
        }
        auto err = getBitstreamOneFrame(bsOut, header);
        if (err == RGY_ERR_MORE_BITSTREAM) {
            if ((err = openNextFile()) != RGY_ERR_NONE) {
                return err;
            }
            err = getBitstreamOneFrame(bsOut, header);
        }
        return err;
    }
public:
    virtual RGY_ERR sendFrame([[maybe_unused]] std::unique_ptr<PipelineTaskOutput>& frame) override {
        m_inFrames++;
        auto ret = m_input->LoadNextFrame(nullptr); // 進捗表示用のダミー
        if (ret != RGY_ERR_NONE && ret != RGY_ERR_MORE_DATA && ret != RGY_ERR_MORE_BITSTREAM) {
            PrintMes(RGY_LOG_ERROR, _T("Error in reader: %s.\n"), get_err_mes(ret));
            return ret;
        }
        m_inputBitstreamEOF |= (ret == RGY_ERR_MORE_DATA || ret == RGY_ERR_MORE_BITSTREAM);

        // 音声等抽出のため、入力ファイルの読み込みを進める
        //この関数がMFX_ERR_NONE以外を返せば、入力ビットストリームは終了
        ret = m_input->GetNextBitstream(&m_decInputBitstream);
        m_inputBitstreamEOF |= (ret == RGY_ERR_MORE_DATA || ret == RGY_ERR_MORE_BITSTREAM);
        if (ret != RGY_ERR_NONE && ret != RGY_ERR_MORE_DATA && ret != RGY_ERR_MORE_BITSTREAM) {
            PrintMes(RGY_LOG_ERROR, _T("Error in reader: %s.\n"), get_err_mes(ret));
            return ret; //エラー
        }
        m_decInputBitstream.clear();

        if (m_taskAudio) {
            ret = m_taskAudio->extractAudio(m_inFrames);
            if (ret != RGY_ERR_NONE) {
                return ret;
            }
        }

        // 定期的に全スレッドでエラー終了したものがないかチェックする
        if ((m_inFrames & 15) == 0) {
            if ((ret = m_parallelEnc->checkAllProcessErrors()) != RGY_ERR_NONE) {
                return ret; //エラー
            }
        }

        auto bsOut = m_bitStreamOut.get([](RGYBitstream *bs) {
            *bs = RGYBitstreamInit();
            return 0;
        });
        RGYOutputRawPEExtHeader header;
        ret = getBitstream(bsOut.get(), header);
        if (ret != RGY_ERR_NONE && ret != RGY_ERR_MORE_BITSTREAM) {
            return ret;
        }
        if (ret == RGY_ERR_NONE && bsOut->size() > 0) {
            std::vector<std::shared_ptr<RGYFrameData>> metadatalist;
            const auto duration = (ENCODER_QSV) ? header.duration : bsOut->duration(); // QSVの場合、Bitstreamにdurationの値がないため、durationはheaderから取得する
            m_encTimestamp->add(bsOut->pts(), header.inputFrameIdx, header.encodeFrameIdx, duration, metadatalist);
            if (bsOut->pts() != AV_NOPTS_VALUE) {
                if (m_firstPts == AV_NOPTS_VALUE) {
                    m_firstPts = bsOut->pts();
                }
                m_maxPts = (m_maxPts == AV_NOPTS_VALUE) ? bsOut->pts() : std::max(m_maxPts, bsOut->pts());
            }
            m_maxEncFrameIdx = std::max(m_maxEncFrameIdx, header.encodeFrameIdx);
            m_maxInputFrameIdx = std::max(m_maxInputFrameIdx, header.inputFrameIdx);
            PrintMes(m_tsDebug ? RGY_LOG_WARN : RGY_LOG_TRACE, _T("Packet: pts %lld, dts: %lld, duration: %d, input idx: %lld, encode idx: %lld, size %lld.\n"), bsOut->pts(), bsOut->dts(), duration, header.inputFrameIdx, header.encodeFrameIdx, bsOut->size());
            if (m_timecode) {
                m_timecode->write(bsOut->pts(), m_outputTimebase);
            }
            m_durationCheck.add(bsOut->pts());
            m_outQeueue.push_back(std::make_unique<PipelineTaskOutputBitstream>(bsOut));
        }
        if (m_inputBitstreamEOF && ret == RGY_ERR_MORE_BITSTREAM && m_taskAudio) {
            m_taskAudio->flushAudio();
        }
        return (m_inputBitstreamEOF && ret == RGY_ERR_MORE_BITSTREAM) ? RGY_ERR_MORE_BITSTREAM : RGY_ERR_NONE;
    }
};

class PipelineTaskTrim : public PipelineTask {
protected:
    const sTrimParam &m_trimParam;
    RGYInput *m_input;
    RGYParallelEnc *m_parallelEnc;
    rgy_rational<int> m_srcTimebase;
public:
    PipelineTaskTrim(amf::AMFContextPtr context, const sTrimParam &trimParam, RGYInput *input, RGYParallelEnc *parallelEnc, const rgy_rational<int>& srcTimebase, int outMaxQueueSize, std::shared_ptr<RGYLog> log) :
        PipelineTask(PipelineTaskType::TRIM, context, outMaxQueueSize, log),
        m_trimParam(trimParam), m_input(input), m_parallelEnc(parallelEnc), m_srcTimebase(srcTimebase) {
    };
    virtual ~PipelineTaskTrim() {};

    virtual void setStopWatch() override {
        m_stopwatch = std::make_unique<PipelineTaskStopWatch>(
            std::vector<tstring>{ _T("") },
            std::vector<tstring>{_T("")}
        );
    }

    virtual bool isPassThrough() const override { return true; }
    virtual std::optional<std::pair<RGYFrameInfo, int>> requiredSurfIn() override { return std::nullopt; };
    virtual std::optional<std::pair<RGYFrameInfo, int>> requiredSurfOut() override { return std::nullopt; };

    virtual RGY_ERR sendFrame(std::unique_ptr<PipelineTaskOutput>& frame) override {
        if (m_stopwatch) m_stopwatch->set(0);
        if (!frame) {
            return RGY_ERR_MORE_DATA;
        }
        m_inFrames++;
        PipelineTaskOutputSurf *taskSurf = dynamic_cast<PipelineTaskOutputSurf *>(frame.get());
        // --preview-serverの窓の外のフレーム(開始時刻より前で捨てる分、上限を超えた分)は、フィルタへ渡さない。
        bool keepPreview = true;
        const auto previewErr = m_input->checkPreviewWindow(taskSurf->surf().frame()->timestamp(), m_srcTimebase, keepPreview);
        if (previewErr != RGY_ERR_NONE) return previewErr;
        if (!keepPreview) return RGY_ERR_NONE;
        if (!frame_inside_range(taskSurf->surf().frame()->inputFrameId(), m_trimParam.list).first) {
            return RGY_ERR_NONE;
        }
        const auto surfPts = (int64_t)taskSurf->surf().frame()->timestamp();
        if (m_parallelEnc) {
            auto finKeyPts = m_parallelEnc->getVideoEndKeyPts();
            if (finKeyPts >= 0 && surfPts >= finKeyPts) {
                m_parallelEnc->setVideoFinished();
                return RGY_ERR_NONE;
            }
        }
        if (!m_input->checkTimeSeekTo(surfPts, m_srcTimebase)) {
            return RGY_ERR_NONE; //seektoにより脱落させるフレーム
        }
        m_outQeueue.push_back(std::make_unique<PipelineTaskOutputSurf>(taskSurf->surf()));
        if (m_stopwatch) m_stopwatch->add(0, 0);
        return RGY_ERR_NONE;
    }
};
class PipelineTaskVideoQualityMetric : public PipelineTask {
private:
    std::shared_ptr<RGYOpenCLContext> m_cl;
    RGYFilterSsim *m_videoMetric;
public:
    PipelineTaskVideoQualityMetric(amf::AMFContextPtr context, RGYFilterSsim *videoMetric, std::shared_ptr<RGYOpenCLContext> cl, int outMaxQueueSize, std::shared_ptr<RGYLog> log)
        : PipelineTask(PipelineTaskType::VIDEOMETRIC, context, outMaxQueueSize, log), m_cl(cl), m_videoMetric(videoMetric) {
    };

    virtual bool isPassThrough() const override { return true; }
    virtual std::optional<std::pair<RGYFrameInfo, int>> requiredSurfIn() override { return std::nullopt; };
    virtual std::optional<std::pair<RGYFrameInfo, int>> requiredSurfOut() override { return std::nullopt; };
    virtual RGY_ERR sendFrame(std::unique_ptr<PipelineTaskOutput>& frame) override {
        if (!frame) {
            return RGY_ERR_MORE_DATA;
        }
        //明示的に待機が必要
        frame->depend_clear();

        PipelineTaskOutputSurf *taskSurf = dynamic_cast<PipelineTaskOutputSurf *>(frame.get());
        if (taskSurf == nullptr) {
            PrintMes(RGY_LOG_ERROR, _T("Invalid task surface.\n"));
            return RGY_ERR_NULL_PTR;
        }
        RGYFrameInfo inputFrame;
        if (auto surfVppIn = taskSurf->surf().amf(); surfVppIn != nullptr) {
            if (taskSurf->surf().frame()->mem_type() != RGY_MEM_TYPE_CPU
                && surfVppIn->amf()->GetMemoryType() != amf::AMF_MEMORY_OPENCL) {
                amf::AMFContext::AMFOpenCLLocker locker(m_context);
#if 0
                auto ar = inAmf->Interop(amf::AMF_MEMORY_OPENCL);
#else
#if 0
                //dummyのCPUへのメモリコピーを行う
                //こうしないとデコーダからの出力をOpenCLに渡したときに、フレームが壊れる(フレーム順序が入れ替わってガクガクする)
                amf::AMFDataPtr data;
                surfVppIn->Duplicate(amf::AMF_MEMORY_HOST, &data);
#endif
                auto ar = surfVppIn->amf()->Convert(amf::AMF_MEMORY_OPENCL);
#endif
                if (ar != AMF_OK) {
                    PrintMes(RGY_LOG_ERROR, _T("Failed to convert plane: %s.\n"), get_err_mes(err_to_rgy(ar)));
                    return err_to_rgy(ar);
                }
            }
            inputFrame = taskSurf->surf().amf()->getInfoCopy();
        } else if (taskSurf->surf().cl() != nullptr) {
            //OpenCLフレームが出てきた時の場合
            auto clframe = taskSurf->surf().cl();
            if (clframe == nullptr) {
                PrintMes(RGY_LOG_ERROR, _T("Invalid cl frame.\n"));
                return RGY_ERR_NULL_PTR;
            }
            inputFrame = clframe->frameInfo();
        } else {
            PrintMes(RGY_LOG_ERROR, _T("Invalid input frame.\n"));
            return RGY_ERR_NULL_PTR;
        }
        //フレームを転送
        RGYOpenCLEvent inputReleaseEvent;
        int dummy = 0;
        auto err = m_videoMetric->filter(&inputFrame, nullptr, &dummy, m_cl->queue(), &inputReleaseEvent);
        if (err != RGY_ERR_NONE) {
            PrintMes(RGY_LOG_ERROR, _T("Failed to send frame for video metric calcualtion: %s.\n"), get_err_mes(err));
            return err;
        }
        //eventを入力フレームを使用し終わったことの合図として登録する
        taskSurf->addClEvent(inputReleaseEvent);
        m_outQeueue.push_back(std::move(frame));
        return RGY_ERR_NONE;
    }
};

class PipelineTaskEncodeCommon : public PipelineTask {
protected:
    RGY_CODEC m_encCodec;
    RGYTimecode *m_timecode;
    RGYTimestamp *m_encTimestamp;
    rgy_rational<int> m_outputTimebase;
    const RGYHDR10Plus *m_hdr10plus;
    const DOVIRpu *m_doviRpu;
    PipelineTaskEncodeCommon(PipelineTaskType type, amf::AMFContextPtr context, int outMaxQueueSize,
        RGY_CODEC codec, RGYTimecode *timecode, RGYTimestamp *encTimestamp, rgy_rational<int> outputTimebase,
        const RGYHDR10Plus *hdr10plus, const DOVIRpu *doviRpu, std::shared_ptr<RGYLog> log)
        : PipelineTask(type, context, outMaxQueueSize, log), m_encCodec(codec), m_timecode(timecode),
        m_encTimestamp(encTimestamp), m_outputTimebase(outputTimebase), m_hdr10plus(hdr10plus), m_doviRpu(doviRpu) {}
    RGY_ERR registerEncodeFrame(RGYFrame *frame, int64_t pts, int64_t duration, int inputFrameId) {
        if (inputFrameId < 0) {
            PrintMes(RGY_LOG_ERROR, _T("Invalid inputFrameId: %d.\n"), inputFrameId);
            return RGY_ERR_UNKNOWN;
        }
        std::vector<std::shared_ptr<RGYFrameData>> metadatalist;
        if ((m_encCodec == RGY_CODEC_HEVC || m_encCodec == RGY_CODEC_AV1) && frame) {
            metadatalist = frame->dataList();
            if (m_hdr10plus) {
                // 外部からHDR10+を読み込む場合、metadatalist 内のHDR10+の削除
                metadatalist.erase(std::remove_if(metadatalist.begin(), metadatalist.end(), [](const auto& data) {
                    return data->dataType() == RGY_FRAME_DATA_HDR10PLUS;
                }), metadatalist.end());
            }
            if (m_doviRpu) {
                // 外部からdoviを読み込む場合、metadatalist 内のdovi rpuの削除
                metadatalist.erase(std::remove_if(metadatalist.begin(), metadatalist.end(), [](const auto& data) {
                    return data->dataType() == RGY_FRAME_DATA_DOVIRPU;
                }), metadatalist.end());
            }
        }
        if (m_timecode) m_timecode->write(pts, m_outputTimebase);
        m_encTimestamp->add(pts, inputFrameId, m_inFrames, duration, metadatalist);
        m_inFrames++;
        //エンコーダまでたどり着いたフレームについてはdataListを解放
        if (frame) frame->clearDataList();
        return RGY_ERR_NONE;
    }
};

class PipelineTaskAMFEncode : public PipelineTaskEncodeCommon {
protected:
    amf::AMFComponentPtr m_encoder;
    AMFParams& m_encParams;
    RGYListRef<RGYBitstream> m_bitStreamOut;
    std::thread m_outputThread;
    std::atomic<bool> m_abortOutput;
    std::atomic<bool> m_outputFinished;
    std::atomic<RGY_ERR> m_outputStatus;
    std::mutex m_outputMutex;
    std::deque<std::unique_ptr<PipelineTaskOutput>> m_outputQueue;
    bool m_drainSent;
    std::atomic<uint64_t> m_outputCount{0};
    struct OutputWait {
        uint64_t count = 0;
        std::chrono::steady_clock::time_point since{};
    };
    OutputWait m_drainWait;
    OutputWait m_inputWait; // m_inputMutexで保護し、入力完了のたびに監視をリセットする

    // GPUリセット後にAMFが入力待ちを返し続ける場合がある。出力が進む限りは待機を続ける。
    bool outputTimedOut(OutputWait& wait, const TCHAR *operation) {
        const auto count = m_outputCount.load();
        const auto now = std::chrono::steady_clock::now();
        if (wait.since == std::chrono::steady_clock::time_point{} || wait.count != count) {
            wait = { count, now };
        } else if (now - wait.since >= std::chrono::seconds(60)) {
            PrintMes(RGY_LOG_ERROR, _T("AMF %s stalled for 60 seconds without encoder output.\n"), operation);
            return true;
        }
        return false;
    }
    std::thread m_inputThread;
    std::atomic<bool> m_abortInput;
    std::atomic<RGY_ERR> m_inputStatus;
    std::mutex m_inputMutex;
    unique_event m_inputReady;
    unique_event m_inputSpace;
    // 未投入のまま中断しても転送先の解放前にデストラクタで完了を待てるよう、フレームごと保持する。
    std::deque<std::unique_ptr<PipelineTaskOutput>> m_inputQueue;
    bool m_inputBusy;
    std::atomic<int64_t> m_submitTimeNs;
    bool m_submitTimeReported;
    const bool m_statisticsFeedback;
    // --dynamic-rc ゾーン判定用 (VCECore::m_dynamicRC を参照。タスク生成前に検証済み)
    std::vector<VCERCParam>& m_dynamicRC;
    // VCECoreへ新コンポーネント生成を依頼するコールバック (旧コンポーネントの破棄もVCECore側で行う)
    std::function<RGY_ERR(const VCERCParam *, amf::AMFComponentPtr &)> m_replaceEncoder;
    // 現在適用中のRCゾーンインデックス (-1 = 基本設定)
    int m_appliedDynamicRC;
    const size_t m_inputQueueDepth;
public:
    PipelineTaskAMFEncode(
        amf::AMFComponentPtr enc, RGY_CODEC encCodec, AMFParams& encParams, amf::AMFContextPtr context, int outMaxQueueSize,
        RGYTimecode *timecode, RGYTimestamp *encTimestamp, rgy_rational<int> outputTimebase, const RGYHDR10Plus *hdr10plus, const DOVIRpu *doviRpu, bool statisticsFeedback, std::shared_ptr<RGYLog> log,
        std::function<RGY_ERR(const VCERCParam *, amf::AMFComponentPtr &)> replaceEncoder, std::vector<VCERCParam> &dynamicRC, size_t inputQueueDepth)
        : PipelineTaskEncodeCommon(PipelineTaskType::AMFENC, context, outMaxQueueSize, encCodec, timecode, encTimestamp, outputTimebase, hdr10plus, doviRpu, log),
        m_encoder(enc), m_encParams(encParams), m_bitStreamOut(),
        m_outputThread(), m_abortOutput(false), m_outputFinished(false), m_outputStatus(RGY_ERR_NONE), m_outputMutex(), m_outputQueue(), m_drainSent(false),
        m_inputThread(), m_abortInput(false), m_inputStatus(RGY_ERR_NONE), m_inputMutex(),
        m_inputReady(CreateEventUnique(nullptr, false, false)), m_inputSpace(CreateEventUnique(nullptr, false, false)), m_inputQueue(),
        m_inputBusy(false), m_submitTimeNs(0), m_submitTimeReported(false), m_statisticsFeedback(statisticsFeedback),
        m_dynamicRC(dynamicRC), m_replaceEncoder(std::move(replaceEncoder)), m_appliedDynamicRC(-1), m_inputQueueDepth(inputQueueDepth) {
        PrintMes(RGY_LOG_DEBUG, _T("AMF statistics feedback for average QP: %s\n"), m_statisticsFeedback ? _T("enabled") : _T("disabled"));
    };
    virtual ~PipelineTaskAMFEncode() {
        // SubmitInputが出力待ちになる場合に備え、入力側の終了まではQueryOutputを継続する。
        {
            std::lock_guard<std::mutex> lock(m_inputMutex);
            m_abortInput = true;
        }
        SetEvent(m_inputReady.get());
        SetEvent(m_inputSpace.get());
        if (m_inputThread.joinable()) {
            m_inputThread.join();
        }
        m_inputQueue.clear();
        m_abortOutput = true;
        if (m_outputThread.joinable()) {
            m_outputThread.join();
        }
        m_outQeueue.clear(); // m_bitStreamOutが解放されるよう前にこちらを解放する
        m_outputQueue.clear();
    };
    void setEnc(amf::AMFComponentPtr encode) { m_encoder = encode; };
    virtual void setStopWatch() override {
        m_stopwatch = std::make_unique<PipelineTaskStopWatch>(
            std::vector<tstring>{ _T("GetFramePorperties"), _T("getOutputBitstream"), _T("EnqueueInput"), _T("Drain") },
            std::vector<tstring>{_T("")}
        );
    }

    virtual std::optional<std::pair<RGYFrameInfo, int>> requiredSurfIn() override {
        int outWidth = 0, outHeight = 0;
        m_encParams.GetParam(VCE_PARAM_KEY_OUTPUT_WIDTH, outWidth);
        m_encParams.GetParam(VCE_PARAM_KEY_OUTPUT_HEIGHT, outHeight);
        int bitdepth = 8;
        if (m_encCodec == RGY_CODEC_HEVC || m_encCodec == RGY_CODEC_AV1) {
            m_encParams.GetParam(AMF_PARAM_COLOR_BIT_DEPTH(m_encCodec), bitdepth);
        }
        auto csp = RGY_CSP_NV12;
        const bool yuv444 = false;
        if (bitdepth > 8) {
            csp = (yuv444) ? RGY_CSP_YUV444_16 : RGY_CSP_P010;
        } else {
            csp = (yuv444) ? RGY_CSP_YUV444 : RGY_CSP_NV12;
        }
        RGYFrameInfo info(outWidth, outHeight, csp, bitdepth, RGY_PICSTRUCT_FRAME, RGY_MEM_TYPE_GPU_IMAGE);
        return std::make_pair(info, 0);
    }
    virtual std::optional<std::pair<RGYFrameInfo, int>> requiredSurfOut() override { return std::nullopt; };

    std::pair<RGY_ERR, std::shared_ptr<RGYBitstream>> getOutputBitstream() {
        const auto VCE_TIMEBASE = rgy_rational<int>(1, AMF_SECOND);
        amf::AMFDataPtr data;
        try {
            auto ar = m_encoder->QueryOutput(&data);
            if (ar == AMF_REPEAT || (ar == AMF_OK && data == nullptr)) {
                return { RGY_ERR_MORE_SURFACE, nullptr };
            }
            if (ar == AMF_EOF) {
                return { RGY_ERR_MORE_DATA, nullptr };
            }
            if (ar != AMF_OK) {
#if ENABLE_PROBE_BUILD
                rgy_probe::remember_failure(rgy_probe::failure("encode_failed", "AMFComponent::QueryOutput",
                    static_cast<int>(ar), rgy_probe::utf8(AMFRetString(ar))));
#endif
                return { err_to_rgy(ar), nullptr };
            }
        } catch (...) {
            PrintMes(RGY_LOG_ERROR, _T("Fatal error when getting output bitstream from encoder.\n"));
            return { RGY_ERR_DEVICE_FAILED, nullptr };
        }

        auto output = m_bitStreamOut.get([](RGYBitstream *bs) {
            *bs = RGYBitstreamInit();
            return 0;
        });
        if (!output) {
            return { RGY_ERR_NULL_PTR, nullptr };
        }
        amf::AMFBufferPtr buffer(data);
        int64_t value = 0;
        int64_t pts = rgy_change_scale(buffer->GetPts(), VCE_TIMEBASE, m_outputTimebase);
        int64_t duration = rgy_change_scale(buffer->GetDuration(), VCE_TIMEBASE, m_outputTimebase);
        if (buffer->GetProperty(RGY_PROP_TIMESTAMP, &value) == AMF_OK) {
            pts = value;
        }
        if (buffer->GetProperty(RGY_PROP_DURATION, &value) == AMF_OK) {
            duration = value;
        }
        output->copy((uint8_t *)buffer->GetNative(), buffer->GetSize(), pts, 0, duration);
        if (buffer->GetProperty(AMF_PARAM_OUTPUT_DATA_TYPE(m_encCodec), &value) == AMF_OK) {
            switch ((AMF_VIDEO_ENCODER_OUTPUT_DATA_TYPE_ENUM)value) {
            case AMF_VIDEO_ENCODER_OUTPUT_DATA_TYPE_IDR: output->setFrametype(RGY_FRAMETYPE_IDR); break;
            case AMF_VIDEO_ENCODER_OUTPUT_DATA_TYPE_I:   output->setFrametype(RGY_FRAMETYPE_I); break;
            case AMF_VIDEO_ENCODER_OUTPUT_DATA_TYPE_P:   output->setFrametype(RGY_FRAMETYPE_P); break;
            case AMF_VIDEO_ENCODER_OUTPUT_DATA_TYPE_B:
            default:
                output->setFrametype((m_encCodec == RGY_CODEC_AV1) ? RGY_FRAMETYPE_P : RGY_FRAMETYPE_B); break;
            }
        }
        if (m_encCodec == RGY_CODEC_H264 || m_encCodec == RGY_CODEC_HEVC) {
            uint32_t value32 = 0;
            if (buffer->GetProperty(AMF_PARAM_STATISTIC_AVERAGE_QP(m_encCodec), &value32) == AMF_OK) {
                output->setAvgQP(value32);
            }
        }
        return { RGY_ERR_NONE, output };
    }

    void startOutputThread() {
        if (m_outputThread.joinable()) {
            return;
        }
        // PA有効時はSubmitInputがエンコーダ出力キューの空きを待つことがあるため、
        // QueryOutputを別スレッドで継続し、相互待ちを避ける。
        m_outputThread = std::thread([this]() {
            while (!m_abortOutput) {
                auto [sts, bitstream] = getOutputBitstream();
                if (sts == RGY_ERR_NONE) {
                    if (bitstream) {
                        std::lock_guard<std::mutex> lock(m_outputMutex);
                        m_outputQueue.push_back(std::make_unique<PipelineTaskOutputBitstream>(bitstream));
                        ++m_outputCount;
                    }
                } else if (sts == RGY_ERR_MORE_SURFACE) {
                    std::this_thread::sleep_for(std::chrono::milliseconds(1));
                } else {
                    m_outputStatus = sts;
                    break;
                }
            }
            {
                // 背圧待ちの条件確認と通知の間で終了通知を取りこぼさない。
                std::lock_guard<std::mutex> lock(m_inputMutex);
                m_outputFinished = true;
            }
            SetEvent(m_inputSpace.get());
        });
    }

    // 通常のドレインでは呼び出し元に制御を返し、中断確認と出力回収を続ける。
    RGY_ERR waitInputDrain(bool singleStep) {
        std::unique_lock<std::mutex> lock(m_inputMutex);
        while (!m_inputQueue.empty() || m_inputBusy) {
            if (m_abortInput) return RGY_ERR_ABORTED;
            if (m_inputStatus != RGY_ERR_NONE) return m_inputStatus.load();
            if (outputTimedOut(m_inputWait, _T("input drain"))) return RGY_ERR_GPU_HANG;
            lock.unlock();
            WaitForSingleObject(m_inputSpace.get(), singleStep ? 1 : 1000);
            if (singleStep) return RGY_ERR_MORE_SURFACE;
            lock.lock();
        }
        return m_inputStatus.load();
    }

    // 指定フレームが所属する --dynamic-rc ゾーンのインデックスを返す (-1 = 非該当 = 基本設定)。
    // 時刻指定は半開区間 [startTime, endTime)、フレーム番号指定は両端閉区間 [start, end]。
    // 走査は先勝ち (ソートなし、QSVEnc/NVEncと同じ)。
    // ptsは surfEncodeIn->timestamp() (m_outputTimebase基準)、
    // inputFrameIdはVPP前基準 (QSVEnc準拠)。
    int getDynamicRCIndex(const int inputFrameId, const int64_t pts) const {
        if (m_dynamicRC.empty()) {
            return -1;
        }
        const double timeSec = pts * (double)m_outputTimebase.n() / (double)m_outputTimebase.d();
        for (int i = 0; i < (int)m_dynamicRC.size(); i++) {
            const auto& prm = m_dynamicRC[i];
            if (prm.startTime >= 0.0 || prm.endTime >= 0.0) {
                // 時刻指定: [startTime, endTime) 半開区間
                const double start = (prm.startTime < 0.0) ? 0.0 : prm.startTime;
                const double end = (prm.endTime < 0.0) ? std::numeric_limits<double>::max() : prm.endTime;
                if (start <= timeSec && timeSec < end) {
                    return i;
                }
            } else {
                // フレーム番号指定: [start, end] 両端閉区間 (end省略は終端まで)
                const int end = (prm.end < 0) ? std::numeric_limits<int>::max() : prm.end;
                if (prm.start <= inputFrameId && inputFrameId <= end) {
                    return i;
                }
            }
        }
        return -1;
    }

    // --dynamic-rc ゾーン境界でエンコーダコンポーネントを作り直す (sendFrame内で同期完了させる)。
    // ここで同期完了させる理由: ドライバーループは sendFrame が RGY_ERR_NONE を返さない場合、
    // 投入したフレームを再投入しないため、境界フレームを保持したまま MORE_SURFACE を戻すと
    // フレーム紛失になる (設計書 §4.3.3)。QSVEnc/NVEnc もいずれも同期再起動。
    // 遮断中 (旧エンコーダのドレイン完了まで) は checkAbort() が評価されないため、
    // 中止応答が遅れる点だけリスクとして維持する (設計書 §6-6)。
    RGY_ERR restartEncoder(const int targetDynamicRC, const int inputFrameId, const int64_t pts) {
        const int prevRC = m_appliedDynamicRC;
        // 境界より前の入力を旧エンコーダに投入し終えてから切り替える。
        const auto inputErr = waitInputDrain(false);
        if (inputErr != RGY_ERR_NONE) return inputErr;
        // 旧コンポーネントのドレイン (AMF_INPUT_FULLの間リトライ、既存ドレイン経路と同じ扱い)。
        // 出力スレッドは QueryOutput を AMF_EOF まで続け、全ビットストリームを m_outputQueue に
        // 積み、終了時に m_outputFinished=true を立てる (既存機構をそのまま使う)。
        for (;;) {
            AMF_RESULT ar = AMF_OK;
            try {
                ar = m_encoder->Drain();
            } catch (...) {
                PrintMes(RGY_LOG_ERROR, _T("Fatal error when draining encoder for dynamic-rc switch.\n"));
                return RGY_ERR_DEVICE_FAILED;
            }
            if (ar == AMF_INPUT_FULL) {
                if (outputTimedOut(m_drainWait, _T("Drain"))) return RGY_ERR_GPU_HANG;
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
                continue;
            }
            if (ar != AMF_OK) {
#if ENABLE_PROBE_BUILD
                rgy_probe::remember_failure(rgy_probe::failure("encode_failed", "AMFComponent::Drain(dynamic-rc)",
                    static_cast<int>(ar), rgy_probe::utf8(AMFRetString(ar))));
#endif
                return err_to_rgy(ar);
            }
            break;
        }
        // 出力スレッドの回収待ちとエラー判定。
        // 正常系は RGY_ERR_NONE または RGY_ERR_MORE_DATA (EOF。出力スレッドはEOFをMORE_DATAとして格納する)。
        // それ以外のエラーはそのまま伝播してエンコード終了させる (リセットしてはならない。
        // 最終ドレイン経路が m_outputStatus をそのまま返すのと同じ理由)。
        while (!m_outputFinished) {
            if (outputTimedOut(m_drainWait, _T("QueryOutput"))) return RGY_ERR_GPU_HANG;
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        const auto outputStatus = m_outputStatus.load();
        if (outputStatus != RGY_ERR_NONE && outputStatus != RGY_ERR_MORE_DATA) {
            return outputStatus;
        }
        // スレッド状態のリセット (startOutputThread()は joinable() を見るため必ず join してから)。
        // m_outputFinished は std::atomic<bool> なのでポーリング待機で取りこぼしはない。
        if (m_outputThread.joinable()) {
            m_outputThread.join();
        }
        m_outputFinished = false;
        m_outputStatus = RGY_ERR_NONE;
        m_drainSent = false;
        m_drainWait = {};
        // 新コンポーネントの生成 (旧コンポーネントの破棄はVCECore側のコールバック内で行い、
        // 二重破棄を避ける)。失敗したらエラーを返してエンコード終了 (QSVEncの再起動失敗扱いと同じ)。
        amf::AMFComponentPtr newEnc;
        const auto sts = m_replaceEncoder((targetDynamicRC >= 0) ? &m_dynamicRC[targetDynamicRC] : nullptr, newEnc);
        if (sts != RGY_ERR_NONE) {
            PrintMes(RGY_LOG_ERROR, _T("Failed to replace encoder component for dynamic-rc switch.\n"));
            return sts;
        }
        // 切り替え: 境界フレームは以降の通常経路で新コンポーネントへ投入される
        // (新コンポーネントの先頭フレームは自動的にIDRになる)
        m_encoder = newEnc;
        m_appliedDynamicRC = targetDynamicRC;
        startOutputThread();
        PrintMes(RGY_LOG_DEBUG, _T("AMFENC: dynamic-rc switch at inputFrameId=%d, pts=%lld, rc index %d -> %d\n"),
            inputFrameId, (long long)pts, prevRC, targetDynamicRC);
        return RGY_ERR_NONE;
    }

    RGY_ERR submitSurface(amf::AMFSurfacePtr pSurface) {
        OutputWait wait;
        for (;;) {
            if (m_abortInput) return RGY_ERR_ABORTED;
            if (m_outputFinished) {
                const auto outputStatus = m_outputStatus.load();
                return (outputStatus == RGY_ERR_MORE_DATA) ? RGY_ERR_UNDEFINED_BEHAVIOR : outputStatus;
            }
            AMF_RESULT ar = AMF_OK;
            try {
                ar = m_encoder->SubmitInput(pSurface);
            } catch (...) {
                PrintMes(RGY_LOG_ERROR, _T("Fatal error when submitting frame to encoder.\n"));
                return RGY_ERR_DEVICE_FAILED;
            }
            if (ar == AMF_NEED_MORE_INPUT) {
                return RGY_ERR_NONE;
            } else if (ar == AMF_INPUT_FULL) {
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            } else if (ar == AMF_REPEAT) {
                pSurface = nullptr;
            } else {
#if ENABLE_PROBE_BUILD
                if (ar != AMF_OK) {
                    rgy_probe::remember_failure(rgy_probe::failure("encode_failed", "AMFComponent::SubmitInput",
                        static_cast<int>(ar), rgy_probe::utf8(AMFRetString(ar))));
                }
#endif
                return err_to_rgy(ar);
            }
            if (outputTimedOut(wait, _T("SubmitInput"))) return RGY_ERR_GPU_HANG;
        }
    }

    void startInputThread() {
        if (m_inputThread.joinable()) return;
        m_inputThread = std::thread([this]() {
            for (;;) {
                std::unique_ptr<PipelineTaskOutput> item;
                {
                    std::unique_lock<std::mutex> lock(m_inputMutex);
                    while (!m_abortInput && m_inputQueue.empty()) {
                        lock.unlock();
                        WaitForSingleObject(m_inputReady.get(), INFINITE);
                        lock.lock();
                    }
                    if (m_abortInput) break;
                    item = std::move(m_inputQueue.front());
                    m_inputQueue.pop_front();
                    m_inputBusy = true;
                }
                SetEvent(m_inputSpace.get());
                auto *output = static_cast<PipelineTaskOutputSurf *>(item.get());
                auto status = output->waitDependencies();
                if (status == RGY_ERR_NONE) {
                    auto surf = output->surf().amf()->detachSurface();
#if ENABLE_D3D11
                    if (surf && surf->GetMemoryType() == amf::AMF_MEMORY_OPENCL) {
                        amf::AMFContext::AMFOpenCLLocker locker(m_context);
                        const auto ar = surf->Convert(amf::AMF_MEMORY_DX11);
                        if (ar != AMF_OK) {
                            PrintMes(RGY_LOG_ERROR, _T("Failed to convert encoder input surface to DX11: %s.\n"), AMFRetString(ar));
                            status = err_to_rgy(ar);
                        }
                    }
#endif
                    if (status == RGY_ERR_NONE) {
                        const auto start = std::chrono::steady_clock::now();
                        status = submitSurface(surf);
                        m_submitTimeNs += std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - start).count();
                    }
                } else {
                    PrintMes(RGY_LOG_ERROR, _T("入力フレームの転送待機に失敗しました: %s.\n"), get_err_mes(status));
                }
                item.reset();
                {
                    std::lock_guard<std::mutex> lock(m_inputMutex);
                    if (status != RGY_ERR_NONE) m_inputStatus = status;
                    m_inputBusy = false;
                    m_inputWait = {};
                }
                SetEvent(m_inputSpace.get());
                if (status != RGY_ERR_NONE) break;
            }
        });
    }

    virtual std::vector<std::unique_ptr<PipelineTaskOutput>> getOutput(const bool sync) override {
        {
            std::lock_guard<std::mutex> lock(m_outputMutex);
            while (!m_outputQueue.empty()) {
                m_outQeueue.push_back(std::move(m_outputQueue.front()));
                m_outputQueue.pop_front();
            }
        }
        return PipelineTask::getOutput(sync);
    }

    virtual RGY_ERR sendFrame(std::unique_ptr<PipelineTaskOutput>& frame) override {
        startOutputThread();
        startInputThread();
        if (m_inputStatus != RGY_ERR_NONE) return m_inputStatus.load();
        if (m_stopwatch) m_stopwatch->set(0);
        if (frame && frame->type() != PipelineTaskOutputType::SURFACE) {
            PrintMes(RGY_LOG_ERROR, _T("Invalid frame type.\n"));
            return RGY_ERR_UNSUPPORTED;
        }

        //以下の処理は
        amf::AMFSurfacePtr pSurface = nullptr;
        RGYFrameAMF *surfEncodeIn = (frame) ? dynamic_cast<PipelineTaskOutputSurf *>(frame.get())->surf().amf() : nullptr;
        const bool drain = surfEncodeIn == nullptr;
        if (surfEncodeIn) {
            const int64_t pts = surfEncodeIn->timestamp();
            const int64_t duration = surfEncodeIn->duration();
            const auto inputFrameId = surfEncodeIn->inputFrameId();
            // --dynamic-rc ゾーン境界チェック: ゾーンが変わったら境界フレームを投入する前に
            // エンコーダコンポーネントを再起動する (同期完了させる。restartEncoderのコメント参照)
            if (!m_dynamicRC.empty()) {
                const int targetRC = getDynamicRCIndex(inputFrameId, pts);
                if (targetRC != m_appliedDynamicRC) {
                    const auto sts = restartEncoder(targetRC, inputFrameId, pts);
                    if (sts != RGY_ERR_NONE) {
                        return sts;
                    }
                }
            }
            pSurface = surfEncodeIn->amf();
            //現状VCEはインタレをサポートしないので、強制的にプログレとして処理する
            pSurface->SetFrameType(amf::AMF_FRAME_PROGRESSIVE);
            //現状VCEはインタレをサポートしないので、強制的にプログレとして処理する
            //フレーム情報のほうもプログレに書き換えなければ、SubmitInputでエラーが返る
            if (m_encCodec == RGY_CODEC_H264) {
                m_encParams.SetParam(AMF_VIDEO_ENCODER_PICTURE_STRUCTURE, AMF_VIDEO_ENCODER_PICTURE_STRUCTURE_TOP_FIELD);
            }
            // apply frame-specific properties to the current frame
            m_encParams.Apply(pSurface, AMF_PARAM_FRAME, m_log.get());
            // apply dynamic properties to the encoder
            //m_encParams.Apply(m_pEncoder, AMF_PARAM_DYNAMIC, m_pLog.get());
            
            // ヘッダ関連に関してはm_encParams.Apply後にここで上書きする
            // 特にHEVCの場合、ここでフラグを設定すると常にヘッダーが入ってしまうので指定しない
            //if (m_encCodec == RGY_CODEC_H264) {
            //    //m_encParams.SetParam(AMF_VIDEO_ENCODER_INSERT_PPS, m_inFrames==0);
            //    //m_encParams.SetParam(AMF_VIDEO_ENCODER_INSERT_SPS, m_inFrames==0);
            //} else if (m_encCodec == RGY_CODEC_HEVC) {  
            //    //m_encParams.SetParam(AMF_VIDEO_ENCODER_HEVC_INSERT_HEADER, m_inFrames==0);
            //}

            pSurface->SetProperty(RGY_PROP_TIMESTAMP, pts);
            pSurface->SetProperty(RGY_PROP_DURATION, duration);

            pSurface->SetProperty(AMF_PARAM_STATISTICS_FEEDBACK(m_encCodec), m_statisticsFeedback);

            auto registerErr = registerEncodeFrame(surfEncodeIn, pts, duration, inputFrameId);
            if (registerErr != RGY_ERR_NONE) return registerErr;
        }
        if (m_stopwatch) m_stopwatch->add(0, 0);

        if (drain) {
            const auto inputErr = waitInputDrain(true);
            if (inputErr != RGY_ERR_NONE) return inputErr;
            if (!m_drainSent) {
                AMF_RESULT ar = AMF_OK;
                try {
                    ar = m_encoder->Drain();
                } catch (...) {
                    PrintMes(RGY_LOG_ERROR, _T("Fatal error when draining encoder.\n"));
                    return RGY_ERR_DEVICE_FAILED;
                }
                if (ar == AMF_INPUT_FULL) {
                    if (outputTimedOut(m_drainWait, _T("Drain"))) return RGY_ERR_GPU_HANG;
                    std::this_thread::sleep_for(std::chrono::milliseconds(1));
                    return RGY_ERR_MORE_SURFACE;
                }
                if (ar != AMF_OK) {
#if ENABLE_PROBE_BUILD
                    rgy_probe::remember_failure(rgy_probe::failure("encode_failed", "AMFComponent::Drain",
                        static_cast<int>(ar), rgy_probe::utf8(AMFRetString(ar))));
#endif
                    return err_to_rgy(ar);
                }
                m_drainSent = true;
                if (m_stopwatch) m_stopwatch->add(0, 3);
            }
            if (!m_outputFinished) {
                if (outputTimedOut(m_drainWait, _T("QueryOutput"))) return RGY_ERR_GPU_HANG;
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
                return RGY_ERR_MORE_SURFACE;
            }
            if (m_stopwatch && !m_submitTimeReported) {
                PrintMes(RGY_LOG_INFO, _T("AMFENC: 入力スレッド:SubmitInput : %.3f ms\n"), m_submitTimeNs.load() * 1.0e-6);
                m_submitTimeReported = true;
            }
            return m_outputStatus.load();
        }

        const auto memType = pSurface->GetMemoryType();
#if defined(__linux__)
        const bool asyncSubmit = memType == amf::AMF_MEMORY_HOST;
#else
        const bool asyncSubmit = memType == amf::AMF_MEMORY_OPENCL || memType == amf::AMF_MEMORY_HOST;
#endif
        if (!asyncSubmit) {
            const auto err = static_cast<PipelineTaskOutputSurf *>(frame.get())->waitDependencies();
            if (err != RGY_ERR_NONE) return err;
        }
        {
            std::unique_lock<std::mutex> lock(m_inputMutex);
            // 非対象入力は先行する非同期投入の完了まで待ち、メモリ種別をまたいでも順序を保つ。
            while (!m_abortInput && m_inputStatus == RGY_ERR_NONE && !m_outputFinished
                && (asyncSubmit ? m_inputQueue.size() >= m_inputQueueDepth : (!m_inputQueue.empty() || m_inputBusy))) {
                if (outputTimedOut(m_inputWait, _T("input queue"))) return RGY_ERR_GPU_HANG;
                lock.unlock();
                WaitForSingleObject(m_inputSpace.get(), 1000);
                lock.lock();
            }
            if (m_abortInput) return RGY_ERR_ABORTED;
            if (m_inputStatus != RGY_ERR_NONE) return m_inputStatus.load();
            if (m_outputFinished) {
                const auto status = m_outputStatus.load();
                return status == RGY_ERR_MORE_DATA ? RGY_ERR_UNDEFINED_BEHAVIOR : status;
            }
            m_inputWait = {};
            if (asyncSubmit) m_inputQueue.push_back(std::move(frame));
        }
        if (!asyncSubmit) {
            const auto status = submitSurface(surfEncodeIn->detachSurface());
            if (m_stopwatch) m_stopwatch->add(0, 2);
            return status;
        }
        SetEvent(m_inputReady.get());
        if (m_stopwatch) m_stopwatch->add(0, 2);
        return RGY_ERR_NONE;
    }
};

#if ENABLE_VAAPI
class PipelineTaskVAAPIEncode : public PipelineTaskEncodeCommon {
    VCEEncoderVA *m_encoder;
    RGY_ERR m_receiveStatus;
    bool m_drainSent;
    std::deque<std::unique_ptr<PipelineTaskOutput>> m_pendingFrames;
public:
    PipelineTaskVAAPIEncode(VCEEncoderVA *enc, RGY_CODEC codec, amf::AMFContextPtr context, int outMaxQueueSize,
        RGYTimecode *timecode, RGYTimestamp *encTimestamp, rgy_rational<int> outputTimebase,
        const RGYHDR10Plus *hdr10plus, const DOVIRpu *doviRpu, std::shared_ptr<RGYLog> log)
        : PipelineTaskEncodeCommon(PipelineTaskType::VAAPIENC, context, outMaxQueueSize, codec, timecode, encTimestamp,
            outputTimebase, hdr10plus, doviRpu, log), m_encoder(enc), m_receiveStatus(RGY_ERR_NONE), m_drainSent(false), m_pendingFrames() {}
    virtual void setStopWatch() override {
        m_stopwatch = std::make_unique<PipelineTaskStopWatch>(
            std::vector<tstring>{ _T("eventReady"), _T("SubmitInput"), _T("Drain") },
            std::vector<tstring>{ _T("Receive") }
        );
    }
    virtual std::optional<std::pair<RGYFrameInfo, int>> requiredSurfIn() override {
        if (!m_encoder) return std::nullopt;
        const auto csp = m_encoder->bitdepth() > 8 ? RGY_CSP_P010 : RGY_CSP_NV12;
        return std::make_pair(RGYFrameInfo(m_encoder->width(), m_encoder->height(), csp, m_encoder->bitdepth(), RGY_PICSTRUCT_FRAME, RGY_MEM_TYPE_CPU), 0);
    }
    virtual std::optional<std::pair<RGYFrameInfo, int>> requiredSurfOut() override { return std::nullopt; }
    virtual RGY_ERR sendFrame(std::unique_ptr<PipelineTaskOutput>& frame) override {
        if (m_stopwatch) m_stopwatch->set(0);
        const bool drain = frame == nullptr;
        if (frame && frame->type() != PipelineTaskOutputType::SURFACE) return RGY_ERR_UNSUPPORTED;
        if (frame) {
            auto *surface = dynamic_cast<PipelineTaskOutputSurf *>(frame.get());
            if (!surface || !surface->surf().sys()) return RGY_ERR_UNSUPPORTED;
            m_pendingFrames.push_back(std::move(frame));
        }
        auto submitAndCollect = [&](RGYFrame *submitFrame) {
            for (;;) {
                if (m_stopwatch) m_stopwatch->set(0);
                auto err = m_encoder->submit(submitFrame);
                if (m_stopwatch) m_stopwatch->add(0, 1);
                if (err != RGY_ERR_MORE_DATA) return err;
                bool received = false;
                for (;;) {
                    std::shared_ptr<RGYBitstream> bs;
                    err = m_encoder->receive(bs);
                    if (err == RGY_ERR_MORE_DATA) break;
                    if (err == RGY_ERR_MORE_BITSTREAM) return RGY_ERR_DEVICE_FAILED;
                    if (err != RGY_ERR_NONE) return err;
                    received = true;
                    m_outQeueue.push_back(std::make_unique<PipelineTaskOutputBitstream>(std::move(bs)));
                }
                if (!received) return RGY_ERR_DEVICE_FAILED;
            }
        };
        while (!m_pendingFrames.empty()) {
            bool ready = false;
            auto err = m_pendingFrames.front()->isDependReady(ready);
            if (err != RGY_ERR_NONE) return err;
            if (!ready) {
                if (!drain) break;
                std::this_thread::yield();
                continue;
            }
            auto pending = std::move(m_pendingFrames.front());
            m_pendingFrames.pop_front();
            pending->depend_clear();
            auto *surface = dynamic_cast<PipelineTaskOutputSurf *>(pending.get());
            if (!surface || !surface->surf().sys()) return RGY_ERR_UNSUPPORTED;
            auto *input = surface->surf().frame();
            err = registerEncodeFrame(input, input->timestamp(), input->duration(), input->inputFrameId());
            if (err != RGY_ERR_NONE) return err;
            if (m_stopwatch) m_stopwatch->add(0, 0);
            err = submitAndCollect(input);
            if (err != RGY_ERR_NONE) return err;
        }
        if (drain && m_pendingFrames.empty() && !m_drainSent) {
            if (m_stopwatch) m_stopwatch->add(0, 0);
            if (m_stopwatch) m_stopwatch->set(0);
            auto err = submitAndCollect(nullptr);
            if (err != RGY_ERR_NONE) return err;
            m_drainSent = true;
            if (m_stopwatch) m_stopwatch->add(0, 2);
        }
        if (m_stopwatch) m_stopwatch->add(0, 0);
        if (m_stopwatch) m_stopwatch->set(1);
        for (;;) {
            std::shared_ptr<RGYBitstream> bs;
            auto err = m_encoder->receive(bs);
            if (err == RGY_ERR_MORE_DATA) break;
            if (err == RGY_ERR_MORE_BITSTREAM) {
                m_receiveStatus = RGY_ERR_MORE_DATA;
                break;
            }
            if (err != RGY_ERR_NONE) return err;
            m_outQeueue.push_back(std::make_unique<PipelineTaskOutputBitstream>(std::move(bs)));
        }
        if (m_stopwatch) m_stopwatch->add(1, 0);
        return (m_drainSent && m_receiveStatus == RGY_ERR_MORE_DATA) ? RGY_ERR_MORE_DATA : RGY_ERR_NONE;
    }
};
#endif

class PipelineTaskAMFPreProcess : public PipelineTask {
protected:
    std::shared_ptr<RGYOpenCLContext> m_cl;
    std::unique_ptr<AMFFilter>& m_vppFilter;
    int m_vppOutFrames;
    std::unordered_map<int64_t, std::vector<std::shared_ptr<RGYFrameData>>> m_metadatalist;
    std::deque<std::unique_ptr<PipelineTaskOutput>> m_prevInputFrame; //前回投入されたフレーム、完了通知を待ってから解放するため、参照を保持する
    RGYFilterSsim *m_videoMetric;

    struct AMFFRCTmp {
        bool isFRC;
        int64_t output;
        int64_t prevPts;
        int64_t prevDuration;

        AMFFRCTmp() : isFRC(false), output(0), prevPts(0), prevDuration(0) {};

        void addFrame(int64_t& pts, int64_t& duration) {
            if (!isFRC) {
                return;
            }
            if ((output++) % 2 == 0) {
                // オリジナルのフレーム
                prevPts = pts;
                prevDuration = duration;
                duration = duration / 2;
                return;
            }
            if (prevDuration == 0) prevDuration = pts - prevPts;
            auto interpPts = std::min(prevPts + prevDuration / 2, pts - 1);
            auto interpDuration = pts - interpPts;
            pts = interpPts;
            duration = interpDuration;
        }
    } frc;

public:
    PipelineTaskAMFPreProcess(amf::AMFContextPtr context, std::unique_ptr<AMFFilter>& vppfilter, std::shared_ptr<RGYOpenCLContext> cl, int outMaxQueueSize, std::shared_ptr<RGYLog> log) :
        PipelineTask(PipelineTaskType::AMFVPP, context, outMaxQueueSize, log), m_cl(cl), m_vppFilter(vppfilter), m_vppOutFrames(), m_metadatalist(), m_prevInputFrame() {
        frc.isFRC = m_vppFilter->name() == AMFFilterFRC::FRC_FILTER_NAME;
    };
    virtual ~PipelineTaskAMFPreProcess() {
        m_prevInputFrame.clear();
        m_cl.reset();
    };
    virtual void setStopWatch() override {
        m_stopwatch = std::make_unique<PipelineTaskStopWatch>(
            std::vector<tstring>{ _T("depend_clear"), _T("Convert"), _T("QueryOutput"), _T("SubmitInput"), _T("Drain") },
            std::vector<tstring>{_T("")}
        );
    }
    virtual std::optional<std::pair<RGYFrameInfo, int>> requiredSurfIn() override {
        return std::make_pair(m_vppFilter->GetFilterParam()->frameIn, 0);
    };
    virtual std::optional<std::pair<RGYFrameInfo, int>> requiredSurfOut() override {
        return std::make_pair(m_vppFilter->GetFilterParam()->frameOut, 0);
    };
    virtual RGY_ERR sendFrame(std::unique_ptr<PipelineTaskOutput>& frame) override {
        if (m_stopwatch) m_stopwatch->set(0);
        while (!m_prevInputFrame.empty()) {
            bool ready = false;
            auto readyErr = m_prevInputFrame.front()->isDependReady(ready);
            if (readyErr != RGY_ERR_NONE) return readyErr;
            if (!ready) break;
            // OpenCLがSYS入力を読み終えたフレームだけ参照を解放する
            auto prevframe = std::move(m_prevInputFrame.front());
            m_prevInputFrame.pop_front();
            prevframe->depend_clear();
        }

        if (frame && frame->type() != PipelineTaskOutputType::SURFACE) {
            PrintMes(RGY_LOG_ERROR, _T("Invalid frame type.\n"));
            return RGY_ERR_UNSUPPORTED;
        }

        if (m_stopwatch) m_stopwatch->add(0, 0);
        amf::AMFSurfacePtr pSurface = nullptr;
        RGYFrameAMF *surfVppIn = (frame) ? dynamic_cast<PipelineTaskOutputSurf *>(frame.get())->surf().amf() : nullptr;
        const bool drain = surfVppIn == nullptr;
        if (surfVppIn) {
            if (surfVppIn->dataList().size() > 0) {
                m_metadatalist[surfVppIn->timestamp()] = surfVppIn->dataList();
            }
            int64_t pts = surfVppIn->timestamp();
            int64_t duration = surfVppIn->duration();
            const auto inputFrameId = surfVppIn->inputFrameId();
            auto frameDataList = surfVppIn->dataList();
            if (inputFrameId < 0) {
                PrintMes(RGY_LOG_ERROR, _T("Invalid inputFrameId: %d.\n"), inputFrameId);
                return RGY_ERR_UNKNOWN;
            }
            pSurface = surfVppIn->detachSurface();
            //現状VCEはインタレをサポートしないので、強制的にプログレとして処理する
            pSurface->SetFrameType(amf::AMF_FRAME_PROGRESSIVE);
            pSurface->SetProperty(RGY_PROP_TIMESTAMP, pts);
            pSurface->SetProperty(RGY_PROP_DURATION, duration);
            pSurface->SetProperty(RGY_PROP_INPUT_FRAMEID, inputFrameId);
            m_vppFilter->setFrameParam(pSurface);

            // HOSTのままAMF VPPへ渡すとQueryOutputが返らなくなるため、利用中のGPU backendへ変換する。
            // --disable-opencl時にOPENCLへ変換するとConvert自体が停止する場合があるので、
            // WindowsではDX11、LinuxではVulkanを使用する。
            if (pSurface->GetMemoryType() == amf::AMF_MEMORY_HOST) {
                const auto targetMemoryType = (m_cl)
                    ? amf::AMF_MEMORY_OPENCL
#if ENABLE_D3D11
                    : amf::AMF_MEMORY_DX11;
#else
                    : amf::AMF_MEMORY_VULKAN;
#endif
                const auto ar = pSurface->Convert(targetMemoryType);
                if (ar != AMF_OK) {
                    PrintMes(RGY_LOG_ERROR, _T("Failed to convert AMF VPP input surface: %s.\n"), AMFRetString(ar));
                    return err_to_rgy(ar);
                }
            }

            m_inFrames++;

            surfVppIn->clearDataList();
        }
        if (m_stopwatch) m_stopwatch->add(0, 1);

        auto add_surf_to_out_queue = [&](amf::AMFSurfacePtr surfVppOut) {
            int64_t pts = 0, duration = 0, inputFrameId = 0;
            surfVppOut->GetProperty(RGY_PROP_TIMESTAMP, &pts);
            surfVppOut->GetProperty(RGY_PROP_DURATION, &duration);
            surfVppOut->GetProperty(RGY_PROP_INPUT_FRAMEID, &inputFrameId);

            frc.addFrame(pts, duration);

            auto surfDecOut = std::make_unique<RGYFrameAMF>(surfVppOut);
            surfDecOut->clearDataList();
            surfDecOut->setTimestamp(pts);
            surfDecOut->setDuration(duration);
            surfDecOut->setInputFrameId((int)inputFrameId);
            if (auto it = m_metadatalist.find(pts); it != m_metadatalist.end()) {
                surfDecOut->setDataList(m_metadatalist[pts]);
            }
            m_outQeueue.push_back(std::make_unique<PipelineTaskOutputSurf>(m_workSurfs.addSurface(surfDecOut)));
        };

        auto enc_sts = RGY_ERR_NONE;
        auto ar = (drain) ? AMF_INPUT_FULL : AMF_OK;
        for (;;) {
            if (m_stopwatch) m_stopwatch->set(0);
            do {
                //VPPからの取り出し
                amf::AMFDataPtr data;
                const auto ar_out = m_vppFilter->filter()->QueryOutput(&data);
                if (ar_out == AMF_EOF) {
                    enc_sts = RGY_ERR_MORE_DATA;
                    break;
                } else if (ar_out == AMF_REPEAT) { //これ重要...ここが欠けると最後の数フレームが欠落する
                    if (data != nullptr) {
                        add_surf_to_out_queue(amf::AMFSurfacePtr(data));
                    }
                    break;
                } else if (ar_out != AMF_OK) {
                    enc_sts = err_to_rgy(ar_out);
                    break;
                } else if (data != nullptr) {
                    add_surf_to_out_queue(amf::AMFSurfacePtr(data));
                }
            } while (enc_sts == RGY_ERR_NONE);
            if (enc_sts != RGY_ERR_NONE) {
                break;
            }
            if (m_stopwatch) m_stopwatch->add(0, 2);

            if (drain) {
                if (ar == AMF_INPUT_FULL) {
                    //VPPのflush
                    try {
                        ar = m_vppFilter->filter()->Drain();
                    } catch (...) {
                        PrintMes(RGY_LOG_ERROR, _T("Fatal error when submitting frame to encoder.\n"));
                        return RGY_ERR_DEVICE_FAILED;
                    }
                    if (ar == AMF_INPUT_FULL) {
                        std::this_thread::sleep_for(std::chrono::milliseconds(10));
                    } else {
                        enc_sts = err_to_rgy(ar);
                    }
                }
                if (m_stopwatch) m_stopwatch->add(0, 4);
            } else {
                //VPPへの投入
                try {
                    ar = m_vppFilter->filter()->SubmitInput(pSurface);
                } catch (...) {
                    PrintMes(RGY_LOG_ERROR, _T("Fatal error when submitting frame to encoder.\n"));
                    return RGY_ERR_DEVICE_FAILED;
                }
                if (ar == AMF_NEED_MORE_INPUT) {
                    break;
                } else if (ar == AMF_INPUT_FULL) {
                    std::this_thread::sleep_for(std::chrono::milliseconds(1));
                } else if (ar == AMF_REPEAT) {
                    pSurface = nullptr;
                } else {
                    enc_sts = err_to_rgy(ar);
                    break;
                }
                if (m_stopwatch) m_stopwatch->add(0, 3);
            }
        };
        return enc_sts;
    }
};

class PipelineTaskOpenCL : public PipelineTask {
protected:
    std::shared_ptr<RGYOpenCLContext> m_cl;
    bool m_dx11interlop;
    std::vector<std::unique_ptr<RGYFilter>>& m_vpFilters;
    std::deque<std::unique_ptr<PipelineTaskOutput>> m_prevInputFrame; //前回投入されたフレーム、完了通知を待ってから解放するため、参照を保持する
    RGYFilterSsim *m_videoMetric;
    // --- 入力途中の解像度変更への追従 ---
    // 方針: 解像度変更を下流へ伝播させない。入力が変わったら先頭CspCropを新解像度で再initし、その直後に元の解像度へ戻す正規化resizeを挟む
    //       これによりエンコーダ・出力・タイムスタンプ・音声同期はいずれも影響を受けない
    //   [変更前] input(1440x1080) → CspCrop → ... → CspCrop → encode(1440x1080)
    //   [変更後] input( 720x480 ) → CspCrop' → Resize(→1440x1080) → ... → CspCrop → encode(1440x1080)
    RGYFrameInfo m_normalizeTargetFrame;                        // 戻すべき解像度(初期の先頭フィルタの出力)。コンストラクタで控える
    std::shared_ptr<RGYFilterParamResize> m_normalizeResizeParam; // 正規化resizeの生成元パラメータ。initPipeline()からsetNormalizeResizeParam()で渡される
    int m_normalizeResizeIdx;                                   // 正規化resizeのm_vpFilters内index (-1: 未挿入)。2回目以降はここをupdateする(毎回insertするとresizeが積み上がる)
    // 以下2つはフィルタゼロ構成(vce_core.cppでCL_CROPを常設した構成)専用。「構成そのものの判定」と「今バイパス中か」は別物なので分けてある
    bool m_bypassForResChange;                                  // 解像度変更対応のために常設されたCL_CROPブロックである(不変)。AMF HOST入力のConvert要否判定に使う
    bool m_bypassActive;                                        // 現在バイパス中(解像度変更を検出したらfalseになる)。素通し判定に使う
    // 新しい入力解像度に合わせてOpenCLフィルタチェーンを組み直す。呼び出し前にチェーンのdrainと保留イベントのクリアを済ませておくこと
    // 想定するチェーン形状は「先頭CspCrop → (任意のフィルタ) → 末尾CspCrop」。initFilters()のaddOpenCLCopyFilter()が必ず前後にCspCropを置くため成立する
    // 以下の事前条件チェックはその形状が崩れていないことの確認で、1つでも外れたら黙って壊すより明示エラーで止める
    RGY_ERR reconstructFilterChain(const RGYFrameInfo& newInputFrame) {
        if (m_vpFilters.empty()) {
            PrintMes(RGY_LOG_ERROR, _T("resolution change is not supported for an empty OpenCL filter configuration.\n"));
            return RGY_ERR_UNSUPPORTED;
        }
        for (const auto& filter : m_vpFilters) {
            if (filter == nullptr) {
                PrintMes(RGY_LOG_ERROR, _T("resolution change is not supported because the OpenCL filter configuration contains a null filter.\n"));
                return RGY_ERR_UNSUPPORTED;
            }
        }
        const auto firstFilterParam = m_vpFilters.front()->GetFilterParam();
        if (firstFilterParam == nullptr) {
            PrintMes(RGY_LOG_ERROR, _T("resolution change is not supported because the first OpenCL filter has no parameters.\n"));
            return RGY_ERR_UNSUPPORTED;
        }
        if (newInputFrame.csp != firstFilterParam->frameIn.csp) {
            PrintMes(RGY_LOG_ERROR, _T("resolution change with colorspace change is not supported: %s -> %s.\n"),
                RGY_CSP_NAMES[firstFilterParam->frameIn.csp], RGY_CSP_NAMES[newInputFrame.csp]);
            return RGY_ERR_UNSUPPORTED;
        }
        if (m_vpFilters.size() < 2
            || typeid(*m_vpFilters.front()) != typeid(RGYFilterCspCrop)
            || typeid(*m_vpFilters.back()) != typeid(RGYFilterCspCrop)
            || RGY_CSP_PLANES[firstFilterParam->frameOut.csp] < 3) {
            PrintMes(RGY_LOG_ERROR, _T("resolution change is not supported for this OpenCL filter configuration (filters: %d, first frameOut csp: %s).\n"),
                (int)m_vpFilters.size(), RGY_CSP_NAMES[firstFilterParam->frameOut.csp]);
            return RGY_ERR_UNSUPPORTED;
        }
        const auto oldCropParam = dynamic_cast<const RGYFilterParamCrop *>(firstFilterParam);
        if (oldCropParam == nullptr) {
            PrintMes(RGY_LOG_ERROR, _T("resolution change is not supported because the first OpenCL filter is not CspCrop.\n"));
            return RGY_ERR_UNSUPPORTED;
        }
        if (m_normalizeResizeParam == nullptr
            || m_normalizeTargetFrame.width <= 0
            || m_normalizeTargetFrame.height <= 0
            || m_normalizeTargetFrame.csp == RGY_CSP_NA) {
            PrintMes(RGY_LOG_ERROR, _T("resolution change is not supported because the OpenCL normalization resize parameters are not initialized.\n"));
            return RGY_ERR_INVALID_OPERATION;
        }

        // 先頭CspCropのframeInだけを新解像度で作り直す。frameOutは元のまま = 先頭の出力は「新解像度・変換後csp」になる
        // mem_typeは意図的にコピーしない。newInputFrameはConvert前の値(AMF HOST入力ならCPU)を持つが、実際にフィルタへ渡るのはConvert後のGPUメモリのため
        auto newCropParam = std::make_shared<RGYFilterParamCrop>(*oldCropParam);
        newCropParam->frameIn.width = newInputFrame.width;
        newCropParam->frameIn.height = newInputFrame.height;
        newCropParam->frameIn.picstruct = newInputFrame.picstruct;
        for (int i = 0; i < (int)_countof(newCropParam->frameIn.pitch); i++) {
            newCropParam->frameIn.pitch[i] = newInputFrame.pitch[i];
        }

        // VCEEncのOpenCLフィルタ初期化はAMF OpenCLコンテキストのロック下で行う。
        amf::AMFContext::AMFOpenCLLocker locker(m_context);
        auto sts = m_vpFilters.front()->init(newCropParam, m_log);
        if (sts != RGY_ERR_NONE) {
            PrintMes(RGY_LOG_ERROR, _T("Failed to reinitialize the first OpenCL CspCrop on resolution change (%dx%d): %s.\n"),
                newInputFrame.width, newInputFrame.height, get_err_mes(sts));
            return sts;
        }
        const auto cropParam = m_vpFilters.front()->GetFilterParam();
        if (cropParam == nullptr) {
            PrintMes(RGY_LOG_ERROR, _T("Failed to get the reinitialized first OpenCL CspCrop parameters.\n"));
            return RGY_ERR_INVALID_OPERATION;
        }
        PrintMes(RGY_LOG_DEBUG, _T("resolution change: first OpenCL CspCrop reinitialized (frameIn: %dx%d %s, frameOut: %dx%d %s).\n"),
            cropParam->frameIn.width, cropParam->frameIn.height, RGY_CSP_NAMES[cropParam->frameIn.csp],
            cropParam->frameOut.width, cropParam->frameOut.height, RGY_CSP_NAMES[cropParam->frameOut.csp]);

        // 正規化resize: 再init後の先頭CspCropの出力(新解像度)を受け取り、初期解像度へ戻す。これ以降のフィルタは解像度が変わったことに気づかない
        // 解像度が初期値へ戻った場合はここが等倍resizeになる(無駄ではあるが、チェーンから外すと以降の変更でindexがずれるため残している)
        auto resizeParam = std::make_shared<RGYFilterParamResize>(*m_normalizeResizeParam);
        resizeParam->frameIn = cropParam->frameOut;
        resizeParam->frameOut = m_normalizeTargetFrame;
        resizeParam->frameOut.csp = resizeParam->frameIn.csp;
        resizeParam->frameOut.bitdepth = RGY_CSP_BIT_DEPTH[resizeParam->frameOut.csp];
        resizeParam->frameOut.picstruct = resizeParam->frameIn.picstruct;
        resizeParam->baseFps = m_normalizeResizeParam->baseFps;
        const bool insertResize = m_normalizeResizeIdx < 0;   // 初回のみinsert、2回目以降は同じindexをinit()でupdateする
        if (insertResize) {
            auto resizeFilter = std::make_unique<RGYFilterResize>(m_cl);
            sts = resizeFilter->init(resizeParam, m_log);
            if (sts != RGY_ERR_NONE) {
                PrintMes(RGY_LOG_ERROR, _T("Failed to initialize the OpenCL normalization resize on resolution change: %s.\n"), get_err_mes(sts));
                return sts;
            }
            m_vpFilters.insert(m_vpFilters.begin() + 1, std::move(resizeFilter));
            m_normalizeResizeIdx = 1;
        } else {
            if (m_normalizeResizeIdx >= (int)m_vpFilters.size()
                || m_vpFilters[m_normalizeResizeIdx] == nullptr
                || typeid(*m_vpFilters[m_normalizeResizeIdx]) != typeid(RGYFilterResize)) {
                PrintMes(RGY_LOG_ERROR, _T("Invalid OpenCL normalization resize filter index: %d.\n"), m_normalizeResizeIdx);
                return RGY_ERR_INVALID_OPERATION;
            }
            sts = m_vpFilters[m_normalizeResizeIdx]->init(resizeParam, m_log);
            if (sts != RGY_ERR_NONE) {
                PrintMes(RGY_LOG_ERROR, _T("Failed to reinitialize the OpenCL normalization resize on resolution change: %s.\n"), get_err_mes(sts));
                return sts;
            }
        }
        PrintMes(RGY_LOG_DEBUG, _T("resolution change: OpenCL normalization resize %s (frameIn: %dx%d %s, frameOut: %dx%d %s).\n"),
            insertResize ? _T("inserted") : _T("updated"),
            resizeParam->frameIn.width, resizeParam->frameIn.height, RGY_CSP_NAMES[resizeParam->frameIn.csp],
            resizeParam->frameOut.width, resizeParam->frameOut.height, RGY_CSP_NAMES[resizeParam->frameOut.csp]);

        // 時間方向に前フレームを参照するフィルタ(afs/nnedi/degrain/kfm等)は、解像度の違うフレームを跨いで参照すると破綻するのでリセットする
        // 先頭CspCropと正規化resizeは今作り直したばかりなので除外する
        int temporalStateResetCount = 0;
        for (int i = 0; i < (int)m_vpFilters.size(); i++) {
            if (i != 0 && i != m_normalizeResizeIdx) {
                m_vpFilters[i]->resetTemporalState();
                temporalStateResetCount++;
            }
        }
        PrintMes(RGY_LOG_DEBUG, _T("resolution change: reset temporal state for %d OpenCL filters.\n"), temporalStateResetCount);
        PrintMes(RGY_LOG_DEBUG, _T("resolution change: OpenCL filter chain reconstruction completed.\n"));
        return RGY_ERR_NONE;
    }
public:
    PipelineTaskOpenCL(amf::AMFContextPtr context, std::vector<std::unique_ptr<RGYFilter>>& vppfilters, RGYFilterSsim *videoMetric, std::shared_ptr<RGYOpenCLContext> cl, int outMaxQueueSize, bool dx11interlop, std::shared_ptr<RGYLog> log) :
        PipelineTask(PipelineTaskType::OPENCL, context, outMaxQueueSize, log), m_cl(cl), m_dx11interlop(dx11interlop), m_vpFilters(vppfilters), m_prevInputFrame(), m_videoMetric(videoMetric), m_normalizeTargetFrame(), m_normalizeResizeParam(), m_normalizeResizeIdx(-1), m_bypassForResChange(false), m_bypassActive(false) {
        // 解像度変更時に「戻すべき解像度」= 初期状態の先頭フィルタの出力。チェーンを組み直す前に控えておく必要がある
        if (!m_vpFilters.empty() && m_vpFilters.front()->GetFilterParam() != nullptr) {
            m_normalizeTargetFrame = m_vpFilters.front()->GetFilterParam()->frameOut;
        }

    };
    virtual ~PipelineTaskOpenCL() {
        m_prevInputFrame.clear();
        m_cl.reset();
    };
    virtual void setStopWatch() override {
        m_stopwatch = std::make_unique<PipelineTaskStopWatch>(
            std::vector<tstring>{ _T("depend_clear"), _T("Convert"), _T("filter"), _T("getOutFrame"), _T("setOutFrame") },
            std::vector<tstring>{_T("")}
        );
    }

    void setVideoQualityMetricFilter(RGYFilterSsim *videoMetric) {
        m_videoMetric = videoMetric;
    }
    // フィルタゼロ構成で常設したCL_CROPブロックであることを伝える。解像度が変わるまでフィルタを通さず素通しし、V4以前と同じ性能・同じ出力を保つ
    // このブロックはOpenCLフレームを確保しない(allocatePiplelineFrames()参照)ため、入力はPipelineTaskInputが作るAMF HOSTサーフェスのまま流れてくる
    void setBypassUntilResolutionChange() {
        m_bypassForResChange = true;
        m_bypassActive = true;
    }
    void setNormalizeResizeParam(const std::shared_ptr<RGYFilterParamResize>& resizeParam) {
        if (resizeParam == nullptr) {
            m_normalizeResizeParam.reset();
            return;
        }
        m_normalizeResizeParam = std::make_shared<RGYFilterParamResize>(*resizeParam);
        // baseFpsはこのブロックの実際の値へ合わせる(initPipeline()が渡してくるのは全体のm_encFpsで、fpsを変えるフィルタの後ろだと食い違うため)
        if (!m_vpFilters.empty() && m_vpFilters.front()->GetFilterParam() != nullptr) {
            m_normalizeResizeParam->baseFps = m_vpFilters.front()->GetFilterParam()->baseFps;
        }
    }

    virtual std::optional<std::pair<RGYFrameInfo, int>> requiredSurfIn() override { return std::nullopt; };
    virtual std::optional<std::pair<RGYFrameInfo, int>> requiredSurfOut() override {
        return std::make_pair(m_vpFilters.back()->GetFilterParam()->frameOut, m_outMaxQueueSize);
    };
    virtual int additionalOutputSurfaces() const override {
        int frames = 0;
        for (const auto& filter : m_vpFilters) {
            frames += filter->requiredOutputFrames();
        }
        return frames;
    }
    virtual RGY_ERR sendFrame(std::unique_ptr<PipelineTaskOutput>& frame) override {
        if (m_stopwatch) m_stopwatch->set(0);
        while (!m_prevInputFrame.empty()) {
            bool ready = false;
            auto readyErr = m_prevInputFrame.front()->isDependReady(ready);
            if (readyErr != RGY_ERR_NONE) return readyErr;
            if (!ready) break;
            auto prevframe = std::move(m_prevInputFrame.front());
            m_prevInputFrame.pop_front();
            prevframe->depend_clear();
        }
        if (m_prevInputFrame.size() >= 2) {
            // 入力サーフェス枯渇を防ぐため、未完了フレームが上限に達した場合のみ先頭を同期解放する。
            auto prevframe = std::move(m_prevInputFrame.front());
            m_prevInputFrame.pop_front();
            prevframe->depend_clear();
        }
        if (m_stopwatch) m_stopwatch->add(0, 0);

        // バイパス中はフィルタに何も溜まっていないので、drain要求(frame==nullptr)は即座に完了扱いにする
        // ここを通さず通常のdrain経路へ流すとフィルタが呼ばれてしまう
        if (!frame && m_bypassActive) {
            return RGY_ERR_MORE_DATA;
        }

        // --- 入力解像度の変化を検出してフィルタチェーンを組み直す ---
        // 検出位置がここなのは、入力フレームをm_prevInputFrameへ積む前でなければならないため(積んだ後だとdrain中に新フレームが巻き込まれる)
        if (frame && !m_vpFilters.empty()) {
            auto taskSurf = dynamic_cast<PipelineTaskOutputSurf *>(frame.get());
            const auto filterParam = m_vpFilters.front()->GetFilterParam();
            if (taskSurf != nullptr && filterParam != nullptr) {
                const auto inputFrame = taskSurf->surf().frame();
                if (inputFrame->width() != filterParam->frameIn.width || inputFrame->height() != filterParam->frameIn.height) {
                    const auto newInputFrame = inputFrame->frameInfo();
                    const int oldInputWidth = filterParam->frameIn.width;
                    const int oldInputHeight = filterParam->frameIn.height;
                    PrintMes(RGY_LOG_DEBUG, _T("input resolution change detected in OpenCL filter input: %dx%d -> %dx%d, mem_type: %d, flushing filter chain.\n"),
                        oldInputWidth, oldInputHeight, newInputFrame.width, newInputFrame.height, (int)newInputFrame.mem_type);

                    // 旧解像度のフレームをチェーンから吐き出しきる。ここで残すと再init後のフィルタが旧解像度のフレームを処理してしまう
                    // 出力はm_outQeueueに積まれたままにして順序を保つ(このフレームより前の絵が後に出ることはない)
                    // VCEEncにはacquire/releaseワーカーが無いため単純な反復で足りるが、前進判定も併用して想定外の空回りを検出できるようにしておく
                    const size_t queueSizeBefore = m_outQeueue.size();
                    size_t queueSizeLast = queueSizeBefore;
                    int drainLoop = 0;
                    int drainStall = 0;
                    for (;;) {
                        std::unique_ptr<PipelineTaskOutput> nullFrame;
                        auto sts = sendFrame(nullFrame);
                        drainLoop++;
                        if (sts == RGY_ERR_MORE_DATA) {
                            break;
                        }
                        if (sts != RGY_ERR_NONE) {
                            PrintMes(RGY_LOG_ERROR, _T("Failed to drain the OpenCL filter chain on resolution change %dx%d -> %dx%d: %s.\n"),
                                oldInputWidth, oldInputHeight, newInputFrame.width, newInputFrame.height, get_err_mes(sts));
                            return sts;
                        }
                        if (m_outQeueue.size() != queueSizeLast) {
                            queueSizeLast = m_outQeueue.size();
                            drainStall = 0;
                        } else if (++drainStall > 4096) {
                            PrintMes(RGY_LOG_ERROR, _T("Failed to drain the OpenCL filter chain on resolution change: no progress after %d iterations.\n"), drainLoop);
                            return RGY_ERR_UNKNOWN;
                        }
                    }
                    PrintMes(RGY_LOG_DEBUG, _T("resolution change: OpenCL filter chain drained (loops: %d, frames queued: %d).\n"),
                        drainLoop, (int)(m_outQeueue.size() - queueSizeBefore));

                    // フィルタが内部に持つバッファを作り直す前に、それらを参照している未完了のOpenCLイベントを全て完了させる
                    for (auto& output : m_outQeueue) {
                        output->depend_clear();
                    }
                    while (!m_prevInputFrame.empty()) {
                        auto prevframe = std::move(m_prevInputFrame.front());
                        m_prevInputFrame.pop_front();
                        prevframe->depend_clear();
                    }

                    auto sts = reconstructFilterChain(newInputFrame);
                    if (sts != RGY_ERR_NONE) {
                        return sts;
                    }
                    m_bypassActive = false;   // 以降はフィルタを通す。バイパス構成でもここから先は通常構成と同じ経路になる
                    PrintMes(RGY_LOG_DEBUG, _T("resolution change: OpenCL filter processing resumed (bypass disabled).\n"));
                } else if (m_bypassActive) {
                    // 解像度が変わっていない間はフィルタを通さず素通しする。入力サーフェス(AMF HOST)がそのまま下流のエンコーダへ渡り、V4以前と同一の出力になる
                    // 参照を保持する必要が無い(OpenCL処理をしていない)ので m_prevInputFrame へは積まない
                    m_outQeueue.push_back(std::move(frame));
                    return RGY_ERR_NONE;
                }
            }
        }

        deque<std::pair<RGYFrameInfo, uint32_t>> filterframes;
        bool drain = !frame;
        if (!frame) {
            filterframes.push_back(std::make_pair(RGYFrameInfo(), 0u));
        } else {
            auto taskSurf = dynamic_cast<PipelineTaskOutputSurf *>(frame.get());
            if (taskSurf == nullptr) {
                PrintMes(RGY_LOG_ERROR, _T("Invalid task surface.\n"));
                return RGY_ERR_NULL_PTR;
            }
            if (auto surfVppInAMF = taskSurf->surf().amf(); surfVppInAMF != nullptr) {
                // 通常はデコーダ出力(GPUメモリ)が来るのでmem_type != CPUの判定で足りるが、バイパス構成ではPipelineTaskInputが
                // AMF_MEMORY_HOSTのサーフェスを渡してくる(RGYFrameAMF::getInfo()はHOSTならmem_type=CPUを返す)。
                // HOSTのままだと先頭CspCropのcsp変換がmemcpyKind != D2Dで拒否されるため、この構成に限りCPUメモリでもConvertする
                // (PipelineTaskAMFPreProcessにも同じ理由のConvertがある)。バイパス解除後も入力はHOSTのままなのでm_bypassActiveではなく構成フラグで判定すること
                if ((taskSurf->surf().frame()->mem_type() != RGY_MEM_TYPE_CPU || m_bypassForResChange)
                    && surfVppInAMF->amf()->GetMemoryType() != amf::AMF_MEMORY_OPENCL) {
                    amf::AMFContext::AMFOpenCLLocker locker(m_context);
#if 0
                    auto ar = inAmf->Interop(amf::AMF_MEMORY_OPENCL);
#else
#if 0
                    //dummyのCPUへのメモリコピーを行う
                    //こうしないとデコーダからの出力をOpenCLに渡したときに、フレームが壊れる(フレーム順序が入れ替わってガクガクする)
                    amf::AMFDataPtr data;
                    surfVppInAMF->Duplicate(amf::AMF_MEMORY_HOST, &data);
#endif
                    auto ar = surfVppInAMF->amf()->Convert(amf::AMF_MEMORY_OPENCL);
#endif
                    if (ar != AMF_OK) {
                        PrintMes(RGY_LOG_ERROR, _T("Failed to convert plane: %s.\n"), get_err_mes(err_to_rgy(ar)));
                        return err_to_rgy(ar);
                    }
                }
                filterframes.push_back(std::make_pair(surfVppInAMF->getInfoCopy(), 0u));
            } else if (auto surfVppInCL = taskSurf->surf().cl(); surfVppInCL != nullptr) {
                filterframes.push_back(std::make_pair(surfVppInCL->frameInfo(), 0u));
            } else if (auto surfVppInSys = taskSurf->surf().sys(); surfVppInSys != nullptr) {
                filterframes.push_back(std::make_pair(surfVppInSys->frameInfo(), 0u));
            } else {
                PrintMes(RGY_LOG_ERROR, _T("Invalid task surface (not system, opencl or amf).\n"));
                return RGY_ERR_NULL_PTR;
            }
            //ここでinput frameの参照を m_prevInputFrame で保持するようにして、OpenCLによるフレームの処理が完了しているかを確認できるようにする
            //これを行わないとこのフレームが再度使われてしまうことになる
            m_prevInputFrame.push_back(std::move(frame));
        }
        if (m_stopwatch) m_stopwatch->add(0, 1);
#define FRAME_COPY_ONLY 0
#if !FRAME_COPY_ONLY
        std::vector<std::unique_ptr<PipelineTaskOutputSurf>> outputSurfs;
        auto queueOutputSurfs = [this, &outputSurfs]() {
            m_outQeueue.insert(m_outQeueue.end(),
                std::make_move_iterator(outputSurfs.begin()),
                std::make_move_iterator(outputSurfs.end())
            );
            outputSurfs.clear();
        };
        while (filterframes.size() > 0 || drain) {
            if (filterframes.empty() && drain) {
                filterframes.push_back(std::make_pair(RGYFrameInfo(), 0u));
            }
            if (m_stopwatch) m_stopwatch->set(0);
            //フィルタリングするならここ
            bool filterFrameConsumed = false;
            for (uint32_t ifilter = filterframes.front().second; ifilter < m_vpFilters.size() - 1; ifilter++) {
                // コピーを作ってそれをfilter関数に渡す
                // vpp-rffなどoverwirteするフィルタのときに、filterframes.pop_front -> push がうまく動作しない
                RGYFrameInfo input = filterframes.front().first;
                const bool drainFrame = input.ptr[0] == nullptr;

                int nOutFrames = 0;
                RGYFrameInfo *outInfo[16] = { 0 };
                RGYOpenCLEvent inputReleaseEvent;
                const bool trackInputRelease = ifilter == 0 && !drainFrame;
                if (trackInputRelease && !m_prevInputFrame.empty()) {
                    if (auto *surface = dynamic_cast<PipelineTaskOutputSurf *>(m_prevInputFrame.back().get()); surface != nullptr) {
                        const auto& readyEv = surface->surf().readyEvent();
                        if (readyEv && (*readyEv)() != nullptr) {
                            // 別キューでの非同期HtoD完了をGPU側バリアで待機してから先頭フィルタを実行する。
                            const auto waitErr = m_cl->queue().enqueueWait(*readyEv);
                            if (waitErr != RGY_ERR_NONE) return waitErr;
                            surface->surf().clearReadyEvent();
                        }
                    }
                }
                auto sts_filter = m_vpFilters[ifilter]->filter(&input, (RGYFrameInfo **)&outInfo, &nOutFrames,
                    m_cl->queue(), trackInputRelease ? &inputReleaseEvent : nullptr);
                if (sts_filter != RGY_ERR_NONE) {
                    PrintMes(RGY_LOG_ERROR, _T("Error while running filter \"%s\".\n"), m_vpFilters[ifilter]->name().c_str());
                    return sts_filter;
                }
                if (trackInputRelease) {
                    if (m_prevInputFrame.empty()) {
                        PrintMes(RGY_LOG_ERROR, _T("Failed to retain input frame for OpenCL processing.\n"));
                        return RGY_ERR_UNDEFINED_BEHAVIOR;
                    }
                    auto *surface = dynamic_cast<PipelineTaskOutputSurf *>(m_prevInputFrame.back().get());
                    if (surface == nullptr) {
                        PrintMes(RGY_LOG_ERROR, _T("Failed to retain input frame for OpenCL processing.\n"));
                        return RGY_ERR_UNDEFINED_BEHAVIOR;
                    }
                    surface->addClEvent(inputReleaseEvent);
                }
                if (nOutFrames == 0) {
                    if (trackInputRelease && workSurfaceType() == PipelineTaskSurfaceType::SYS) {
                        // 完了イベントをポーリングするため、出力がない場合もキューを投入しておく。
                        auto flushErr = m_cl->queue().flush();
                        if (flushErr != RGY_ERR_NONE) return flushErr;
                    }
                    if (drainFrame) {
                        filterframes.front().second++;
                        continue;
                    }
                    if (drain || filterframes.size() > 1 || !outputSurfs.empty()) {
                        filterframes.pop_front();
                        filterFrameConsumed = true;
                        break;
                    }
                    return RGY_ERR_NONE;
                }

                const auto nextFilter = ifilter + 1;
                filterframes.pop_front();
                if (drainFrame) {
                    filterframes.push_back(std::make_pair(RGYFrameInfo(), ifilter));
                }
                //最初に出てきたフレームは先頭に追加する
                for (int jframe = nOutFrames - 1; jframe >= 0; jframe--) {
                    filterframes.push_front(std::make_pair(*outInfo[jframe], nextFilter));
                }
            }
            if (filterFrameConsumed) {
                continue;
            }
            if (filterframes.front().first.ptr[0] == nullptr) {
                if (!outputSurfs.empty()) {
                    queueOutputSurfs();
                    if (m_stopwatch) m_stopwatch->add(0, 2);
                    return RGY_ERR_NONE;
                }
                return RGY_ERR_MORE_DATA; //最後までdrain = trueなら、drain完了
            }
            if (m_stopwatch) m_stopwatch->add(0, 2);
            PipelineTaskSurface surfVppOut;
            RGYFrameInfo surfVppOutInfo;
            if (workSurfaceType() == PipelineTaskSurfaceType::CL) {
                surfVppOut = getWorkSurf();
                if (surfVppOut == nullptr) {
                    PrintMes(RGY_LOG_ERROR, _T("failed to get work surface for input.\n"));
                    return RGY_ERR_NOT_ENOUGH_BUFFER;
                }
                surfVppOutInfo = surfVppOut.cl()->frameInfo();
            } else if (workSurfaceType() == PipelineTaskSurfaceType::SYS) {
                surfVppOut = getWorkSurf();
                if (surfVppOut == nullptr || surfVppOut.sys() == nullptr) {
                    PrintMes(RGY_LOG_ERROR, _T("failed to get system work surface for VA-API output.\n"));
                    return RGY_ERR_NOT_ENOUGH_BUFFER;
                }
                surfVppOutInfo = surfVppOut.sys()->frameInfo();
            } else {
                //エンコードバッファにコピー
                amf::AMFContext::AMFOpenCLLocker locker(m_context);
                auto &lastFilter = m_vpFilters[m_vpFilters.size() - 1];
                const auto lastFilterOut = lastFilter->GetFilterParam()->frameOut;
                amf::AMFSurfacePtr pSurface;
                if (m_dx11interlop) {
                    auto ar = m_context->AllocSurface(amf::AMF_MEMORY_DX11, csp_rgy_to_enc(lastFilterOut.csp),
                        lastFilterOut.width, lastFilterOut.height, &pSurface);
                    if (ar != AMF_OK) {
                        PrintMes(RGY_LOG_ERROR, _T("Failed to allocate surface: %s.\n"), get_err_mes(err_to_rgy(ar)));
                        return err_to_rgy(ar);
                    }
                    ar = pSurface->Convert(amf::AMF_MEMORY_OPENCL);
                    if (ar != AMF_OK) {
                        PrintMes(RGY_LOG_ERROR, _T("Failed to convert plane: %s.\n"), get_err_mes(err_to_rgy(ar)));
                        return err_to_rgy(ar);
                    }
                } else {
                    auto memoryType = amf::AMF_MEMORY_OPENCL;
#if defined(__linux__)
                    // 末尾のDtoHはHOSTのplaneへ直接書き込み、完了は既存のAMF境界で待つ。
                    if (lastFilterOut.mem_type == RGY_MEM_TYPE_CPU) {
                        memoryType = amf::AMF_MEMORY_HOST;
                    }
#endif
                    auto ar = m_context->AllocSurface(memoryType, csp_rgy_to_enc(lastFilterOut.csp),
                        lastFilterOut.width, lastFilterOut.height, &pSurface);
                    if (ar != AMF_OK) {
                        PrintMes(RGY_LOG_ERROR, _T("Failed to allocate surface: %s.\n"), get_err_mes(err_to_rgy(ar)));
                        return err_to_rgy(ar);
                    }
                }
                auto surfVppOutAMF = std::make_unique<RGYFrameAMF>(pSurface);
                surfVppOutInfo = surfVppOutAMF->getInfoCopy();
                surfVppOut = m_workSurfs.addSurface(surfVppOutAMF);
            }
            if (m_stopwatch) m_stopwatch->add(0, 3);
            //エンコードバッファにコピー
            auto &lastFilter = m_vpFilters[m_vpFilters.size() - 1];
            //最後のフィルタはRGYFilterCspCropでなければならない
            if (typeid(*lastFilter.get()) != typeid(RGYFilterCspCrop)) {
                PrintMes(RGY_LOG_ERROR, _T("Last filter setting invalid.\n"));
                return RGY_ERR_INVALID_PARAM;
            }
            //エンコードバッファのポインタを渡す
            int nOutFrames = 0;
            RGYFrameInfo *outInfo[1];
            outInfo[0] = &surfVppOutInfo;
            RGYOpenCLEvent clevent; // 最終フィルタの処理完了を伝えるevent
            auto sts_filter = lastFilter->filter(&filterframes.front().first, (RGYFrameInfo **)&outInfo, &nOutFrames, m_cl->queue(), &clevent);
            if (sts_filter != RGY_ERR_NONE) {
                PrintMes(RGY_LOG_ERROR, _T("Error while running filter \"%s\".\n"), lastFilter->name().c_str());
                return sts_filter;
            }
            if (m_videoMetric) {
                //フレームを転送
                int dummy = 0;
                auto err = m_videoMetric->filter(&filterframes.front().first, nullptr, &dummy, m_cl->queue(), &clevent);
                if (err != RGY_ERR_NONE) {
                    PrintMes(RGY_LOG_ERROR, _T("Failed to send frame for video metric calcualtion: %s.\n"), get_err_mes(err));
                    return err;
                }
            }
            if (workSurfaceType() == PipelineTaskSurfaceType::SYS
                || surfVppOutInfo.mem_type == RGY_MEM_TYPE_CPU
                || surfVppOut.amf() != nullptr
            ) {
                // VAエンコーダおよびAMF非同期入力スレッドがイベントを待てるよう、最終変換を明示的に投入する。
                auto flushErr = m_cl->queue().flush();
                if (flushErr != RGY_ERR_NONE) return flushErr;
            }
            filterframes.pop_front();

            surfVppOut.frame()->setDuration(surfVppOutInfo.duration);
            surfVppOut.frame()->setTimestamp(surfVppOutInfo.timestamp);
            surfVppOut.frame()->setInputFrameId(surfVppOutInfo.inputFrameId);
            surfVppOut.frame()->setPicstruct(surfVppOutInfo.picstruct);
            surfVppOut.frame()->setFlags(surfVppOutInfo.flags);
            surfVppOut.frame()->setDataList(surfVppOutInfo.dataList);

            outputSurfs.push_back(std::make_unique<PipelineTaskOutputSurf>(surfVppOut, frame, clevent));
            if (m_stopwatch) m_stopwatch->add(0, 4);
            if (drain) {
                const auto drainOutputLimit = std::max<size_t>(1, std::min<size_t>(
                    4,
                    std::max<size_t>(1, m_workSurfs.bufCount() / 2)));
                if (outputSurfs.size() >= drainOutputLimit
                    && (filterframes.empty() || filterframes.front().first.ptr[0] == nullptr)) {
                    queueOutputSurfs();
                    return RGY_ERR_NONE;
                }
            }
            #undef clFrameOutInteropRelease
        }
        queueOutputSurfs();
#else
        auto surfVppOut = getWorkSurf();
        if (m_surfVppOutInterop.count(surfVppOut.get()) == 0) {
            m_surfVppOutInterop[surfVppOut.get()] = getOpenCLFrameInterop(surfVppOut.get(), m_memType, CL_MEM_WRITE_ONLY, m_allocator, m_cl.get(), m_cl->queue(), m_vpFilters.front()->GetFilterParam()->frameIn);
        }
        auto clFrameOutInterop = m_surfVppOutInterop[surfVppOut.get()].get();
        if (!clFrameOutInterop) {
            PrintMes(RGY_LOG_ERROR, _T("Failed to get OpenCL interop [out].\n"));
            return RGY_ERR_NULL_PTR;
        }
        auto err = clFrameOutInterop->acquire(m_cl->queue());
        if (err != RGY_ERR_NONE) {
            PrintMes(RGY_LOG_ERROR, _T("Failed to acquire OpenCL interop [out]: %s.\n"), get_err_mes(err));
            return RGY_ERR_NULL_PTR;
        }
        auto inputSurface = clFrameInInterop->frameInfo();
        surfVppOut->Data.TimeStamp = inputSurface.timestamp;
        surfVppOut->Data.FrameOrder = inputSurface.inputFrameId;
        surfVppOut->Info.PicStruct = picstruct_rgy_to_enc(inputSurface.picstruct);
        surfVppOut->Data.DataFlag = (mfxU16)inputSurface.flags;

        auto encSurfaceInfo = clFrameOutInterop->frameInfo();
        RGYOpenCLEvent clevent;
        m_cl->copyFrame(&encSurfaceInfo, &inputSurface, nullptr, m_cl->queue(), &clevent);
        if (clFrameInInterop) {
            clFrameInInterop->release(&clevent);
            if (!m_prevInputFrame.empty() && m_prevInputFrame.back()) {
                dynamic_cast<PipelineTaskOutputSurf *>(m_prevInputFrame.back().get())->addClEvent(clevent);
            }
        }
        clFrameOutInterop->release(&clevent);
        m_outQeueue.push_back(std::make_unique<PipelineTaskOutputSurf>(m_mfxSession, surfVppOut, frame, clevent));
#endif
        return RGY_ERR_NONE;
    }
};

class PipelineTaskOutputRaw : public PipelineTask {
    RGYOutput *m_writer;
    RGYTimecode *m_timecode;
    rgy_rational<int> m_outputTimebase;
    std::shared_ptr<RGYOpenCLContext> m_cl;
    RGYOpenCLQueue m_queueDownload;
public:
    PipelineTaskOutputRaw(amf::AMFContextPtr context, RGYOutput *writer, RGYTimecode *timecode, rgy_rational<int> outputTimebase, std::shared_ptr<RGYOpenCLContext> cl, int outMaxQueueSize, std::shared_ptr<RGYLog> log) :
        PipelineTask(PipelineTaskType::OUTPUTRAW, context, outMaxQueueSize, log), m_writer(writer), m_timecode(timecode), m_outputTimebase(outputTimebase), m_cl(cl), m_queueDownload() {
        // NVEncのdownload streamと同様、DtoHをVPP用キューから分離する。
        // 転送中もメインキューで次フレームのOpenCL処理を進められる。
        if (m_cl != nullptr) {
            m_queueDownload = m_cl->createQueue(m_cl->queue().devid(), 0);
            if (m_queueDownload.get() == nullptr) {
                PrintMes(RGY_LOG_ERROR, _T("Failed to create OpenCL queue for async DtoH.\n"));
            }
        }
    };
    virtual ~PipelineTaskOutputRaw() {
        // 基底クラスのデストラクタでは既にm_queueDownloadが破棄されている。
        m_outQeueue.clear();
        if (m_writer) {
            m_writer->WriteNextFrame((RGYFrame *)nullptr);
        }
    };

    virtual std::optional<std::pair<RGYFrameInfo, int>> requiredSurfIn() override { return std::nullopt; };
    virtual std::optional<std::pair<RGYFrameInfo, int>> requiredSurfOut() override { return std::nullopt; };

    virtual RGY_ERR sendFrame(std::unique_ptr<PipelineTaskOutput>& frame) override {
        if (!frame) {
            return RGY_ERR_MORE_DATA;
        }
        m_inFrames++;
        auto surf = dynamic_cast<PipelineTaskOutputSurf *>(frame.get());
        if (surf == nullptr || surf->surf().frame() == nullptr) {
            return RGY_ERR_INVALID_OPERATION;
        }
        // OpenCLサーフェスでは、出力キューに保持している間に非同期DtoHを進める。
        if (surf->surf().cl() != nullptr) {
            if (m_cl == nullptr || m_queueDownload.get() == nullptr) {
                return RGY_ERR_NULL_PTR;
            }
            const auto err = surf->queueMapCL(&m_queueDownload);
            if (err != RGY_ERR_NONE) {
                return err;
            }
        }
        if (m_timecode) {
            m_timecode->write(surf->surf().frame()->timestamp(), m_outputTimebase);
        }
        m_outQeueue.push_back(std::move(frame));
        return RGY_ERR_NONE;
    }
};

#endif //__VCE_PIPELINE_H__
