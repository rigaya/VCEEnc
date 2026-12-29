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

#include <cmath>
#include <numeric>
#include <future>
#include "rgy_version.h"
#include "rgy_osdep.h"
#include "rgy_util.h"
#include "rgy_env.h"
#include "rgy_input.h"
#include "rgy_input_avi.h"
#include "rgy_input_avs.h"
#include "rgy_input_raw.h"
#include "rgy_input_vpy.h"
#include "rgy_input_sm.h"
#include "rgy_input_avcodec.h"
#include "rgy_output.h"
#include "rgy_output_avcodec.h"
#include "vce_core.h"
#include "vce_cmd.h"
#include "vce_param.h"
#include "rgy_filter.h"
#include "rgy_filter_resize.h"
#include "rgy_filter_colorspace.h"
#include "rgy_filter_afs.h"
#include "rgy_filter_nnedi.h"
#include "rgy_filter_nnedi_upscale.h"
#include "rgy_filter_bwdif.h"
#include "rgy_filter_maa.h"
#include "rgy_filter_rtgmc.h"
#include "rgy_filter_rtgmc_bob.h"
#include "rgy_filter_rtgmc_search_prefilter.h"
#include "rgy_filter_rtgmc_edi.h"
#include "rgy_filter_kfm.h"
#include "rgy_filter_yadif.h"
#include "rgy_filter_decomb.h"
#include "rgy_filter_ivtc.h"
#include "rgy_filter_convolution3d.h"
#include "rgy_filter_rff.h"
#include "rgy_filter_delogo.h"
#include "rgy_filter_denoise_dct.h"
#include "rgy_filter_denoise_bm3d.h"
#include "rgy_filter_denoise_fft3d.h"
#include "rgy_filter_denoise_knn.h"
#include "rgy_filter_denoise_nlmeans.h"
#include "rgy_filter_denoise_pmd.h"
#include "rgy_filter_denoise_hqdn3d.h"
#include "rgy_filter_descale.h"
#include "rgy_filter_degrain.h"
#include "rgy_filter_rtgmc_retouch.h"
#include "rgy_filter_rtgmc_shimmer_repair.h"
#if defined(__has_include)
#if __has_include("rgy_filter_rtgmc_primitive.h")
#include "rgy_filter_rtgmc_primitive.h"
#define RGY_HAS_RTGMC_PRIMITIVE_FILTER 1
#endif
#endif
#ifndef RGY_HAS_RTGMC_PRIMITIVE_FILTER
#define RGY_HAS_RTGMC_PRIMITIVE_FILTER 0
#endif
#include "rgy_filter_decimate.h"
#include "rgy_filter_mpdecimate.h"
#include "rgy_filter_smooth.h"
#include "rgy_filter_msmooth.h"
#include "rgy_filter_subburn.h"
#include "rgy_filter_unsharp.h"
#include "rgy_filter_anime4k.h"
#include "rgy_filter_onnx.h"
#if ENABLE_VPP_FILTER_RIFE_OV
#include "rgy_filter_rife_ov.h"
#endif
#if ENABLE_VPP_FILTER_ONNX_DEINT
#include "rgy_filter_onnx_deint.h"
#endif
#include "rgy_filter_vinverse.h"
#include "rgy_filter_chromashift.h"
#include "rgy_filter_deblock.h"
#include "rgy_filter_deflicker.h"
#include "rgy_filter_autolevels.h"
#include "rgy_filter_hdr10plus_gen.h"
#include "rgy_filter_stab.h"
#include "rgy_filter_colorfix.h"
#include "rgy_filter_dehalo.h"
#include "rgy_filter_finedehalo.h"
#include "rgy_filter_hqdering.h"
#include "rgy_filter_guidedfilter.h"
#include "rgy_filter_clahe.h"
#include "rgy_filter_mosquitonr.h"
#include "rgy_filter_dehaze.h"
#include "rgy_filter_edgelevel.h"
#include "rgy_filter_msharpen.h"
#include "rgy_filter_cas.h"
#include "rgy_filter_warpsharp.h"
#include "rgy_filter_detailsharpen.h"
#include "rgy_filter_curves.h"
#include "rgy_filter_softlight.h"
#include "rgy_filter_tweak.h"
#include "rgy_filter_transform.h"
#include "rgy_filter_lenscorrection.h"
#include "rgy_filter_v360.h"
#include "rgy_filter_overlay.h"
#include "rgy_filter_deband.h"
#include "rgy_filter_libplacebo.h"
#include "rgy_filesystem.h"
#include "rgy_version.h"
#include "rgy_bitstream.h"
#include "rgy_chapter.h"
#include "rgy_codepage.h"
#include "rgy_device_info_cache.h"
#include "rgy_timecode.h"
#include "rgy_aspect_ratio.h"
#include "cpu_info.h"
#include "gpu_info.h"

#include "VideoEncoderVCE.h"
#include "VideoEncoderHEVC.h"
#include "VideoDecoderUVD.h"
#include "Factory.h"

#include "rgy_level.h"
#include "rgy_level_hevc.h"

static const int VBV_BUFSIZE_MAX_Kbit = 500000;

namespace {

int countVppDeinterlacer(const VCEParam *inputParam, const bool includeIvtc) {
    int deinterlacer = 0;
    if (inputParam->vpp.afs.enable) deinterlacer++;
    if (inputParam->vpp.nnedi.enable) deinterlacer++;
    if (inputParam->vpp.bwdif.enable) deinterlacer++;
    if (inputParam->vpp.rtgmc.enable) deinterlacer++;
    if (inputParam->vpp.kfm.enable) deinterlacer++;
    if (inputParam->vpp.rtgmc_bob.enable) deinterlacer++;
    if (inputParam->vpp.yadif.enable) deinterlacer++;
    if (inputParam->vpp.decomb.enable) deinterlacer++;
    if (inputParam->vpp.onnxDeint.enable) deinterlacer++;
    if (includeIvtc && inputParam->vpp.ivtc.enable) deinterlacer++;
    return deinterlacer;
}

bool hasVppDeinterlacer(const VCEParam *inputParam, const bool includeIvtc) {
    return countVppDeinterlacer(inputParam, includeIvtc) > 0;
}

RGY_CSP getOpenCLFilterCsp(const RGY_CSP csp) {
    switch (csp) {
    case RGY_CSP_NV12: return RGY_CSP_YV12;
    // 高bit depthのplanar raw出力でも、OpenCLフィルタ内部は従来どおり16bit精度を使用する。
    // 最終段のCspCropでのみ指定bit depthへ縮小し、フィルタの値域・精度を変えない。
    case RGY_CSP_P010:
    case RGY_CSP_YV12_09:
    case RGY_CSP_YV12_10:
    case RGY_CSP_YV12_12:
    case RGY_CSP_YV12_14: return RGY_CSP_YV12_16;
    case RGY_CSP_VUYA: return RGY_CSP_YUV444;
    case RGY_CSP_Y410: return RGY_CSP_YUV444_16;
    case RGY_CSP_Y416: return RGY_CSP_YUV444_16;
    default:
        break;
    }
    return csp;
}

} // namespace

VCECore::VCECore() :
    m_encCodec(RGY_CODEC_UNKNOWN),
    m_encCSP(RGY_CSP_NA),
    m_bTimerPeriodTuning(true),
#if ENABLE_AVSW_READER
    m_keyOnChapter(false),
    m_keyFile(),
    m_Chapters(),
#endif
    m_timecode(),
    m_hdr10plus(),
    m_hdr10plusMetadataCopy(false),
    m_hdrseiIn(),
    m_hdrseiOut(),
    m_dovirpu(),
    m_dovirpuMetadataCopy(false),
    m_doviProfile(RGY_DOVI_PROFILE_UNSET),
    m_encTimestamp(),
    m_trimParam(),
    m_poolPkt(),
    m_poolFrame(),
    m_pFileReader(),
    m_AudioReaders(),
    m_pFileWriter(),
    m_pFileWriterListAudio(),
    m_pStatus(),
    m_pPerfMonitor(),
    m_pipelineDepth(2),
    m_nProcSpeedLimit(0),
    m_taskPerfMonitor(false),
    m_nAVSyncMode(RGY_AVSYNC_AUTO),
    m_timestampPassThrough(false),
    m_inputFps(),
    m_encFps(),
    m_outputTimebase(),
    m_encWidth(0),
    m_encHeight(0),
    m_sar(),
    m_picStruct(RGY_PICSTRUCT_UNKNOWN),
    m_encVUI(),
    m_repeatHeaders(false),
    m_devNames(),
    m_dev(),
    m_backend(VCEBackend::Auto),
    m_amfProbeDevices(),
#if ENABLE_VAAPI
    m_vaPciBusIds(),
#endif
    m_inputAvhwExplicit(false),
    m_deviceUsage(),
    m_parallelEnc(),
    m_vpFilters(),
    m_pLastFilterParam(),
    m_videoQualityMetric(),
    m_clFilterBypassForResChange(false),
    m_state(RGY_STATE_STOPPED),
    m_pTrimParam(nullptr),
    m_pDecoder(),
    m_pEncoder(),
#if ENABLE_VAAPI
    m_encVA(),
    m_vaDirectSurface(false),
#endif
    m_thDecoder(),
    m_thOutput(),
    m_params(),
    m_pipelineTasks(),
    m_pAbortByUser(nullptr),
    m_pPreviewAbort(nullptr) {
}

VCECore::~VCECore() {
    Terminate();
}

void VCECore::Terminate() {
#if defined(_WIN32) || defined(_WIN64)
    if (m_bTimerPeriodTuning) {
        timeEndPeriod(1);
        PrintMes(RGY_LOG_DEBUG, _T("timeEndPeriod(1)\n"));
        m_bTimerPeriodTuning = false;
    }
#endif //#if defined(_WIN32) || defined(_WIN64)
    m_state = RGY_STATE_STOPPED;
    PrintMes(RGY_LOG_DEBUG, _T("Pipeline Stopped.\n"));

    m_videoQualityMetric.reset();

    m_pTrimParam = nullptr;

    m_pipelineTasks.clear();

    if (m_pEncoder != nullptr) {
        PrintMes(RGY_LOG_DEBUG, _T("Closing Encoder...\n"));
        m_pEncoder->Terminate();
        m_pEncoder = nullptr;
        PrintMes(RGY_LOG_DEBUG, _T("Closed Encoder.\n"));
    }
#if ENABLE_VAAPI
    m_encVA.reset();
#endif

    if (m_pDecoder != nullptr) {
        PrintMes(RGY_LOG_DEBUG, _T("Closing Decoder...\n"));
        m_pDecoder->Terminate();
        m_pDecoder = nullptr;
        PrintMes(RGY_LOG_DEBUG, _T("Closed Decoder.\n"));
    }

    m_vpFilters.clear();
    m_pLastFilterParam.reset();
    m_deviceUsage.reset();
    m_dev.reset();
    m_timecode.reset();
    m_parallelEnc.reset();

    m_pFileWriterListAudio.clear();
    m_pFileWriter.reset();
    m_AudioReaders.clear();
    m_pFileReader.reset();
    m_Chapters.clear();
    m_keyFile.clear();
    m_hdr10plus.reset();
    m_hdrseiIn.reset();
    m_hdrseiOut.reset();
    m_dovirpu.reset();
    m_encTimestamp.reset();
    m_pPerfMonitor.reset();
    m_pStatus.reset();
    m_tracer.reset();

    PrintMes(RGY_LOG_DEBUG, _T("Closing logger...\n"));
    m_pLog.reset();
    m_encCodec = RGY_CODEC_UNKNOWN;
    m_pAbortByUser = nullptr;
    m_pPreviewAbort = nullptr;
}

void VCECore::SetAbortFlagPointer(bool *abortFlag) {
    m_pAbortByUser = abortFlag;
}

void VCECore::SetPreviewAbortFlagPointer(std::atomic<bool> *abortFlag) {
    m_pPreviewAbort = abortFlag;
}

RGY_ERR VCECore::readChapterFile(tstring chapfile) {
#if ENABLE_AVSW_READER
    ChapterRW chapter;
    auto err = chapter.read_file(chapfile.c_str(), CODE_PAGE_UNSET, 0.0);
    if (err != AUO_CHAP_ERR_NONE) {
        PrintMes(RGY_LOG_ERROR, _T("failed to %s chapter file: \"%s\".\n"), (err == AUO_CHAP_ERR_FILE_OPEN) ? _T("open") : _T("read"), chapfile.c_str());
        return RGY_ERR_UNKNOWN;
    }
    if (chapter.chapterlist().size() == 0) {
        PrintMes(RGY_LOG_ERROR, _T("no chapter found from chapter file: \"%s\".\n"), chapfile.c_str());
        return RGY_ERR_UNKNOWN;
    }
    m_Chapters.clear();
    const auto& chapter_list = chapter.chapterlist();
    tstring chap_log;
    for (size_t i = 0; i < chapter_list.size(); i++) {
        unique_ptr<AVChapter> avchap(new AVChapter);
        avchap->time_base = av_make_q(1, 1000);
        avchap->start = chapter_list[i]->get_ms();
        avchap->end = (i < chapter_list.size()-1) ? chapter_list[i+1]->get_ms() : avchap->start + 1;
        avchap->id = (int)m_Chapters.size();
        avchap->metadata = nullptr;
        av_dict_set(&avchap->metadata, "title", chapter_list[i]->name.c_str(), 0); //chapter_list[i]->nameはUTF-8になっている
        chap_log += strsprintf(_T("chapter #%02d [%d.%02d.%02d.%03d]: %s.\n"),
            avchap->id, chapter_list[i]->h, chapter_list[i]->m, chapter_list[i]->s, chapter_list[i]->ms,
            char_to_tstring(chapter_list[i]->name, CODE_PAGE_UTF8).c_str()); //chapter_list[i]->nameはUTF-8になっている
        m_Chapters.push_back(std::move(avchap));
    }
    PrintMes(RGY_LOG_DEBUG, _T("%s"), chap_log.c_str());
    return RGY_ERR_NONE;
#else
    PrintMes(RGY_LOG_ERROR, _T("chater reading unsupportted in this build"));
    return RGY_ERR_UNSUPPORTED;
#endif //#if ENABLE_AVSW_READER
}

RGY_ERR VCECore::initChapters(VCEParam *prm) {
#if ENABLE_AVSW_READER
    m_Chapters.clear();
    if (prm->common.chapterFile.length() > 0) {
        //チャプターファイルを読み込む
        auto chap_sts = readChapterFile(prm->common.chapterFile);
        if (chap_sts != RGY_ERR_NONE) {
            return chap_sts;
        }
    }
    if (m_Chapters.size() == 0) {
        auto pAVCodecReader = std::dynamic_pointer_cast<RGYInputAvcodec>(m_pFileReader);
        if (pAVCodecReader != nullptr) {
            auto chapterList = pAVCodecReader->GetChapterList();
            //入力ファイルのチャプターをコピーする
            for (uint32_t i = 0; i < chapterList.size(); i++) {
                unique_ptr<AVChapter> avchap(new AVChapter);
                *avchap = *chapterList[i];
                m_Chapters.push_back(std::move(avchap));
            }
        }
    }
    if (m_Chapters.size() > 0) {
        if (prm->common.keyOnChapter && m_trimParam.list.size() > 0) {
            PrintMes(RGY_LOG_WARN, _T("--key-on-chap not supported when using --trim.\n"));
        } else {
            m_keyOnChapter = prm->common.keyOnChapter;
        }
    }
#endif //#if ENABLE_AVSW_READER
    return RGY_ERR_NONE;
}

RGY_ERR VCECore::initLog(VCEParam *prm) {
    m_pLog.reset(new RGYLog(prm->ctrl.logfile.c_str(), prm->ctrl.loglevel, prm->ctrl.logOpt.addTime, prm->ctrl.logOpt.addLogLevel, prm->ctrl.logOpt.disableColor));
    if (prm->ctrl.parallelEnc.isChild() && prm->ctrl.parallelEnc.sendData) {
        m_pLog->setLock(prm->ctrl.parallelEnc.sendData->logMutex);
    }
    if ((prm->ctrl.logfile.length() > 0 || prm->common.outputFilename.length() > 0) && prm->input.type != RGY_INPUT_FMT_SM) {
        m_pLog->writeFileHeader(prm->common.outputFilename.c_str());
    }
    return RGY_ERR_NONE;
}

//Power throttolingは消費電力削減に有効だが、
//fpsが高い場合やvppフィルタを使用する場合は、速度に悪影響がある場合がある
//そのあたりを適当に考慮し、throttolingのauto/onを自動的に切り替え
RGY_ERR VCECore::initPowerThrottoling(VCEParam *prm) {
    //解像度が低いほど、fpsが出やすい
    int score_resolution = 0;
    const int outputResolution = m_encWidth * m_encHeight;
    if (outputResolution <= 1024 * 576) {
        score_resolution += 4;
    } else if (outputResolution <= 1280 * 720) {
        score_resolution += 3;
    } else if (outputResolution <= 1920 * 1080) {
        score_resolution += 2;
    } else if (outputResolution <= 2560 * 1440) {
        score_resolution += 1;
    }
    const int parallelMul = (prm->ctrl.parallelEnc.isEnabled()) ? prm->ctrl.parallelEnc.parallelCount : 1;
    const bool speedLimit = prm->ctrl.procSpeedLimit > 0 && prm->ctrl.procSpeedLimit <= 240;
    const int score = (speedLimit) ? 0 : score_resolution * parallelMul;

    //一定以上のスコアなら、throttolingをAuto、それ以外はthrottolingを有効にして消費電力を削減
    const int score_threshold = 3;
    const auto mode = (score >= score_threshold) ? RGYThreadPowerThrottlingMode::Auto : RGYThreadPowerThrottlingMode::Enabled;
    PrintMes(RGY_LOG_DEBUG, _T("selected mode %s : score %d: resolution %d, speed limit %s.\n"),
        rgy_thread_power_throttoling_mode_to_str(mode), score, score_resolution, speedLimit ? _T("on") : _T("off"));

    if (prm->ctrl.parallelEnc.isEnabled()) {
        // 並列エンコード時には音声スレッドと出力スレッドが重要なので、throttolingを有効にはならないように
        auto& target = prm->ctrl.threadParams.get(RGYThreadType::AUDIO);
        if (target.throttling == RGYThreadPowerThrottlingMode::Unset) {
            target.throttling = RGYThreadPowerThrottlingMode::Auto;
        }
        target = prm->ctrl.threadParams.get(RGYThreadType::OUTPUT);
        if (target.throttling == RGYThreadPowerThrottlingMode::Unset) {
            target.throttling = RGYThreadPowerThrottlingMode::Auto;
        }
    }

    for (int i = (int)RGYThreadType::ALL + 1; i < (int)RGYThreadType::END; i++) {
        auto& target = prm->ctrl.threadParams.get((RGYThreadType)i);
        if (target.throttling == RGYThreadPowerThrottlingMode::Unset) {
            target.throttling = mode;
        }
    }
    return RGY_ERR_NONE;
}

RGY_ERR VCECore::initPerfMonitor(VCEParam *prm) {
    const bool bLogOutput = prm->ctrl.perfMonitorSelect || prm->ctrl.perfMonitorSelectMatplot;
    tstring perfMonLog;
    if (bLogOutput) {
        perfMonLog = prm->common.outputFilename + _T("_perf.csv");
    }
    CPerfMonitorPrm perfMonitorPrm;
#if ENABLE_NVML
    perfMonitorPrm.pciBusId = selectedGpu->pciBusId.c_str();
#endif
    if (m_pPerfMonitor->init(perfMonLog.c_str(), _T(""), (bLogOutput) ? prm->ctrl.perfMonitorInterval : 1000,
        (int)prm->ctrl.perfMonitorSelect, (int)prm->ctrl.perfMonitorSelectMatplot,
#if defined(_WIN32) || defined(_WIN64)
        std::unique_ptr<void, handle_deleter>(OpenThread(SYNCHRONIZE | THREAD_QUERY_INFORMATION, false, GetCurrentThreadId()), handle_deleter()),
#else
        nullptr,
#endif
        prm->ctrl.threadParams.get(RGYThreadType::PERF_MONITOR),
        m_pLog, &perfMonitorPrm)) {
        PrintMes(RGY_LOG_WARN, _T("Failed to initialize performance monitor, disabled.\n"));
        m_pPerfMonitor.reset();
    }
    return RGY_ERR_NONE;
}

RGY_ERR VCECore::InitParallelEncode(VCEParam *inputParam, const int maxEncoders) {
    if (!inputParam->ctrl.parallelEnc.isEnabled()) {
        return RGY_ERR_NONE;
    }
    const bool isChild = inputParam->ctrl.parallelEnc.isChild();
    auto [sts, errmes] = RGYParallelEnc::isParallelEncPossible(inputParam, m_pFileReader.get());
    if (sts != RGY_ERR_NONE) {
        PrintMes(RGY_LOG_WARN, _T("%s"), errmes);
        inputParam->ctrl.parallelEnc.parallelCount = 0;
        inputParam->ctrl.parallelEnc.parallelId = -1;
        return (isChild) ? sts : RGY_ERR_NONE; // 子スレッド側でエラーが起こった場合はエラー、親の場合は正常終了(並列動作を無効化して継続)を返す
    }
    // 並列処理が有効の場合、メインスレッドではエンコードは行わないので、m_deviceUsageは解放する
    if (inputParam->ctrl.parallelEnc.isParent() && m_deviceUsage) {
        m_deviceUsage->close();
    }
    if (inputParam->ctrl.parallelEnc.isParent()) {
#if ENABLE_VAAPI
        // 子は別スレッドで初期化するため VA だけを引き継ぎ、GPU の自動選択は子ごとに行う。
        if (m_backend == VCEBackend::VAAPI) {
            inputParam->backend = m_backend;
        }
#endif
        // とんでもなく大きい値にする人がいそうなので、適当に制限する
        const int maxParallelCount = std::max(4, maxEncoders * 2);
        if (inputParam->ctrl.parallelEnc.parallelCount < 0) {
            inputParam->ctrl.parallelEnc.parallelCount = maxEncoders;
            PrintMes(RGY_LOG_DEBUG, _T("parallelCount set to %d\n"), inputParam->ctrl.parallelEnc.parallelCount);
        } else if (inputParam->ctrl.parallelEnc.parallelCount > maxParallelCount) {
            inputParam->ctrl.parallelEnc.parallelCount = maxParallelCount;
            PrintMes(RGY_LOG_WARN, _T("Parallel count limited to %d\n"), inputParam->ctrl.parallelEnc.parallelCount);
        }
        if (inputParam->ctrl.parallelEnc.parallelCount <= 1) { // 並列数が1以下ならparallelを無効化
            inputParam->ctrl.parallelEnc.parallelCount = 0;
            inputParam->ctrl.parallelEnc.parallelId = -1;
            PrintMes(RGY_LOG_DEBUG, _T("Parallel encoding disabled, as parallel count id set to %d.\n"), inputParam->ctrl.parallelEnc.parallelCount);
            return RGY_ERR_NONE;
        }
    }
    m_parallelEnc = std::make_unique<RGYParallelEnc>(m_pLog);
    if ((sts = m_parallelEnc->parallelRun(inputParam, m_pFileReader.get(), m_outputTimebase, inputParam->ctrl.parallelEnc.parallelCount > maxEncoders, m_pStatus.get(),
        // 子スレッドの場合はパフォーマンスカウンタは親と共有する
        inputParam->ctrl.parallelEnc.isParent() ? m_pPerfMonitor.get() : nullptr)) != RGY_ERR_NONE) {
        if (inputParam->ctrl.parallelEnc.isChild()) {
            return sts; // 子スレッド側でエラーが起こった場合はエラー
        }
        // うまくいかなかった場合、並列処理を無効化して続行する
        PrintMes(RGY_LOG_WARN, _T("Failed to initialize parallel encoding, disabled.\n"));
        m_parallelEnc.reset();
        // m_deviceUsageはいったん解放したので、登録を再追加
        if (m_deviceUsage) {
            m_deviceUsage = std::make_unique<RGYDeviceUsage>();
            auto devUsageLock = m_deviceUsage->lock(); // ロックは親プロセス側でとる
            // 登録を解除するプロセスを起動
            const auto [err_run_proc, child_pid] = m_deviceUsage->startProcessMonitor((int)m_dev->id());
            if (err_run_proc == RGY_ERR_NONE) {
                // プロセスが起動できたら、その子プロセスのIDを登録する
                m_deviceUsage->add((int)m_dev->id(), child_pid, devUsageLock.get());
            }
        }
        return RGY_ERR_NONE; // 親の場合は正常終了(並列動作を無効化して継続)を返す
    }
    if (inputParam->ctrl.parallelEnc.isChild()) {
        m_pLog->write(RGY_LOG_DEBUG, RGY_LOGT_CORE_GPU_SELECT, _T("Parallel Enc %d: Selected GPU #%d (%s)\n"), inputParam->ctrl.parallelEnc.parallelId, m_dev->id(), m_dev->name().c_str());
    }
    return RGY_ERR_NONE;
}

RGY_CSP VCECore::GetEncoderCSP(const VCEParam *inputParam) const {
    const int bitdepth = GetEncoderBitdepth(inputParam);
    if (bitdepth <= 0) {
        return RGY_CSP_NA;
    }
    const bool yuv444 = false;
    if (bitdepth > 8) {
        return (yuv444) ? RGY_CSP_YUV444_16 : RGY_CSP_P010;
    } else {
        return (yuv444) ? RGY_CSP_YUV444 : RGY_CSP_NV12;
    }
}

int VCECore::GetEncoderBitdepth(const VCEParam *inputParam) const {
    switch (inputParam->codec) {
    case RGY_CODEC_H264: return 8;
    case RGY_CODEC_HEVC:
    case RGY_CODEC_AV1:
    case RGY_CODEC_AVCODEC:
    case RGY_CODEC_RAW: return inputParam->outputDepth;
    default:
        return 0;
    }
}

RGY_ERR VCECore::initInput(VCEParam *inputParam, DeviceCodecCsp& HWDecCodecCsp) {
#if ENABLE_RAW_READER
    m_pStatus = std::make_shared<EncodeStatus>();

    int subburnTrackId = 0;
    for (const auto &subburn : inputParam->vpp.subburn) {
        if (subburn.trackId > 0) {
            subburnTrackId = subburn.trackId;
            break;
        }
    }

    //--input-cspの値 (raw読み込み用の入力色空間)
    //この後上書きするので、ここで保存する
    const auto inputCspOfRawReader = inputParam->input.csp;

    //入力モジュールが、エンコーダに返すべき色空間をセット
    inputParam->input.csp = GetEncoderCSP(inputParam);
    if (inputParam->input.csp == RGY_CSP_NA) {
        PrintMes(RGY_LOG_ERROR, _T("Unknown Error in GetEncoderCSP().\n"));
        return RGY_ERR_UNSUPPORTED;
    }

    // 入力CSPでインタレ解除する場合、リーダー内で出力CSPへ先行変換せず、
    // インタレ解除後にVPPフィルタ列内で変換する。
    const bool useInputCspForDeint = inputParam->vpp.deintCsp == VppDeintCsp::Input && hasVppDeinterlacer(inputParam, true);
    if (useInputCspForDeint) {
        inputParam->input.csp = RGY_CSP_NA;
    }

    // インタレ解除が指定され、かつインタレの指定がない場合は、自動的にインタレの情報取得を行う
    if (hasVppDeinterlacer(inputParam, false) && ((inputParam->input.picstruct & RGY_PICSTRUCT_INTERLACED) == 0)) {
        inputParam->input.picstruct = RGY_PICSTRUCT_AUTO;
    }

    m_poolPkt = std::make_unique<RGYPoolAVPacket>();
    m_poolFrame = std::make_unique<RGYPoolAVFrame>();

    const bool vpp_kfm_rff_aware =
        (ENABLE_VPP_FILTER_KFM && inputParam->vpp.kfm.enable && inputParam->vpp.kfm.rff);

    auto err = initReaders(m_pFileReader, m_AudioReaders, &inputParam->input, &inputParam->inprm, inputCspOfRawReader,
        m_pStatus, &inputParam->common, &inputParam->ctrl, HWDecCodecCsp, subburnTrackId,
        inputParam->vpp.afs.enable, inputParam->vpp.rff.enable || inputParam->vpp.afs.rff || vpp_kfm_rff_aware, inputParam->vpp.libplacebo_tonemapping.enable, inputParam->vpp.ivtc.expand != 0,
        m_poolPkt.get(), m_poolFrame.get(), nullptr, m_pPerfMonitor.get(), m_pLog);
    if (err != RGY_ERR_NONE) {
        PrintMes(RGY_LOG_ERROR, _T("failed to initialize file reader(s).\n"));
        return err;
    }

    m_inputFps = rgy_rational<int>(inputParam->input.fpsN, inputParam->input.fpsD);
    m_outputTimebase = (inputParam->common.timebase.is_valid()) ? inputParam->common.timebase : m_inputFps.inv() * rgy_rational<int>(1, 4);
    m_timestampPassThrough = inputParam->common.timestampPassThrough;
    if (inputParam->common.timestampPassThrough) {
        PrintMes(RGY_LOG_DEBUG, _T("Switching to VFR mode as --timestamp-paththrough is used.\n"));
        m_nAVSyncMode = RGY_AVSYNC_VFR;
    }
    if (inputParam->common.tcfileIn.length() > 0) {
        PrintMes(RGY_LOG_DEBUG, _T("Switching to VFR mode as --tcfile-in is used.\n"));
        m_nAVSyncMode |= RGY_AVSYNC_VFR;
    }
#if ENABLE_RAW_READER
    if (auto rawReader = std::dynamic_pointer_cast<RGYInputRaw>(m_pFileReader); rawReader && rawReader->y4mHeaderHasTimebase()) {
        PrintMes(RGY_LOG_DEBUG, _T("Switching to VFR mode as y4m header has XTIMEBASE.\n"));
        m_nAVSyncMode |= RGY_AVSYNC_VFR;
    }
#endif
    if (m_nAVSyncMode & RGY_AVSYNC_VFR) {
        //avsync vfr時は、入力streamのtimebaseをそのまま使用する
        m_outputTimebase = m_pFileReader->getInputTimebase();
    }

    //trim情報の作成
    if (
#if ENABLE_AVSW_READER
        std::dynamic_pointer_cast<RGYInputAvcodec>(m_pFileReader) == nullptr &&
#endif
        inputParam->common.pTrimList && inputParam->common.nTrimCount > 0) {
        //avhw/avswリーダー以外は、trimは自分ではセットされないので、ここでセットする
        sTrimParam trimParam;
        trimParam.list = make_vector(inputParam->common.pTrimList, inputParam->common.nTrimCount);
        trimParam.offset = 0;
        m_pFileReader->SetTrimParam(trimParam);
    }
    //trim情報をリーダーから取得する
    m_trimParam = m_pFileReader->GetTrimParam();
    if (m_trimParam.list.size() > 0) {
        PrintMes(RGY_LOG_DEBUG, _T("Input: trim options\n"));
        for (int i = 0; i < (int)m_trimParam.list.size(); i++) {
            PrintMes(RGY_LOG_DEBUG, _T("%d-%d "), m_trimParam.list[i].start, m_trimParam.list[i].fin);
        }
        PrintMes(RGY_LOG_DEBUG, _T(" (offset: %d)\n"), m_trimParam.offset);
    }

#if ENABLE_AVSW_READER
    auto pAVCodecReader = std::dynamic_pointer_cast<RGYInputAvcodec>(m_pFileReader);
    const bool vpp_afs = inputParam->vpp.afs.enable;
    if ((m_nAVSyncMode & (RGY_AVSYNC_VFR | RGY_AVSYNC_FORCE_CFR)) || inputParam->vpp.rff.enable) {
        tstring err_target;
        if (m_nAVSyncMode & RGY_AVSYNC_VFR)       err_target += _T("avsync vfr, ");
        if (m_nAVSyncMode & RGY_AVSYNC_FORCE_CFR) err_target += _T("avsync forcecfr, ");
#if ENABLE_VPP_FILTER_RFF
        if (inputParam->vpp.rff.enable) {
            err_target += _T("vpp-rff, ");
            // --vpp-ivtc が後段にある場合は RFF 展開 → IVTC デシメートで CFR (24fps など) に
            // 戻るため、avsync を VFR に切り替えない (出力 timebase も CFR-friendly なまま保つ)。
#if ENABLE_VPP_FILTER_IVTC
            if (!inputParam->vpp.ivtc.enable) {
                m_nAVSyncMode = RGY_AVSYNC_VFR;
            }
#else
            m_nAVSyncMode = RGY_AVSYNC_VFR;
#endif
        }
#endif
        err_target = err_target.substr(0, err_target.length()-2);

        if (pAVCodecReader) {
            //timestampになんらかの問題がある場合、vpp-rffとavsync vfrは使用できない
            const auto timestamp_status = pAVCodecReader->GetFramePosList()->getStreamPtsStatus();
            if ((timestamp_status & (~RGY_PTS_NORMAL)) != 0) {

                tstring err_sts;
                if (timestamp_status & RGY_PTS_SOMETIMES_INVALID) err_sts += _T("SOMETIMES_INVALID, "); //時折、無効なptsを得る
                if (timestamp_status & RGY_PTS_HALF_INVALID)      err_sts += _T("HALF_INVALID, "); //PAFFなため、半分のフレームのptsやdtsが無効
                if (timestamp_status & RGY_PTS_ALL_INVALID)       err_sts += _T("ALL_INVALID, "); //すべてのフレームのptsやdtsが無効
                if (timestamp_status & RGY_PTS_NONKEY_INVALID)    err_sts += _T("NONKEY_INVALID, "); //キーフレーム以外のフレームのptsやdtsが無効
                if (timestamp_status & RGY_PTS_DUPLICATE)         err_sts += _T("PTS_DUPLICATE, "); //重複するpts/dtsが存在する
                if (timestamp_status & RGY_DTS_SOMETIMES_INVALID) err_sts += _T("DTS_SOMETIMES_INVALID, "); //時折、無効なdtsを得る
                err_sts = err_sts.substr(0, err_sts.length()-2);

                PrintMes(RGY_LOG_ERROR, _T("timestamp not acquired successfully from input stream, %s cannot be used. \n  [0x%x] %s\n"),
                    err_target.c_str(), (uint32_t)timestamp_status, err_sts.c_str());
                return RGY_ERR_INVALID_VIDEO_PARAM;
            }
            PrintMes(RGY_LOG_DEBUG, _T("timestamp check: 0x%x\n"), timestamp_status);
        } else if (m_outputTimebase.n() == 0 || !m_outputTimebase.is_valid()) {
            PrintMes(RGY_LOG_ERROR, _T("%s cannot be used with current reader.\n"), err_target.c_str());
            return RGY_ERR_INVALID_VIDEO_PARAM;
        }
    } else if (pAVCodecReader && ((pAVCodecReader->GetFramePosList()->getStreamPtsStatus() & (~RGY_PTS_NORMAL)) == 0)) {
        m_nAVSyncMode |= RGY_AVSYNC_VFR;
        const auto timebaseStreamIn = to_rgy(pAVCodecReader->GetInputVideoStream()->time_base);
        if ((timebaseStreamIn.inv() * m_inputFps.inv()).d() == 1 || timebaseStreamIn.n() > 1000) { //fpsを割り切れるtimebaseなら
            if (!vpp_afs && !inputParam->vpp.rff.enable) {
                m_outputTimebase = m_inputFps.inv() * rgy_rational<int>(1, 8);
            }
        }
        PrintMes(RGY_LOG_DEBUG, _T("vfr mode automatically enabled with timebase %d/%d\n"), m_outputTimebase.n(), m_outputTimebase.d());
    }
#endif
    if (inputParam->common.dynamicHdr10plusJson.length() > 0) {
        m_hdr10plus = initDynamicHDR10Plus(inputParam->common.dynamicHdr10plusJson, m_pLog);
        if (!m_hdr10plus) {
            PrintMes(RGY_LOG_ERROR, _T("Failed to initialize hdr10plus reader.\n"));
            return RGY_ERR_UNKNOWN;
        }
    } else if (inputParam->common.hdr10plusMetadataCopy) {
        m_hdr10plusMetadataCopy = true;
        // avswではメタデータがデコード済みフレームに付随するため、タイムスタンプの照合が必要なのはavhwのみ。
        if (pAVCodecReader != nullptr && pAVCodecReader->getInputCodec() != RGY_CODEC_UNKNOWN) {
            const auto timestamp_status = pAVCodecReader->GetFramePosList()->getStreamPtsStatus();
            if ((timestamp_status & (~RGY_PTS_NORMAL)) != 0) {
                PrintMes(RGY_LOG_ERROR, _T("HDR10+ dynamic metadata cannot be copied from input file using avhw reader, as timestamp was not properly got from input file.\n"));
                PrintMes(RGY_LOG_ERROR, _T("Please consider using avsw reader.\n"));
                return RGY_ERR_UNSUPPORTED;
            }
        }
    }
    if (inputParam->common.doviRpuFile.length() > 0) {
        m_dovirpu = std::make_unique<DOVIRpu>();
        if (m_dovirpu->init(inputParam->common.doviRpuFile.c_str()) != 0) {
            PrintMes(RGY_LOG_ERROR, _T("Failed to open dovi rpu \"%s\".\n"), inputParam->common.doviRpuFile.c_str());
            return RGY_ERR_FILE_OPEN;
        }
    } else if (inputParam->common.doviRpuMetadataCopy) {
        m_dovirpuMetadataCopy = true;
    }
    m_doviProfile = inputParam->common.doviProfile;

    m_hdrseiIn = createHEVCHDRSei(maxCLLSource, masterDisplaySource, RGY_TRANSFER_UNKNOWN, m_pFileReader.get());
    if (!m_hdrseiIn) {
        PrintMes(RGY_LOG_ERROR, _T("Failed to parse HEVC HDR10 metadata.\n"));
        return RGY_ERR_UNSUPPORTED;
    }
    m_hdrseiOut = createHEVCHDRSei(inputParam->common.maxCll, inputParam->common.masterDisplay, inputParam->common.atcSei, m_pFileReader.get());
    if (!m_hdrseiOut) {
        PrintMes(RGY_LOG_ERROR, _T("Failed to parse HEVC HDR10 metadata.\n"));
        return RGY_ERR_UNSUPPORTED;
    }
#endif
    return RGY_ERR_NONE;
}

RGY_ERR VCECore::checkParam(VCEParam *prm) {
    if (prm->input.fpsN <= 0 || prm->input.fpsD <= 0) {
        PrintMes(RGY_LOG_ERROR, _T("Invalid fps - zero or negative (%d/%d).\n"), prm->input.fpsN, prm->input.fpsD);
        return RGY_ERR_INVALID_PARAM;
    }
    rgy_reduce(prm->input.fpsN, prm->input.fpsD);
    if (prm->input.srcWidth <= 0 || prm->input.srcHeight <= 0) {
        PrintMes(RGY_LOG_ERROR, _T("Invalid frame size - zero or negative (%dx%d).\n"), prm->input.srcWidth, prm->input.srcHeight);
        return RGY_ERR_INVALID_PARAM;
    }
    const int h_mul = 2; // VCEは常にインタレなし (prm->input.picstruct & RGY_PICSTRUCT_INTERLACED) ? 4 : 2;
    if (prm->input.srcWidth % 2 != 0) {
        PrintMes(RGY_LOG_ERROR, _T("Invalid input frame size - non mod2 (width: %d).\n"), prm->input.srcWidth);
        return RGY_ERR_INVALID_PARAM;
    }
    if (prm->input.srcHeight % h_mul != 0) {
        PrintMes(RGY_LOG_ERROR, _T("Invalid input frame size - non mod%d (height: %d).\n"), h_mul, prm->input.srcHeight);
        return RGY_ERR_INVALID_PARAM;
    }
    if (prm->input.srcWidth - (prm->input.crop.e.left + prm->input.crop.e.right) < 0
        || prm->input.srcHeight - (prm->input.crop.e.bottom + prm->input.crop.e.up) < 0) {
        PrintMes(RGY_LOG_ERROR, _T("crop size is too big.\n"));
        return RGY_ERR_INVALID_PARAM;
    }
    if (prm->input.dstWidth % 2 != 0) {
        PrintMes(RGY_LOG_ERROR, _T("Invalid output frame size - non mod2 (width: %d).\n"), prm->input.dstWidth);
        return RGY_ERR_INVALID_PARAM;
    }
    if (prm->input.dstHeight % h_mul != 0) {
        PrintMes(RGY_LOG_ERROR, _T("Invalid output frame size - non mod%d (height: %d).\n"), h_mul, prm->input.dstHeight);
        return RGY_ERR_INVALID_PARAM;
    }
    if (prm->input.dstWidth < 0 && prm->input.dstHeight < 0) {
        PrintMes(RGY_LOG_ERROR, _T("Either one of output resolution must be positive value.\n"));
        return RGY_ERR_INVALID_VIDEO_PARAM;
    }
    auto outpar = std::make_pair(prm->par[0], prm->par[1]);
    if ((!prm->par[0] || !prm->par[1]) //SAR比の指定がない
        && prm->input.sar[0] && prm->input.sar[1] //入力側からSAR比を取得ずみ
        && (prm->input.dstWidth == prm->input.srcWidth && prm->input.dstHeight == prm->input.srcHeight)) {//リサイズは行われない
        outpar = std::make_pair(prm->input.sar[0], prm->input.sar[1]);
    }
    set_auto_resolution(prm->input.dstWidth, prm->input.dstHeight, outpar.first, outpar.second,
        prm->input.srcWidth, prm->input.srcHeight, prm->input.sar[0], prm->input.sar[1], 2, 2, prm->inprm.resizeResMode, prm->inprm.ignoreSAR, prm->input.crop);

    if (prm->codec == RGY_CODEC_UNKNOWN) {
        prm->codec = RGY_CODEC_H264;
    }
    if (prm->bframes.value_or(0) > VCE_MAX_BFRAMES) {
        PrintMes(RGY_LOG_WARN, _T("Maximum consecutive B frames is %d.\n"), VCE_MAX_BFRAMES);
        prm->bframes = VCE_MAX_BFRAMES;
    }
    if (prm->nGOPLen > VCE_MAX_GOP_LEN) {
        PrintMes(RGY_LOG_WARN, _T("Maximum GOP len is %d.\n"), VCE_MAX_GOP_LEN);
        prm->nGOPLen = VCE_MAX_GOP_LEN;
    }
    if (abs(prm->deltaQPBFrame.value_or(0)) > VCE_MAX_B_DELTA_QP) {
        PrintMes(RGY_LOG_WARN, _T("Maximum Delta QP for Bframes is %d.\n"), VCE_MAX_B_DELTA_QP);
        prm->deltaQPBFrame = clamp(prm->deltaQPBFrame.value(), -1 * VCE_MAX_B_DELTA_QP, VCE_MAX_B_DELTA_QP);
    }
    if (abs(prm->deltaQPBFrameRef.value_or(0)) > VCE_MAX_B_DELTA_QP) {
        PrintMes(RGY_LOG_WARN, _T("Maximum Delta QP for Bframes is %d.\n"), VCE_MAX_B_DELTA_QP);
        prm->deltaQPBFrameRef = clamp(prm->deltaQPBFrameRef.value(), -1 * VCE_MAX_B_DELTA_QP, VCE_MAX_B_DELTA_QP);
    }
    if (prm->bVBAQ.has_value() && prm->bVBAQ.value() && prm->codec == RGY_CODEC_HEVC && prm->rateControl == AMF_VIDEO_ENCODER_HEVC_RATE_CONTROL_METHOD_CONSTANT_QP) {
#ifndef VCE_AUO
        PrintMes(RGY_LOG_WARN, _T("VBAQ is not supported with CQP + HEVC encoding, disabled.\n"));
#endif
        prm->bVBAQ = false;
    }
    if (prm->codec == RGY_CODEC_HEVC) {
        if (prm->codecParam[prm->codec].nProfile == AMF_VIDEO_ENCODER_HEVC_PROFILE_MAIN_10) {
            prm->outputDepth = 10;
        }
        // Main10 の自動設定は、GPU 確定後に選択した GPU の能力を確認して行う。
    }
    if (prm->bframes.value_or(0) > 0 && prm->codec == RGY_CODEC_HEVC
#if ENABLE_VAAPI
        && m_backend != VCEBackend::VAAPI
#endif
    ) {
        PrintMes(RGY_LOG_WARN, _T("Bframes is not supported with HEVC encoding, disabled.\n"));
        prm->bframes = 0;
        prm->bPyramid = 0;
        prm->deltaQPBFrame = 0;
        prm->deltaQPBFrameRef = 0;
    }
    if (prm->codec == RGY_CODEC_H264) {
        if (prm->outputDepth != 8) {
            PrintMes(RGY_LOG_WARN, _T("Only 8 bitdepth is supported in H.264 encoding.\n"));
            prm->outputDepth = 8;
        }
    }
    const int maxQP = (prm->codec == RGY_CODEC_AV1) ? 255 : (prm->outputDepth > 8 ? 63 : 51);
    if (prm->nQPMin.has_value())      prm->nQPMin      = clamp(prm->nQPMin,      0, maxQP);
    if (prm->nQPMax.has_value())      prm->nQPMax      = clamp(prm->nQPMax,      0, maxQP);
    if (prm->nQPMinInter.has_value()) prm->nQPMinInter = clamp(prm->nQPMinInter, 0, maxQP);
    if (prm->nQPMaxInter.has_value()) prm->nQPMaxInter = clamp(prm->nQPMaxInter, 0, maxQP);
    prm->qp.applyQPMinMax(0, maxQP);

    return RGY_ERR_NONE;
}

std::pair<RGY_ERR, VideoInfo> VCECore::GetOutputVideoInfo() {
#if ENABLE_VAAPI
    if (m_backend == VCEBackend::VAAPI && m_encVA) {
        VideoInfo info;
        info.codec = m_encCodec;
        info.csp = m_encCSP;
        info.bitdepth = m_encVA->bitdepth();
        info.srcWidth = info.dstWidth = m_encVA->width();
        info.srcHeight = info.dstHeight = m_encVA->height();
        info.videoDelay = m_encVA->videoDelay();
        info.fpsN = m_encFps.n();
        info.fpsD = m_encFps.d();
        info.sar[0] = m_sar.n();
        info.sar[1] = m_sar.d();
        info.picstruct = RGY_PICSTRUCT_FRAME;
        info.vui = m_encVUI;
        return { RGY_ERR_NONE, info };
    }
#endif
    if (m_pEncoder) {
        return { RGY_ERR_NONE, videooutputinfo(
            m_encCodec,
            csp_rgy_to_enc(m_encCSP),
            m_params,
            m_sar,
            m_picStruct,
            m_encVUI
        )};
    }
    if (m_vpFilters.size() > 0) {
        auto& lastFilter = m_vpFilters.back();
        RGYFrameInfo frameOut;
        if (lastFilter.type == VppFilterType::FILTER_AMF) {
            frameOut = lastFilter.vppamf->GetFilterParam()->frameOut;
        } else if (lastFilter.type == VppFilterType::FILTER_OPENCL) {
            frameOut = lastFilter.vppcl.back()->GetFilterParam()->frameOut;
        } else {
            PrintMes(RGY_LOG_ERROR, _T("GetOutputVideoInfo: Unknown VPP filter type.\n"));
            return { RGY_ERR_UNSUPPORTED, VideoInfo() };
        }
        VideoInfo info;
        info.codec = RGY_CODEC_RAW;
        info.dstWidth = frameOut.width;
        info.dstHeight = frameOut.height;
        info.srcWidth = frameOut.width;
        info.srcHeight = frameOut.height;
        info.fpsN = m_encFps.n();
        info.fpsD = m_encFps.d();
        info.sar[0] = m_sar.n();
        info.sar[1] = m_sar.d();
        adjust_sar(&info.sar[0], &info.sar[1], info.dstWidth, info.dstHeight);
        info.picstruct = frameOut.picstruct;
        info.csp = frameOut.csp;
        info.bitdepth = frameOut.bitdepth;
        info.vui = m_encVUI;
        return { RGY_ERR_NONE, info };
    }
    if (m_pFileReader) {
        auto info = m_pFileReader->GetInputFrameInfo();
        info.codec = RGY_CODEC_RAW;
        if (info.dstWidth == 0) info.dstWidth = info.srcWidth;
        if (info.dstHeight == 0) info.dstHeight = info.srcHeight;
        return { RGY_ERR_NONE, info };
    }
    PrintMes(RGY_LOG_ERROR, _T("GetOutputVideoInfo: No encoder or VPP filter.\n"));
    return { RGY_ERR_UNSUPPORTED, VideoInfo() };
}

RGY_ERR VCECore::initOutput(VCEParam *inputParams) {
    auto [err, outputVideoInfo] = GetOutputVideoInfo();
    if (err != RGY_ERR_NONE) {
        PrintMes(RGY_LOG_ERROR, _T("failed to get output video info.\n"));
        return err;
    }
    if (inputParams->codec == RGY_CODEC_RAW || inputParams->codec == RGY_CODEC_AVCODEC) {
        outputVideoInfo.bitdepth = GetEncoderBitdepth(inputParams);
        inputParams->common.AVMuxTarget &= ~RGY_MUX_VIDEO;
    }
    if (outputVideoInfo.codec == RGY_CODEC_RAW) {
        // OpenCLのフレーム情報にはSARがないため、エンコード時と同じ規則で補う。
        auto sar = std::make_pair(inputParams->par[0], inputParams->par[1]);
        if ((!sar.first || !sar.second)
            && inputParams->input.sar[0] && inputParams->input.sar[1]
            && outputVideoInfo.dstWidth == inputParams->input.srcWidth
            && outputVideoInfo.dstHeight == inputParams->input.srcHeight) {
            sar = std::make_pair(inputParams->input.sar[0], inputParams->input.sar[1]);
        }
        adjust_sar(&sar.first, &sar.second, outputVideoInfo.dstWidth, outputVideoInfo.dstHeight);
        if (sar.first <= 0 || sar.second <= 0) sar = { 1, 1 };
        outputVideoInfo.sar[0] = sar.first;
        outputVideoInfo.sar[1] = sar.second;
    }

    auto require_repeat_headers = [this, inputParams]() {
        return m_hdr10plus || m_hdr10plusMetadataCopy || inputParams->common.hdr10plusGen || m_dovirpuMetadataCopy || (m_hdrseiOut && m_hdrseiOut->gen_nal().size() > 0);
    };
    m_repeatHeaders = inputParams->repeatHeaders || require_repeat_headers();

    auto muxerCmdline = tstring();
    if (inputParams->common.muxerAddCmd) {
        muxerCmdline = trim(gen_cmd(inputParams, false, RGYDisableGenCmdFlags::FilePath | RGYDisableGenCmdFlags::CtrlPrms | RGYDisableGenCmdFlags::InputPrms));
    }

    // VA-API backend 特有の補正を RGYOutput 側へ渡す。
    // (映像自身の情報ではなく、エンコーダが出力したビットストリームの癖なので
    //  VideoInfo ではなく RGYOutputEncoderPrm で渡す)
    //  - HEVC : SPS が符号化ブロック境界まで拡張されている → conformance window を BSF で後付け
    //  - H.264: mesa radeonsi の packed header 解析ハング回避のため、SPS の色記述・SAR を
    //           エンコーダに設定していない (RGYEncoderVA::init) → h264_metadata BSF で後付け
    RGYOutputEncoderPrm encPrm;
    if (m_backend == VCEBackend::VAAPI) {
        encPrm.hevcConformanceWindow = (m_encCodec == RGY_CODEC_HEVC);
        encPrm.deferSpsVuiToBsf = (m_encCodec == RGY_CODEC_H264);
    }

    err = initWriters(m_pFileWriter, m_pFileWriterListAudio, m_pFileReader, m_AudioReaders,
        &inputParams->common, &inputParams->input, &inputParams->ctrl, outputVideoInfo,
        encPrm,
        m_trimParam, m_outputTimebase, m_Chapters, m_hdrseiOut.get(), m_hdr10plus.get(), m_dovirpu.get(), m_encTimestamp.get(), false, false, false, 0,
        m_repeatHeaders ? INSERT_HEADER_SPS_PPS : 0,
        muxerCmdline, m_poolPkt.get(), m_poolFrame.get(), m_pStatus, m_pPerfMonitor, m_pLog);
    if (err != RGY_ERR_NONE) {
        PrintMes(RGY_LOG_ERROR, _T("failed to initialize file reader(s).\n"));
        return err;
    }
    if (inputParams->common.timecode) {
        m_timecode = std::make_unique<RGYTimecode>();
        const auto tcfilename = (inputParams->common.timecodeFile.length() > 0) ? inputParams->common.timecodeFile : PathRemoveExtensionS(inputParams->common.outputFilename) + _T(".timecode.txt");
        err = m_timecode->init(tcfilename);
        if (err != RGY_ERR_NONE) {
            PrintMes(RGY_LOG_ERROR, _T("failed to open timecode file: \"%s\".\n"), tcfilename.c_str());
            return RGY_ERR_FILE_OPEN;
        }
    }
    return RGY_ERR_NONE;
}

#pragma warning(push)
#pragma warning(disable: 4100)

RGY_ERR VCECore::createDecoder(VCEParam *prm, amf::AMFComponentPtr& decoder) {
    const auto inputCodec = m_pFileReader->getInputCodec();
    if (inputCodec == RGY_CODEC_UNKNOWN) {
        PrintMes(RGY_LOG_DEBUG, _T("decoder not required.\n"));
        return RGY_ERR_NONE;
    }
    auto codec_uvd_name = codec_rgy_to_dec(inputCodec);
    if (codec_uvd_name == nullptr) {
        PrintMes(RGY_LOG_ERROR, _T("Input codec \"%s\" not supported.\n"), CodecToStr(inputCodec).c_str());
        return RGY_ERR_UNSUPPORTED;
    }
    if (prm->input.csp == RGY_CSP_P010) {
        codec_uvd_name = codec_rgy_to_dec_10bit(inputCodec);
        if (codec_uvd_name == nullptr) {
            PrintMes(RGY_LOG_ERROR, _T("\"%s\" not supported for high bit depth decoding.\n"), CodecToStr(inputCodec).c_str());
            return RGY_ERR_UNSUPPORTED;
        }
    }
    PrintMes(RGY_LOG_DEBUG, _T("decoder: use codec \"%s\".\n"), wstring_to_tstring(codec_uvd_name).c_str());
    auto res = m_pFactory->CreateComponent(m_dev->context(), codec_uvd_name, &decoder);
    if (res != AMF_OK) {
        PrintMes(RGY_LOG_ERROR, _T("Failed to create decoder context: %s\n"), AMFRetString(res));
        return err_to_rgy(res);
    }
    PrintMes(RGY_LOG_DEBUG, _T("created decoder context.\n"));

    // 以前はPre-analysis併用時の停止を明示的なDuplicateで回避し、SurfaceCopyのメモリ確保エラーを避けていた。
    // AV1ではDuplicateだけだとAMF_DECODER_NO_FREE_SURFACESで停止するため、SurfaceCopyも再度有効にした。
    // 下流へ独立したサーフェスを渡すQueryOutput後のDuplicateも維持する。
    decoder->SetProperty(AMF_VIDEO_DECODER_SURFACE_COPY, true);

    decoder->SetProperty(AMF_VIDEO_DECODER_ENABLE_SMART_ACCESS_VIDEO, prm->smartAccessVideo);

    //RGY_CODEC_VC1のときはAMF_TS_SORTを選択する必要がある
    const AMF_TIMESTAMP_MODE_ENUM timestamp_mode = (inputCodec == RGY_CODEC_VC1) ? AMF_TS_SORT : AMF_TS_PRESENTATION;
    if (AMF_OK != (res = decoder->SetProperty(AMF_TIMESTAMP_MODE, amf_int64(timestamp_mode)))) {
        PrintMes(RGY_LOG_ERROR, _T("Failed to set deocder: %s\n"), AMFRetString(res));
        return err_to_rgy(res);
    }
    RGYBitstream header = RGYBitstreamInit();
    auto ret = m_pFileReader->GetHeader(&header);
    if (ret != RGY_ERR_NONE) {
        PrintMes(RGY_LOG_ERROR, _T("Failed to get video header: %s\n"), get_err_mes(ret));
        return ret;
    }
    PrintMes(RGY_LOG_DEBUG, _T("set codec header to decoder: %d bytes.\n"), header.size());

    if (header.size() > 0) {
        amf::AMFBufferPtr buffer;
        res = m_dev->context()->AllocBuffer(amf::AMF_MEMORY_HOST, header.size(), &buffer);
        if (res != AMF_OK) {
            PrintMes(RGY_LOG_ERROR, _T("Failed to allocate %s decoder extradata buffer (%llu bytes): %s.\n"),
                CodecToStr(inputCodec).c_str(), (unsigned long long)header.size(), AMFRetString(res));
            return err_to_rgy(res);
        }
        if (!buffer || buffer->GetNative() == nullptr) {
            PrintMes(RGY_LOG_ERROR, _T("%s decoder extradata buffer is null (%llu bytes).\n"),
                CodecToStr(inputCodec).c_str(), (unsigned long long)header.size());
            return RGY_ERR_NULL_PTR;
        }
        memcpy(buffer->GetNative(), header.data(), header.size());
        if (AMF_OK != (res = decoder->SetProperty(AMF_VIDEO_DECODER_EXTRADATA, amf::AMFVariant(buffer)))) {
            PrintMes(RGY_LOG_ERROR, _T("Failed to set %s decoder extradata (%llu bytes): %s.\n"),
                CodecToStr(inputCodec).c_str(), (unsigned long long)header.size(), AMFRetString(res));
            return err_to_rgy(res);
        }
    }

    PrintMes(RGY_LOG_DEBUG, _T("initialize %s decoder: %dx%d, %s.\n"),
        CodecToStr(inputCodec).c_str(), prm->input.srcWidth, prm->input.srcHeight,
        wstring_to_tstring(m_pTrace->SurfaceGetFormatName(csp_rgy_to_enc(prm->input.csp))).c_str());
    if (AMF_OK != (res = decoder->Init(csp_rgy_to_enc(prm->input.csp), prm->input.srcWidth, prm->input.srcHeight))) {
        PrintMes(RGY_LOG_ERROR, _T("Failed to init %s decoder (%s %dx%d): %s\n"), CodecToStr(inputCodec).c_str(),
            wstring_to_tstring(m_pTrace->SurfaceGetFormatName(csp_rgy_to_enc(prm->input.csp))).c_str(), prm->input.srcWidth, prm->input.srcHeight,
            AMFRetString(res));
        return err_to_rgy(res);
    }
    PrintMes(RGY_LOG_DEBUG, _T("Initialized decoder.\n"));
    if (inputCodec == RGY_CODEC_H264 || inputCodec == RGY_CODEC_HEVC) {
        amf_int64 dpbSize = 0;
        amf_int64 poolSize = 0;
        const auto dpbResult = decoder->GetProperty(AMF_VIDEO_DECODER_DPB_SIZE, &dpbSize);
        const auto poolResult = decoder->GetProperty(AMF_VIDEO_DECODER_SURFACE_POOL_SIZE, &poolSize);
        // AMF は Init 時に SPS を解析し、H.264 の max_num_ref_frames / VUI の
        // max_dec_frame_buffering、または HEVC の sps_max_dec_pic_buffering に基づく値を公開する。
        // Init 前の値は仮値の 1。ヘッダがない、または読み取れない場合は仕様上限の 16 面を使用する。
        static const amf_int64 MAX_DECODER_DPB_SIZE = 16;
        const amf_int64 streamDpbSize = (header.size() > 0 && dpbResult == AMF_OK && dpbSize > 0 && dpbSize <= MAX_DECODER_DPB_SIZE)
            ? dpbSize : MAX_DECODER_DPB_SIZE;
        // asyncdepth 3、各タスクの出力キュー (上限 1 でも一時的に 2 枚)、
        // デコーダ出力の Duplicate と VPP/エンコーダへの受け渡しで保持する面の余裕。
        // 8 面では参照 12 枚の H.264 が停止し、12 面では完走することを実機で確認した。
        static const amf_int64 PIPELINE_DECODER_SURFACES = 12;
        const amf_int64 requestedPoolSize = streamDpbSize + PIPELINE_DECODER_SURFACES;
        PrintMes(RGY_LOG_DEBUG, _T("Decoder surface pool: DPB=%lld (%s), current=%lld (%s), required=%lld.\n"),
            (long long)dpbSize, AMFRetString(dpbResult), (long long)poolSize, AMFRetString(poolResult), (long long)requestedPoolSize);
        if (poolResult != AMF_OK || poolSize < requestedPoolSize) {
            // 初期化後の SetProperty は成功を返してもプールを作り直さないため、いったん破棄して再初期化する。
            if (AMF_OK != (res = decoder->Terminate())) {
                PrintMes(RGY_LOG_ERROR, _T("Failed to terminate decoder before resizing the surface pool: %s\n"), AMFRetString(res));
                return err_to_rgy(res);
            }
            if (AMF_OK != (res = decoder->SetProperty(AMF_VIDEO_DECODER_SURFACE_POOL_SIZE, requestedPoolSize))) {
                PrintMes(RGY_LOG_ERROR, _T("Failed to set decoder surface pool size: %s\n"), AMFRetString(res));
                return err_to_rgy(res);
            }
            if (AMF_OK != (res = decoder->Init(csp_rgy_to_enc(prm->input.csp), prm->input.srcWidth, prm->input.srcHeight))) {
                PrintMes(RGY_LOG_ERROR, _T("Failed to reinitialize decoder with %lld surfaces: %s\n"),
                    (long long)requestedPoolSize, AMFRetString(res));
                return err_to_rgy(res);
            }
            PrintMes(RGY_LOG_DEBUG, _T("Decoder surface pool resized to %lld.\n"), (long long)requestedPoolSize);
        }
    }
    return RGY_ERR_NONE;
}

RGY_ERR VCECore::tryDecode(amf::AMFComponentPtr& decoder) {
    auto sts = RGY_ERR_NONE;
    RGYBitstream bitstream = RGYBitstreamInit();
    for (int i = 0; i < 1000; i++) {
        sts = m_pFileReader->GetNextBitstreamNoDelete(&bitstream, i);
        if (sts != RGY_ERR_NONE && sts != RGY_ERR_MORE_DATA) {
            return sts;
        }
        amf::AMFBufferPtr pictureBuffer;
        if (sts == RGY_ERR_NONE) {
            auto ar = m_dev->context()->AllocBuffer(amf::AMF_MEMORY_HOST, bitstream.size(), &pictureBuffer);
            if (ar != AMF_OK) {
                return err_to_rgy(ar);
            }
            memcpy(pictureBuffer->GetNative(), bitstream.data(), bitstream.size());
            pictureBuffer->SetDuration(bitstream.duration());
            pictureBuffer->SetPts(bitstream.pts());
        }
        bitstream.setSize(0);
        bitstream.setOffset(0);
        if (pictureBuffer || sts == RGY_ERR_MORE_BITSTREAM /*EOFの場合はDrainを送る*/) {
            auto ar = AMF_OK;
            do {
                if (sts == RGY_ERR_MORE_BITSTREAM) {
                    ar = decoder->Drain();
                } else {
                    try {
                        ar = decoder->SubmitInput(pictureBuffer);
                    } catch (...) {
                        //PrintMes(RGY_LOG_ERROR, _T("ERROR: Unexpected error while submitting bitstream to decoder.\n"));
                        ar = AMF_UNEXPECTED;
                    }
                }
                if (ar == AMF_NEED_MORE_INPUT) {
                    break;
                } else if (ar == AMF_RESOLUTION_CHANGED || ar == AMF_RESOLUTION_UPDATED) {
                    //PrintMes(RGY_LOG_ERROR, _T("ERROR: Resolution changed during decoding.\n"));
                    break;
                } else if (ar == AMF_INPUT_FULL || ar == AMF_DECODER_NO_FREE_SURFACES) {
                    std::this_thread::sleep_for(std::chrono::milliseconds(1));
                    break;
                } else if (ar == AMF_REPEAT) {
                    continue; // データはまだ使用されていないので、再度呼び出し
                } else {
                    break;
                }
            } while (true);
            if (   ar != AMF_OK
                && ar != AMF_NEED_MORE_INPUT
                && ar != AMF_INPUT_FULL
                && ar != AMF_DECODER_NO_FREE_SURFACES) {
                //PrintMes(RGY_LOG_ERROR, _T("ERROR: Unexpected error while submitting bitstream to decoder: %s.\n"), get_err_mes(err_to_rgy(ar)));
                return err_to_rgy(ar);
            }
            for (;;) {
                amf::AMFDataPtr data;
                try {
                    ar = decoder->QueryOutput(&data);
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
                if (ar == AMF_OK) {
                    if (data != nullptr) {
                        return RGY_ERR_NONE;
                    }
                    break;
                }
                if (ar != AMF_OK) break;
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
            if (ar == AMF_EOF || m_state == RGY_STATE_EOF) {
                sts = RGY_ERR_MORE_BITSTREAM;
            } else if (ar != AMF_OK) {
                sts = err_to_rgy(ar); m_state = RGY_STATE_ERROR;
                PrintMes(RGY_LOG_ERROR, _T("Failed to load input frame: %s.\n"), get_err_mes(sts));
                return sts;
            }
        }
    }
    return sts;
}

RGY_ERR VCECore::initDecoder(VCEParam *prm) {
    if (m_backend == VCEBackend::VAAPI) {
#if ENABLE_VAAPI && ENABLE_AVSW_READER
        const auto inputCodec = m_pFileReader->getInputCodec();
        if (inputCodec == RGY_CODEC_UNKNOWN) {
            return RGY_ERR_NONE;
        }
        auto avswreader = std::dynamic_pointer_cast<RGYInputAvcodec>(m_pFileReader);
        if (avswreader == nullptr) {
            PrintMes(RGY_LOG_ERROR, _T("Failed to initialize VA-API hw decoder, unknown reader type.\n"));
            return RGY_ERR_UNSUPPORTED;
        }
        if (m_dev == nullptr) {
            PrintMes(RGY_LOG_ERROR, _T("Failed to initialize VA-API hw decoder, device is not selected.\n"));
            return RGY_ERR_DEVICE_NOT_FOUND;
        }
        // --avhw で開いた読み込みは、出力の色空間がデコーダの出力形式 (P010 など) になっていて、
        // initReaders() でそれが prm->input.csp にも書き戻されている。
        // VA の hwaccel はダウンロード後に avsw と同じ経路を通るので、色空間も avsw と同じ決め方 (initInput() と同じ) にし、
        // 切り替えたあとの読み込みの出力の色空間を prm->input.csp に反映する。
        // (そのままだと、HEVC Main10 → 8bit のときに OpenCL での色変換が必要になり、OpenCL がないと失敗する)
        const auto initSWDecoder = [&](AVBufferRef *hwdevice) {
            const bool useInputCspForDeint = prm->vpp.deintCsp == VppDeintCsp::Input && hasVppDeinterlacer(prm, true);
            avswreader->setPreferredOutputCsp(useInputCspForDeint ? RGY_CSP_NA : GetEncoderCSP(prm));
            // libdav1d には VA-API の hw config がないため、AV1 の明示 HW デコードには FFmpeg 標準デコーダを使う。
            const auto decoderName = (hwdevice && inputCodec == RGY_CODEC_AV1) ? _T("av1") : _T("");
            const auto& crop = prm->input.crop.e;
            const bool directCandidate = hwdevice && prm->outputDepth <= 8 && !prm->common.metric.enabled()
                && crop.left == 0 && crop.right == 0 && crop.up == 0 && crop.bottom == 0
                && prm->common.adaptResolution.first == 0 && prm->common.adaptResolution.second == 0;
            // FFmpegのDPB確保分とは別に、入力プール6面、VAエンコーダのasync_depth 2面、
            // Bフレームの保持分と、タスク間で一時的に参照が重なる4面を追加する。
            const int extraHWFrames = directCandidate ? 6 + 2 + std::max(0, prm->bframes.value_or(0)) + 4 : 0;
            const auto err = (hwdevice) ? avswreader->initSWVideoDecoder(decoderName, hwdevice, AV_HWDEVICE_TYPE_VAAPI, extraHWFrames) : avswreader->initSWVideoDecoder(_T(""));
            if (err == RGY_ERR_NONE) {
                prm->input.csp = m_pFileReader->GetInputFrameInfo().csp;
            }
            return err;
        };
        // VA の hwaccel はデコード後の転送が遅く、avsw より遅い (設計書 17.8)。
        // また Polaris の MPEG-2 では映像の乱れと GPU reset が起きたため、明示指定がなければ avsw を使う。
        if (!m_inputAvhwExplicit) {
            PrintMes(RGY_LOG_INFO, _T("VA-API hw decode is used only with --avhw, using sw decoder for %s.\n"), CodecToStr(inputCodec).c_str());
            return initSWDecoder(nullptr);
        }
        const auto inputInfo = m_pFileReader->GetInputFrameInfo();
        const auto& decCaps = m_dev->getHWDecCodecCsp(false);
        const auto codecCaps = decCaps.find(inputCodec);
        const bool supported = inputInfo.csp >= 0 && inputInfo.csp < RGY_CSP_COUNT
            && codecCaps != decCaps.end()
            && std::find(codecCaps->second.begin(), codecCaps->second.end(), inputInfo.csp) != codecCaps->second.end();
        if (!supported) {
            PrintMes(RGY_LOG_ERROR, _T("VA-API device #%d (%s) does not support %s %s decoding.\n"),
                m_dev->id(), m_dev->name().c_str(), CodecToStr(inputCodec).c_str(),
                inputInfo.csp >= 0 && inputInfo.csp < RGY_CSP_COUNT ? RGY_CSP_NAMES[inputInfo.csp] : _T("unknown CSP"));
            return RGY_ERR_UNSUPPORTED;
        }
        if (m_dev->va() == nullptr || m_dev->va()->hwdevice() == nullptr) {
            PrintMes(RGY_LOG_ERROR, _T("Failed to get VA-API device for input decoding.\n"));
            return RGY_ERR_DEVICE_LOST;
        }
        return initSWDecoder(m_dev->va()->hwdevice());
#else
        return RGY_ERR_NONE;
#endif
    }
#if ENABLE_AVSW_READER
    if (m_pFileReader->getInputCodec() != RGY_CODEC_UNKNOWN) {
        amf::AMFComponentPtr testDecoder;
        auto err = createDecoder(prm, testDecoder);
        if (err != RGY_ERR_NONE) {
            PrintMes(RGY_LOG_ERROR, _T("Failed to create decoder.\n"));
            return err;
        }
        if (testDecoder) {
#if !defined(_WIN32) && !defined(_WIN64)
            amf_int64 decoderDpbSize = 0;
            if (m_pFileReader->getInputCodec() == RGY_CODEC_H264
                && testDecoder->GetProperty(AMF_VIDEO_DECODER_DPB_SIZE, &decoderDpbSize) == AMF_OK
                && decoderDpbSize >= 16) {
                // Linux の AMF/Vulkan デコーダは、最大 DPB 16 面の H.264 で
                // プールを 32 面に増やしてもドライバ内で SIGSEGV になる実例がある。
                PrintMes(RGY_LOG_WARN, _T("AMF H.264 decoder with %lld reference surfaces is unstable on Linux, switching to sw decoder.\n"),
                    (long long)decoderDpbSize);
                auto avswreader = std::dynamic_pointer_cast<RGYInputAvcodec>(m_pFileReader);
                if (avswreader == nullptr) {
                    return RGY_ERR_UNSUPPORTED;
                }
                return avswreader->initSWVideoDecoder(_T(""));
            }
#endif
            err = tryDecode(testDecoder);
            if (err != RGY_ERR_NONE) {
                PrintMes(RGY_LOG_WARN, _T("Failed to try hw decoder, switching to sw decoder.\n"));
                auto avswreader = std::dynamic_pointer_cast<RGYInputAvcodec>(m_pFileReader);
                if (avswreader == nullptr) {
                    PrintMes(RGY_LOG_ERROR, _T("Failed to switch to sw decoder, unknown reader type.\n"));
                    return err;
                }
                return avswreader->initSWVideoDecoder(_T(""));
            }
            // 試験用デコーダのプールを解放してから、本番用デコーダを確保する。
            testDecoder = nullptr;
        }
    }
    auto err = createDecoder(prm, m_pDecoder);
    if (err != RGY_ERR_NONE) {
        PrintMes(RGY_LOG_ERROR, _T("Failed to create decoder.\n"));
        return err;
    }
    return RGY_ERR_NONE;
#else
    return RGY_ERR_NONE;
#endif
}
#pragma warning(pop)

#define ENABLE_VPPAMF 1

RGY_ERR VCECore::createOpenCLCopyFilterForPreVideoMetric(const VCEParam *prm) {
    std::unique_ptr<RGYFilter> filterCrop(new RGYFilterCspCrop(m_dev->cl()));
    std::shared_ptr<RGYFilterParamCrop> param(new RGYFilterParamCrop());
    param->frameOut = RGYFrameInfo(m_encWidth, m_encHeight, GetEncoderCSP(prm), GetEncoderBitdepth(prm), m_picStruct, RGY_MEM_TYPE_GPU_IMAGE);
    param->frameIn = param->frameOut;
    param->frameIn.bitdepth = RGY_CSP_BIT_DEPTH[param->frameIn.csp];
    param->baseFps = m_encFps;
    param->bOutOverwrite = false;
    auto sts = filterCrop->init(param, m_pLog);
    if (sts != RGY_ERR_NONE) {
        return sts;
    }
    //登録
    std::vector<std::unique_ptr<RGYFilter>> filters;
    filters.push_back(std::move(filterCrop));
    if (m_vpFilters.size() > 0) {
        PrintMes(RGY_LOG_ERROR, _T("Unknown error, not expected that m_vpFilters has size.\n"));
        return RGY_ERR_UNDEFINED_BEHAVIOR;
    }
    m_vpFilters.push_back(VppVilterBlock(filters));
    return RGY_ERR_NONE;
}

RGY_ERR VCECore::initFilters(VCEParam *inputParam) {
    m_clFilterBypassForResChange = false;   // 再入時に前回の判定を持ち越さないようここでリセットする(実際に立てるのはInitFiltersCreateVppList())
    //hwデコーダの場合、cropを入力時に行っていない
    // 逆にavsw(getInputCodec() == RGY_CODEC_UNKNOWN)ではリーダー側でcrop済みのため、以降のinputFrameはcrop適用後のサイズになる
    // PipelineTaskInput::getReaderOutputResolution()がcropを差し引いた値を返すのはこれと対になっている
    const bool cropRequired = cropEnabled(inputParam->input.crop)
        && m_pFileReader->getInputCodec() != RGY_CODEC_UNKNOWN;

    RGYFrameInfo inputFrame;
    inputFrame.width = inputParam->input.srcWidth;
    inputFrame.height = inputParam->input.srcHeight;
    inputFrame.csp = inputParam->input.csp;
    inputFrame.bitdepth = RGY_CSP_BIT_DEPTH[inputFrame.csp];
    const int croppedWidth = inputFrame.width - inputParam->input.crop.e.left - inputParam->input.crop.e.right;
    const int croppedHeight = inputFrame.height - inputParam->input.crop.e.bottom - inputParam->input.crop.e.up;
    if (!cropRequired) {
        //入力時にcrop済み
        inputFrame.width = croppedWidth;
        inputFrame.height = croppedHeight;
    }
    if (m_pFileReader->getInputCodec() != RGY_CODEC_UNKNOWN) {
        inputFrame.mem_type = RGY_MEM_TYPE_GPU_IMAGE;
    }
    m_encFps = rgy_rational<int>(inputParam->input.fpsN, inputParam->input.fpsD);

    // raw出力はAMFエンコーダへ渡さないため、最終段だけ指定bit depthのplanar形式へ変換する。
    // 入力・AMF処理用のGetEncoderCSP()はNV12/P010のまま維持し、AMFが扱えないplanar形式を渡さない。
    const int outputBitdepth = GetEncoderBitdepth(inputParam);
    auto filterOutputCsp = GetEncoderCSP(inputParam);
    if (inputParam->codec == RGY_CODEC_RAW) {
        switch (outputBitdepth) {
        case 8:  break; // そのまま
        case 9:  filterOutputCsp = RGY_CSP_YV12_09; break;
        case 10: filterOutputCsp = RGY_CSP_YV12_10; break;
        case 12: filterOutputCsp = RGY_CSP_YV12_12; break;
        case 14: filterOutputCsp = RGY_CSP_YV12_14; break;
        case 16: filterOutputCsp = RGY_CSP_YV12_16; break;
        default:
            PrintMes(RGY_LOG_ERROR, _T("Unsupported raw output bit depth: %d.\n"), outputBitdepth);
            return RGY_ERR_UNSUPPORTED;
        }
    }
    const bool cspConvRequired = inputFrame.csp != filterOutputCsp;

    m_encWidth = croppedWidth;
    m_encHeight = croppedHeight;
    //リサイザの出力すべきサイズ
    int resizeWidth = 0;
    int resizeHeight = 0;

    //指定のリサイズがあればそのサイズに設定する
    if (inputParam->input.dstWidth > 0 && inputParam->input.dstHeight > 0) {
        m_encWidth = resizeWidth = inputParam->input.dstWidth;
        m_encHeight = resizeHeight = inputParam->input.dstHeight;
        if (inputParam->vpp.pad.enable) {
            resizeWidth -= (inputParam->vpp.pad.right + inputParam->vpp.pad.left);
            resizeHeight -= (inputParam->vpp.pad.bottom + inputParam->vpp.pad.top);
        }
    }
    RGY_VPP_RESIZE_TYPE resizeRequired = RGY_VPP_RESIZE_TYPE_NONE;
    if (resizeWidth > 0 && resizeHeight > 0) {
        resizeRequired = getVppResizeType(inputParam->vpp.resize_algo);
        if (resizeRequired == RGY_VPP_RESIZE_TYPE_UNKNOWN) {
            PrintMes(RGY_LOG_ERROR, _T("Unknown resize type.\n"));
            return RGY_ERR_INVALID_VIDEO_PARAM;
        }
    }
    //picStructの設定
    //m_stPicStruct = picstruct_rgy_to_enc(inputParam->input.picstruct);
    //if (inputParam->vpp.deinterlace != cudaVideoDeinterlaceMode_Weave) {
    //    m_stPicStruct = NV_ENC_PIC_STRUCT_FRAME;
    //} else if (inputParam->vpp.afs.enable || inputParam->vpp.nnedi.enable || inputParam->vpp.yadif.enable) {
    //    m_stPicStruct = NV_ENC_PIC_STRUCT_FRAME;
    //}
    //インタレ解除の個数をチェック
    const auto deinterlacer = countVppDeinterlacer(inputParam, true);
    if (deinterlacer >= 2) {
        PrintMes(RGY_LOG_ERROR, _T("Activating 2 or more deinterlacer is not supported.\n"));
        return RGY_ERR_UNSUPPORTED;
    }
    //vpp-rffの制約事項
    if (inputParam->vpp.rff.enable) {
        if (trim_active(&m_trimParam)) {
            PrintMes(RGY_LOG_ERROR, _T("vpp-rff cannot be used with trim.\n"));
            return RGY_ERR_UNSUPPORTED;
        }
        auto pAVCodecReader = std::dynamic_pointer_cast<RGYInputAvcodec>(m_pFileReader);
        if (pAVCodecReader == nullptr
            || m_pFileReader->getInputCodec() != RGY_CODEC_UNKNOWN) {
            PrintMes(RGY_LOG_ERROR, _T("vpp-rff can only be used with avsw reader.\n"));
            return RGY_ERR_UNSUPPORTED;
        }
    }

    //VUI情報
    auto VuiFiltered = inputParam->input.vui;


    m_vpFilters.clear();

    const auto VCE_AMF_GPU_IMAGE = RGY_MEM_TYPE_GPU_IMAGE;

    //OpenCLが使用できない場合
    if (!m_dev->cl() && cspConvRequired) {
        PrintMes(RGY_LOG_ERROR, _T("Cannot continue as OpenCL is disabled, but csp conversion required!\n"));
        return RGY_ERR_UNSUPPORTED;
    }
    if (!m_dev->cl() && resizeRequired == RGY_VPP_RESIZE_TYPE_OPENCL) {
        PrintMes(RGY_LOG_ERROR, _T("Cannot continue as OpenCL is disabled, but OpenCL resize requested!\n"));
        return RGY_ERR_UNSUPPORTED;
    }
    if (resizeRequired != RGY_VPP_RESIZE_TYPE_NONE
        && !m_dev->cl() && !m_dev->getFilterCaps(AMFHQScaler)) {
        PrintMes(RGY_LOG_WARN, _T("HQScaler and OpenCL both unavailable, cannot enable resize!\n"));
        return RGY_ERR_UNSUPPORTED;
    }

    if (inputParam->common.hdr10plusGen && !m_dev->cl()) {
        PrintMes(RGY_LOG_ERROR, _T("--dhdr10-gen requires OpenCL.\n"));
        return RGY_ERR_UNSUPPORTED;
    }
    std::vector<VppType> filterPipeline = InitFiltersCreateVppList(inputParam, cspConvRequired, cropRequired, resizeRequired);
    if (filterPipeline.size() == 0) {
        PrintMes(RGY_LOG_DEBUG, _T("No filters required.\n"));
        return RGY_ERR_NONE;
    }
    const auto clfilterCount = std::count_if(filterPipeline.begin(), filterPipeline.end(), [](VppType type) { return getVppFilterType(type) == VppFilterType::FILTER_OPENCL; });
    if (!m_dev->cl() && clfilterCount > 0) {
        PrintMes(RGY_LOG_ERROR, _T("Cannot continue as OpenCL is disabled, but OpenCL filter required!\n"));
        return RGY_ERR_UNSUPPORTED;
    }
    //読み込み時のcrop
    sInputCrop *inputCrop = (cropRequired) ? &inputParam->input.crop : nullptr;
    const auto resize = std::make_pair(resizeWidth, resizeHeight);
    const auto inputSurfaceCsp = inputFrame.csp;
    const auto inputSurfaceBitdepth = inputFrame.bitdepth;
    const bool useInputCspForDeint = inputParam->vpp.deintCsp == VppDeintCsp::Input && hasVppDeinterlacer(inputParam, true);
    const bool delayCspConvForDeint = useInputCspForDeint && cspConvRequired;
    bool outputCspConverted = !delayCspConvForDeint;
    auto targetSurfaceCsp = [&]() {
        return outputCspConverted ? filterOutputCsp : inputSurfaceCsp;
    };
    auto targetSurfaceBitdepth = [&]() {
        return outputCspConverted ? GetEncoderBitdepth(inputParam) : inputSurfaceBitdepth;
    };

    std::vector<std::unique_ptr<RGYFilter>> vppOpenCLFilters;
    auto addOpenCLCopyFilter = [&](std::vector<std::unique_ptr<RGYFilter>>& filters, const bool normalizedToOpenCL, const RGY_CSP targetCsp, const int targetBitdepth, const RGY_MEM_TYPE frameInMemType, const RGY_MEM_TYPE frameOutMemType, const bool applyInputCrop) -> RGY_ERR {
        auto filterCrop = std::make_unique<RGYFilterCspCrop>(m_dev->cl());
        shared_ptr<RGYFilterParamCrop> param(new RGYFilterParamCrop());
        param->frameIn = inputFrame;
        param->frameOut = inputFrame;
        param->frameOut.csp = normalizedToOpenCL ? getOpenCLFilterCsp(targetCsp) : targetCsp;
        param->frameOut.bitdepth = normalizedToOpenCL ? RGY_CSP_BIT_DEPTH[param->frameOut.csp] : targetBitdepth;
        // OpenCLブロックの出口で上位詰めの出力を指定精度に丸める。
        if (!normalizedToOpenCL && cspShiftUsed(targetCsp) && targetBitdepth > 0) {
            param->outShift = std::max(0, RGY_CSP_BIT_DEPTH[targetCsp] - targetBitdepth);
        }
        if (applyInputCrop && inputCrop) {
            param->crop = *inputCrop;
            inputCrop = nullptr;
        }
        param->baseFps = m_encFps;
        param->frameIn.mem_type = frameInMemType;
        param->frameOut.mem_type = frameOutMemType;
        param->bOutOverwrite = false;
        auto sts = filterCrop->init(param, m_pLog);
        if (sts != RGY_ERR_NONE) {
            return sts;
        }
        inputFrame = param->frameOut;
        m_encFps = param->baseFps;
        filters.push_back(std::move(filterCrop));
        return RGY_ERR_NONE;
    };
    for (size_t i = 0; i < filterPipeline.size(); i++) {
        const VppFilterType ftype0 = (i >= 1)                      ? getVppFilterType(filterPipeline[i-1]) : VppFilterType::FILTER_NONE;
        const VppFilterType ftype1 =                                 getVppFilterType(filterPipeline[i+0]);
        const VppFilterType ftype2 = (i+1 < filterPipeline.size()) ? getVppFilterType(filterPipeline[i+1]) : VppFilterType::FILTER_NONE;
        if (ftype1 == VppFilterType::FILTER_AMF) {
#if ENABLE_VPPAMF
            auto [err, vppamf] = AddFilterAMF(inputFrame, filterPipeline[i], inputParam, inputCrop, resize, VuiFiltered);
            inputCrop = nullptr;
            if (err != RGY_ERR_NONE) {
                return err;
            }
            if (vppamf) {
                m_vpFilters.push_back(VppVilterBlock(vppamf));
            }
#endif
        } else if (ftype1 == VppFilterType::FILTER_OPENCL) {
            const bool delayedCspConv = delayCspConvForDeint && filterPipeline[i] == VppType::CL_CROP && i > 0 && !outputCspConverted;
            if (delayedCspConv) {
                outputCspConverted = true;
            }
            if (ftype0 != VppFilterType::FILTER_OPENCL || filterPipeline[i] == VppType::CL_CROP) { // 前のfilterがOpenCLでない場合、変換が必要
                const auto frameInMemType = (delayedCspConv) ? RGY_MEM_TYPE_GPU : (m_backend == VCEBackend::VAAPI ? RGY_MEM_TYPE_CPU : VCE_AMF_GPU_IMAGE);
                auto sts = addOpenCLCopyFilter(vppOpenCLFilters, true, targetSurfaceCsp(), targetSurfaceBitdepth(), frameInMemType, RGY_MEM_TYPE_GPU, !delayedCspConv);
                if (sts != RGY_ERR_NONE) {
                    return sts;
                }
            }
            if (filterPipeline[i] != VppType::CL_CROP) {
                int instanceIdx = 0;
                for (size_t j = 0; j < i; j++) if (filterPipeline[j] == filterPipeline[i]) instanceIdx++;
                auto err = AddFilterOpenCL(vppOpenCLFilters, inputFrame, filterPipeline[i], inputParam, inputCrop, resize, VuiFiltered, instanceIdx);
                if (err != RGY_ERR_NONE) {
                    return err;
                }
            }
            if (ftype2 != VppFilterType::FILTER_OPENCL) { // 次のfilterがOpenCLでない場合、変換が必要
                bool amfHostOutput = false;
#if defined(__linux__)
                // LinuxのAMFエンコーダへはHOSTで渡し、AMF内部の同期DtoHを避ける。
                // AMFフィルタ間の転送とraw出力には従来の経路を使う。
                amfHostOutput = m_backend == VCEBackend::AMF && ftype2 == VppFilterType::FILTER_NONE
                    && inputParam->codec != RGY_CODEC_RAW && inputParam->codec != RGY_CODEC_AVCODEC;
#endif
                const auto frameOutMemType = (m_backend == VCEBackend::VAAPI || amfHostOutput) ? RGY_MEM_TYPE_GPU : VCE_AMF_GPU_IMAGE;
                auto sts = addOpenCLCopyFilter(vppOpenCLFilters, false, targetSurfaceCsp(), targetSurfaceBitdepth(), RGY_MEM_TYPE_GPU, frameOutMemType, false);
                if (sts != RGY_ERR_NONE) {
                    return sts;
                }
                if (m_backend == VCEBackend::VAAPI || amfHostOutput) {
                    sts = addOpenCLCopyFilter(vppOpenCLFilters, false, targetSurfaceCsp(), targetSurfaceBitdepth(), RGY_MEM_TYPE_GPU, RGY_MEM_TYPE_CPU, false);
                    if (sts != RGY_ERR_NONE) return sts;
                }
                // ブロックに追加する
                m_vpFilters.push_back(VppVilterBlock(vppOpenCLFilters));
                vppOpenCLFilters.clear();
            }
        } else {
            PrintMes(RGY_LOG_ERROR, _T("Unsupported vpp filter type.\n"));
            return RGY_ERR_UNSUPPORTED;
        }
    }

    if (inputParam->vpp.checkPerformance) {
        for (auto& block : m_vpFilters) {
            if (block.type == VppFilterType::FILTER_OPENCL) {
                for (auto& filter : block.vppcl) {
                    filter->setCheckPerformance(inputParam->vpp.checkPerformance);
                }
            }
        }
    }

    m_encWidth  = inputFrame.width;
    m_encHeight = inputFrame.height;
    m_picStruct = inputFrame.picstruct;
    // 色変換フィルタを通った後のVUIでautoを解決し、実際の出力画像と一致させる。
    m_encVUI = inputParam->common.out_vui;
    m_encVUI.apply_auto(VuiFiltered, m_encHeight);
    m_encVUI.setDescriptPreset();
    return RGY_ERR_NONE;
}

// デバイスに依存する置換より前の列挙を、通常経路とpreviewの履歴判定で共有する。
std::vector<VppType> VCECore::CreateVppFilterOrder(const VCEParam *inputParam, const bool cspConvRequired, const bool cropRequired, const RGY_VPP_RESIZE_TYPE resizeRequired) {
    std::vector<VppType> filterPipeline;
    filterPipeline.reserve((size_t)VppType::CL_MAX);
    const bool useInputCspForDeint = inputParam->vpp.deintCsp == VppDeintCsp::Input && hasVppDeinterlacer(inputParam, true);
    const bool delayCspConvForDeint = useInputCspForDeint && cspConvRequired;

    auto addColorspaceFilters = [&]() {
        if (inputParam->vpp.colorspace.enable) {
#if 0
            bool requireOpenCL = inputParam->vpp.colorspace.hdr2sdr.tonemap != HDR2SDR_DISABLED || inputParam->vpp.colorspace.lut3d.table_file.length() > 0;
            if (!requireOpenCL) {
                auto currentVUI = inputParam->input.vui;
                for (size_t i = 0; i < inputParam->vpp.colorspace.convs.size(); i++) {
                    auto conv_from = inputParam->vpp.colorspace.convs[i].from;
                    auto conv_to = inputParam->vpp.colorspace.convs[i].to;
                    if (conv_from.chromaloc != conv_to.chromaloc
                        || conv_from.colorprim != conv_to.colorprim
                        || conv_from.transfer != conv_to.transfer) {
                        requireOpenCL = true;
                    } else if (conv_from.matrix != conv_to.matrix
                        && (conv_from.matrix != RGY_MATRIX_ST170_M && conv_from.matrix != RGY_MATRIX_BT709)
                        && (conv_to.matrix != RGY_MATRIX_ST170_M && conv_to.matrix != RGY_MATRIX_BT709)) {
                        requireOpenCL = true;
                    }
                }
            }
            filterPipeline.push_back((requireOpenCL) ? VppType::CL_COLORSPACE : VppType::AMF_COLORSPACE);
#else
            filterPipeline.push_back(VppType::CL_COLORSPACE);
#endif
        }
        if (inputParam->vpp.libplacebo_tonemapping.enable) filterPipeline.push_back(VppType::CL_LIBPLACEBO_TONEMAP);
    };

    if ((cspConvRequired && !delayCspConvForDeint) || cropRequired) filterPipeline.push_back(VppType::CL_CROP);
    if (!useInputCspForDeint) {
        addColorspaceFilters();
    }
    if (inputParam->vpp.rff.enable)           filterPipeline.push_back(VppType::CL_RFF);
    if (inputParam->vpp.delogo.enable)        filterPipeline.push_back(VppType::CL_DELOGO);
    if (inputParam->vpp.afs.enable)           filterPipeline.push_back(VppType::CL_AFS);
    if (inputParam->vpp.nnedi.enable)         filterPipeline.push_back(VppType::CL_NNEDI);
    if (inputParam->vpp.nnediUpscale.enable)  filterPipeline.push_back(VppType::CL_NNEDI_UPSCALE);
    if (inputParam->vpp.rtgmc.enable)         filterPipeline.push_back(VppType::CL_RTGMC);
    if (inputParam->vpp.kfm.enable)           filterPipeline.push_back(VppType::CL_KFM);
    const bool degrainLegacy = inputParam->vpp.degrain.enable;
    const bool degrainAnalyze = inputParam->vpp.degrainAnalyze.enable;
    const bool degrainTR1 = inputParam->vpp.degrainTR1.enable;
    const bool degrainTR2 = inputParam->vpp.degrainTR2.enable;
    const bool shimmerRepairRep1 = inputParam->vpp.rtgmc_shimmer_repairRep1.enable;
    const bool shimmerRepairRep2 = inputParam->vpp.rtgmc_shimmer_repairRep2.enable;
    if (inputParam->vpp.rtgmc_bob.enable)     filterPipeline.push_back(VppType::CL_RTGMC_BOB);
    if (inputParam->vpp.rtgmc_search_prefilter.enable) filterPipeline.push_back(VppType::CL_RTGMC_SEARCH_PREFILTER);
    if (degrainAnalyze)                       filterPipeline.push_back(VppType::CL_DEGRAIN_ANALYZE);
    if (inputParam->vpp.rtgmc_edi.enable && !degrainLegacy) filterPipeline.push_back(VppType::CL_RTGMC_EDI);
    if (inputParam->vpp.bwdif.enable)         filterPipeline.push_back(VppType::CL_BWDIF);
    if (inputParam->vpp.yadif.enable)         filterPipeline.push_back(VppType::CL_YADIF);
    if (inputParam->vpp.decomb.enable)        filterPipeline.push_back(VppType::CL_DECOMB);
    if (inputParam->vpp.onnxDeint.enable)     filterPipeline.push_back(VppType::CL_ONNX_DEINT);
    if (inputParam->vpp.ivtc.enable)          filterPipeline.push_back(VppType::CL_IVTC);
    if (inputParam->vpp.decimate.enable)      filterPipeline.push_back(VppType::CL_DECIMATE);
    if (inputParam->vpp.mpdecimate.enable)    filterPipeline.push_back(VppType::CL_MPDECIMATE);
    if (delayCspConvForDeint)                 filterPipeline.push_back(VppType::CL_CROP);
    if (useInputCspForDeint) {
        addColorspaceFilters();
    }
    if (inputParam->vpp.convolution3d.enable) filterPipeline.push_back(VppType::CL_CONVOLUTION3D);
    if (inputParam->vpp.smooth.enable)        filterPipeline.push_back(VppType::CL_DENOISE_SMOOTH);
    if (inputParam->vpp.dct.enable)           filterPipeline.push_back(VppType::CL_DENOISE_DCT);
    if (inputParam->vpp.fft3d.enable)         filterPipeline.push_back(VppType::CL_DENOISE_FFT3D);
    if (inputParam->vpp.msmooth.enable)       filterPipeline.push_back(VppType::CL_MSMOOTH);
    if (inputParam->vpp.knn.enable)           filterPipeline.push_back(VppType::CL_DENOISE_KNN);
    if (inputParam->vpp.nlmeans.enable)       filterPipeline.push_back(VppType::CL_DENOISE_NLMEANS);
    if (inputParam->vpp.pmd.enable)           filterPipeline.push_back(VppType::CL_DENOISE_PMD);
    if (inputParam->vpp.hqdn3d.enable)        filterPipeline.push_back(VppType::CL_DENOISE_HQDN3D);
    if (inputParam->vpp.bm3d.enable)          filterPipeline.push_back(VppType::CL_DENOISE_BM3D);
    if (inputParam->vpp.descale.enable)       filterPipeline.push_back(VppType::CL_DESCALE);
    if (inputParam->vpp.anime4k.enable)       filterPipeline.push_back(VppType::CL_ANIME4K);
    if (inputParam->vpp.onnx.enable)          filterPipeline.push_back(VppType::CL_ONNX);
    if (inputParam->vpp.rife_ov.enable)       filterPipeline.push_back(VppType::CL_RIFE_OV);
    if (degrainLegacy)                        filterPipeline.push_back(VppType::CL_DEGRAIN);
    if (inputParam->vpp.rtgmc_edi.enable && degrainLegacy) filterPipeline.push_back(VppType::CL_RTGMC_EDI);
    if (degrainTR1)                           filterPipeline.push_back(VppType::CL_DEGRAIN_APPLY_TR1);
    if (shimmerRepairRep1)                    filterPipeline.push_back(VppType::CL_RTGMC_SHIMMER_REPAIR_REP1);
    if (inputParam->vpp.rtgmc_retouch.enable) filterPipeline.push_back(VppType::CL_RTGMC_RETOUCH);
    if (degrainTR2)                           filterPipeline.push_back(VppType::CL_DEGRAIN_APPLY_TR2);
    if (shimmerRepairRep2)                    filterPipeline.push_back(VppType::CL_RTGMC_SHIMMER_REPAIR_REP2);
    if (inputParam->vpp.rtgmc_shimmer_repair.enable) filterPipeline.push_back(VppType::CL_RTGMC_SHIMMER_REPAIR);
    if (inputParam->vpp.rtgmc_primitive.enable) filterPipeline.push_back(VppType::CL_RTGMC_PRIMITIVE);
    if (inputParam->vppamf.pp.enable)         filterPipeline.push_back(VppType::AMF_PREPROCESS);
    if (inputParam->vpp.subburn.size()>0)     filterPipeline.push_back(VppType::CL_SUBBURN);
    if (inputParam->vpp.libplacebo_shader.size() > 0)  filterPipeline.push_back(VppType::CL_LIBPLACEBO_SHADER);
    const bool useOpenCLResizeForAdaptResolution =
        resizeRequired == RGY_VPP_RESIZE_TYPE_AUTO
        && inputParam->common.adaptResolution.first > 0
        && inputParam->common.adaptResolution.second > 0;
    if (     resizeRequired == RGY_VPP_RESIZE_TYPE_OPENCL
#if ENABLE_LIBPLACEBO
        || resizeRequired == RGY_VPP_RESIZE_TYPE_LIBPLACEBO
#endif
        // AMF HQScalerは入力解像度の途中変更に追従できないため、既定リサイズだけ動的再構築可能なOpenCLへ切り替える。
        || useOpenCLResizeForAdaptResolution
    ) filterPipeline.push_back(VppType::CL_RESIZE);
    else if (resizeRequired != RGY_VPP_RESIZE_TYPE_NONE)   filterPipeline.push_back(VppType::AMF_RESIZE);
    if (inputParam->vpp.unsharp.enable)    filterPipeline.push_back(VppType::CL_UNSHARP);
    if (inputParam->vpp.vinverse.enable)   filterPipeline.push_back(VppType::CL_VINVERSE);
    if (inputParam->vpp.chromashift.enable) filterPipeline.push_back(VppType::CL_CHROMASHIFT);
    if (inputParam->vpp.deblock.enable)    filterPipeline.push_back(VppType::CL_DEBLOCK);
    if (inputParam->vpp.deflicker.enable)  filterPipeline.push_back(VppType::CL_DEFLICKER);
    if (inputParam->vpp.autolevels.enable) filterPipeline.push_back(VppType::CL_AUTOLEVELS);
    if (inputParam->vpp.stab.enable)       filterPipeline.push_back(VppType::CL_STAB);
    if (inputParam->vpp.colorfix.enable)   filterPipeline.push_back(VppType::CL_COLORFIX);
    if (inputParam->vpp.dehalo.enable)     filterPipeline.push_back(VppType::CL_DEHALO);
    if (inputParam->vpp.finedehalo.enable) filterPipeline.push_back(VppType::CL_FINEDEHALO);
    if (inputParam->vpp.dering.enable)     filterPipeline.push_back(VppType::CL_HQDERING);
    if (inputParam->vpp.mosquitonr.enable) filterPipeline.push_back(VppType::CL_MOSQUITONR);
    if (inputParam->vpp.dehaze.enable)       filterPipeline.push_back(VppType::CL_DEHAZE);
    if (inputParam->vpp.clahe.enable)        filterPipeline.push_back(VppType::CL_CLAHE);
    if (inputParam->vpp.guidedfilter.enable) filterPipeline.push_back(VppType::CL_GUIDEDFILTER);
    if (inputParam->vpp.edgelevel.enable)  filterPipeline.push_back(VppType::CL_EDGELEVEL);
    if (inputParam->vpp.msharpen.enable)   filterPipeline.push_back(VppType::CL_MSHARPEN);
    if (inputParam->vpp.cas.enable)        filterPipeline.push_back(VppType::CL_CAS);
    if (inputParam->vpp.warpsharp.enable)  filterPipeline.push_back(VppType::CL_WARPSHARP);
    if (inputParam->vpp.detailsharpen.enable) filterPipeline.push_back(VppType::CL_DETAILSHARPEN);
    if (inputParam->vpp.maa.enable)        filterPipeline.push_back(VppType::CL_MAA);
    if (inputParam->vppamf.enhancer.enable)  filterPipeline.push_back(VppType::AMF_VQENHANCE);
    if (inputParam->vpp.transform.enable)  filterPipeline.push_back(VppType::CL_TRANSFORM);
    if (inputParam->vpp.lenscorrection.enable) filterPipeline.push_back(VppType::CL_LENSCORRECTION);
    if (inputParam->vpp.v360.enable)       filterPipeline.push_back(VppType::CL_V360);
    if (inputParam->vpp.softlight.enable)  filterPipeline.push_back(VppType::CL_SOFTLIGHT);
    if (inputParam->vpp.curves.enable)     filterPipeline.push_back(VppType::CL_CURVES);
    if (inputParam->vpp.tweak.enable)      filterPipeline.push_back(VppType::CL_TWEAK);
    if (inputParam->vpp.deband.enable)     filterPipeline.push_back(VppType::CL_DEBAND);
    if (inputParam->vpp.libplacebo_deband.enable)     filterPipeline.push_back(VppType::CL_LIBPLACEBO_DEBAND);
    if (inputParam->vpp.pad.enable)        filterPipeline.push_back(VppType::CL_PAD);
    if (inputParam->vppamf.frc.enable)     filterPipeline.push_back(VppType::AMF_FRC);
    if (inputParam->vpp.overlay.size() > 0)  filterPipeline.push_back(VppType::CL_OVERLAY);
    if (inputParam->common.hdr10plusGen) filterPipeline.push_back(VppType::CL_HDR10PLUS_GEN);

    return filterPipeline;
}

std::vector<VppType> VCECore::InitFiltersCreateVppList(const VCEParam *inputParam, const bool cspConvRequired, const bool cropRequired, const RGY_VPP_RESIZE_TYPE resizeRequired) {
    auto filterPipeline = CreateVppFilterOrder(inputParam, cspConvRequired, cropRequired, resizeRequired);

    // AviUtlの共有メモリ入力は開始時に解像度が固定されるため、待機用OpenCLブロックを追加する必要はない。
    if (filterPipeline.size() == 0 && inputParam->input.type != RGY_INPUT_FMT_SM) {
        // フィルタが1つも無い構成ではOpenCLブロック自体が無く、解像度変更を吸収する場所がない。
        // このため等倍のCL_CROPを1つ常設してOpenCLブロックを作る。これはInitFilters()で先頭・末尾のCspCrop2つに展開され、
        // reconstructFilterChain()が要求する「先頭と末尾がCspCrop」の形になる
        // m_dev->cl()の判定は必須。このreturnはOpenCL無効時のフィルタ削除処理(下方)より手前にあるため、
        // 判定を省くとOpenCL無効環境でOpenCLフィルタが残ってしまい、InitFilters()の先頭で全エンコードがエラー終了する
        if (m_dev->cl()) {
            filterPipeline.push_back(VppType::CL_CROP);
            // 品質指標計算が有効な場合、metricはこの常設ブロックのPipelineTaskOpenCLへattachされる(initPipelineのmetric分岐、prevtask == OPENCL経路)。
            // バイパスするとsendFrame()が素通しして m_videoMetric->filter() を呼ばないため指標計算が飛ぶ。よってこの構成ではバイパスしない
            // (常設自体は行うので解像度変更への追従機能は落ちない。落とすのは性能最適化だけ)
            // なおここではm_videoQualityMetricがまだ生成されていない(生成はinitFilters()より後)ので、パラメータ側で判定する
            // adapt-resolution指定時はバイパスを禁止し、最初から最大寸法のOpenCLサーフェスを使用する。
            // バイパス中のLoadNextFrameAMF()は、readerが次のフレームをデコードして新解像度を知る「前」に現在解像度でAMF面を確保する。
            // そのため最初の拡大フレームだけ旧サイズの面へ書こうとしてしまい、reader側の上限判定を緩めるだけではメモリ安全にならない。
            // OpenCL経路ならPipelineTaskInput::requiredSurfOut()が指定最大値でプールを事前確保するため、この確保順序の問題を避けられる。
            // map/unmapとcsp往復の性能コストがあるので、未指定時まで一律にバイパスを外さずオプトイン時だけに限定する。
            m_clFilterBypassForResChange = !inputParam->common.metric.enabled()
                && inputParam->common.adaptResolution.first == 0
                && inputParam->common.adaptResolution.second == 0;
        }
        return filterPipeline;
    }
    // HQScalerが使用できない場合
    if (!m_dev->getFilterCaps(AMFHQScaler)) {
        //置き換え
        for (auto& filter : filterPipeline) {
            if (filter == VppType::AMF_RESIZE) {
                if (resizeRequired == RGY_VPP_RESIZE_TYPE_AMF) {
                    PrintMes(RGY_LOG_WARN, _T("HQScaler unavailable, switching to OpenCL based resize filter.\n"));
                }
                filter = VppType::CL_RESIZE;
            }
        }
    }
    //OpenCLが使用できない場合
    if (!m_dev->cl()) {
        if (m_backend == VCEBackend::VAAPI
            && std::any_of(filterPipeline.begin(), filterPipeline.end(), [](const VppType filter) {
                return getVppFilterType(filter) == VppFilterType::FILTER_OPENCL && filter != VppType::CL_CROP;
            })) {
            return filterPipeline;
        }
        //置き換え
        for (auto& filter : filterPipeline) {
            if (filter == VppType::CL_RESIZE) filter = VppType::AMF_RESIZE;
        }
        //削除
        decltype(filterPipeline) newPipeline;
        for (auto& filter : filterPipeline) {
            if (getVppFilterType(filter) != VppFilterType::FILTER_OPENCL) {
                newPipeline.push_back(filter);
            }
        }
        if (filterPipeline.size() != newPipeline.size()) {
            PrintMes(RGY_LOG_WARN, _T("OpenCL disabled, OpenCL based vpp filters will be disabled!\n"));
        }
        filterPipeline = newPipeline;
    }

    // cropとresizeはmfxとopencl両方ともあるので、前後のフィルタがどちらもOpenCLだったら、そちらに合わせる
    for (size_t i = 0; i < filterPipeline.size(); i++) {
        const VppFilterType prev = (i >= 1)                        ? getVppFilterType(filterPipeline[i - 1]) : VppFilterType::FILTER_NONE;
        const VppFilterType next = (i + 1 < filterPipeline.size()) ? getVppFilterType(filterPipeline[i + 1]) : VppFilterType::FILTER_NONE;
        if (filterPipeline[i] == VppType::AMF_RESIZE) {
            if (resizeRequired == RGY_VPP_RESIZE_TYPE_AUTO // 自動以外の指定があれば、それに従うので、自動の場合のみ変更
                && m_dev->cl()
                && prev == VppFilterType::FILTER_OPENCL
                && next == VppFilterType::FILTER_OPENCL) {
                filterPipeline[i] = VppType::CL_RESIZE; // OpenCLに挟まれていたら、OpenCLのresizeを優先する
            }
        } else if (filterPipeline[i] == VppType::AMF_CONVERTER) {
            if (m_dev->cl()
                && prev == VppFilterType::FILTER_OPENCL
                && next == VppFilterType::FILTER_OPENCL) {
                filterPipeline[i] = VppType::CL_COLORSPACE; // OpenCLに挟まれていたら、OpenCLのcolorspaceを優先する
            }
        }
    }
    return filterPipeline;
}

std::tuple<RGY_ERR, std::unique_ptr<AMFFilter>> VCECore::AddFilterAMF(
    RGYFrameInfo & inputFrame, const VppType vppType, const VCEParam *inputParam, const sInputCrop *crop, const std::pair<int, int> resize, VideoVUIInfo& vuiInfo) {
    std::unique_ptr<AMFFilter> filter;
    switch (vppType) {
    case VppType::AMF_CONVERTER: {
        filter = std::make_unique<AMFFilterConverter>(m_dev->context(), m_pLog);
        auto param = std::make_shared<AMFFilterParamConverter>();
        param->frameIn = inputFrame;
        param->frameOut = inputFrame;
        param->baseFps = m_encFps;
        param->bOutOverwrite = false;
        m_pLastFilterParam = param;
    } break;
    case VppType::AMF_PREPROCESS: {
        filter = std::make_unique<AMFFilterPreProcessing>(m_dev->context(), m_pLog);
        auto param = std::make_shared<AMFFilterParamPreProcessing>();
        param->pp = inputParam->vppamf.pp;
        param->bitrate = inputParam->nBitrate;
        param->frameIn = inputFrame;
        param->frameOut = inputFrame;
        param->baseFps = m_encFps;
        param->bOutOverwrite = false;
        m_pLastFilterParam = param;
        if (RGY_CSP_BIT_DEPTH[param->frameIn.csp] != 8) {
            PrintMes(RGY_LOG_ERROR, _T("PreProcess currently supports 8bit only.\n"));
            return { RGY_ERR_UNSUPPORTED, nullptr };
        }
        } break;
    case VppType::AMF_RESIZE: {
        if (resize.first == 0 || resize.second == 0
            || (resize.first == inputFrame.width && resize.second == inputFrame.height)) {
            return { RGY_ERR_NONE, nullptr };
        }
        filter = std::make_unique<AMFFilterHQScaler>(m_dev->context(), m_pLog);
        auto param = std::make_shared<AMFFilterParamHQScaler>();
        param->scaler = inputParam->vppamf.scaler;
        param->scaler.algorithm = resize_mode_rgy_to_enc(inputParam->vpp.resize_algo);
        if (param->scaler.algorithm < 0) {
            PrintMes(RGY_LOG_ERROR, _T("Unknown resize algorithm %s for HQ Scaler.\n"), get_cx_desc(list_vpp_resize, inputParam->vpp.resize_mode));
            return { RGY_ERR_UNSUPPORTED, nullptr };
        }
        param->frameIn = inputFrame;
        param->frameOut = inputFrame;
        param->frameOut.width = resize.first;
        param->frameOut.height = resize.second;
        param->baseFps = m_encFps;
        m_pLastFilterParam = param;
        } break;
    case VppType::AMF_VQENHANCE: {
        filter = std::make_unique<AMFFilterVQEnhancer>(m_dev->context(), m_pLog);
        auto param = std::make_shared<AMFFilterParamVQEnhancer>();
        param->enhancer = inputParam->vppamf.enhancer;
        param->frameIn = inputFrame;
        param->frameOut = inputFrame;
        param->baseFps = m_encFps;
        m_pLastFilterParam = param;
        } break;
    case VppType::AMF_FRC: {
        filter = std::make_unique<AMFFilterFRC>(m_dev->context(), m_pLog);
        auto param = std::make_shared<AMFFilterParamFRC>();
        param->frc = inputParam->vppamf.frc;
        param->frameIn = inputFrame;
        param->frameOut = inputFrame;
        param->baseFps = m_encFps;
        m_pLastFilterParam = param;
        } break;
    default:
        PrintMes(RGY_LOG_ERROR, _T("Unknown filter type.\n"));
        return { RGY_ERR_UNSUPPORTED, nullptr };
    }
    auto sts = filter->init(m_pFactory, m_pTrace, m_pLastFilterParam);
    if (sts != RGY_ERR_NONE) {
        return { sts, nullptr };
    }
    //入力フレーム情報を更新
    inputFrame = m_pLastFilterParam->frameOut;
    m_encFps = m_pLastFilterParam->baseFps;
    return { RGY_ERR_NONE, std::move(filter) };
}

RGY_ERR VCECore::AddFilterOpenCL(std::vector<std::unique_ptr<RGYFilter>>&clfilters,
        RGYFrameInfo & inputFrame, const VppType vppType, const VCEParam *inputParam, const sInputCrop *crop, const std::pair<int, int> resize, VideoVUIInfo& vuiInfo, const int instanceIndex) {
    //colorspace
    if (vppType == VppType::CL_COLORSPACE) {
        amf::AMFContext::AMFOpenCLLocker locker(m_dev->context());
        unique_ptr<RGYFilterColorspace> filter(new RGYFilterColorspace(m_dev->cl()));
        shared_ptr<RGYFilterParamColorspace> param(new RGYFilterParamColorspace());
        param->colorspace = inputParam->vpp.colorspace;
        param->encCsp = inputFrame.csp;
        param->VuiIn = vuiInfo;
        param->frameIn = inputFrame;
        param->frameOut = inputFrame;
        param->baseFps = m_encFps;
        auto sts = filter->init(param, m_pLog);
        if (sts != RGY_ERR_NONE) {
            return sts;
        }
        //フィルタチェーンに追加
        vuiInfo = filter->VuiOut();
        clfilters.push_back(std::move(filter));
        //パラメータ情報を更新
        m_pLastFilterParam = std::dynamic_pointer_cast<RGYFilterParam>(param);
        //入力フレーム情報を更新
        inputFrame = param->frameOut;
        m_encFps = param->baseFps;
        return RGY_ERR_NONE;
    }
    //libplacebo-tonemap
    if (vppType == VppType::CL_LIBPLACEBO_TONEMAP) {
        amf::AMFContext::AMFOpenCLLocker locker(m_dev->context());
        unique_ptr<RGYFilterLibplaceboToneMapping> filter(new RGYFilterLibplaceboToneMapping(m_dev->cl()));
        shared_ptr<RGYFilterParamLibplaceboToneMapping> param(new RGYFilterParamLibplaceboToneMapping());
        param->toneMapping = inputParam->vpp.libplacebo_tonemapping;
        param->hdrMetadataIn = m_hdrseiIn.get();
        param->hdrMetadataOut = m_hdrseiOut.get();
        param->vk = m_dev->vulkan();
        param->vui = vuiInfo;
        param->frameIn = inputFrame;
        param->frameOut = inputFrame;
        param->baseFps = m_encFps;
        auto sts = filter->init(param, m_pLog);
        if (sts != RGY_ERR_NONE) {
            return sts;
        }
        //入力フレーム情報を更新
        inputFrame = param->frameOut;
        m_encFps = param->baseFps;
#if ENABLE_LIBPLACEBO
        vuiInfo = filter->VuiOut();
#endif
        //登録
        clfilters.push_back(std::move(filter));
        return RGY_ERR_NONE;
    }
    //rff
    if (vppType == VppType::CL_RFF) {
        amf::AMFContext::AMFOpenCLLocker locker(m_dev->context());
        unique_ptr<RGYFilter> filter(new RGYFilterRff(m_dev->cl()));
        shared_ptr<RGYFilterParamRff> param(new RGYFilterParamRff());
        param->frameIn = inputFrame;
        param->frameOut = inputFrame;
        param->frameOut.picstruct = RGY_PICSTRUCT_FRAME;
        param->baseFps = m_encFps;
        param->inFps = m_inputFps;
        param->timebase = m_outputTimebase;
        param->outFilename = inputParam->common.outputFilename;
        param->bOutOverwrite = true;
        auto sts = filter->init(param, m_pLog);
        if (sts != RGY_ERR_NONE) {
            return sts;
        }
        //登録
        clfilters.push_back(std::move(filter));
        //パラメータ情報を更新
        m_pLastFilterParam = std::dynamic_pointer_cast<RGYFilterParam>(param);
        //入力フレーム情報を更新
        inputFrame = param->frameOut;
        m_encFps = param->baseFps;
        return RGY_ERR_NONE;
    }
    //delogo
    if (vppType == VppType::CL_DELOGO) {
        amf::AMFContext::AMFOpenCLLocker locker(m_dev->context());
        unique_ptr<RGYFilter> filter(new RGYFilterDelogo(m_dev->cl()));
        shared_ptr < RGYFilterParamDelogo> param(new RGYFilterParamDelogo());
        param->delogo = inputParam->vpp.delogo;
        param->inputFileName = inputParam->common.inputFilename.c_str();
        param->frameIn = inputFrame;
        param->frameOut = inputFrame;
        param->baseFps = m_encFps;
        param->bOutOverwrite = true;
        auto sts = filter->init(param, m_pLog);
        if (sts != RGY_ERR_NONE) {
            return sts;
        }
        //フィルタチェーンに追加
        clfilters.push_back(std::move(filter));
        //パラメータ情報を更新
        m_pLastFilterParam = std::dynamic_pointer_cast<RGYFilterParam>(param);
        //入力フレーム情報を更新
        inputFrame = param->frameOut;
        m_encFps = param->baseFps;
        return RGY_ERR_NONE;
    }
    //afs
    if (vppType == VppType::CL_AFS) {
        amf::AMFContext::AMFOpenCLLocker locker(m_dev->context());
        unique_ptr<RGYFilter> filter(new RGYFilterAfs(m_dev->cl()));
        shared_ptr<RGYFilterParamAfs> param(new RGYFilterParamAfs());
        param->afs = inputParam->vpp.afs;
        param->afs.tb_order = (inputParam->input.picstruct & RGY_PICSTRUCT_TFF) != 0;
        if (inputParam->common.timecode && param->afs.timecode) {
            param->afs.timecode = 2;
        }
        param->frameIn = inputFrame;
        param->frameOut = inputFrame;
        param->inFps = m_inputFps;
        param->inTimebase = m_outputTimebase;
        param->outTimebase = m_outputTimebase;
        param->baseFps = m_encFps;
        param->outFilename = inputParam->common.outputFilename;
        param->bOutOverwrite = false;
        auto sts = filter->init(param, m_pLog);
        if (sts != RGY_ERR_NONE) {
            return sts;
        }
        //フィルタチェーンに追加
        clfilters.push_back(std::move(filter));
        //パラメータ情報を更新
        m_pLastFilterParam = std::dynamic_pointer_cast<RGYFilterParam>(param);
        //入力フレーム情報を更新
        inputFrame = param->frameOut;
        m_encFps = param->baseFps;
        return RGY_ERR_NONE;
    }
    //nnedi
    if (vppType == VppType::CL_NNEDI) {
        amf::AMFContext::AMFOpenCLLocker locker(m_dev->context());
        unique_ptr<RGYFilter> filter(new RGYFilterNnedi(m_dev->cl()));
        shared_ptr<RGYFilterParamNnedi> param(new RGYFilterParamNnedi());
        param->nnedi.enable = inputParam->vpp.nnedi.enable;
        for (size_t iplane = 0; iplane < inputParam->vpp.nnedi.planes.size(); iplane++) {
            param->nnedi.processPlane[iplane] = inputParam->vpp.nnedi.planes[iplane];
        }
        param->nnedi.field = inputParam->vpp.nnedi.field;
        param->nnedi.nsize = inputParam->vpp.nnedi.nsize;
        param->nnedi.nns = inputParam->vpp.nnedi.nns;
        param->nnedi.quality = inputParam->vpp.nnedi.quality;
        param->nnedi.precision = inputParam->vpp.nnedi.precision;
        param->nnedi.prescreen = inputParam->vpp.nnedi.prescreen;
        param->nnedi.errortype = inputParam->vpp.nnedi.errortype;
        param->nnedi.clamp = inputParam->vpp.nnedi.clamp;
        param->nnedi.doubleHeight = inputParam->vpp.nnedi.doubleHeight;
        param->nnedi.weightfile = inputParam->vpp.nnedi.weightfile;
        param->frameIn = inputFrame;
        param->frameOut = inputFrame;
        param->baseFps = m_encFps;
        param->timebase = m_outputTimebase;
        param->bOutOverwrite = false;
        auto sts = filter->init(param, m_pLog);
        if (sts != RGY_ERR_NONE) {
            return sts;
        }
        //フィルタチェーンに追加
        clfilters.push_back(std::move(filter));
        //パラメータ情報を更新
        m_pLastFilterParam = std::dynamic_pointer_cast<RGYFilterParam>(param);
        //入力フレーム情報を更新
        inputFrame = param->frameOut;
        m_encFps = param->baseFps;
        return RGY_ERR_NONE;
    }
    // NNEDIの縦2倍処理を2軸へ順に適用する。
    if (vppType == VppType::CL_NNEDI_UPSCALE) {
        amf::AMFContext::AMFOpenCLLocker locker(m_dev->context());
        unique_ptr<RGYFilter> filter(new RGYFilterNnediUpscale(m_dev->cl()));
        shared_ptr<RGYFilterParamNnediUpscale> param(new RGYFilterParamNnediUpscale());
        param->nnediUpscale = inputParam->vpp.nnediUpscale;
        param->frameIn = inputFrame;
        param->frameOut = inputFrame;
        param->baseFps = m_encFps;
        param->timebase = m_outputTimebase;
        param->bOutOverwrite = false;
        auto sts = filter->init(param, m_pLog);
        if (sts != RGY_ERR_NONE) {
            return sts;
        }
        inputFrame = param->frameOut;
        m_encFps = param->baseFps;
        clfilters.push_back(std::move(filter));
        return RGY_ERR_NONE;
    }
    //rtgmc
    if (vppType == VppType::CL_RTGMC) {
        amf::AMFContext::AMFOpenCLLocker locker(m_dev->context());
        unique_ptr<RGYFilter> filter(new RGYFilterRtgmc(m_dev->cl()));
        shared_ptr<RGYFilterParamRtgmc> param(new RGYFilterParamRtgmc());
        param->rtgmc = inputParam->vpp.rtgmc;
        param->frameIn = inputFrame;
        param->frameOut = inputFrame;
        param->baseFps = m_encFps;
        param->timebase = m_outputTimebase;
        param->bOutOverwrite = false;
        auto sts = filter->init(param, m_pLog);
        if (sts != RGY_ERR_NONE) {
            return sts;
        }
        inputFrame = param->frameOut;
        m_encFps = param->baseFps;
        clfilters.push_back(std::move(filter));
        return RGY_ERR_NONE;
    }
    //kfm
    if (vppType == VppType::CL_KFM) {
        amf::AMFContext::AMFOpenCLLocker locker(m_dev->context());
        unique_ptr<RGYFilter> filter(new RGYFilterKfm(m_dev->cl()));
        shared_ptr<RGYFilterParamKfm> param(new RGYFilterParamKfm());
        param->kfm = inputParam->vpp.kfm;
        param->frameIn = inputFrame;
        param->frameOut = inputFrame;
        param->baseFps = m_encFps;
        param->timebase = m_outputTimebase;
        param->bOutOverwrite = false;
        auto sts = filter->init(param, m_pLog);
        if (sts != RGY_ERR_NONE) {
            return sts;
        }
        inputFrame = param->frameOut;
        m_encFps = param->baseFps;
        clfilters.push_back(std::move(filter));
        return RGY_ERR_NONE;
    }
    //rtgmc bob
    if (vppType == VppType::CL_RTGMC_BOB) {
        amf::AMFContext::AMFOpenCLLocker locker(m_dev->context());
        unique_ptr<RGYFilter> filter(new RGYFilterRtgmcBob(m_dev->cl()));
        shared_ptr<RGYFilterParamRtgmcBob> param(new RGYFilterParamRtgmcBob());
        param->order = (inputParam->vpp.rtgmc_bob.order == VppRtgmcBobOrder::TFF) ? RGYRtgmcBobFieldOrder::TFF
            : (inputParam->vpp.rtgmc_bob.order == VppRtgmcBobOrder::BFF) ? RGYRtgmcBobFieldOrder::BFF
            : RGYRtgmcBobFieldOrder::Auto;
        param->frameIn = inputFrame;
        param->frameOut = inputFrame;
        param->baseFps = m_encFps;
        param->timebase = m_outputTimebase;
        param->bOutOverwrite = false;
        auto sts = filter->init(param, m_pLog);
        if (sts != RGY_ERR_NONE) {
            return sts;
        }
        inputFrame = param->frameOut;
        m_encFps = param->baseFps;
        clfilters.push_back(std::move(filter));
        return RGY_ERR_NONE;
    }
    //rtgmc search prefilter
    if (vppType == VppType::CL_RTGMC_SEARCH_PREFILTER) {
        amf::AMFContext::AMFOpenCLLocker locker(m_dev->context());
        unique_ptr<RGYFilter> filter(new RGYFilterRtgmcSearchPrefilter(m_dev->cl()));
        shared_ptr<RGYFilterParamRtgmcSearchPrefilter> param(new RGYFilterParamRtgmcSearchPrefilter());
        param->tr0 = inputParam->vpp.rtgmc_search_prefilter.tr0;
        param->rep0Thin = inputParam->vpp.rtgmc_search_prefilter.rep0Thin;
        param->rep0Pad = inputParam->vpp.rtgmc_search_prefilter.rep0Pad;
        param->searchRefine = inputParam->vpp.rtgmc_search_prefilter.searchRefine;
        param->tvRange = inputParam->vpp.rtgmc_search_prefilter.tvRange;
        param->chromaMotion = inputParam->vpp.rtgmc_search_prefilter.chromaMotion;
        param->dumpY4m = inputParam->vpp.rtgmc_search_prefilter.dumpY4m;
        param->dumpStage = inputParam->vpp.rtgmc_search_prefilter.dumpStage;
        param->dumpMaxFrames = inputParam->vpp.rtgmc_search_prefilter.dumpMaxFrames;
        param->attachSearchLuma = inputParam->vpp.rtgmc_edi.enable || inputParam->vpp.degrain.enable
            || inputParam->vpp.degrainAnalyze.enable || inputParam->vpp.degrainTR1.enable || inputParam->vpp.degrainTR2.enable
            || inputParam->vpp.rtgmc_retouch.enable || inputParam->vpp.rtgmc_shimmer_repair.enable
            || inputParam->vpp.rtgmc_shimmer_repairRep1.enable || inputParam->vpp.rtgmc_shimmer_repairRep2.enable;
        param->frameIn = inputFrame;
        param->frameOut = inputFrame;
        param->baseFps = m_encFps;
        param->bOutOverwrite = false;
        auto sts = filter->init(param, m_pLog);
        if (sts != RGY_ERR_NONE) {
            return sts;
        }
        inputFrame = param->frameOut;
        m_encFps = param->baseFps;
        clfilters.push_back(std::move(filter));
        return RGY_ERR_NONE;
    }
    //rtgmc edi
    if (vppType == VppType::CL_RTGMC_EDI) {
        amf::AMFContext::AMFOpenCLLocker locker(m_dev->context());
        unique_ptr<RGYFilter> filter(new RGYFilterRtgmcEdi(m_dev->cl()));
        shared_ptr<RGYFilterParamRtgmcEdi> param(new RGYFilterParamRtgmcEdi());
        param->mode = inputParam->vpp.rtgmc_edi.mode;
        param->chromaEdi = inputParam->vpp.rtgmc_edi.chromaEdi;
        param->nnsize = inputParam->vpp.rtgmc_edi.nnsize;
        param->nneurons = inputParam->vpp.rtgmc_edi.nneurons;
        param->ediqual = inputParam->vpp.rtgmc_edi.ediqual;
        param->frameIn = inputFrame;
        param->frameOut = inputFrame;
        param->baseFps = m_encFps;
        param->bOutOverwrite = false;
        auto sts = filter->init(param, m_pLog);
        if (sts != RGY_ERR_NONE) {
            return sts;
        }
        inputFrame = param->frameOut;
        m_encFps = param->baseFps;
        clfilters.push_back(std::move(filter));
        return RGY_ERR_NONE;
    }
    //yadif
    if (vppType == VppType::CL_YADIF) {
        amf::AMFContext::AMFOpenCLLocker locker(m_dev->context());
        unique_ptr<RGYFilter> filter(new RGYFilterYadif(m_dev->cl()));
        shared_ptr<RGYFilterParamYadif> param(new RGYFilterParamYadif());
        param->yadif = inputParam->vpp.yadif;
        param->frameIn = inputFrame;
        param->frameOut = inputFrame;
        param->baseFps = m_encFps;
        param->timebase = m_outputTimebase;
        param->bOutOverwrite = false;
        auto sts = filter->init(param, m_pLog);
        if (sts != RGY_ERR_NONE) {
            return sts;
        }
        //フィルタチェーンに追加
        clfilters.push_back(std::move(filter));
        //パラメータ情報を更新
        m_pLastFilterParam = std::dynamic_pointer_cast<RGYFilterParam>(param);
        //入力フレーム情報を更新
        inputFrame = param->frameOut;
        m_encFps = param->baseFps;
        return RGY_ERR_NONE;
    }
    //bwdif
    if (vppType == VppType::CL_BWDIF) {
        amf::AMFContext::AMFOpenCLLocker locker(m_dev->context());
        unique_ptr<RGYFilter> filter(new RGYFilterBwdif(m_dev->cl()));
        shared_ptr<RGYFilterParamBwdif> param(new RGYFilterParamBwdif());
        param->bwdif = inputParam->vpp.bwdif;
        param->frameIn = inputFrame;
        param->frameOut = inputFrame;
        param->baseFps = m_encFps;
        param->timebase = m_outputTimebase;
        param->bOutOverwrite = false;
        auto sts = filter->init(param, m_pLog);
        if (sts != RGY_ERR_NONE) {
            return sts;
        }
        inputFrame = param->frameOut;
        m_encFps = param->baseFps;
        clfilters.push_back(std::move(filter));
        return RGY_ERR_NONE;
    }
    if (vppType == VppType::CL_MAA) {
        amf::AMFContext::AMFOpenCLLocker locker(m_dev->context());
        unique_ptr<RGYFilter> filter(new RGYFilterMaa(m_dev->cl()));
        shared_ptr<RGYFilterParamMaa> param(new RGYFilterParamMaa());
        param->maa = inputParam->vpp.maa;
        param->frameIn = inputFrame;
        param->frameOut = inputFrame;
        param->baseFps = m_encFps;
        param->bOutOverwrite = false;
        auto sts = filter->init(param, m_pLog);
        if (sts != RGY_ERR_NONE) {
            return sts;
        }
        inputFrame = param->frameOut;
        m_encFps = param->baseFps;
        clfilters.push_back(std::move(filter));
        return RGY_ERR_NONE;
    }
    //decomb
    if (vppType == VppType::CL_DECOMB) {
        amf::AMFContext::AMFOpenCLLocker locker(m_dev->context());
        unique_ptr<RGYFilter> filter(new RGYFilterDecomb(m_dev->cl()));
        shared_ptr<RGYFilterParamDecomb> param(new RGYFilterParamDecomb());
        param->decomb = inputParam->vpp.decomb;
        param->frameIn = inputFrame;
        param->frameOut = inputFrame;
        param->baseFps = m_encFps;
        param->timebase = m_outputTimebase;
        param->bOutOverwrite = false;
        auto sts = filter->init(param, m_pLog);
        if (sts != RGY_ERR_NONE) {
            return sts;
        }
        //フィルタチェーンに追加
        clfilters.push_back(std::move(filter));
        //パラメータ情報を更新
        m_pLastFilterParam = std::dynamic_pointer_cast<RGYFilterParam>(param);
        //入力フレーム情報を更新
        inputFrame = param->frameOut;
        m_encFps = param->baseFps;
        return RGY_ERR_NONE;
    }
#if ENABLE_VPP_FILTER_ONNX_DEINT
    // ONNXモデルによるデインターレース
    if (vppType == VppType::CL_ONNX_DEINT) {
        amf::AMFContext::AMFOpenCLLocker locker(m_dev->context());
        unique_ptr<RGYFilter> filter(new RGYFilterOnnxDeint(m_dev->cl()));
        shared_ptr<RGYFilterParamOnnxDeint> param(new RGYFilterParamOnnxDeint());
        param->modelFile = inputParam->vpp.onnxDeint.modelFile;
        param->modelDir = inputParam->vpp.onnxModelDir;
        param->device = inputParam->vpp.onnxDeint.device;
        param->precision = inputParam->vpp.onnxDeint.precision;
        param->mode = inputParam->vpp.onnxDeint.mode;
        param->vhsRestore = inputParam->vpp.onnxDeint.operation == VppOnnxDeintOperation::VhsRestore;
        param->colormatrix = inputParam->vpp.onnxDeint.colormatrix;
        param->colorrange = inputParam->vpp.onnxDeint.colorrange;
        const LUID devLuid = m_dev->luid();
        param->adapterLuidLow = (uint32_t)devLuid.LowPart;
        param->adapterLuidHigh = (int32_t)devLuid.HighPart;
        param->frameIn = inputFrame;
        param->frameOut = inputFrame;
        param->frameOut.picstruct = RGY_PICSTRUCT_FRAME;
        param->baseFps = m_encFps;
        param->timebase = m_outputTimebase;
        param->bOutOverwrite = false;
        auto sts = filter->init(param, m_pLog);
        if (sts != RGY_ERR_NONE) {
            return sts;
        }
        inputFrame = param->frameOut;
        m_encFps = param->baseFps;
        clfilters.push_back(std::move(filter));
        m_pLastFilterParam = std::dynamic_pointer_cast<RGYFilterParam>(param);
        return RGY_ERR_NONE;
    }
#endif
    //ivtc
    if (vppType == VppType::CL_IVTC) {
        amf::AMFContext::AMFOpenCLLocker locker(m_dev->context());
        unique_ptr<RGYFilter> filter(new RGYFilterIvtc(m_dev->cl()));
        shared_ptr<RGYFilterParamIvtc> param(new RGYFilterParamIvtc());
        param->ivtc = inputParam->vpp.ivtc;
        param->inputFilePath = inputParam->common.inputFilename;
        param->frameIn = inputFrame;
        param->frameOut = inputFrame;
        param->frameOut.picstruct = RGY_PICSTRUCT_FRAME;
        param->baseFps = m_encFps;
        param->bOutOverwrite = false;
        auto sts = filter->init(param, m_pLog);
        if (sts != RGY_ERR_NONE) {
            return sts;
        }
        //入力フレーム情報を更新
        inputFrame = param->frameOut;
        m_encFps = param->baseFps;
        //登録
        clfilters.push_back(std::move(filter));
        return RGY_ERR_NONE;
    }
    //decimate
    if (vppType == VppType::CL_DECIMATE) {
        amf::AMFContext::AMFOpenCLLocker locker(m_dev->context());
        unique_ptr<RGYFilter> filter(new RGYFilterDecimate(m_dev->cl()));
        shared_ptr<RGYFilterParamDecimate> param(new RGYFilterParamDecimate());
        param->decimate = inputParam->vpp.decimate;
        param->useSeparateQueue = false; // やはりuseSeparateQueueはバグっているかもしれない
        param->outfilename = inputParam->common.outputFilename;
        param->frameIn = inputFrame;
        param->frameOut = inputFrame;
        param->baseFps = m_encFps;
        param->bOutOverwrite = false;
        auto sts = filter->init(param, m_pLog);
        if (sts != RGY_ERR_NONE) {
            return sts;
        }
        //フィルタチェーンに追加
        clfilters.push_back(std::move(filter));
        //パラメータ情報を更新
        m_pLastFilterParam = std::dynamic_pointer_cast<RGYFilterParam>(param);
        //入力フレーム情報を更新
        inputFrame = param->frameOut;
        m_encFps = param->baseFps;
        return RGY_ERR_NONE;
    }
    //mpdecimate
    if (vppType == VppType::CL_MPDECIMATE) {
        amf::AMFContext::AMFOpenCLLocker locker(m_dev->context());
        unique_ptr<RGYFilter> filter(new RGYFilterMpdecimate(m_dev->cl()));
        shared_ptr<RGYFilterParamMpdecimate> param(new RGYFilterParamMpdecimate());
        param->mpdecimate = inputParam->vpp.mpdecimate;
        param->useSeparateQueue = false; // やはりuseSeparateQueueはバグっているかもしれない
        param->outfilename = inputParam->common.outputFilename;
        param->frameIn = inputFrame;
        param->frameOut = inputFrame;
        param->baseFps = m_encFps;
        param->bOutOverwrite = false;
        auto sts = filter->init(param, m_pLog);
        if (sts != RGY_ERR_NONE) {
            return sts;
        }
        //フィルタチェーンに追加
        clfilters.push_back(std::move(filter));
        //パラメータ情報を更新
        m_pLastFilterParam = std::dynamic_pointer_cast<RGYFilterParam>(param);
        //入力フレーム情報を更新
        inputFrame = param->frameOut;
        m_encFps = param->baseFps;
        return RGY_ERR_NONE;
    }
    //回転
    if (vppType == VppType::CL_TRANSFORM) {
        amf::AMFContext::AMFOpenCLLocker locker(m_dev->context());
        unique_ptr<RGYFilter> filter(new RGYFilterTransform(m_dev->cl()));
        shared_ptr<RGYFilterParamTransform> param(new RGYFilterParamTransform());
        param->trans = inputParam->vpp.transform;
        param->frameIn = inputFrame;
        param->frameOut = inputFrame;
        param->baseFps = m_encFps;
        param->bOutOverwrite = false;
        auto sts = filter->init(param, m_pLog);
        if (sts != RGY_ERR_NONE) {
            return sts;
        }
        //フィルタチェーンに追加
        clfilters.push_back(std::move(filter));
        //パラメータ情報を更新
        m_pLastFilterParam = std::dynamic_pointer_cast<RGYFilterParam>(param);
        //入力フレーム情報を更新
        inputFrame = param->frameOut;
        m_encFps = param->baseFps;
        return RGY_ERR_NONE;
    }
    if (vppType == VppType::CL_LENSCORRECTION) {
        amf::AMFContext::AMFOpenCLLocker locker(m_dev->context());
        unique_ptr<RGYFilter> filter(new RGYFilterLensCorrection(m_dev->cl()));
        shared_ptr<RGYFilterParamLensCorrection> param(new RGYFilterParamLensCorrection());
        param->lenscorrection = inputParam->vpp.lenscorrection;
        param->frameIn = inputFrame;
        param->frameOut = inputFrame;
        param->baseFps = m_encFps;
        param->bOutOverwrite = false;
        auto sts = filter->init(param, m_pLog);
        if (sts != RGY_ERR_NONE) return sts;
        clfilters.push_back(std::move(filter));
        m_pLastFilterParam = std::dynamic_pointer_cast<RGYFilterParam>(param);
        inputFrame = param->frameOut;
        m_encFps = param->baseFps;
        return RGY_ERR_NONE;
    }
    if (vppType == VppType::CL_V360) {
        amf::AMFContext::AMFOpenCLLocker locker(m_dev->context());
        unique_ptr<RGYFilter> filter(new RGYFilterV360(m_dev->cl()));
        shared_ptr<RGYFilterParamV360> param(new RGYFilterParamV360());
        param->v360 = inputParam->vpp.v360;
        param->frameIn = inputFrame;
        param->frameOut = inputFrame;
        param->baseFps = m_encFps;
        param->bOutOverwrite = false;
        auto sts = filter->init(param, m_pLog);
        if (sts != RGY_ERR_NONE) return sts;
        clfilters.push_back(std::move(filter));
        m_pLastFilterParam = std::dynamic_pointer_cast<RGYFilterParam>(param);
        inputFrame = param->frameOut;
        m_encFps = param->baseFps;
        return RGY_ERR_NONE;
    }
    //ノイズ除去 (convolution3d)
    if (vppType == VppType::CL_CONVOLUTION3D) {
        amf::AMFContext::AMFOpenCLLocker locker(m_dev->context());
        unique_ptr<RGYFilter> filter(new RGYFilterConvolution3D(m_dev->cl()));
        shared_ptr<RGYFilterParamConvolution3D> param(new RGYFilterParamConvolution3D());
        param->convolution3d = inputParam->vpp.convolution3d;
        param->frameIn = inputFrame;
        param->frameOut = inputFrame;
        param->baseFps = m_encFps;
        param->bOutOverwrite = false;
        auto sts = filter->init(param, m_pLog);
        if (sts != RGY_ERR_NONE) {
            return sts;
        }
        //フィルタチェーンに追加
        clfilters.push_back(std::move(filter));
        //パラメータ情報を更新
        m_pLastFilterParam = std::dynamic_pointer_cast<RGYFilterParam>(param);
        //入力フレーム情報を更新
        inputFrame = param->frameOut;
        m_encFps = param->baseFps;
        return RGY_ERR_NONE;
    }
    //smooth
    if (vppType == VppType::CL_DENOISE_SMOOTH) {
        amf::AMFContext::AMFOpenCLLocker locker(m_dev->context());
        unique_ptr<RGYFilter> filter(new RGYFilterSmooth(m_dev->cl()));
        shared_ptr<RGYFilterParamSmooth> param(new RGYFilterParamSmooth());
        param->smooth = inputParam->vpp.smooth;
        param->qpTableRef = nullptr;
        param->frameIn = inputFrame;
        param->frameOut = inputFrame;
        param->baseFps = m_encFps;
        param->bOutOverwrite = false;
        auto sts = filter->init(param, m_pLog);
        if (sts != RGY_ERR_NONE) {
            return sts;
        }
        //フィルタチェーンに追加
        clfilters.push_back(std::move(filter));
        //パラメータ情報を更新
        m_pLastFilterParam = std::dynamic_pointer_cast<RGYFilterParam>(param);
        //入力フレーム情報を更新
        inputFrame = param->frameOut;
        m_encFps = param->baseFps;
        return RGY_ERR_NONE;
    }
    //dct
    if (vppType == VppType::CL_DENOISE_DCT) {
        amf::AMFContext::AMFOpenCLLocker locker(m_dev->context());
        unique_ptr<RGYFilter> filter(new RGYFilterDenoiseDct(m_dev->cl()));
        shared_ptr<RGYFilterParamDenoiseDct> param(new RGYFilterParamDenoiseDct());
        param->dct = inputParam->vpp.dct;
        param->frameIn = inputFrame;
        param->frameOut = inputFrame;
        param->baseFps = m_encFps;
        param->bOutOverwrite = false;
        auto sts = filter->init(param, m_pLog);
        if (sts != RGY_ERR_NONE) {
            return sts;
        }
        //フィルタチェーンに追加
        clfilters.push_back(std::move(filter));
        //パラメータ情報を更新
        m_pLastFilterParam = std::dynamic_pointer_cast<RGYFilterParam>(param);
        //入力フレーム情報を更新
        inputFrame = param->frameOut;
        m_encFps = param->baseFps;
        return RGY_ERR_NONE;
    }
    //fft3d
    if (vppType == VppType::CL_DENOISE_FFT3D) {
        amf::AMFContext::AMFOpenCLLocker locker(m_dev->context());
        unique_ptr<RGYFilter> filter(new RGYFilterDenoiseFFT3D(m_dev->cl()));
        shared_ptr<RGYFilterParamDenoiseFFT3D> param(new RGYFilterParamDenoiseFFT3D());
        param->fft3d = inputParam->vpp.fft3d;
        param->frameIn = inputFrame;
        param->frameOut = inputFrame;
        param->baseFps = m_encFps;
        param->bOutOverwrite = false;
        auto sts = filter->init(param, m_pLog);
        if (sts != RGY_ERR_NONE) {
            return sts;
        }
        //フィルタチェーンに追加
        clfilters.push_back(std::move(filter));
        //パラメータ情報を更新
        m_pLastFilterParam = std::dynamic_pointer_cast<RGYFilterParam>(param);
        //入力フレーム情報を更新
        inputFrame = param->frameOut;
        m_encFps = param->baseFps;
        return RGY_ERR_NONE;
    }
    //msmooth
    if (vppType == VppType::CL_MSMOOTH) {
        amf::AMFContext::AMFOpenCLLocker locker(m_dev->context());
        unique_ptr<RGYFilter> filter(new RGYFilterMsmooth(m_dev->cl()));
        shared_ptr<RGYFilterParamMsmooth> param(new RGYFilterParamMsmooth());
        param->msmooth = inputParam->vpp.msmooth;
        param->frameIn = inputFrame;
        param->frameOut = inputFrame;
        param->baseFps = m_encFps;
        param->bOutOverwrite = false;
        auto sts = filter->init(param, m_pLog);
        if (sts != RGY_ERR_NONE) {
            return sts;
        }
        //フィルタチェーンに追加
        clfilters.push_back(std::move(filter));
        //パラメータ情報を更新
        m_pLastFilterParam = std::dynamic_pointer_cast<RGYFilterParam>(param);
        //入力フレーム情報を更新
        inputFrame = param->frameOut;
        m_encFps = param->baseFps;
        return RGY_ERR_NONE;
    }
    //knn
    if (vppType == VppType::CL_DENOISE_KNN) {
        amf::AMFContext::AMFOpenCLLocker locker(m_dev->context());
        unique_ptr<RGYFilter> filter(new RGYFilterDenoiseKnn(m_dev->cl()));
        shared_ptr<RGYFilterParamDenoiseKnn> param(new RGYFilterParamDenoiseKnn());
        param->knn = inputParam->vpp.knn;
        param->frameIn = inputFrame;
        param->frameOut = inputFrame;
        param->baseFps = m_encFps;
        param->bOutOverwrite = false;
        auto sts = filter->init(param, m_pLog);
        if (sts != RGY_ERR_NONE) {
            return sts;
        }
        //フィルタチェーンに追加
        clfilters.push_back(std::move(filter));
        //パラメータ情報を更新
        m_pLastFilterParam = std::dynamic_pointer_cast<RGYFilterParam>(param);
        //入力フレーム情報を更新
        inputFrame = param->frameOut;
        m_encFps = param->baseFps;
        return RGY_ERR_NONE;
    }
    //nlmeans
#if ENABLE_VPP_FILTER_ONNX
    if (vppType == VppType::CL_ONNX) {
        amf::AMFContext::AMFOpenCLLocker locker(m_dev->context());
        unique_ptr<RGYFilter> filter(new RGYFilterOnnx(m_dev->cl()));
        shared_ptr<RGYFilterParamOnnx> param(new RGYFilterParamOnnx());
        param->onnx = inputParam->vpp.onnx;
        param->modelDir = inputParam->vpp.onnxModelDir;
        param->sar[0] = inputParam->input.sar[0];
        param->sar[1] = inputParam->input.sar[1];
        const LUID devLuid = m_dev->luid();
        param->adapterLuidLow  = (uint32_t)devLuid.LowPart;
        param->adapterLuidHigh = (int32_t)devLuid.HighPart;
        param->frameIn = inputFrame;
        param->frameOut = inputFrame;
        param->baseFps = m_encFps;
        param->bOutOverwrite = false;
        auto sts = filter->init(param, m_pLog);
        if (sts != RGY_ERR_NONE) {
            return sts;
        }
        inputFrame = param->frameOut;
        m_encFps = param->baseFps;
        clfilters.push_back(std::move(filter));
        m_pLastFilterParam = std::dynamic_pointer_cast<RGYFilterParam>(param);
        return RGY_ERR_NONE;
    }
#endif
#if ENABLE_VPP_FILTER_RIFE_OV
    if (vppType == VppType::CL_RIFE_OV) {
        amf::AMFContext::AMFOpenCLLocker locker(m_dev->context());
        unique_ptr<RGYFilter> filter(new RGYFilterRifeOV(m_dev->cl()));
        shared_ptr<RGYFilterParamRifeOV> param(new RGYFilterParamRifeOV());
        param->modelFile = inputParam->vpp.rife_ov.modelFile;
        param->modelDir = inputParam->vpp.onnxModelDir;
        param->device = inputParam->vpp.rife_ov.device;
        param->multi = inputParam->vpp.rife_ov.multi;
        param->fps = inputParam->vpp.rife_ov.fps;
        param->colormatrix = inputParam->vpp.rife_ov.colormatrix;
        param->colorrange = inputParam->vpp.rife_ov.colorrange;
        const LUID devLuid = m_dev->luid();
        param->adapterLuidLow = (uint32_t)devLuid.LowPart;
        param->adapterLuidHigh = (int32_t)devLuid.HighPart;
        param->frameIn = inputFrame;
        param->frameOut = inputFrame;
        param->baseFps = m_encFps;
        param->bOutOverwrite = false;
        auto sts = filter->init(param, m_pLog);
        if (sts != RGY_ERR_NONE) {
            return sts;
        }
        inputFrame = param->frameOut;
        m_encFps = param->baseFps;
        clfilters.push_back(std::move(filter));
        m_pLastFilterParam = std::dynamic_pointer_cast<RGYFilterParam>(param);
        return RGY_ERR_NONE;
    }
#endif
    //anime4k (hand-written GLSL luma refinement / 2x upscale)
    if (vppType == VppType::CL_ANIME4K) {
        amf::AMFContext::AMFOpenCLLocker locker(m_dev->context());
        unique_ptr<RGYFilter> filter(new RGYFilterAnime4k(m_dev->cl()));
        shared_ptr<RGYFilterParamAnime4k> param(new RGYFilterParamAnime4k());
        param->anime4k = inputParam->vpp.anime4k;
        param->sar[0] = inputParam->input.sar[0];
        param->sar[1] = inputParam->input.sar[1];
        param->frameIn = inputFrame;
        param->frameOut = inputFrame;
        param->baseFps = m_encFps;
        param->bOutOverwrite = false;
        auto sts = filter->init(param, m_pLog);
        if (sts != RGY_ERR_NONE) {
            return sts;
        }
        inputFrame = param->frameOut;
        m_encFps = param->baseFps;
        clfilters.push_back(std::move(filter));
        m_pLastFilterParam = std::dynamic_pointer_cast<RGYFilterParam>(param);
        return RGY_ERR_NONE;
    }
    if (vppType == VppType::CL_DENOISE_NLMEANS) {
        amf::AMFContext::AMFOpenCLLocker locker(m_dev->context());
        unique_ptr<RGYFilter> filter(new RGYFilterDenoiseNLMeans(m_dev->cl()));
        shared_ptr<RGYFilterParamDenoiseNLMeans> param(new RGYFilterParamDenoiseNLMeans());
        param->nlmeans = inputParam->vpp.nlmeans;
        param->frameIn = inputFrame;
        param->frameOut = inputFrame;
        param->baseFps = m_encFps;
        param->bOutOverwrite = false;
        auto sts = filter->init(param, m_pLog);
        if (sts != RGY_ERR_NONE) {
            return sts;
        }
        //フィルタチェーンに追加
        clfilters.push_back(std::move(filter));
        //パラメータ情報を更新
        m_pLastFilterParam = std::dynamic_pointer_cast<RGYFilterParam>(param);
        //入力フレーム情報を更新
        inputFrame = param->frameOut;
        m_encFps = param->baseFps;
        return RGY_ERR_NONE;
    }
    //pmd
    if (vppType == VppType::CL_DENOISE_PMD) {
        amf::AMFContext::AMFOpenCLLocker locker(m_dev->context());
        unique_ptr<RGYFilter> filter(new RGYFilterDenoisePmd(m_dev->cl()));
        shared_ptr<RGYFilterParamDenoisePmd> param(new RGYFilterParamDenoisePmd());
        param->pmd = inputParam->vpp.pmd;
        param->frameIn = inputFrame;
        param->frameOut = inputFrame;
        param->baseFps = m_encFps;
        param->bOutOverwrite = false;
        auto sts = filter->init(param, m_pLog);
        if (sts != RGY_ERR_NONE) {
            return sts;
        }
        //フィルタチェーンに追加
        clfilters.push_back(std::move(filter));
        //パラメータ情報を更新
        m_pLastFilterParam = std::dynamic_pointer_cast<RGYFilterParam>(param);
        //入力フレーム情報を更新
        inputFrame = param->frameOut;
        m_encFps = param->baseFps;
        return RGY_ERR_NONE;
    }
    //hqdn3d
    if (vppType == VppType::CL_DENOISE_HQDN3D) {
        amf::AMFContext::AMFOpenCLLocker locker(m_dev->context());
        unique_ptr<RGYFilter> filter(new RGYFilterDenoiseHqdn3d(m_dev->cl()));
        shared_ptr<RGYFilterParamDenoiseHqdn3d> param(new RGYFilterParamDenoiseHqdn3d());
        param->hqdn3d = inputParam->vpp.hqdn3d;
        param->frameIn = inputFrame;
        param->frameOut = inputFrame;
        param->baseFps = m_encFps;
        param->bOutOverwrite = false;
        auto sts = filter->init(param, m_pLog);
        if (sts != RGY_ERR_NONE) {
            return sts;
        }
        //フィルタチェーンに追加
        clfilters.push_back(std::move(filter));
        //パラメータ情報を更新
        m_pLastFilterParam = std::dynamic_pointer_cast<RGYFilterParam>(param);
        //入力フレーム情報を更新
        inputFrame = param->frameOut;
        m_encFps = param->baseFps;
        return RGY_ERR_NONE;
    }
    // bm3d
    if (vppType == VppType::CL_DENOISE_BM3D) {
        amf::AMFContext::AMFOpenCLLocker locker(m_dev->context());
        unique_ptr<RGYFilter> filter(new RGYFilterDenoiseBm3d(m_dev->cl()));
        shared_ptr<RGYFilterParamDenoiseBm3d> param(new RGYFilterParamDenoiseBm3d());
        param->bm3d = inputParam->vpp.bm3d;
        param->frameIn = inputFrame;
        param->frameOut = inputFrame;
        param->baseFps = m_encFps;
        param->bOutOverwrite = false;
        auto sts = filter->init(param, m_pLog);
        if (sts != RGY_ERR_NONE) {
            return sts;
        }
        inputFrame = param->frameOut;
        m_encFps = param->baseFps;
        clfilters.push_back(std::move(filter));
        return RGY_ERR_NONE;
    }
    //descale
    if (vppType == VppType::CL_DESCALE) {
        amf::AMFContext::AMFOpenCLLocker locker(m_dev->context());
        unique_ptr<RGYFilter> filter(new RGYFilterDescale(m_dev->cl()));
        shared_ptr<RGYFilterParamDescale> param(new RGYFilterParamDescale());
        param->descale = inputParam->vpp.descale;
        param->inputFilePath = inputParam->common.inputFilename;
        param->frameIn = inputFrame;
        param->frameOut = inputFrame;
        param->baseFps = m_encFps;
        param->bOutOverwrite = false;
        auto sts = filter->init(param, m_pLog);
        if (sts != RGY_ERR_NONE) {
            return sts;
        }
        //フィルタチェーンに追加
        clfilters.push_back(std::move(filter));
        //パラメータ情報を更新
        m_pLastFilterParam = std::dynamic_pointer_cast<RGYFilterParam>(param);
        //入力フレーム情報を更新
        inputFrame = param->frameOut;
        m_encFps = param->baseFps;
        return RGY_ERR_NONE;
    }
    //degrain
    if (vppType == VppType::CL_DEGRAIN
        || vppType == VppType::CL_DEGRAIN_ANALYZE
        || vppType == VppType::CL_DEGRAIN_APPLY_TR1
        || vppType == VppType::CL_DEGRAIN_APPLY_TR2) {
        amf::AMFContext::AMFOpenCLLocker locker(m_dev->context());
        unique_ptr<RGYFilter> filter(new RGYFilterDegrain(m_dev->cl()));
        shared_ptr<RGYFilterParamDegrain> param(new RGYFilterParamDegrain());
        switch (vppType) {
        case VppType::CL_DEGRAIN_ANALYZE:
            param->degrain = inputParam->vpp.degrainAnalyze;
            param->degrain.mode = VppDegrainMode::Analyze;
            param->degrain.stage = VppDegrainStage::TR1;
            break;
        case VppType::CL_DEGRAIN_APPLY_TR1:
            param->degrain = inputParam->vpp.degrainTR1;
            param->degrain.mode = VppDegrainMode::Degrain;
            param->degrain.stage = VppDegrainStage::TR1;
            break;
        case VppType::CL_DEGRAIN_APPLY_TR2:
            param->degrain = inputParam->vpp.degrainTR2;
            param->degrain.mode = VppDegrainMode::Degrain;
            param->degrain.stage = VppDegrainStage::TR2;
            break;
        default:
            param->degrain = inputParam->vpp.degrain;
            break;
        }
        param->frameIn = inputFrame;
        param->frameOut = inputFrame;
        param->baseFps = m_encFps;
        param->bOutOverwrite = false;
        auto sts = filter->init(param, m_pLog);
        if (sts != RGY_ERR_NONE) {
            return sts;
        }
        inputFrame = param->frameOut;
        m_encFps = param->baseFps;
        clfilters.push_back(std::move(filter));
        return RGY_ERR_NONE;
    }
    //rtgmc retouch
    if (vppType == VppType::CL_RTGMC_RETOUCH) {
        amf::AMFContext::AMFOpenCLLocker locker(m_dev->context());
        unique_ptr<RGYFilter> filter(new RGYFilterRtgmcRetouch(m_dev->cl()));
        shared_ptr<RGYFilterParamRtgmcRetouch> param(new RGYFilterParamRtgmcRetouch());
        param->rtgmc_retouch = inputParam->vpp.rtgmc_retouch;
        param->frameIn = inputFrame;
        param->frameOut = inputFrame;
        param->baseFps = m_encFps;
        param->bOutOverwrite = false;
        auto sts = filter->init(param, m_pLog);
        if (sts != RGY_ERR_NONE) {
            return sts;
        }
        inputFrame = param->frameOut;
        m_encFps = param->baseFps;
        clfilters.push_back(std::move(filter));
        return RGY_ERR_NONE;
    }
    //rtgmc shimmer repair
    if (vppType == VppType::CL_RTGMC_SHIMMER_REPAIR
        || vppType == VppType::CL_RTGMC_SHIMMER_REPAIR_REP1
        || vppType == VppType::CL_RTGMC_SHIMMER_REPAIR_REP2) {
        amf::AMFContext::AMFOpenCLLocker locker(m_dev->context());
        unique_ptr<RGYFilter> filter(new RGYFilterRtgmcShimmerRepair(m_dev->cl()));
        shared_ptr<RGYFilterParamRtgmcShimmerRepair> param(new RGYFilterParamRtgmcShimmerRepair());
        const auto& shimmerRepair = (vppType == VppType::CL_RTGMC_SHIMMER_REPAIR_REP1)
            ? inputParam->vpp.rtgmc_shimmer_repairRep1
            : (vppType == VppType::CL_RTGMC_SHIMMER_REPAIR_REP2)
                ? inputParam->vpp.rtgmc_shimmer_repairRep2
                : inputParam->vpp.rtgmc_shimmer_repair;
        param->stage = (shimmerRepair.stage == VppRtgmcShimmerRepairStage::Rep1)
            ? RGYRtgmcShimmerRepairStage::PreRetouch
            : RGYRtgmcShimmerRepairStage::PostTR2;
        param->repairThin = shimmerRepair.repThin;
        param->repairPad = shimmerRepair.repPad;
        param->processChroma = shimmerRepair.repChroma;
        param->frameIn = inputFrame;
        param->frameOut = inputFrame;
        param->baseFps = m_encFps;
        param->bOutOverwrite = false;
        auto sts = filter->init(param, m_pLog);
        if (sts != RGY_ERR_NONE) {
            return sts;
        }
        inputFrame = param->frameOut;
        m_encFps = param->baseFps;
        clfilters.push_back(std::move(filter));
        return RGY_ERR_NONE;
    }
    //rtgmc primitive
    if (vppType == VppType::CL_RTGMC_PRIMITIVE) {
#if RGY_HAS_RTGMC_PRIMITIVE_FILTER
        amf::AMFContext::AMFOpenCLLocker locker(m_dev->context());
        unique_ptr<RGYFilter> filter(new RGYFilterRtgmcPrimitive(m_dev->cl()));
        shared_ptr<RGYFilterParamRtgmcPrimitive> param(new RGYFilterParamRtgmcPrimitive());
        switch (inputParam->vpp.rtgmc_primitive.op) {
        case VppRtgmcPrimitiveOp::Copy:        param->op = RGYRtgmcPrimitiveOp::Copy; break;
        case VppRtgmcPrimitiveOp::MakeDiff:    param->op = RGYRtgmcPrimitiveOp::MakeDiff; break;
        case VppRtgmcPrimitiveOp::AddDiff:     param->op = RGYRtgmcPrimitiveOp::AddDiff; break;
        case VppRtgmcPrimitiveOp::AddWeightedDiff: param->op = RGYRtgmcPrimitiveOp::AddWeightedDiff; break;
        case VppRtgmcPrimitiveOp::RemoveGrain: param->op = RGYRtgmcPrimitiveOp::RemoveGrain; break;
        case VppRtgmcPrimitiveOp::Repair:      param->op = RGYRtgmcPrimitiveOp::Repair; break;
        case VppRtgmcPrimitiveOp::Merge:       param->op = RGYRtgmcPrimitiveOp::Merge; break;
        case VppRtgmcPrimitiveOp::GaussResize: param->op = RGYRtgmcPrimitiveOp::GaussResize; break;
        case VppRtgmcPrimitiveOp::VerticalMin5: param->op = RGYRtgmcPrimitiveOp::VerticalMin5; break;
        case VppRtgmcPrimitiveOp::VerticalMax5: param->op = RGYRtgmcPrimitiveOp::VerticalMax5; break;
        case VppRtgmcPrimitiveOp::LogicMin:    param->op = RGYRtgmcPrimitiveOp::LogicMin; break;
        case VppRtgmcPrimitiveOp::LogicMax:    param->op = RGYRtgmcPrimitiveOp::LogicMax; break;
        default:                               param->op = RGYRtgmcPrimitiveOp::Copy; break;
        }
        param->mode = inputParam->vpp.rtgmc_primitive.mode;
        param->weight = inputParam->vpp.rtgmc_primitive.weight;
        switch (inputParam->vpp.rtgmc_primitive.ref) {
        case VppRtgmcPrimitiveRef::RemoveGrain20: param->refMode = RGYRtgmcPrimitiveRefMode::RemoveGrain20; break;
        default:                                  param->refMode = RGYRtgmcPrimitiveRefMode::Disabled; break;
        }
        param->processChroma = inputParam->vpp.rtgmc_primitive.chroma;
        param->frameIn = inputFrame;
        param->frameOut = inputFrame;
        param->baseFps = m_encFps;
        param->bOutOverwrite = false;
        auto sts = filter->init(param, m_pLog);
        if (sts != RGY_ERR_NONE) {
            return sts;
        }
        inputFrame = param->frameOut;
        m_encFps = param->baseFps;
        clfilters.push_back(std::move(filter));
        return RGY_ERR_NONE;
#else
        PrintMes(RGY_LOG_ERROR, _T("rtgmc-primitive filter is not available in this build.\n"));
        return RGY_ERR_UNSUPPORTED;
#endif
    }
    //字幕焼きこみ
    if (vppType == VppType::CL_SUBBURN) {
        std::vector<std::unique_ptr<RGYFilter>> filters;
        for (const auto& subburn : inputParam->vpp.subburn) {
            if (!subburn.enable)
#if ENABLE_AVSW_READER
            if (subburn.filename.length() > 0
                && m_trimParam.list.size() > 0) {
                PrintMes(RGY_LOG_ERROR, _T("--vpp-subburn with input as file cannot be used with --trim.\n"));
                return RGY_ERR_UNSUPPORTED;
            }
            amf::AMFContext::AMFOpenCLLocker locker(m_dev->context());
            unique_ptr<RGYFilter> filter(new RGYFilterSubburn(m_dev->cl()));
            shared_ptr<RGYFilterParamSubburn> param(new RGYFilterParamSubburn());
            param->subburn = subburn;

            auto pAVCodecReader = std::dynamic_pointer_cast<RGYInputAvcodec>(m_pFileReader);
            if (pAVCodecReader != nullptr) {
                param->videoInputStream = pAVCodecReader->GetInputVideoStream();
                param->videoInputFirstKeyPts = pAVCodecReader->GetVideoFirstKeyPts();
                for (const auto &stream : pAVCodecReader->GetInputStreamInfo()) {
                    if (stream.trackId == trackFullID(AVMEDIA_TYPE_SUBTITLE, param->subburn.trackId)) {
                        param->streamIn = stream;
                        break;
                    }
                }
                param->attachmentStreams = pAVCodecReader->GetInputAttachmentStreams();
            }
            param->videoInfo = m_pFileReader->GetInputFrameInfo();
            if (param->subburn.trackId != 0 && param->streamIn.stream == nullptr) {
                PrintMes(RGY_LOG_WARN, _T("Could not find subtitle track #%d, vpp-subburn for track #%d will be disabled.\n"),
                    param->subburn.trackId, param->subburn.trackId);
            } else {
                param->bOutOverwrite = true;
                param->videoOutTimebase = av_make_q(m_outputTimebase);
                param->frameIn = inputFrame;
                param->frameOut = inputFrame;
                param->baseFps = m_encFps;
                param->poolPkt = m_poolPkt.get();
                param->crop = inputParam->input.crop;
                auto sts = filter->init(param, m_pLog);
                if (sts != RGY_ERR_NONE) {
                    return sts;
                }
                //フィルタチェーンに追加
                clfilters.push_back(std::move(filter));
                //パラメータ情報を更新
                m_pLastFilterParam = std::dynamic_pointer_cast<RGYFilterParam>(param);
                //入力フレーム情報を更新
                inputFrame = param->frameOut;
                m_encFps = param->baseFps;
            }
#else
            PrintMes(RGY_LOG_ERROR, _T("--vpp-subburn not supported in this build.\n"));
            return RGY_ERR_UNSUPPORTED;
#endif
        }
        return RGY_ERR_NONE;
    }
    if (vppType == VppType::CL_LIBPLACEBO_SHADER) {
        for (const auto& shader : inputParam->vpp.libplacebo_shader) {
            amf::AMFContext::AMFOpenCLLocker locker(m_dev->context());
            unique_ptr<RGYFilter> filter(new RGYFilterLibplaceboShader(m_dev->cl()));
            shared_ptr<RGYFilterParamLibplaceboShader> param(new RGYFilterParamLibplaceboShader());
            param->shader = shader;
            param->frameIn = inputFrame;
            param->frameOut = inputFrame;
            if (param->shader.width > 0 && param->shader.height > 0) {
                param->frameOut.width = param->shader.width;
                param->frameOut.height = param->shader.height;
            }
            param->baseFps = m_encFps;
            param->bOutOverwrite = false;
            param->vk = m_dev->vulkan();
            auto sts = filter->init(param, m_pLog);
            if (sts != RGY_ERR_NONE) {
                return sts;
            }
            //入力フレーム情報を更新
            inputFrame = param->frameOut;
            m_encFps = param->baseFps;
            m_pLastFilterParam = std::dynamic_pointer_cast<RGYFilterParam>(param);
            //登録
            clfilters.push_back(std::move(filter));
        }
        return RGY_ERR_NONE;
    }
    //リサイズ
    if (vppType == VppType::CL_RESIZE) {
        amf::AMFContext::AMFOpenCLLocker locker(m_dev->context());
        unique_ptr<RGYFilter> filterResize(new RGYFilterResize(m_dev->cl()));
        shared_ptr<RGYFilterParamResize> param(new RGYFilterParamResize());
        param->interp = (inputParam->vpp.resize_algo != RGY_VPP_RESIZE_AUTO) ? inputParam->vpp.resize_algo : RGY_VPP_RESIZE_SPLINE36;
        param->frameIn = inputFrame;
        param->frameOut = inputFrame;
        param->frameOut.width = resize.first;
        param->frameOut.height = resize.second;
        param->fsr1 = inputParam->vpp.resize_fsr1;
        param->dpid = inputParam->vpp.resize_dpid;
        param->nis = inputParam->vpp.resize_nis;
        param->bicubic = inputParam->vpp.resize_bicubic;
        param->vui = vuiInfo;
        if (isLibplaceboResizeFiter(inputParam->vpp.resize_algo)) {
            param->libplaceboResample = std::make_shared<RGYFilterParamLibplaceboResample>();
            param->libplaceboResample->resample = inputParam->vpp.resize_libplacebo;
            param->libplaceboResample->resize_algo = inputParam->vpp.resize_algo;
            param->libplaceboResample->vk = m_dev->vulkan();
            param->libplaceboResample->vui = vuiInfo;
        }
        param->baseFps = m_encFps;
        param->bOutOverwrite = false;
        auto sts = filterResize->init(param, m_pLog);
        if (sts != RGY_ERR_NONE) {
            return sts;
        }
        //フィルタチェーンに追加
        clfilters.push_back(std::move(filterResize));
        //パラメータ情報を更新
        m_pLastFilterParam = std::dynamic_pointer_cast<RGYFilterParam>(param);
        //入力フレーム情報を更新
        inputFrame = param->frameOut;
        m_encFps = param->baseFps;
        return RGY_ERR_NONE;
    }
    //unsharp
    if (vppType == VppType::CL_UNSHARP) {
        amf::AMFContext::AMFOpenCLLocker locker(m_dev->context());
        unique_ptr<RGYFilter> filter(new RGYFilterUnsharp(m_dev->cl()));
        shared_ptr<RGYFilterParamUnsharp> param(new RGYFilterParamUnsharp());
        param->unsharp = inputParam->vpp.unsharp;
        param->frameIn = inputFrame;
        param->frameOut = inputFrame;
        param->baseFps = m_encFps;
        param->bOutOverwrite = false;
        auto sts = filter->init(param, m_pLog);
        if (sts != RGY_ERR_NONE) {
            return sts;
        }
        //フィルタチェーンに追加
        clfilters.push_back(std::move(filter));
        //パラメータ情報を更新
        m_pLastFilterParam = std::dynamic_pointer_cast<RGYFilterParam>(param);
        //入力フレーム情報を更新
        inputFrame = param->frameOut;
        m_encFps = param->baseFps;
        return RGY_ERR_NONE;
    }
    //vinverse
    if (vppType == VppType::CL_VINVERSE) {
        amf::AMFContext::AMFOpenCLLocker locker(m_dev->context());
        unique_ptr<RGYFilter> filter(new RGYFilterVinverse(m_dev->cl()));
        shared_ptr<RGYFilterParamVinverse> param(new RGYFilterParamVinverse());
        param->vinverse = inputParam->vpp.vinverse;
        param->frameIn = inputFrame;
        param->frameOut = inputFrame;
        param->baseFps = m_encFps;
        param->bOutOverwrite = false;
        auto sts = filter->init(param, m_pLog);
        if (sts != RGY_ERR_NONE) {
            return sts;
        }
        //フィルタチェーンに追加
        clfilters.push_back(std::move(filter));
        //パラメータ情報を更新
        m_pLastFilterParam = std::dynamic_pointer_cast<RGYFilterParam>(param);
        //入力フレーム情報を更新
        inputFrame = param->frameOut;
        m_encFps = param->baseFps;
        return RGY_ERR_NONE;
    }
    //chromashift
    if (vppType == VppType::CL_CHROMASHIFT) {
        amf::AMFContext::AMFOpenCLLocker locker(m_dev->context());
        unique_ptr<RGYFilter> filter(new RGYFilterChromaShift(m_dev->cl()));
        shared_ptr<RGYFilterParamChromaShift> param(new RGYFilterParamChromaShift());
        param->chromashift = inputParam->vpp.chromashift;
        param->frameIn = inputFrame;
        param->frameOut = inputFrame;
        param->baseFps = m_encFps;
        param->bOutOverwrite = false;
        auto sts = filter->init(param, m_pLog);
        if (sts != RGY_ERR_NONE) {
            return sts;
        }
        //フィルタチェーンに追加
        clfilters.push_back(std::move(filter));
        //パラメータ情報を更新
        m_pLastFilterParam = std::dynamic_pointer_cast<RGYFilterParam>(param);
        //入力フレーム情報を更新
        inputFrame = param->frameOut;
        m_encFps = param->baseFps;
        return RGY_ERR_NONE;
    }
    //deblock
    if (vppType == VppType::CL_DEBLOCK) {
        amf::AMFContext::AMFOpenCLLocker locker(m_dev->context());
        unique_ptr<RGYFilter> filter(new RGYFilterDeblock(m_dev->cl()));
        shared_ptr<RGYFilterParamDeblock> param(new RGYFilterParamDeblock());
        param->deblock = inputParam->vpp.deblock;
        param->frameIn = inputFrame;
        param->frameOut = inputFrame;
        param->baseFps = m_encFps;
        param->bOutOverwrite = false;
        auto sts = filter->init(param, m_pLog);
        if (sts != RGY_ERR_NONE) {
            return sts;
        }
        //フィルタチェーンに追加
        clfilters.push_back(std::move(filter));
        //パラメータ情報を更新
        m_pLastFilterParam = std::dynamic_pointer_cast<RGYFilterParam>(param);
        //入力フレーム情報を更新
        inputFrame = param->frameOut;
        m_encFps = param->baseFps;
        return RGY_ERR_NONE;
    }
    //deflicker
    if (vppType == VppType::CL_DEFLICKER) {
        amf::AMFContext::AMFOpenCLLocker locker(m_dev->context());
        unique_ptr<RGYFilter> filter(new RGYFilterDeflicker(m_dev->cl()));
        shared_ptr<RGYFilterParamDeflicker> param(new RGYFilterParamDeflicker());
        param->deflicker = inputParam->vpp.deflicker;
        param->frameIn = inputFrame;
        param->frameOut = inputFrame;
        param->baseFps = m_encFps;
        param->bOutOverwrite = false;
        auto sts = filter->init(param, m_pLog);
        if (sts != RGY_ERR_NONE) {
            return sts;
        }
        //フィルタチェーンに追加
        clfilters.push_back(std::move(filter));
        //パラメータ情報を更新
        m_pLastFilterParam = std::dynamic_pointer_cast<RGYFilterParam>(param);
        //入力フレーム情報を更新
        inputFrame = param->frameOut;
        m_encFps = param->baseFps;
        return RGY_ERR_NONE;
    }
    if (vppType == VppType::CL_HDR10PLUS_GEN) {
        amf::AMFContext::AMFOpenCLLocker locker(m_dev->context());
        auto filter = std::make_unique<RGYFilterHdr10plusGen>(m_dev->cl());
        auto param = std::make_shared<RGYFilterParamHdr10plusGen>();
        // エンコーダが出力するVUIで判定・換算する。InitFilters()でm_encVUIを決めるのと同じ手順。
        param->vui = inputParam->common.out_vui;
        param->vui.apply_auto(vuiInfo, inputFrame.height);
        param->sampleBitDepth = std::min<int>(RGY_CSP_BIT_DEPTH[inputFrame.csp], GetEncoderBitdepth(inputParam));
        param->frameIn = inputFrame;
        param->frameOut = inputFrame;
        param->baseFps = m_encFps;
        param->bOutOverwrite = false;
        auto sts = filter->init(param, m_pLog);
        if (sts != RGY_ERR_NONE) {
            return sts;
        }
        clfilters.push_back(std::move(filter));
        m_pLastFilterParam = param;
        inputFrame = param->frameOut;
        m_encFps = param->baseFps;
        return RGY_ERR_NONE;
    }
    if (vppType == VppType::CL_AUTOLEVELS) {
        amf::AMFContext::AMFOpenCLLocker locker(m_dev->context());
        auto filter = std::make_unique<RGYFilterAutoLevels>(m_dev->cl());
        auto param = std::make_shared<RGYFilterParamAutoLevels>();
        param->autolevels = inputParam->vpp.autolevels;
        param->sampleBitDepth = std::min<int>(RGY_CSP_BIT_DEPTH[inputFrame.csp], GetEncoderBitdepth(inputParam));
        param->vui = vuiInfo;
        const auto inputRange = param->vui.colorrange;
        const auto requestedRange = inputParam->common.out_vui.colorrange;
        if ((inputRange == RGY_COLORRANGE_UNSPECIFIED || inputRange == RGY_COLORRANGE_AUTO)
            && (requestedRange == RGY_COLORRANGE_FULL || requestedRange == RGY_COLORRANGE_LIMITED)) {
            param->vui.colorrange = requestedRange;
        }
        param->frameIn = inputFrame;
        param->frameOut = inputFrame;
        param->baseFps = m_encFps;
        param->bOutOverwrite = false;
        auto sts = filter->init(param, m_pLog);
        if (sts != RGY_ERR_NONE) {
            return sts;
        }
        clfilters.push_back(std::move(filter));
        m_pLastFilterParam = param;
        inputFrame = param->frameOut;
        m_encFps = param->baseFps;
        return RGY_ERR_NONE;
    }
    //stab
    if (vppType == VppType::CL_STAB) {
        amf::AMFContext::AMFOpenCLLocker locker(m_dev->context());
        unique_ptr<RGYFilter> filter(new RGYFilterStab(m_dev->cl()));
        shared_ptr<RGYFilterParamStab> param(new RGYFilterParamStab());
        param->stab = inputParam->vpp.stab;
        param->frameIn = inputFrame;
        param->frameOut = inputFrame;
        param->baseFps = m_encFps;
        param->bOutOverwrite = false;
        auto sts = filter->init(param, m_pLog);
        if (sts != RGY_ERR_NONE) {
            return sts;
        }
        //フィルタチェーンに追加
        clfilters.push_back(std::move(filter));
        //パラメータ情報を更新
        m_pLastFilterParam = std::dynamic_pointer_cast<RGYFilterParam>(param);
        //入力フレーム情報を更新
        inputFrame = param->frameOut;
        m_encFps = param->baseFps;
        return RGY_ERR_NONE;
    }
    //colorfix
    if (vppType == VppType::CL_COLORFIX) {
        amf::AMFContext::AMFOpenCLLocker locker(m_dev->context());
        unique_ptr<RGYFilter> filter(new RGYFilterColorFix(m_dev->cl()));
        shared_ptr<RGYFilterParamColorFix> param(new RGYFilterParamColorFix());
        param->colorfix = inputParam->vpp.colorfix;
        param->vui = vuiInfo;
        param->frameIn = inputFrame;
        param->frameOut = inputFrame;
        param->baseFps = m_encFps;
        param->bOutOverwrite = true;
        auto sts = filter->init(param, m_pLog);
        if (sts != RGY_ERR_NONE) {
            return sts;
        }
        //フィルタチェーンに追加
        clfilters.push_back(std::move(filter));
        //パラメータ情報を更新
        m_pLastFilterParam = std::dynamic_pointer_cast<RGYFilterParam>(param);
        //入力フレーム情報を更新
        inputFrame = param->frameOut;
        m_encFps = param->baseFps;
        return RGY_ERR_NONE;
    }
    //warpsharp
    if (vppType == VppType::CL_WARPSHARP) {
        amf::AMFContext::AMFOpenCLLocker locker(m_dev->context());
        unique_ptr<RGYFilter> filter(new RGYFilterWarpsharp(m_dev->cl()));
        shared_ptr<RGYFilterParamWarpsharp> param(new RGYFilterParamWarpsharp());
        param->warpsharp = inputParam->vpp.warpsharp;
        param->frameIn = inputFrame;
        param->frameOut = inputFrame;
        param->baseFps = m_encFps;
        param->bOutOverwrite = false;
        auto sts = filter->init(param, m_pLog);
        if (sts != RGY_ERR_NONE) {
            return sts;
        }
        //フィルタチェーンに追加
        clfilters.push_back(std::move(filter));
        //パラメータ情報を更新
        m_pLastFilterParam = std::dynamic_pointer_cast<RGYFilterParam>(param);
        //入力フレーム情報を更新
        inputFrame = param->frameOut;
        m_encFps = param->baseFps;
        return RGY_ERR_NONE;
    }
    //detailsharpen
    if (vppType == VppType::CL_DETAILSHARPEN) {
        amf::AMFContext::AMFOpenCLLocker locker(m_dev->context());
        unique_ptr<RGYFilter> filter(new RGYFilterDetailSharpen(m_dev->cl()));
        shared_ptr<RGYFilterParamDetailSharpen> param(new RGYFilterParamDetailSharpen());
        param->detailsharpen = inputParam->vpp.detailsharpen;
        param->frameIn = inputFrame;
        param->frameOut = inputFrame;
        param->baseFps = m_encFps;
        param->bOutOverwrite = false;
        auto sts = filter->init(param, m_pLog);
        if (sts != RGY_ERR_NONE) {
            return sts;
        }
        //フィルタチェーンに追加
        clfilters.push_back(std::move(filter));
        //パラメータ情報を更新
        m_pLastFilterParam = std::dynamic_pointer_cast<RGYFilterParam>(param);
        //入力フレーム情報を更新
        inputFrame = param->frameOut;
        m_encFps = param->baseFps;
        return RGY_ERR_NONE;
    }
    //edgelevel
    if (vppType == VppType::CL_EDGELEVEL) {
        amf::AMFContext::AMFOpenCLLocker locker(m_dev->context());
        unique_ptr<RGYFilter> filter(new RGYFilterEdgelevel(m_dev->cl()));
        shared_ptr<RGYFilterParamEdgelevel> param(new RGYFilterParamEdgelevel());
        param->edgelevel = inputParam->vpp.edgelevel;
        param->frameIn = inputFrame;
        param->frameOut = inputFrame;
        param->baseFps = m_encFps;
        param->bOutOverwrite = false;
        auto sts = filter->init(param, m_pLog);
        if (sts != RGY_ERR_NONE) {
            return sts;
        }
        //フィルタチェーンに追加
        clfilters.push_back(std::move(filter));
        //パラメータ情報を更新
        m_pLastFilterParam = std::dynamic_pointer_cast<RGYFilterParam>(param);
        //入力フレーム情報を更新
        inputFrame = param->frameOut;
        m_encFps = param->baseFps;
        return RGY_ERR_NONE;
    }
    //dehalo
    if (vppType == VppType::CL_DEHALO) {
        amf::AMFContext::AMFOpenCLLocker locker(m_dev->context());
        unique_ptr<RGYFilter> filter(new RGYFilterDehalo(m_dev->cl()));
        shared_ptr<RGYFilterParamDehalo> param(new RGYFilterParamDehalo());
        param->dehalo = inputParam->vpp.dehalo;
        param->frameIn = inputFrame;
        param->frameOut = inputFrame;
        param->baseFps = m_encFps;
        param->bOutOverwrite = false;
        auto sts = filter->init(param, m_pLog);
        if (sts != RGY_ERR_NONE) {
            return sts;
        }
        //フィルタチェーンに追加
        clfilters.push_back(std::move(filter));
        //パラメータ情報を更新
        m_pLastFilterParam = std::dynamic_pointer_cast<RGYFilterParam>(param);
        //入力フレーム情報を更新
        inputFrame = param->frameOut;
        m_encFps = param->baseFps;
        return RGY_ERR_NONE;
    }
    //finedehalo
    if (vppType == VppType::CL_FINEDEHALO) {
        amf::AMFContext::AMFOpenCLLocker locker(m_dev->context());
        unique_ptr<RGYFilter> filter(new RGYFilterFineDehalo(m_dev->cl()));
        shared_ptr<RGYFilterParamFineDehalo> param(new RGYFilterParamFineDehalo());
        param->finedehalo = inputParam->vpp.finedehalo;
        param->frameIn = inputFrame;
        param->frameOut = inputFrame;
        param->baseFps = m_encFps;
        param->bOutOverwrite = false;
        auto sts = filter->init(param, m_pLog);
        if (sts != RGY_ERR_NONE) {
            return sts;
        }
        //フィルタチェーンに追加
        clfilters.push_back(std::move(filter));
        //パラメータ情報を更新
        m_pLastFilterParam = std::dynamic_pointer_cast<RGYFilterParam>(param);
        //入力フレーム情報を更新
        inputFrame = param->frameOut;
        m_encFps = param->baseFps;
        return RGY_ERR_NONE;
    }
    //hqdering
    if (vppType == VppType::CL_HQDERING) {
        amf::AMFContext::AMFOpenCLLocker locker(m_dev->context());
        unique_ptr<RGYFilter> filter(new RGYFilterDering(m_dev->cl()));
        shared_ptr<RGYFilterParamDering> param(new RGYFilterParamDering());
        param->dering = inputParam->vpp.dering;
        param->frameIn = inputFrame;
        param->frameOut = inputFrame;
        param->baseFps = m_encFps;
        param->bOutOverwrite = false;
        auto sts = filter->init(param, m_pLog);
        if (sts != RGY_ERR_NONE) {
            return sts;
        }
        //フィルタチェーンに追加
        clfilters.push_back(std::move(filter));
        //パラメータ情報を更新
        m_pLastFilterParam = std::dynamic_pointer_cast<RGYFilterParam>(param);
        //入力フレーム情報を更新
        inputFrame = param->frameOut;
        m_encFps = param->baseFps;
        return RGY_ERR_NONE;
    }
    // mosquitonrを追加
    if (vppType == VppType::CL_MOSQUITONR) {
        amf::AMFContext::AMFOpenCLLocker locker(m_dev->context());
        unique_ptr<RGYFilter> filter(new RGYFilterMosquitoNR(m_dev->cl()));
        shared_ptr<RGYFilterParamMosquitoNR> param(new RGYFilterParamMosquitoNR());
        param->mosquitonr = inputParam->vpp.mosquitonr;
        param->frameIn = inputFrame;
        param->frameOut = inputFrame;
        param->baseFps = m_encFps;
        param->bOutOverwrite = false;
        auto sts = filter->init(param, m_pLog);
        if (sts != RGY_ERR_NONE) {
            return sts;
        }
        //フィルタチェーンに追加
        clfilters.push_back(std::move(filter));
        //パラメータ情報を更新
        m_pLastFilterParam = std::dynamic_pointer_cast<RGYFilterParam>(param);
        //入力フレーム情報を更新
        inputFrame = param->frameOut;
        m_encFps = param->baseFps;
        return RGY_ERR_NONE;
    }
    // guidedfilterを追加
    if (vppType == VppType::CL_GUIDEDFILTER) {
        amf::AMFContext::AMFOpenCLLocker locker(m_dev->context());
        unique_ptr<RGYFilter> filter(new RGYFilterGuidedfilter(m_dev->cl()));
        shared_ptr<RGYFilterParamGuidedfilter> param(new RGYFilterParamGuidedfilter());
        param->guidedfilter = inputParam->vpp.guidedfilter;
        param->frameIn = inputFrame;
        param->frameOut = inputFrame;
        param->baseFps = m_encFps;
        param->bOutOverwrite = false;
        auto sts = filter->init(param, m_pLog);
        if (sts != RGY_ERR_NONE) {
            return sts;
        }
        inputFrame = param->frameOut;
        m_encFps = param->baseFps;
        clfilters.push_back(std::move(filter));
        return RGY_ERR_NONE;
    }
    // CLAHEを追加
    if (vppType == VppType::CL_CLAHE) {
        amf::AMFContext::AMFOpenCLLocker locker(m_dev->context());
        unique_ptr<RGYFilter> filter(new RGYFilterClahe(m_dev->cl()));
        shared_ptr<RGYFilterParamClahe> param(new RGYFilterParamClahe());
        param->clahe = inputParam->vpp.clahe;
        param->histBitdepth = inputParam->outputDepth;
        param->frameIn = inputFrame;
        param->frameOut = inputFrame;
        param->baseFps = m_encFps;
        param->bOutOverwrite = false;
        auto sts = filter->init(param, m_pLog);
        if (sts != RGY_ERR_NONE) {
            return sts;
        }
        inputFrame = param->frameOut;
        m_encFps = param->baseFps;
        clfilters.push_back(std::move(filter));
        return RGY_ERR_NONE;
    }
    // dehazeを追加
    if (vppType == VppType::CL_DEHAZE) {
        amf::AMFContext::AMFOpenCLLocker locker(m_dev->context());
        unique_ptr<RGYFilter> filter(new RGYFilterDehaze(m_dev->cl()));
        shared_ptr<RGYFilterParamDehaze> param(new RGYFilterParamDehaze());
        param->dehaze = inputParam->vpp.dehaze;
        param->frameIn = inputFrame;
        param->frameOut = inputFrame;
        param->baseFps = m_encFps;
        param->bOutOverwrite = false;
        auto sts = filter->init(param, m_pLog);
        if (sts != RGY_ERR_NONE) {
            return sts;
        }
        inputFrame = param->frameOut;
        m_encFps = param->baseFps;
        clfilters.push_back(std::move(filter));
        return RGY_ERR_NONE;
    }
    //msharpen
    if (vppType == VppType::CL_MSHARPEN) {
        amf::AMFContext::AMFOpenCLLocker locker(m_dev->context());
        unique_ptr<RGYFilter> filter(new RGYFilterMsharpen(m_dev->cl()));
        shared_ptr<RGYFilterParamMsharpen> param(new RGYFilterParamMsharpen());
        param->msharpen = inputParam->vpp.msharpen;
        param->frameIn = inputFrame;
        param->frameOut = inputFrame;
        param->baseFps = m_encFps;
        param->bOutOverwrite = false;
        auto sts = filter->init(param, m_pLog);
        if (sts != RGY_ERR_NONE) {
            return sts;
        }
        //フィルタチェーンに追加
        clfilters.push_back(std::move(filter));
        //パラメータ情報を更新
        m_pLastFilterParam = std::dynamic_pointer_cast<RGYFilterParam>(param);
        //入力フレーム情報を更新
        inputFrame = param->frameOut;
        m_encFps = param->baseFps;
        return RGY_ERR_NONE;
    }
    //cas
    if (vppType == VppType::CL_CAS) {
        amf::AMFContext::AMFOpenCLLocker locker(m_dev->context());
        unique_ptr<RGYFilter> filter(new RGYFilterCas(m_dev->cl()));
        shared_ptr<RGYFilterParamCas> param(new RGYFilterParamCas());
        param->cas = inputParam->vpp.cas;
        param->frameIn = inputFrame;
        param->frameOut = inputFrame;
        param->baseFps = m_encFps;
        param->bOutOverwrite = false;
        auto sts = filter->init(param, m_pLog);
        if (sts != RGY_ERR_NONE) {
            return sts;
        }
        //フィルタチェーンに追加
        clfilters.push_back(std::move(filter));
        //パラメータ情報を更新
        m_pLastFilterParam = std::dynamic_pointer_cast<RGYFilterParam>(param);
        //入力フレーム情報を更新
        inputFrame = param->frameOut;
        m_encFps = param->baseFps;
        return RGY_ERR_NONE;
    }
    //softlight
    if (vppType == VppType::CL_SOFTLIGHT) {
        amf::AMFContext::AMFOpenCLLocker locker(m_dev->context());
        unique_ptr<RGYFilter> filter(new RGYFilterSoftLight(m_dev->cl()));
        shared_ptr<RGYFilterParamSoftLight> param(new RGYFilterParamSoftLight());
        param->softlight = inputParam->vpp.softlight;
        param->vuiInfo = vuiInfo;
        param->frameIn = inputFrame;
        param->frameOut = inputFrame;
        param->baseFps = m_encFps;
        param->bOutOverwrite = true;
        auto sts = filter->init(param, m_pLog);
        if (sts != RGY_ERR_NONE) {
            return sts;
        }
        //入力フレーム情報を更新
        inputFrame = param->frameOut;
        m_encFps = param->baseFps;
        //登録
        clfilters.push_back(std::move(filter));
        return RGY_ERR_NONE;
    }
    //curves
    if (vppType == VppType::CL_CURVES) {
        unique_ptr<RGYFilter> filter(new RGYFilterCurves(m_dev->cl()));
        shared_ptr<RGYFilterParamCurves> param(new RGYFilterParamCurves());
        param->curves = inputParam->vpp.curves;
        param->vuiInfo = vuiInfo;
        param->frameIn = inputFrame;
        param->frameOut = inputFrame;
        param->baseFps = m_encFps;
        param->bOutOverwrite = true;
        auto sts = filter->init(param, m_pLog);
        if (sts != RGY_ERR_NONE) {
            return sts;
        }
        //入力フレーム情報を更新
        inputFrame = param->frameOut;
        m_encFps = param->baseFps;
        //登録
        clfilters.push_back(std::move(filter));
        return RGY_ERR_NONE;
    }
    //tweak
    if (vppType == VppType::CL_TWEAK) {
        amf::AMFContext::AMFOpenCLLocker locker(m_dev->context());
        unique_ptr<RGYFilter> filter(new RGYFilterTweak(m_dev->cl()));
        shared_ptr<RGYFilterParamTweak> param(new RGYFilterParamTweak());
        param->tweak = inputParam->vpp.tweak;
        param->frameIn = inputFrame;
        param->frameOut = inputFrame;
        param->vui = vuiInfo;
        param->baseFps = m_encFps;
        param->bOutOverwrite = true;
        auto sts = filter->init(param, m_pLog);
        if (sts != RGY_ERR_NONE) {
            return sts;
        }
        //フィルタチェーンに追加
        clfilters.push_back(std::move(filter));
        //パラメータ情報を更新
        m_pLastFilterParam = std::dynamic_pointer_cast<RGYFilterParam>(param);
        //入力フレーム情報を更新
        inputFrame = param->frameOut;
        m_encFps = param->baseFps;
        return RGY_ERR_NONE;
    }
    //deband
    if (vppType == VppType::CL_DEBAND) {
        amf::AMFContext::AMFOpenCLLocker locker(m_dev->context());
        unique_ptr<RGYFilter> filter(new RGYFilterDeband(m_dev->cl()));
        shared_ptr<RGYFilterParamDeband> param(new RGYFilterParamDeband());
        param->deband = inputParam->vpp.deband;
        param->frameIn = inputFrame;
        param->frameOut = inputFrame;
        param->baseFps = m_encFps;
        param->bOutOverwrite = false;
        auto sts = filter->init(param, m_pLog);
        if (sts != RGY_ERR_NONE) {
            return sts;
        }
        //フィルタチェーンに追加
        clfilters.push_back(std::move(filter));
        //パラメータ情報を更新
        m_pLastFilterParam = std::dynamic_pointer_cast<RGYFilterParam>(param);
        //入力フレーム情報を更新
        inputFrame = param->frameOut;
        m_encFps = param->baseFps;
        return RGY_ERR_NONE;
    }
    //libplacebo deband
    if (vppType == VppType::CL_LIBPLACEBO_DEBAND) {
        amf::AMFContext::AMFOpenCLLocker locker(m_dev->context());
        auto filter = std::make_unique<RGYFilterLibplaceboDeband>(m_dev->cl());
        shared_ptr<RGYFilterParamLibplaceboDeband> param(new RGYFilterParamLibplaceboDeband());
        param->frameIn = inputFrame;
        param->frameOut = inputFrame;
        param->baseFps = m_encFps;
        param->bOutOverwrite = false;
        param->deband = inputParam->vpp.libplacebo_deband;
        param->vk = m_dev->vulkan();
        param->vui = vuiInfo;
        auto sts = filter->init(param, m_pLog);
        if (sts != RGY_ERR_NONE) {
            return sts;
        }
        //入力フレーム情報を更新
        inputFrame = param->frameOut;
        m_encFps = param->baseFps;
        //登録
        clfilters.push_back(std::move(filter));
        return RGY_ERR_NONE;
    }
    //padding
    if (vppType == VppType::CL_PAD) {
        amf::AMFContext::AMFOpenCLLocker locker(m_dev->context());
        unique_ptr<RGYFilter> filter(new RGYFilterPad(m_dev->cl()));
        shared_ptr<RGYFilterParamPad> param(new RGYFilterParamPad());
        param->pad = inputParam->vpp.pad;
        param->frameIn = inputFrame;
        param->frameOut = inputFrame;
        param->frameOut.width += (inputParam->vpp.pad.left + inputParam->vpp.pad.right);
        param->frameOut.height += (inputParam->vpp.pad.top + inputParam->vpp.pad.bottom);
        param->encoderCsp = GetEncoderCSP(inputParam);
        param->baseFps = m_encFps;
        param->bOutOverwrite = false;
        auto sts = filter->init(param, m_pLog);
        if (sts != RGY_ERR_NONE) {
            return sts;
        }
        //フィルタチェーンに追加
        clfilters.push_back(std::move(filter));
        //パラメータ情報を更新
        m_pLastFilterParam = std::dynamic_pointer_cast<RGYFilterParam>(param);
        //入力フレーム情報を更新
        inputFrame = param->frameOut;
        m_encFps = param->baseFps;
        return RGY_ERR_NONE;
    }
    //overlay
    if (vppType == VppType::CL_OVERLAY) {
        for (const auto& overlay : inputParam->vpp.overlay) {
            unique_ptr<RGYFilter> filter(new RGYFilterOverlay(m_dev->cl()));
            shared_ptr<RGYFilterParamOverlay> param(new RGYFilterParamOverlay());
            param->overlay = overlay;
            param->frameIn = inputFrame;
            param->frameOut = inputFrame;
            param->baseFps = m_encFps;
            param->bOutOverwrite = false;
            auto sts = filter->init(param, m_pLog);
            if (sts != RGY_ERR_NONE) {
                return sts;
            }
            //入力フレーム情報を更新
            inputFrame = param->frameOut;
            m_encFps = param->baseFps;
            //登録
            clfilters.push_back(std::move(filter));
        }
        return RGY_ERR_NONE;
    }
    PrintMes(RGY_LOG_ERROR, _T("Unknown filter type.\n"));
    return RGY_ERR_UNSUPPORTED;
}

AMF_RESULT VCECore::initAMFEncoderComponent(amf::AMFComponentPtr& encoder, amf::AMF_SURFACE_FORMAT format) {
    // AV1の事前解析などでAMF内部から例外が伝播する場合も、通常の初期化失敗として扱う。
    try {
        return encoder->Init(format, m_encWidth, m_encHeight);
    } catch (const std::exception& ex) {
        PrintMes(RGY_LOG_ERROR, _T("AMF encoder initialization exception: %s.\n"), char_to_tstring(ex.what()).c_str());
        return AMF_FAIL;
    }
}

RGY_ERR VCECore::initEncoder(VCEParam *prm) {
    RGY_PROBE(rgy_probe::event("encoder_init"));
#if ENABLE_VAAPI
    if (m_backend == VCEBackend::VAAPI && prm->common.metric.enabled()) {
        PrintMes(RGY_LOG_ERROR, _T("Video quality metrics (%s) are not supported with --backend vaapi.\n"), prm->common.metric.enabled_metric().c_str());
        return RGY_ERR_UNSUPPORTED;
    }
#endif
    if (prm->codec == RGY_CODEC_RAW || prm->codec == RGY_CODEC_AVCODEC) {
        return RGY_ERR_NONE;
    }
    AMF_RESULT res = AMF_OK;

    m_encWidth  = (m_pLastFilterParam) ? m_pLastFilterParam->frameOut.width  : prm->input.srcWidth  - prm->input.crop.e.left - prm->input.crop.e.right;
    m_encHeight = (m_pLastFilterParam) ? m_pLastFilterParam->frameOut.height : prm->input.srcHeight - prm->input.crop.e.bottom - prm->input.crop.e.up;

    // SAR自動設定
    auto par = std::make_pair(prm->par[0], prm->par[1]);
    if ((!prm->par[0] || !prm->par[1]) //SAR比の指定がない
        && prm->input.sar[0] && prm->input.sar[1] //入力側からSAR比を取得ずみ
        && (m_encWidth == prm->input.srcWidth && m_encHeight == prm->input.srcHeight)) {//リサイズは行われない
        par = std::make_pair(prm->input.sar[0], prm->input.sar[1]);
    }
    adjust_sar(&par.first, &par.second, m_encWidth, m_encHeight);
    m_sar = rgy_rational<int>(par.first, par.second);

#if ENABLE_VAAPI
    if (m_backend == VCEBackend::VAAPI) {
        if (getVppResizeType(prm->vpp.resize_algo) == RGY_VPP_RESIZE_TYPE_AMF) {
            PrintMes(RGY_LOG_ERROR, _T("AMF resize filters are not supported with --backend vaapi.\n"));
            return RGY_ERR_UNSUPPORTED;
        }
        if (std::any_of(m_vpFilters.begin(), m_vpFilters.end(), [](const VppVilterBlock& block) { return block.type == VppFilterType::FILTER_AMF; })) {
            PrintMes(RGY_LOG_ERROR, _T("AMF VPP filters (including amf_* resize) are not supported with --backend vaapi.\n"));
            return RGY_ERR_UNSUPPORTED;
        }
        m_encCodec = prm->codec;
        m_encCSP = prm->outputDepth > 8 ? RGY_CSP_P010 : RGY_CSP_NV12;
        const auto avReader = std::dynamic_pointer_cast<RGYInputAvcodec>(m_pFileReader);
        const auto& crop = prm->input.crop.e;
        // P010はDL後の画素こそ一致するが、surface直結ではエンコーダ出力が異なるため8bitに限定する。
        m_vaDirectSurface = m_encCSP == RGY_CSP_NV12
            && !prm->common.metric.enabled()
            && avReader && avReader->canPassHWFrame(m_encCSP)
            && crop.left == 0 && crop.right == 0 && crop.up == 0 && crop.bottom == 0
            && prm->common.adaptResolution.first == 0 && prm->common.adaptResolution.second == 0
            && (m_vpFilters.empty() || (m_clFilterBypassForResChange && m_vpFilters.size() == 1))
            && m_encWidth == prm->input.srcWidth && m_encHeight == prm->input.srcHeight;
        if (m_vaDirectSurface) PrintMes(RGY_LOG_DEBUG, _T("VA-API decoder surface direct path enabled.\n"));
        m_encVA = std::make_unique<VCEEncoderVA>();
        auto err = m_encVA->init(m_dev->va(), prm, m_encWidth, m_encHeight, m_sar, m_encFps, m_outputTimebase, m_pLog);
        if (err != RGY_ERR_NONE) return err;
        return RGY_ERR_NONE;
    }
#endif

    if (m_pLog->getLogLevel(RGY_LOGT_CORE) <= RGY_LOG_DEBUG) {
        TCHAR cpuInfo[256] = { 0 };
        tstring gpu_info = m_dev->getGPUInfo();
        //std::wstring deviceName = (m_deviceDX9.GetDevice() == nullptr) ? m_deviceDX11.GetDisplayDeviceName() : m_deviceDX9.GetDisplayDeviceName();
        //deviceName = str_replace(deviceName, L" (TM)", L"");
        //deviceName = str_replace(deviceName, L" (R)", L"");
        //deviceName = str_replace(deviceName, L" Series", L"");
        //deviceName = str_replace(deviceName, L" Graphics", L"");
        getCPUInfo(cpuInfo, _countof(cpuInfo));
        PrintMes(RGY_LOG_DEBUG, _T("VCEEnc    %s (%s)\n"), VER_STR_FILEVERSION_TCHAR, BUILD_ARCH_STR);
        PrintMes(RGY_LOG_DEBUG, _T("OS        %s (%s)\n"), getOSVersion().c_str(), rgy_is_64bit_os() ? _T("x64") : _T("x86"));
        PrintMes(RGY_LOG_DEBUG, _T("CPU Info  %s\n"), cpuInfo);
        PrintMes(RGY_LOG_DEBUG, _T("GPU Info  %s\n"), gpu_info.c_str());
    }

    m_encCodec = prm->codec;

    m_encCSP = GetEncoderCSP(prm);
    if (m_encCSP == RGY_CSP_NA) {
        PrintMes(RGY_LOG_ERROR, _T("Unknown Error in GetEncoderCSP().\n"));
        return RGY_ERR_UNSUPPORTED;
    }
    const amf::AMF_SURFACE_FORMAT formatIn = csp_rgy_to_enc(m_encCSP);
    if (AMF_OK != (res = m_pFactory->CreateComponent(m_dev->context(), codec_rgy_to_enc(prm->codec), &m_pEncoder))) {
#if ENABLE_PROBE_BUILD
        rgy_probe::remember_failure(rgy_probe::failure(res == AMF_CODEC_NOT_SUPPORTED ? "unsupported_codec" : "encoder_init_failed",
            "AMFFactory::CreateComponent", static_cast<int>(res), rgy_probe::utf8(AMFRetString(res))));
#endif
        PrintMes(RGY_LOG_ERROR, _T("Failed to AMFCreateComponent: %s.\n"), AMFRetString(res));
        return err_to_rgy(res);
    }
    PrintMes(RGY_LOG_DEBUG, _T("initialized Encoder component.\n"));

    amf::AMFCapsPtr encoderCaps;
    if (m_pEncoder->GetCaps(&encoderCaps) == AMF_OK) {
        // Main は 8bit 専用のため、10bit 出力では Main10 にする。
        if (prm->codec == RGY_CODEC_HEVC && prm->outputDepth == 10
            && prm->codecParam[prm->codec].nProfile == AMF_VIDEO_ENCODER_HEVC_PROFILE_MAIN) {
            amf_int64 maxProfile = 0;
            // RX5500XT などが Main10 非対応と申告する場合は、従来の Main を維持する。
            if (encoderCaps->GetProperty(AMF_PARAM_CAP_MAX_PROFILE(prm->codec), &maxProfile) == AMF_OK
                && maxProfile >= AMF_VIDEO_ENCODER_HEVC_PROFILE_MAIN_10) {
                prm->codecParam[prm->codec].nProfile = AMF_VIDEO_ENCODER_HEVC_PROFILE_MAIN_10;
            }
        }
        //パラメータチェック
        amf::AMF_ACCELERATION_TYPE accelType = encoderCaps->GetAccelerationType();
        if (accelType != amf::AMF_ACCEL_GPU && accelType != amf::AMF_ACCEL_HARDWARE) {
            PrintMes(RGY_LOG_ERROR, _T("HW Acceleration of %s is not supported on this platform.\n"), CodecToStr(prm->codec).c_str());
            return RGY_ERR_UNSUPPORTED;
        }

        //HEVCについてはmain10が無効だと返す場合があるので、チェックしないようにする
        if (prm->codec != RGY_CODEC_HEVC || !IGNORE_HEVC_PROFILE_CAP) {
            int maxProfile = 0;
            encoderCaps->GetProperty(AMF_PARAM_CAP_MAX_PROFILE(prm->codec), &maxProfile);
            PrintMes(RGY_LOG_DEBUG, _T("Max Profile: %s.\n"), get_cx_desc(get_profile_list(prm->codec), maxProfile));
            if (prm->codecParam[prm->codec].nProfile > maxProfile) {
                PrintMes(RGY_LOG_ERROR, _T("Max supported %s profile on this platform is %s (%s specified).\n"),
                    CodecToStr(prm->codec).c_str(),
                    get_cx_desc(get_profile_list(prm->codec), maxProfile),
                    get_cx_desc(get_profile_list(prm->codec), prm->codecParam[prm->codec].nProfile));
                return RGY_ERR_UNSUPPORTED;
            }
        }

        int maxLevel = 0;
        encoderCaps->GetProperty(AMF_PARAM_CAP_MAX_LEVEL(prm->codec), &maxLevel);
        PrintMes(RGY_LOG_DEBUG, _T("Max Level: %d.\n"), get_cx_desc(get_level_list(prm->codec), maxLevel));
        if (prm->codecParam[prm->codec].nLevel > maxLevel) {
            PrintMes(RGY_LOG_ERROR, _T("Max supported %s Level on this platform is %s (%s specified).\n"),
                CodecToStr(prm->codec).c_str(),
                get_cx_desc(get_level_list(prm->codec), maxLevel),
                get_cx_desc(get_level_list(prm->codec), prm->codecParam[prm->codec].nLevel));
            return RGY_ERR_UNSUPPORTED;
        }

        if (prm->rateControl != get_rc_method(prm->codec)[0].value) {
            int maxBitrate = 0;
            encoderCaps->GetProperty(AMF_PARAM_CAP_MAX_BITRATE(prm->codec), &maxBitrate);
            maxBitrate /= 1000;
            if (prm->nBitrate > maxBitrate) {
                PrintMes(RGY_LOG_WARN, _T("Max supported %s bitrate on this platform is %d (%d specified).\n"),
                    CodecToStr(prm->codec).c_str(),
                    maxBitrate, prm->nBitrate);
                prm->nBitrate = maxBitrate;
                prm->nMaxBitrate = maxBitrate;
            }
            if (prm->nMaxBitrate > maxBitrate) {
                PrintMes(RGY_LOG_WARN, _T("Max supported %s bitrate on this platform is %d (%d specified).\n"),
                    CodecToStr(prm->codec).c_str(),
                    maxBitrate, prm->nMaxBitrate);
                prm->nMaxBitrate = maxBitrate;
            }
        }
        if (prm->refFrames.has_value()) {
            int maxRef = 0, minRef = 0;
            encoderCaps->GetProperty(AMF_PARAM_CAP_MIN_REFERENCE_FRAMES(prm->codec), &minRef);
            encoderCaps->GetProperty(AMF_PARAM_CAP_MAX_REFERENCE_FRAMES(prm->codec), &maxRef);
            if (maxRef > 0 // maxRefが0になって適切に取得できない場合があるので、その場合はチェックしない
                && (prm->refFrames.value() < minRef || maxRef < prm->refFrames.value())) {
                PrintMes(RGY_LOG_WARN, _T("%s reference frames should be in range of %d - %d (%d specified).\n"),
                    CodecToStr(prm->codec).c_str(),
                    minRef, maxRef, prm->refFrames.value());
                prm->refFrames = clamp(prm->refFrames.value(), minRef, maxRef);
            }
        }

        const amf::AMFPropertyInfo* props = nullptr;
        m_pEncoder->GetPropertyInfo(AMF_PARAM_RATE_CONTROL_METHOD(prm->codec), &props);
        bool rateControlSupported = false;
        for (auto penum = props->pEnumDescription; !rateControlSupported && penum->name; penum++) {
            if (penum->value == prm->rateControl) rateControlSupported = true;
        }
        if (!rateControlSupported) {
            PrintMes(RGY_LOG_ERROR, _T("%s mode is not supported on this device.\n"), get_cx_desc(get_rc_method(prm->codec), prm->rateControl));
            return RGY_ERR_UNSUPPORTED;
        }

        if (prm->codec == RGY_CODEC_H264) {
            bool bBPictureSupported = false;
            encoderCaps->GetProperty(AMF_VIDEO_ENCODER_CAP_BFRAMES, &bBPictureSupported);
            if (prm->bframes.value_or(0) > 0 && !bBPictureSupported) {
                PrintMes(RGY_LOG_WARN, _T("Bframes is not supported on this device, disabled.\n"));
                prm->bframes = 0;
                prm->bPyramid = 0;
                prm->deltaQPBFrame = 0;
                prm->deltaQPBFrameRef = 0;
            }
        } else if (prm->codec == RGY_CODEC_HEVC) {
        } else if (prm->codec == RGY_CODEC_AV1) {
            bool bBPictureSupported = false;
            encoderCaps->GetProperty(AMF_VIDEO_ENCODER_AV1_CAP_BFRAMES, &bBPictureSupported);
            if (prm->bframes.value_or(0) > 0 && !bBPictureSupported) {
                PrintMes(RGY_LOG_WARN, _T("Bframes is not supported on this device, disabled.\n"));
                prm->bframes = 0;
                prm->bPyramid = 0;
                prm->deltaQPBFrame = 0;
                prm->deltaQPBFrameRef = 0;
            }
            if (prm->adaptMiniGOP.value_or(false)) {
                bool preAnalysisSupported = false;
                encoderCaps->GetProperty(AMF_PARAM_CAP_PRE_ANALYSIS(prm->codec), &preAnalysisSupported);
                if (!preAnalysisSupported) {
                    PrintMes(RGY_LOG_WARN, _T("adaptive MiniGOP disabled, as it requires pre-analysis which is not supported on this device.\n"));
                    prm->adaptMiniGOP = false;
                } else if (int encBitDepth = GetEncoderBitdepth(prm); encBitDepth > 8) {
                    PrintMes(RGY_LOG_WARN, _T("adaptive MiniGOP disabled, as it requires pre-analysis which is not supported with %d bit depth encoding.\n"), encBitDepth);
                    prm->adaptMiniGOP = false;
                } else {
                    prm->pa.enable = true;
                }
            }
        } else {
            PrintMes(RGY_LOG_WARN, _T("Unsupported codec.\n"));
            return RGY_ERR_UNSUPPORTED;
        }

        bool preAnalysisSupported = false;
        encoderCaps->GetProperty(AMF_PARAM_CAP_PRE_ANALYSIS(prm->codec), &preAnalysisSupported);
        const int encBitDepth = GetEncoderBitdepth(prm);
        if (   prm->rateControl == get_codec_hqvbr(prm->codec)
            || prm->rateControl == get_codec_hqcbr(prm->codec)) {
            if (!preAnalysisSupported || encBitDepth > 8) {
                if (prm->rateControl == get_codec_hqvbr(prm->codec)) {
                    prm->rateControl = get_codec_vbr(prm->codec);
                    PrintMes(RGY_LOG_WARN, _T("hqvbr mode switching to vbr mode, as hqvbr mode requires pre-analysis which is not supported on this device!\n"));
                } else if (prm->rateControl == get_codec_hqcbr(prm->codec)) {
                    prm->rateControl = get_codec_cbr(prm->codec);
                    PrintMes(RGY_LOG_WARN, _T("hqcbr mode switching to cbr mode, as hqcbr mode requires pre-analysis which is not supported on this device!\n"));
                }
            } else {
                PrintMes(RGY_LOG_INFO, _T("Pre-analysis will be enabled for %s mode.\n"), get_cx_desc(get_rc_method(prm->codec), prm->rateControl));
                prm->pa.enable = true;
            }
        } else if (prm->rateControl == get_codec_qvbr(prm->codec)) {
            if (!preAnalysisSupported) {
                PrintMes(RGY_LOG_ERROR, _T("qvbr mode not supported, as it requires pre-analysis which is not supported on this device!\n"));
                return RGY_ERR_UNSUPPORTED;
            }
            if (encBitDepth > 8) {
                PrintMes(RGY_LOG_ERROR, _T("qvbr mode not supported, as it requires pre-analysis which is not supported with %d bit depth encoding!\n"), encBitDepth);
                return RGY_ERR_UNSUPPORTED;
            }
            PrintMes(RGY_LOG_INFO, _T("Pre-analysis will be enabled for %s mode.\n"), get_cx_desc(get_rc_method(prm->codec), prm->rateControl));
            prm->pa.enable = true;
        }

        if (prm->pa.enable) {
            if (!preAnalysisSupported) {
                PrintMes(RGY_LOG_WARN, _T("Pre-analysis is not supported on this device, disabled.\n"));
                prm->pa.enable = false;
            }
            if (GetEncoderBitdepth(prm) > 8) {
                PrintMes(RGY_LOG_ERROR, _T("Pre analysis is limited to 8bit encoding, disabled.\n"));
                return RGY_ERR_UNSUPPORTED;
            }
        }

        if (prm->smartAccessVideo) {
            bool smartAccessVideoSupported = false;
            encoderCaps->GetProperty(AMF_PARAM_CAP_SUPPORT_SMART_ACCESS_VIDEO(prm->codec), &smartAccessVideoSupported);
            if (!smartAccessVideoSupported) {
                PrintMes(RGY_LOG_WARN, _T("smart access video is not supported on this device, disabled.\n"));
                prm->smartAccessVideo = false;
            }
        }

        amf::AMFIOCapsPtr inputCaps;
        if (encoderCaps->GetInputCaps(&inputCaps) == AMF_OK) {
            int minWidth, maxWidth;
            inputCaps->GetWidthRange(&minWidth, &maxWidth);
            if (prm->input.srcWidth < minWidth || maxWidth < prm->input.srcWidth) {
                PrintMes(RGY_LOG_ERROR, _T("Input width should be in range of %d - %d (%d specified).\n"),
                    minWidth, maxWidth, prm->input.srcWidth);
                return RGY_ERR_UNSUPPORTED;
            }

            int minHeight, maxHeight;
            inputCaps->GetHeightRange(&minHeight, &maxHeight);
            if (prm->input.srcHeight < minHeight || maxHeight < prm->input.srcHeight) {
                PrintMes(RGY_LOG_ERROR, _T("Input height should be in range of %d - %d (%d specified).\n"),
                    minHeight, maxHeight, prm->input.srcHeight);
                return RGY_ERR_UNSUPPORTED;
            }

            bool formatSupported = false;
            int numOfFormats = inputCaps->GetNumOfFormats();
            for (int i = 0; i < numOfFormats; i++) {
                amf::AMF_SURFACE_FORMAT format;
                amf_bool native = false;
                if (inputCaps->GetFormatAt(i, &format, &native) == AMF_OK) {
                    formatSupported = true;
                    break;
                }
            }
            if (!formatSupported) {
                PrintMes(RGY_LOG_ERROR, _T("Input format %s not supported on this platform.\n"), m_pTrace->SurfaceGetFormatName(formatIn));
                return RGY_ERR_UNSUPPORTED;
            }
        }

        amf::AMFIOCapsPtr outputCaps;
        if (encoderCaps->GetOutputCaps(&outputCaps) == AMF_OK) {
            int minWidth, maxWidth;
            outputCaps->GetWidthRange(&minWidth, &maxWidth);
            if (m_encWidth < minWidth || maxWidth < m_encWidth) {
                PrintMes(RGY_LOG_ERROR, _T("Output width should be in range of %d - %d (%d specified).\n"),
                    minWidth, maxWidth, m_encWidth);
                return RGY_ERR_UNSUPPORTED;
            }

            int minHeight, maxHeight;
            outputCaps->GetHeightRange(&minHeight, &maxHeight);
            if (m_encHeight < minHeight || maxHeight < m_encHeight) {
                PrintMes(RGY_LOG_ERROR, _T("Output height should be in range of %d - %d (%d specified).\n"),
                    minHeight, maxHeight, m_encHeight);
                return RGY_ERR_UNSUPPORTED;
            }

            bool formatSupported = false;
            int numOfFormats = outputCaps->GetNumOfFormats();
            for (int i = 0; i < numOfFormats; i++) {
                amf::AMF_SURFACE_FORMAT format;
                amf_bool native = false;
                if (outputCaps->GetFormatAt(i, &format, &native) == AMF_OK) {
                    formatSupported = true;
                    break;
                }
            }
            if (!formatSupported) {
                PrintMes(RGY_LOG_ERROR, _T("Output format %s not supported on this platform.\n"), m_pTrace->SurfaceGetFormatName(formatIn));
                return RGY_ERR_UNSUPPORTED;
            }
        }
    }

    // --dynamic-rc ゾーンの検証と正規化 (内部でデバイス能力を再取得し、m_dynamicRC を充填する)
    // 基本RC/PA検証の直後・パイプライン構築の前がタイミング
    CheckDynamicRCParams(prm);

    if (prm->codec == RGY_CODEC_HEVC && prm->codecParam[prm->codec].nTier == AMF_VIDEO_ENCODER_HEVC_TIER_HIGH) {
        if (prm->codecParam[prm->codec].nLevel != 0
            && !is_avail_high_tier_hevc(prm->codecParam[prm->codec].nLevel)) {
            PrintMes(RGY_LOG_WARN, _T("HEVC Level %s does not support High tier, switching to Main tier.\n"), get_cx_desc(get_level_list(prm->codec), prm->codecParam[prm->codec].nLevel));
            prm->codecParam[prm->codec].nTier = AMF_VIDEO_ENCODER_HEVC_TIER_MAIN;
        }
    }

    m_params.SetParamType(VCE_PARAM_KEY_INPUT,         AMF_PARAM_COMMON, L"Input file name");
    m_params.SetParamType(VCE_PARAM_KEY_INPUT_WIDTH,   AMF_PARAM_COMMON, L"Input Frame width (integer, default = 0)");
    m_params.SetParamType(VCE_PARAM_KEY_INPUT_HEIGHT,  AMF_PARAM_COMMON, L"Input Frame height (integer, default = 0)");
    m_params.SetParamType(VCE_PARAM_KEY_OUTPUT,        AMF_PARAM_COMMON, L"Output file name");
    m_params.SetParamType(VCE_PARAM_KEY_OUTPUT_WIDTH,  AMF_PARAM_COMMON, L"Output Frame width (integer, default = 0)");
    m_params.SetParamType(VCE_PARAM_KEY_OUTPUT_HEIGHT, AMF_PARAM_COMMON, L"Output Frame height (integer, default = 0)");
    m_params.SetParamType(VCE_PARAM_KEY_ENGINE,        AMF_PARAM_COMMON, L"Specifies decoder/encoder engine type (DX9, DX11)");
    m_params.SetParamType(VCE_PARAM_KEY_ADAPTERID,     AMF_PARAM_COMMON, L"Specifies adapter ID (integer, default = 0)");
    m_params.SetParamType(VCE_PARAM_KEY_CAPABILITY,    AMF_PARAM_COMMON, L"Enable/Disable to display the device capabilities (true, false default =  false)");

    if (m_params.SetParamTypeCodec(prm->codec) != RGY_ERR_NONE) {
        PrintMes(RGY_LOG_ERROR, _T("Unknown Codec.\n"));
        return RGY_ERR_UNSUPPORTED;
    }

    m_params.SetParam(VCE_PARAM_KEY_INPUT, tchar_to_wstring(prm->common.inputFilename).c_str());
    m_params.SetParam(VCE_PARAM_KEY_OUTPUT, tchar_to_wstring(prm->common.outputFilename).c_str());
    m_params.SetParam(VCE_PARAM_KEY_ADAPTERID, 0);

    int nGOPLen = prm->nGOPLen;
    if (nGOPLen == 0) {
        nGOPLen = (int)(m_encFps.n() / (double)m_encFps.d() + 0.5) * 10;
    }
    // levelのチェック
    {
        auto codecLevel = createCodecLevel(prm->codec);
        const int codecProfile = prm->codecParam[prm->codec].nProfile;
        const bool hevc_high_tier = prm->codecParam[prm->codec].nTier == AMF_VIDEO_ENCODER_HEVC_TIER_HIGH;
        const int level = prm->codecParam[prm->codec].nLevel;
        if (level != codecLevel->level_auto()) {
            const int required_level = codecLevel->calc_auto_level(m_encWidth, m_encHeight, 0, false,
                m_encFps.n(), m_encFps.d(), codecProfile, hevc_high_tier, 0, 0, 1, 1);
            if (level < required_level) {
                PrintMes(RGY_LOG_WARN, _T("Level %s does not support the current settings (%s @ %s, %dx%d, %d/%d fps), switching level selection to auto.\n"),
                    get_cx_desc(get_level_list(prm->codec), level),
                    CodecToStr(prm->codec).c_str(), get_cx_desc(get_profile_list(prm->codec), codecProfile),
                    m_encWidth, m_encHeight, m_encFps.n(), m_encFps.d());
                prm->codecParam[prm->codec].nLevel = get_cx_value(get_level_list(prm->codec), _T("auto"));
            } else {
                // refの制限を超えている場合、refを下げる
                const int maxRef = codecLevel->get_max_ref(m_encWidth, m_encHeight, level, codecProfile);
                if (prm->refFrames.has_value() && prm->refFrames.value() > maxRef) {
                    PrintMes(RGY_LOG_WARN, _T("Ref frames is lowered %d -> %d due to level %s restriction.\n"), prm->refFrames.value(), maxRef, get_cx_desc(get_level_list(prm->codec), level));
                    prm->refFrames = maxRef;
                }
                // 最大bitrateの制限を超えている場合、最大bitrateを下げる
                if (prm->rateControl != get_codec_cqp(prm->codec)) {
                    int max_bitrate_kbps = codecLevel->get_max_bitrate(level, codecProfile, hevc_high_tier);
                    if ((int)prm->nBitrate > max_bitrate_kbps) {
                        PrintMes(RGY_LOG_WARN, _T("Bitrate is lowered %d -> %d due to level %s restriction.\n"), prm->nBitrate, max_bitrate_kbps, get_cx_desc(get_level_list(prm->codec), level));
                        prm->nBitrate = max_bitrate_kbps;
                    }
                    if ((int)prm->nMaxBitrate > max_bitrate_kbps) {
                        PrintMes(RGY_LOG_WARN, _T("Max bitrate is lowered %d -> %d due to level %s restriction.\n"), prm->nMaxBitrate, max_bitrate_kbps, get_cx_desc(get_level_list(prm->codec), level));
                        prm->nMaxBitrate = max_bitrate_kbps;
                    }
                    if (prm->codec == RGY_CODEC_H264) {
                        int max_vbv_buffer_size = codecLevel->get_max_vbv_buf(level, codecProfile);
                        if ((int)prm->nVBVBufferSize > max_vbv_buffer_size) {
                            PrintMes(RGY_LOG_WARN, _T("VBV buffer size is lowered %d -> %d due to level %s restriction.\n"), prm->nVBVBufferSize, max_vbv_buffer_size, get_cx_desc(get_level_list(prm->codec), level));
                            prm->nVBVBufferSize = max_vbv_buffer_size;
                        }
                    }
                }
            }
        }
    }

    //VCEにはlevelを自動で設定してくれる機能はないようで、"0"などとするとエラー終了してしまう。
    if (prm->codecParam[prm->codec].nLevel == 0 || prm->nMaxBitrate == 0) {
        auto codecLevel = createCodecLevel(prm->codec);
        const int profile = prm->codecParam[prm->codec].nProfile;
        const bool hevc_high_tier = prm->codecParam[prm->codec].nTier == AMF_VIDEO_ENCODER_HEVC_TIER_HIGH;
        int level = prm->codecParam[prm->codec].nLevel;
        int max_bitrate_kbps = prm->nMaxBitrate;
        int vbv_bufsize_kbps = prm->nVBVBufferSize;
        if (level == codecLevel->level_auto()) {
            level = codecLevel->calc_auto_level(m_encWidth, m_encHeight, prm->refFrames.value_or(0), false,
                m_encFps.n(), m_encFps.d(), profile, hevc_high_tier, max_bitrate_kbps, vbv_bufsize_kbps, 1, 1);
            if (prm->codec == RGY_CODEC_H264) {
                //なんかLevel4.0以上でないと設定に失敗する場合がある
                level = std::max(level, 40);
            }
        }
        max_bitrate_kbps = codecLevel->get_max_bitrate(level, profile, hevc_high_tier);
        vbv_bufsize_kbps = (prm->codec == RGY_CODEC_H264) ? codecLevel->get_max_vbv_buf(level, profile) : max_bitrate_kbps;
        if (prm->codecParam[prm->codec].nLevel == codecLevel->level_auto()) {
            prm->codecParam[prm->codec].nLevel = (int16_t)level;
        }
        if (prm->nMaxBitrate == 0) {
            prm->nMaxBitrate = max_bitrate_kbps;
        }
        // VBVバッファサイズを指定すると、ビットレートが期待通りにならないことがるので、自動設定は無効化する
        //if (prm->nVBVBufferSize == 0) {
        //    prm->nVBVBufferSize = vbv_bufsize_kbps;
        //}
    }

    m_encVUI.descriptpresent =
           get_cx_value(list_colormatrix, _T("undef")) != (int)m_encVUI.matrix
        || get_cx_value(list_colorprim, _T("undef")) != (int)m_encVUI.colorprim
        || get_cx_value(list_transfer, _T("undef")) != (int)m_encVUI.transfer;

    m_params.SetParam(VCE_PARAM_KEY_INPUT_WIDTH, prm->input.srcWidth);
    m_params.SetParam(VCE_PARAM_KEY_INPUT_HEIGHT, prm->input.srcHeight);
    m_params.SetParam(VCE_PARAM_KEY_OUTPUT_WIDTH, m_encWidth);
    m_params.SetParam(VCE_PARAM_KEY_OUTPUT_HEIGHT, m_encHeight);
    m_params.SetParam(VCE_PARAM_KEY_CAPABILITY,    false);
    m_params.SetParam(SETFRAMEPARAMFREQ_PARAM_NAME,   0);
    m_params.SetParam(SETDYNAMICPARAMFREQ_PARAM_NAME, 0);

    m_params.SetParam(AMF_PARAM_FRAMESIZE(prm->codec),      AMFConstructSize(m_encWidth, m_encHeight));
    m_params.SetParam(AMF_PARAM_FRAMERATE(prm->codec),      AMFConstructRate(m_encFps.n(), m_encFps.d()));
    m_params.SetParam(AMF_PARAM_USAGE(prm->codec),          (amf_int64)get_encoder_usage(prm->codec));
    m_params.SetParam(AMF_PARAM_PROFILE(prm->codec),        (amf_int64)prm->codecParam[prm->codec].nProfile);
    if (prm->codecParam[prm->codec].nLevel != get_level_auto(prm->codec)) {
        m_params.SetParam(AMF_PARAM_PROFILE_LEVEL(prm->codec), (amf_int64)prm->codecParam[prm->codec].nLevel);
    }
    m_params.SetParam(AMF_PARAM_QUALITY_PRESET(prm->codec), (amf_int64)prm->qualityPreset);
    if (prm->rateControl == get_codec_qvbr(m_encCodec)) {
        m_params.SetParam(AMF_PARAM_QVBR_QUALITY_LEVEL(prm->codec), (amf_int64)prm->qvbrLevel);
    }
    m_params.SetParam(AMF_PARAM_QP_I(prm->codec), (amf_int64)prm->qp.qpI);
    m_params.SetParam(AMF_PARAM_QP_P(prm->codec), (amf_int64)prm->qp.qpP);
    if (prm->codec == RGY_CODEC_H264 || prm->codec == RGY_CODEC_AV1) {
        m_params.SetParam(AMF_PARAM_QP_B(prm->codec), (amf_int64)prm->qp.qpB);
    }
    if (prm->nBitrate != 0)       m_params.SetParam(AMF_PARAM_TARGET_BITRATE(prm->codec), (amf_int64)prm->nBitrate * 1000);
    if (prm->nMaxBitrate != 0)    m_params.SetParam(AMF_PARAM_PEAK_BITRATE(prm->codec),   (amf_int64)prm->nMaxBitrate * 1000);
    if (prm->nVBVBufferSize != 0) m_params.SetParam(AMF_PARAM_VBV_BUFFER_SIZE(prm->codec), (amf_int64)std::min(prm->nVBVBufferSize, VBV_BUFSIZE_MAX_Kbit) * 1000);
    if (prm->initialVBVPercent.has_value()) m_params.SetParam(AMF_PARAM_INITIAL_VBV_BUFFER_FULLNESS(prm->codec),     (amf_int64)prm->initialVBVPercent.value());
    if (prm->refFrames.has_value()) m_params.SetParam(AMF_PARAM_MAX_NUM_REFRAMES(prm->codec), (amf_int64)prm->refFrames.value());
    if (prm->LTRFrames.has_value()) m_params.SetParam(AMF_PARAM_MAX_LTR_FRAMES(prm->codec), (amf_int64)prm->LTRFrames.value());
    if (prm->enableSkipFrame.has_value()) m_params.SetParam(AMF_PARAM_RATE_CONTROL_SKIP_FRAME_ENABLE(prm->codec), prm->enableSkipFrame.value());
    m_params.SetParam(AMF_PARAM_RATE_CONTROL_METHOD(prm->codec),             (amf_int64)prm->rateControl);

    if (prm->bFiller) prm->bEnforceHRD = true; //FillerはHRDを強制する
    m_params.SetParam(AMF_PARAM_ENFORCE_HRD(prm->codec),        prm->bEnforceHRD);
    m_params.SetParam(AMF_PARAM_FILLER_DATA_ENABLE(prm->codec), prm->bFiller);
    m_params.SetParam(AMF_PARAM_GOP_SIZE(prm->codec),                       (amf_int64)nGOPLen);

    if (prm->pa.enable) {
        if (   prm->rateControl != get_codec_vbr(prm->codec)
            && prm->rateControl != get_codec_hqvbr(prm->codec)
            && prm->rateControl != get_codec_vbr_lat(prm->codec)
            && prm->rateControl != get_codec_cbr(prm->codec)
            && prm->rateControl != get_codec_hqcbr(prm->codec)
            && prm->rateControl != get_codec_qvbr(prm->codec)) {
                PrintMes(RGY_LOG_WARN, _T("Pre analysis is currently supported only with CBR/VBR/QVBR mode.\n"));
                PrintMes(RGY_LOG_WARN, _T("Currenlty %s mode is selected, so pre analysis will be disabled.\n"), get_cx_desc(get_rc_method(prm->codec), prm->rateControl));
                prm->pa.enable = false;
        }
    }
    if (prm->pa.enable) {
        m_params.SetParam(AMF_PARAM_PRE_ANALYSIS_ENABLE(prm->codec), prm->pa.enable);
        m_params.SetParam(AMF_PA_SCENE_CHANGE_DETECTION_ENABLE, prm->pa.sc);
        if (prm->pa.sc) m_params.SetParam(AMF_PA_SCENE_CHANGE_DETECTION_SENSITIVITY, (amf_int64)prm->pa.scSensitivity);
        m_params.SetParam(AMF_PA_STATIC_SCENE_DETECTION_ENABLE, prm->pa.ss);
        if (prm->pa.ss) m_params.SetParam(AMF_PA_STATIC_SCENE_DETECTION_SENSITIVITY, (amf_int64)prm->pa.ssSensitivity);
        m_params.SetParam(AMF_PA_ACTIVITY_TYPE, (amf_int64)prm->pa.activityType);
        if (prm->pa.initQPSC > AMF_PA_INITQPSC_AUTO) m_params.SetParam(AMF_PA_INITIAL_QP_AFTER_SCENE_CHANGE, (amf_int64)prm->pa.initQPSC); //設定しなければ自動
        m_params.SetParam(AMF_PA_MAX_QP_BEFORE_FORCE_SKIP, (amf_int64)prm->pa.maxQPBeforeForceSkip);
        m_params.SetParam(AMF_PA_LTR_ENABLE, prm->pa.ltrEnable);
        m_params.SetParam(AMF_PA_CAQ_STRENGTH, (amf_int64)prm->pa.CAQStrength);
        m_params.SetParam(AMF_PA_PAQ_MODE, (amf_int64)prm->pa.PAQMode);
        m_params.SetParam(AMF_PA_TAQ_MODE, (amf_int64)prm->pa.TAQMode);
        m_params.SetParam(AMF_PA_HIGH_MOTION_QUALITY_BOOST_MODE, (amf_int64)prm->pa.motionQualityBoost);
        m_params.SetParam(AMF_PA_LOOKAHEAD_BUFFER_DEPTH, (amf_uint64)prm->pa.lookaheadDepth);
        if (prm->pe) {
            PrintMes(RGY_LOG_WARN, _T("Pre analysis cannot be used with pre encode, pre encode will be disabled.\n"));
            prm->pe = false;
        }
        if (prm->bVBAQ.value_or(false)) {
            PrintMes(RGY_LOG_WARN, _T("Pre analysis cannot be used with VBAQ, VBAQ will be disabled.\n"));
            prm->bVBAQ = false;
        }
    }
    m_params.SetParam(AMF_PARAM_PREENCODE_ENABLE(prm->codec), prm->pe);

    //m_params.SetParam(AMF_PARAM_INPUT_COLOR_PROFILE(prm->codec),           AMF_VIDEO_CONVERTER_COLOR_PROFILE_UNKNOWN);
    //m_params.SetParam(AMF_PARAM_INPUT_TRANSFER_CHARACTERISTIC(prm->codec), AMF_COLOR_TRANSFER_CHARACTERISTIC_UNDEFINED);
    //m_params.SetParam(AMF_PARAM_INPUT_COLOR_PRIMARIES(prm->codec),         AMF_COLOR_PRIMARIES_UNDEFINED);

    //m_params.SetParam(AMF_PARAM_OUTPUT_COLOR_PROFILE(prm->codec),           AMF_VIDEO_CONVERTER_COLOR_PROFILE_UNKNOWN);
    //m_params.SetParam(AMF_PARAM_OUTPUT_TRANSFER_CHARACTERISTIC(prm->codec), AMF_COLOR_TRANSFER_CHARACTERISTIC_UNDEFINED);
    //m_params.SetParam(AMF_PARAM_OUTPUT_COLOR_PRIMARIES(prm->codec),         AMF_COLOR_PRIMARIES_UNDEFINED);

    m_params.SetParam(AMF_PARAM_ENABLE_SMART_ACCESS_VIDEO(prm->codec), prm->smartAccessVideo);

    if (prm->codec == RGY_CODEC_H264 || prm->codec == RGY_CODEC_HEVC) {
        if (m_sar.is_valid()) {
            m_params.SetParam(AMF_PARAM_ASPECT_RATIO(prm->codec), AMFConstructRatio(m_sar.n(), m_sar.d()));
        }
        if (prm->nSlices > 0) {
            m_params.SetParam(AMF_PARAM_SLICES_PER_FRAME(prm->codec), (amf_int64)prm->nSlices);
        }
        m_params.SetParam(AMF_PARAM_LOWLATENCY_MODE(prm->codec), prm->ctrl.lowLatency);
        if (prm->bVBAQ.has_value()) m_params.SetParam(AMF_PARAM_ENABLE_VBAQ(prm->codec), prm->bVBAQ.value());
        //m_params.SetParam(AMF_PARAM_END_OF_SEQUENCE(prm->codec),                false);
        m_params.SetParam(AMF_PARAM_INSERT_AUD(prm->codec), prm->aud);
    }

    if (prm->codec == RGY_CODEC_HEVC || prm->codec == RGY_CODEC_AV1) {
        m_params.SetParam(AMF_PARAM_COLOR_BIT_DEPTH(prm->codec), (amf_int64)prm->outputDepth);
        if (prm->temporalLayers.has_value()) {
            m_params.SetParam(AMF_PARAM_MAX_NUM_TEMPORAL_LAYERS(prm->codec), (amf_int64)prm->temporalLayers.value());
            m_params.SetParam(AMF_PARAM_NUM_TEMPORAL_LAYERS(prm->codec), (amf_int64)prm->temporalLayers.value());
        }
        m_params.SetParam(AMF_PARAM_MULTI_HW_INSTANCE_ENCODE(prm->codec), (amf_int64)prm->multiInstance);
    }

    if (prm->codec == RGY_CODEC_H264) {
        //m_params.SetParam(AMF_PARAM_RATE_CONTROL_PREANALYSIS_ENABLE(prm->codec), (prm->preAnalysis) ? AMF_VIDEO_ENCODER_PREENCODE_ENABLED : AMF_VIDEO_ENCODER_PREENCODE_DISABLED);

        m_params.SetParam(AMF_VIDEO_ENCODER_SCANTYPE,           (amf_int64)((m_picStruct & RGY_PICSTRUCT_INTERLACED) ? AMF_VIDEO_ENCODER_SCANTYPE_INTERLACED : AMF_VIDEO_ENCODER_SCANTYPE_PROGRESSIVE));

        if (prm->adaptMiniGOP.has_value()) m_params.SetParam(AMF_VIDEO_ENCODER_ADAPTIVE_MINIGOP, prm->adaptMiniGOP.value());
        if (prm->bframes.has_value()) {
            m_params.SetParam(AMF_VIDEO_ENCODER_B_PIC_PATTERN, (amf_int64)prm->bframes.value());
            m_params.SetParam(AMF_VIDEO_ENCODER_MAX_CONSECUTIVE_BPICTURES, (amf_int64)prm->bframes.value());
            if (prm->bframes.value() > 0) {
                if (prm->deltaQPBFrame.has_value()) m_params.SetParam(AMF_VIDEO_ENCODER_B_PIC_DELTA_QP, (amf_int64)prm->deltaQPBFrame.value());
                if (prm->deltaQPBFrameRef.has_value()) m_params.SetParam(AMF_VIDEO_ENCODER_REF_B_PIC_DELTA_QP, (amf_int64)prm->deltaQPBFrameRef.value());
                if (prm->bPyramid.has_value()) m_params.SetParam(AMF_VIDEO_ENCODER_B_REFERENCE_ENABLE, !!prm->bPyramid.value());
                m_params.SetParam(AMF_VIDEO_ENCODER_QP_B, (amf_int64)prm->qp.qpB);
            }
        }

        if (prm->nQPMin.has_value()) {
            m_params.SetParam(AMF_VIDEO_ENCODER_MIN_QP,                                (amf_int64)prm->nQPMin.value());
        }
        if (prm->nQPMax.has_value()) {
            m_params.SetParam(AMF_VIDEO_ENCODER_MAX_QP,                                (amf_int64)prm->nQPMax.value());
        }

        //m_params.SetParam(AMF_VIDEO_ENCODER_HEADER_INSERTION_SPACING,       (amf_int64)0);
        ////m_params.SetParam(AMF_VIDEO_ENCODER_INTRA_REFRESH_NUM_MBS_PER_SLOT, false);

        m_params.SetParam(AMF_PARAM_MOTION_HALF_PIXEL(prm->codec),              !!(prm->nMotionEst & VCE_MOTION_EST_HALF));
        m_params.SetParam(AMF_PARAM_MOTION_QUARTERPIXEL(prm->codec),            !!(prm->nMotionEst & VCE_MOTION_EST_QUATER));

        //m_params.SetParam(AMF_VIDEO_ENCODER_FORCE_PICTURE_TYPE,             (amf_int64)AMF_VIDEO_ENCODER_PICTURE_TYPE_NONE);
        //m_params.SetParam(AMF_VIDEO_ENCODER_INSERT_SPS, prm->repeatHeaders); // ここで設定すると毎フレームSPS/PPSが入ってしまう
        //m_params.SetParam(AMF_VIDEO_ENCODER_INSERT_PPS, prm->repeatHeaders);
        //m_params.SetParam(AMF_VIDEO_ENCODER_PICTURE_STRUCTURE,                (amf_int64)((m_picStruct & RGY_PICSTRUCT_INTERLACED) ? AMF_VIDEO_ENCODER_SCANTYPE_INTERLACED : AMF_VIDEO_ENCODER_SCANTYPE_PROGRESSIVE);
        //m_params.SetParam(AMF_VIDEO_ENCODER_MARK_CURRENT_WITH_LTR_INDEX,    false);
        //m_params.SetParam(AMF_VIDEO_ENCODER_FORCE_LTR_REFERENCE_BITFIELD,   (amf_int64)0);

        //m_params.SetParam(AMF_VIDEO_ENCODER_OUTPUT_DATA_TYPE, AMF_VIDEO_ENCODER_OUTPUT_DATA_TYPE_ENUM);
        //m_params.SetParam(AMF_VIDEO_ENCODER_OUTPUT_MARKED_LTR_INDEX, (amf_int64)-1);
        //m_params.SetParam(AMF_VIDEO_ENCODER_OUTPUT_REFERENCED_LTR_INDEX_BITFIELD, (amf_int64)0);
        if (m_encVUI.colorrange == RGY_COLORRANGE_FULL) {
            m_params.SetParam(AMF_VIDEO_ENCODER_FULL_RANGE_COLOR, true);
        }
        if (prm->deblockFilter.has_value()) {
            m_params.SetParam(AMF_VIDEO_ENCODER_DE_BLOCKING_FILTER, prm->deblockFilter.value());
        }
    } else if (prm->codec == RGY_CODEC_HEVC) {
        m_params.SetParam(AMF_VIDEO_ENCODER_HEVC_TIER,                            (amf_int64)prm->codecParam[prm->codec].nTier);

        if (prm->nQPMin.has_value()) {
            m_params.SetParam(AMF_VIDEO_ENCODER_HEVC_MIN_QP_I,                        (amf_int64)prm->nQPMin.value());
        }
        if (prm->nQPMax.has_value()) {
            m_params.SetParam(AMF_VIDEO_ENCODER_HEVC_MAX_QP_I,                        (amf_int64)prm->nQPMax.value());
        }
        if (prm->nQPMinInter.has_value()) {
            m_params.SetParam(AMF_VIDEO_ENCODER_HEVC_MIN_QP_P,                        (amf_int64)prm->nQPMinInter.value());
        }
        if (prm->nQPMaxInter.has_value()) {
            m_params.SetParam(AMF_VIDEO_ENCODER_HEVC_MAX_QP_P,                        (amf_int64)prm->nQPMaxInter.value());
        }

        if (prm->deblockFilter.has_value()) {
            m_params.SetParam(AMF_VIDEO_ENCODER_HEVC_DE_BLOCKING_FILTER_DISABLE, !prm->deblockFilter.value());
        }
        if (m_encVUI.colorrange == RGY_COLORRANGE_FULL) {
            m_params.SetParam(AMF_VIDEO_ENCODER_HEVC_NOMINAL_RANGE,                   (amf_int64)AMF_VIDEO_ENCODER_HEVC_NOMINAL_RANGE_FULL);
        }

        //m_params.SetParam(AMF_VIDEO_ENCODER_HEVC_INSERT_HEADER,                   prm->repeatHeaders || require_repeat_headers()); // ここで設定すると毎フレームVPS/SPS/PPSが入ってしまう
    } else if (prm->codec == RGY_CODEC_AV1) {
        if (prm->tiles > 0) {
            m_params.SetParam(AMF_VIDEO_ENCODER_AV1_TILES_PER_FRAME, (amf_int64)prm->tiles);
        }
        if (prm->cdefMode.has_value()) {
            m_params.SetParam(AMF_VIDEO_ENCODER_AV1_CDEF_MODE,           (amf_int64)prm->cdefMode.value());
        }
        if (prm->cdfUpdate.has_value()) {
            m_params.SetParam(AMF_VIDEO_ENCODER_AV1_CDF_UPDATE,          prm->cdfUpdate.value());
        }
        if (prm->cdfFrameEndUpdate.has_value()) {
            m_params.SetParam(AMF_VIDEO_ENCODER_AV1_CDF_FRAME_END_UPDATE_MODE, (amf_int64)(prm->cdfFrameEndUpdate.value() ? AMF_VIDEO_ENCODER_AV1_CDF_FRAME_END_UPDATE_MODE_ENABLE_DEFAULT : AMF_VIDEO_ENCODER_AV1_CDF_FRAME_END_UPDATE_MODE_DISABLE));
        }
        //これをいれないと、1920x1080などの解像度が正常に扱えない
        m_params.SetParam(AMF_VIDEO_ENCODER_AV1_ALIGNMENT_MODE, (amf_int64)AMF_VIDEO_ENCODER_AV1_ALIGNMENT_MODE_NO_RESTRICTIONS);
        if (prm->aqMode.has_value()) {
            m_params.SetParam(AMF_VIDEO_ENCODER_AV1_AQ_MODE,             (amf_int64)prm->aqMode.value());
        }
        m_params.SetParam(AMF_VIDEO_ENCODER_AV1_SCREEN_CONTENT_TOOLS, prm->screenContentTools);
        if (prm->screenContentTools) {
            m_params.SetParam(AMF_VIDEO_ENCODER_AV1_PALETTE_MODE, prm->paletteMode);
            m_params.SetParam(AMF_VIDEO_ENCODER_AV1_FORCE_INTEGER_MV, prm->forceIntegerMV);
        }
        if (prm->nQPMin.has_value()) {
            m_params.SetParam(AMF_VIDEO_ENCODER_AV1_MIN_Q_INDEX_INTRA, (amf_int64)prm->nQPMin.value());
        }
        if (prm->nQPMax.has_value()) {
            m_params.SetParam(AMF_VIDEO_ENCODER_AV1_MAX_Q_INDEX_INTRA, (amf_int64)prm->nQPMax.value());
        }
        if (prm->nQPMinInter.has_value()) {
            m_params.SetParam(AMF_VIDEO_ENCODER_AV1_MIN_Q_INDEX_INTER, (amf_int64)prm->nQPMinInter.value());
        }
        if (prm->nQPMaxInter.has_value()) {
            m_params.SetParam(AMF_VIDEO_ENCODER_AV1_MAX_Q_INDEX_INTER, (amf_int64)prm->nQPMaxInter.value());
        }
        if (prm->bframes.has_value()) {
            m_params.SetParam(AMF_VIDEO_ENCODER_AV1_MAX_CONSECUTIVE_BPICTURES, (amf_int64)(prm->bframes.value() > 0 ? 3 : 0));
            m_params.SetParam(AMF_VIDEO_ENCODER_AV1_B_PIC_PATTERN, (amf_int64)prm->bframes.value());
        }
        if (prm->adaptMiniGOP.has_value()) {
            m_params.SetParam(AMF_VIDEO_ENCODER_AV1_ADAPTIVE_MINIGOP, prm->adaptMiniGOP.value());
        }
    } else {
        PrintMes(RGY_LOG_ERROR, _T("Unsupported codec.\n"));
        return RGY_ERR_UNSUPPORTED;
    }
    // AMF_PARAM_ENCODER_USAGE は必ず設定する必要がある
    if (m_params.CountParam(AMF_PARAM_ENCODER_USAGE) == 0) {
        PrintMes(RGY_LOG_ERROR, _T("Failed to find AMF_PARAM_ENCODER_USAGE.\n"));
        return RGY_ERR_UNSUPPORTED;
    }
    // --dynamic-rc 再起動用のスナップショット:
    // パラメータ組み立て完了 (3段Apply直前) の時点コピーを保持する。
    // 再起動時はこのコピーにRCオーバーライドを適用して新コンポーネントに適用する
    m_paramsBase = m_params;
    // Usage is preset that will set many parameters
    m_params.Apply(m_pEncoder, AMF_PARAM_ENCODER_USAGE, m_pLog.get());
    PrintMes(RGY_LOG_DEBUG, _T("pushed usage params.\n"));
    // override some usage parameters
    m_params.Apply(m_pEncoder, AMF_PARAM_STATIC, m_pLog.get());
    PrintMes(RGY_LOG_DEBUG, _T("pushed static params.\n"));

    m_params.Apply(m_pEncoder, AMF_PARAM_DYNAMIC, m_pLog.get());
    PrintMes(RGY_LOG_DEBUG, _T("pushed dynamic params.\n"));

    if (AMF_OK != (res = initAMFEncoderComponent(m_pEncoder, formatIn))) {
#if ENABLE_PROBE_BUILD
        rgy_probe::remember_failure(rgy_probe::failure(res == AMF_CODEC_NOT_SUPPORTED ? "unsupported_codec" : "encoder_init_failed",
            "AMFComponent::Init", static_cast<int>(res), rgy_probe::utf8(AMFRetString(res))));
#endif
        PrintMes(RGY_LOG_ERROR, _T("Failed to initalize encoder: %s.\n"), AMFRetString(res));
        return err_to_rgy(res);
    }
    PrintMes(RGY_LOG_DEBUG, _T("initalized encoder.\n"));
    return RGY_ERR_NONE;
}

// --dynamic-rc ゾーンの検証と正規化。
// 無効なゾーンは m_dynamicRC に含めない (その範囲のフレームは基本設定でエンコードされる)。
// AMFにはストリーム中のパラメータ再反映APIがなく、ゾーン切り替えはエンコーダコンポーネント
// の作り直しで行うため、ここで事前検証してストリーム中のInit失敗を避ける。
// ソートは行わない (先勝ちセマンティクス、QSVEnc/NVEncと同じ)。
void VCECore::CheckDynamicRCParams(VCEParam *prm) {
    m_dynamicRC.clear();
    if (prm->dynamicRC.empty()) {
        return;
    }

    amf::AMFCapsPtr encoderCaps;
    if (m_pEncoder == nullptr || m_pEncoder->GetCaps(&encoderCaps) != AMF_OK) {
        // ここで能力が取得できなければ基本のInitも失敗するため、ゾーン全部を無効化して続行する方が安全
        PrintMes(RGY_LOG_WARN, _T("Failed to get encoder capabilities, --dynamic-rc disabled.\n"));
        return;
    }
    bool preAnalysisSupported = false;
    encoderCaps->GetProperty(AMF_PARAM_CAP_PRE_ANALYSIS(prm->codec), &preAnalysisSupported);
    const int encBitDepth = GetEncoderBitdepth(prm);
    int maxBitrate = 0;
    encoderCaps->GetProperty(AMF_PARAM_CAP_MAX_BITRATE(prm->codec), &maxBitrate);
    maxBitrate /= 1000;

    // RCメソッドのデバイス対応状況 (列挙値はコーデックごとに異なるためデバイス側の列挙で判定する)
    const amf::AMFPropertyInfo *props = nullptr;
    m_pEncoder->GetPropertyInfo(AMF_PARAM_RATE_CONTROL_METHOD(prm->codec), &props);

    for (const auto &origZone : prm->dynamicRC) {
        auto zone = origZone;
        bool rcSupported = false;
        if (props != nullptr) {
            for (auto penum = props->pEnumDescription; penum->name; penum++) {
                if (penum->value == zone.rateControl) {
                    rcSupported = true;
                    break;
                }
            }
        }
        if (!rcSupported) {
            PrintMes(RGY_LOG_WARN, _T("--dynamic-rc: %s mode is not supported on this device, range disabled.\n"),
                get_dynamic_rc_mode_name(prm->codec, zone.rateControl));
            continue;
        }
        if (zone.rateControl == get_codec_qvbr(prm->codec)) {
            // qvbrLevelの範囲検証 (基本RCには上限チェックがないためゾーン側で明示する)
            if (zone.qvbrLevel < 0 || zone.qvbrLevel > 51) {
                PrintMes(RGY_LOG_WARN, _T("--dynamic-rc: QVBR level should be in range of 0 - 51 (%d specified), range disabled.\n"),
                    zone.qvbrLevel);
                continue;
            }
            if (!preAnalysisSupported || encBitDepth > 8) {
                // 基本RCはエラー終了するが、ゾーンだけのためにエンコード全体は落とさない
                // (QSVEncの「非対応ゾーンは警告して無効化」方針に揃える)
                PrintMes(RGY_LOG_WARN, _T("--dynamic-rc: qvbr mode requires pre-analysis which is not supported on this device (%d bit depth), range disabled.\n"),
                    encBitDepth);
                continue;
            }
        } else if (zone.rateControl == get_codec_hqvbr(prm->codec) || zone.rateControl == get_codec_hqcbr(prm->codec)) {
            if (!preAnalysisSupported || encBitDepth > 8) {
                // 基本RCと同じ挙動: vbr/cbrへフォールバック
                if (zone.rateControl == get_codec_hqvbr(prm->codec)) {
                    zone.rateControl = get_codec_vbr(prm->codec);
                    PrintMes(RGY_LOG_WARN, _T("--dynamic-rc: vbrhq mode switching to vbr mode, as vbrhq mode requires pre-analysis which is not supported on this device!\n"));
                } else {
                    zone.rateControl = get_codec_cbr(prm->codec);
                    PrintMes(RGY_LOG_WARN, _T("--dynamic-rc: cbrhq mode switching to cbr mode, as cbrhq mode requires pre-analysis which is not supported on this device!\n"));
                }
            }
        }
        // ビットレート クランプ (基本RCと同じ)。デバイス最大値が取得できない (0) 場合はクランプしない
        if (maxBitrate > 0) {
            if (zone.nBitrate > maxBitrate) {
                PrintMes(RGY_LOG_WARN, _T("--dynamic-rc: Max supported %s bitrate on this platform is %d (%d specified).\n"),
                    CodecToStr(prm->codec).c_str(), maxBitrate, zone.nBitrate);
                zone.nBitrate = maxBitrate;
                zone.nMaxBitrate = maxBitrate;
            }
            if (zone.nMaxBitrate > maxBitrate) {
                PrintMes(RGY_LOG_WARN, _T("--dynamic-rc: Max supported %s bitrate on this platform is %d (%d specified).\n"),
                    CodecToStr(prm->codec).c_str(), maxBitrate, zone.nMaxBitrate);
                zone.nMaxBitrate = maxBitrate;
            }
        }
        m_dynamicRC.push_back(zone);
    }

    if (!m_dynamicRC.empty() && m_pLog->getLogLevel(RGY_LOGT_CORE) <= RGY_LOG_DEBUG) {
        // 検証・正規化後の実効ゾーンをダンプする (QSVEnc/NVEncと同じ)
        PrintMes(RGY_LOG_DEBUG, _T("DynamicRC:\n%s"), printParams(m_encCodec, m_dynamicRC).c_str());
    }
}

// 指定RCゾーン (nullptrなら基本設定) のエンコーダコンポーネントを新規生成して初期化まで行う。
// --dynamic-rc ゾーン境界到達時に PipelineTaskAMFEncode から呼ばれる (旧コンポーネントの
// ドレイン完了後が前提)。旧コンポーネントはここで破棄し、成功時 m_pEncoder を新コンポーネントに
// 更新する。失敗時 m_pEncoder = nullptr (VCECore::Terminate()の二重破棄を避ける)。
// タスク側は戻り値の newEnc で自前の m_encoder を差し替える。
RGY_ERR VCECore::replaceEncoderComponent(const VCERCParam *rc, amf::AMFComponentPtr &newEnc) {
    AMF_RESULT res = AMF_OK;

    // 旧コンポーネントの破棄 (タスク側の m_encoder は呼び出し後に newEnc で差し替えられる)
    if (m_pEncoder != nullptr) {
        try {
            m_pEncoder->Terminate();
        } catch (...) {
            PrintMes(RGY_LOG_WARN, _T("Failed to terminate old encoder component on dynamic-rc switch.\n"));
        }
        m_pEncoder = nullptr;
    }

    if (AMF_OK != (res = m_pFactory->CreateComponent(m_dev->context(), codec_rgy_to_enc(m_encCodec), &newEnc))) {
        PrintMes(RGY_LOG_ERROR, _T("Failed to AMFCreateComponent on dynamic-rc switch: %s.\n"), AMFRetString(res));
        return err_to_rgy(res);
    }

    // スナップショット再利用: initEncoder完了時に確保した m_paramsBase をコピーしRCオーバーライドを適用する。
    // これにより initEncoder() の巨大なパラメータ設定ブロックを二重化せずに済む。
    AMFParams params = m_paramsBase;
    const RGY_CODEC codec = m_encCodec;
    if (rc != nullptr) {
        params.SetParam(AMF_PARAM_RATE_CONTROL_METHOD(codec), (amf_int64)rc->rateControl);
        if (rc->rateControl == get_codec_cqp(codec)) {
            params.SetParam(AMF_PARAM_QP_I(codec), (amf_int64)rc->qp.qpI);
            params.SetParam(AMF_PARAM_QP_P(codec), (amf_int64)rc->qp.qpP);
            // AMF_PARAM_QP_BはHEVCだとnullptrを返すためスキップする (基本設定の4088-4090行と同形)
            if (AMF_PARAM_QP_B(codec) != nullptr) {
                params.SetParam(AMF_PARAM_QP_B(codec), (amf_int64)rc->qp.qpB);
            }
        }
        // nBitrateが0ならスナップショット値を維持する (基本RCの --qvbr が nBitrate=0 を許すのと同じセマンティクス)
        if (rc->nBitrate > 0) {
            params.SetParam(AMF_PARAM_TARGET_BITRATE(codec), (amf_int64)rc->nBitrate * 1000);
        }
        if (rc->nMaxBitrate > 0) {
            params.SetParam(AMF_PARAM_PEAK_BITRATE(codec), (amf_int64)rc->nMaxBitrate * 1000);
        }
        if (rc->rateControl == get_codec_qvbr(codec)) {
            params.SetParam(AMF_PARAM_QVBR_QUALITY_LEVEL(codec), (amf_int64)rc->qvbrLevel);
        }
        // PA整合: ゾーンがPA(qvbr/vbrhq/cbrhq)を要求し基本設定でPAが無効ならコピー上で有効化する
        // (PAの他パラメータはスナップショットに無いのでAMF既定値が使われる)。
        // 基本設定でPAが有効でもゾーンがPA不要モードなら無効化しない
        // (AMF上PAはVBR系以外では実質無効なはずなので中途で切らなくてよい)。
        const bool paRequired = (rc->rateControl == get_codec_qvbr(codec)
            || rc->rateControl == get_codec_hqvbr(codec)
            || rc->rateControl == get_codec_hqcbr(codec));
        if (paRequired) {
            // 基本PAが無効だとスナップショットのPRE_ANALYSIS_ENABLEは空値 (値がセットされない) なので、
            // 空値かどうかで基本PAの有無を判定する
            amf::AMFVariant varPA;
            bool paEnabledBase = false;
            if (params.GetParam(AMF_PARAM_PRE_ANALYSIS_ENABLE(codec), static_cast<amf::AMFVariantStruct *>(&varPA)) == RGY_ERR_NONE
                && varPA.type != amf::AMF_VARIANT_EMPTY) {
                paEnabledBase = static_cast<amf_bool>(varPA);
            }
            if (!paEnabledBase) {
                params.SetParam(AMF_PARAM_PRE_ANALYSIS_ENABLE(codec), true);
            }
        }
    }

    // initEncoder()と同じ3段Apply (USAGE → STATIC → DYNAMIC)を新コンポーネントへ適用する
    params.Apply(newEnc, AMF_PARAM_ENCODER_USAGE, m_pLog.get());
    params.Apply(newEnc, AMF_PARAM_STATIC, m_pLog.get());
    params.Apply(newEnc, AMF_PARAM_DYNAMIC, m_pLog.get());

    const amf::AMF_SURFACE_FORMAT formatIn = csp_rgy_to_enc(m_encCSP);
    if (AMF_OK != (res = initAMFEncoderComponent(newEnc, formatIn))) {
        PrintMes(RGY_LOG_ERROR, _T("Failed to initalize encoder on dynamic-rc switch: %s.\n"), AMFRetString(res));
        newEnc = nullptr;
        return err_to_rgy(res);
    }
    PrintMes(RGY_LOG_DEBUG, _T("initalized encoder on dynamic-rc switch.\n"));

    m_pEncoder = newEnc;
    return RGY_ERR_NONE;
}

RGY_ERR VCECore::checkGPUListByEncoder(std::vector<std::unique_ptr<VCEDevice>> &gpuList, VCEParam *prm, int deviceId) {
    const int encBitdepth = GetEncoderBitdepth(prm);
    const auto encCsp = GetEncoderCSP(prm);
    if (encCsp == RGY_CSP_NA) {
        PrintMes(RGY_LOG_ERROR, _T("Unknown Error in GetEncoderCSP().\n"));
        return RGY_ERR_UNSUPPORTED;
    }
    if (deviceId >= 0) {
        for (auto gpu = gpuList.begin(); gpu != gpuList.end(); ) {
            if ((*gpu)->id() != deviceId) {
                gpu = gpuList.erase(gpu);
                continue;
            }
            gpu++;
        }
        if (gpuList.size() == 0) {
            PrintMes(RGY_LOG_ERROR, _T("Selected device #%d not found\n"), deviceId);
            return RGY_ERR_NOT_FOUND;
        }
    }
#if ENABLE_VAAPI
    if (m_backend == VCEBackend::VAAPI) {
        const int outputWidth = prm->input.dstWidth > 0 ? prm->input.dstWidth
            : prm->input.srcWidth - prm->input.crop.e.left - prm->input.crop.e.right;
        const int outputHeight = prm->input.dstHeight > 0 ? prm->input.dstHeight
            : prm->input.srcHeight - prm->input.crop.e.bottom - prm->input.crop.e.up;
        tstring message;
        int highBitDepthSupportCount = 0;
        if (prm->codec != RGY_CODEC_RAW && prm->codec != RGY_CODEC_AVCODEC) {
            for (auto gpu = gpuList.begin(); gpu != gpuList.end();) {
                auto *va = (*gpu)->va();
                const auto& caps = va->encCaps(prm->codec);
                if (!caps.available) {
                    message += strsprintf(_T("GPU #%d (%s) does not support %s encoding.\n"),
                        (*gpu)->id(), (*gpu)->name().c_str(), CodecToStr(prm->codec).c_str());
                    gpu = gpuList.erase(gpu);
                    continue;
                }
                if (encBitdepth > 8 && caps.support10bit) {
                    highBitDepthSupportCount++;
                } else if (encBitdepth > 8 && !prm->ctrl.fallbackBitdepth) {
                    message += strsprintf(_T("GPU #%d (%s) does not support %d-bit %s encoding.\n"),
                        (*gpu)->id(), (*gpu)->name().c_str(), encBitdepth, CodecToStr(prm->codec).c_str());
                    gpu = gpuList.erase(gpu);
                    continue;
                }
                if ((caps.maxWidth > 0 && outputWidth > caps.maxWidth)
                    || (caps.maxHeight > 0 && outputHeight > caps.maxHeight)) {
                    message += strsprintf(_T("GPU #%d (%s) does not support output resolution %dx%d (maximum %dx%d).\n"),
                        (*gpu)->id(), (*gpu)->name().c_str(), outputWidth, outputHeight, caps.maxWidth, caps.maxHeight);
                    gpu = gpuList.erase(gpu);
                    continue;
                }
                if (prm->rateControl == get_codec_qvbr(prm->codec) && !(caps.rcModes & RGY_VA_RC_QVBR)) {
                    message += strsprintf(_T("GPU #%d (%s) does not support QVBR for %s encoding.\n"),
                        (*gpu)->id(), (*gpu)->name().c_str(), CodecToStr(prm->codec).c_str());
                    gpu = gpuList.erase(gpu);
                    continue;
                }
                gpu++;
            }
            // 10bit深度のフォールバックが有効なとき (AMF側と同じ扱い)
            if (encBitdepth > 8 && prm->ctrl.fallbackBitdepth && !gpuList.empty()) {
                if (highBitDepthSupportCount > 0) {
                    // 10bit深度のサポートがあるGPUがあるときは、10bit深度をサポートしないGPUは外す
                    for (auto gpu = gpuList.begin(); gpu != gpuList.end();) {
                        if (!(*gpu)->va()->encCaps(prm->codec).support10bit) {
                            gpu = gpuList.erase(gpu);
                            continue;
                        }
                        gpu++;
                    }
                } else {
                    // 10bit深度のサポートがあるGPUがないときは、8bit深度に変更する
                    PrintMes(RGY_LOG_WARN, _T("GPU(s) does not support %d bit %s depth encoding, fallback to 8bit.\n"), prm->outputDepth, CodecToStr(prm->codec).c_str());
                    prm->outputDepth = 8;
                    if (prm->codec == RGY_CODEC_H264) {
                        prm->codecParam[prm->codec].nProfile = AMF_VIDEO_ENCODER_PROFILE_HIGH;
                    } else if (prm->codec == RGY_CODEC_HEVC) {
                        prm->codecParam[prm->codec].nProfile = AMF_VIDEO_ENCODER_HEVC_PROFILE_MAIN;
                    }
                }
            }
            if (prm->bframes.value_or(0) > 0 && std::any_of(gpuList.begin(), gpuList.end(), [prm](const auto& gpu) {
                    return gpu->va()->encCaps(prm->codec).maxRefL1 > 0;
                })) {
                // B フレームの有無が子ごとに異なると、チャンク境界で DTS が逆戻りする。
                for (auto gpu = gpuList.begin(); gpu != gpuList.end();) {
                    if ((*gpu)->va()->encCaps(prm->codec).maxRefL1 <= 0) {
                        PrintMes(RGY_LOG_DEBUG, _T("GPU #%d (%s) excluded: %s B-frames require maxRefL1 > 0.\n"),
                            (*gpu)->id(), (*gpu)->name().c_str(), CodecToStr(prm->codec).c_str());
                        gpu = gpuList.erase(gpu);
                    } else {
                        gpu++;
                    }
                }
            }
        }
        if (!message.empty()) {
            PrintMes(gpuList.empty() ? RGY_LOG_ERROR : RGY_LOG_DEBUG, _T("%s"), message.c_str());
        }
        return gpuList.empty() ? RGY_ERR_UNSUPPORTED : RGY_ERR_NONE;
    }
#endif
    if (prm->ctrl.skipHWEncodeCheck) {
        return RGY_ERR_NONE;
    }
    const auto formatIn = csp_rgy_to_enc(encCsp);
    const auto formatOut = formatIn;
    int highBitDepthSupportCount = 0;
#if ENABLE_PROBE_BUILD
    rgy_probe::Json capsFailure;
    const bool singleCandidate = gpuList.size() == 1;
#endif
    //エンコーダの対応をチェック
    tstring message; //GPUチェックのメッセージ
    for (auto gpu = gpuList.begin(); gpu != gpuList.end(); ) {
        if (prm->codec != RGY_CODEC_RAW && prm->codec != RGY_CODEC_AVCODEC) {
            PrintMes(RGY_LOG_DEBUG, _T("Checking GPU #%d (%s) for codec %s.\n"),
                (*gpu)->id(), (*gpu)->name().c_str(), CodecToStr(prm->codec).c_str());
            //コーデックのチェック
            amf::AMFCapsPtr encoderCaps = (*gpu)->getEncCaps(prm->codec);
            if (encoderCaps == nullptr) {
#if ENABLE_PROBE_BUILD
                if (singleCandidate) {
                    rgy_probe::set_device((*gpu)->probeIdentity());
                }
                if (capsFailure.is_null()) {
                    capsFailure = (*gpu)->probeEncoderCapsFailure(prm->codec);
                }
#endif
                message += strsprintf(_T("GPU #%d (%s) does not support %s encoding.\n"),
                    (*gpu)->id(), (*gpu)->name().c_str(), CodecToStr(prm->codec).c_str());
                gpu = gpuList.erase(gpu);
                continue;
            }

            amf::AMF_ACCELERATION_TYPE accelType = encoderCaps->GetAccelerationType();
            PrintMes(RGY_LOG_DEBUG, _T("  acceleration: %s.\n"), AccelTypeToString(accelType).c_str());
            if (accelType != amf::AMF_ACCEL_GPU && accelType != amf::AMF_ACCEL_HARDWARE) {
                message += strsprintf(_T("GPU #%d (%s) does not HW Acceleration of %s encoding.\n"),
                    (*gpu)->id(), (*gpu)->name().c_str(), CodecToStr(prm->codec).c_str());
                gpu = gpuList.erase(gpu);
                continue;
            }

            //HEVCについてはmain10が無効だと返す場合があるので、チェックしないようにする
            if (prm->codec != RGY_CODEC_HEVC || !IGNORE_HEVC_PROFILE_CAP) {
                int maxProfile = 0;
                encoderCaps->GetProperty(AMF_PARAM_CAP_MAX_PROFILE(prm->codec), &maxProfile);
                PrintMes(RGY_LOG_DEBUG, _T("  Max Profile: %s.\n"), get_cx_desc(get_profile_list(prm->codec), maxProfile));
                if (prm->codecParam[prm->codec].nProfile > maxProfile) {
                    message += strsprintf(_T("GPU #%d (%s) does not support %s %s profile (max supported: %s).\n"),
                                        (*gpu)->id(), (*gpu)->name().c_str(), CodecToStr(prm->codec).c_str(),
                                        get_cx_desc(get_profile_list(prm->codec), prm->codecParam[prm->codec].nProfile),
                                        get_cx_desc(get_profile_list(prm->codec), maxProfile));
                    gpu = gpuList.erase(gpu);
                    continue;
                }
            }

            int maxLevel = 0;
            encoderCaps->GetProperty(AMF_PARAM_CAP_MAX_LEVEL(prm->codec), &maxLevel);
            PrintMes(RGY_LOG_DEBUG, _T("  Max Level: %s.\n"), get_cx_desc(get_level_list(prm->codec), maxLevel));
            if (prm->codecParam[prm->codec].nLevel > maxLevel) {
                message += strsprintf(_T("GPU #%d (%s) does not support %s Level %s (max supported: %s).\n"),
                    (*gpu)->id(), (*gpu)->name().c_str(), CodecToStr(prm->codec).c_str(),
                    get_cx_desc(get_level_list(prm->codec), prm->codecParam[prm->codec].nLevel),
                    get_cx_desc(get_level_list(prm->codec), maxLevel));
                gpu = gpuList.erase(gpu);
                continue;
            }

            if (false) { // 入力フォーマットについてはチェックしないようにする
                amf::AMFIOCapsPtr inputCaps;
                if (encoderCaps->GetInputCaps(&inputCaps) == AMF_OK) {
                    bool formatSupported = false;
                    int numOfFormats = inputCaps->GetNumOfFormats();
                    for (int i = 0; i < numOfFormats; i++) {
                        amf::AMF_SURFACE_FORMAT format;
                        amf_bool native = false;
                        if (inputCaps->GetFormatAt(i, &format, &native) == AMF_OK && format == formatIn) {
                            formatSupported = true;
                            break;
                        }
                    }
                    if (!formatSupported) {
                        message += strsprintf(_T("GPU #%d (%s) [%s] does not support input format %s.\n"),
                            (*gpu)->id(), (*gpu)->name().c_str(), CodecToStr(prm->codec).c_str(),
                            m_pTrace->SurfaceGetFormatName(formatIn));
                        gpu = gpuList.erase(gpu);
                        continue;
                    }
                }
            }

            amf::AMFIOCapsPtr outputCaps;
            if (encoderCaps->GetOutputCaps(&outputCaps) == AMF_OK) {
                if (false) {
                    int minWidth, maxWidth;
                    outputCaps->GetWidthRange(&minWidth, &maxWidth);
                    if (m_encWidth < minWidth || maxWidth < m_encWidth) {
                        message += strsprintf(_T("GPU #%d (%s) [%s] does not support width %d (supported %d - %d).\n"),
                            (*gpu)->id(), (*gpu)->name().c_str(), CodecToStr(prm->codec).c_str(),
                            m_encWidth, minWidth, maxWidth);
                        gpu = gpuList.erase(gpu);
                        continue;
                    }

                    int minHeight, maxHeight;
                    outputCaps->GetHeightRange(&minHeight, &maxHeight);
                    if (m_encHeight < minHeight || maxHeight < m_encHeight) {
                        message += strsprintf(_T("GPU #%d (%s) [%s] does not support height %d (supported %d - %d).\n"),
                            (*gpu)->id(), (*gpu)->name().c_str(), CodecToStr(prm->codec).c_str(),
                            m_encHeight, minHeight, maxHeight);
                        gpu = gpuList.erase(gpu);
                        continue;
                    }
                }
                if (false) { // 出力フォーマットについてはチェックしないようにする
                    bool formatSupported = false;
                    int numOfFormats = outputCaps->GetNumOfFormats();
                    for (int i = 0; i < numOfFormats; i++) {
                        amf::AMF_SURFACE_FORMAT format;
                        amf_bool native = false;
                        if (outputCaps->GetFormatAt(i, &format, &native) == AMF_OK && format == formatOut) {
                            formatSupported = true;
                            break;
                        }
                    }
                    if (!formatSupported) {
                        message += strsprintf(_T("GPU #%d (%s) [%s] does not support ouput format %s.\n"),
                            (*gpu)->id(), (*gpu)->name().c_str(), CodecToStr(prm->codec).c_str(),
                            m_pTrace->SurfaceGetFormatName(formatOut));
                        gpu = gpuList.erase(gpu);
                        continue;
                    }
                }
                //インタレ保持のチェック
                const bool interlacedEncoding =
                    (prm->input.picstruct & RGY_PICSTRUCT_INTERLACED)
                    && !hasVppDeinterlacer(prm, true)
                    && !prm->vpp.rff.enable;
                if (interlacedEncoding
                    && !outputCaps->IsInterlacedSupported()) {
                    message += strsprintf(_T("GPU #%d (%s) does not support %s interlaced encoding.\n"),
                        (*gpu)->id(), (*gpu)->name().c_str(), CodecToStr(prm->codec).c_str());
                    gpu = gpuList.erase(gpu);
                    continue;
                }
            }
            if (encBitdepth > 8) {
                if (encBitdepth == 10) {
                    bool Support10bitDepth = false;
                    if (encoderCaps->GetProperty(VCEDevice::CAP_10BITDEPTH, &Support10bitDepth) == AMF_OK && Support10bitDepth) {
                        highBitDepthSupportCount++;
                    } else if (prm->ctrl.fallbackBitdepth) {
                        // fallbackが有効のときはここではなにもしない
                    } else {
                        message += strsprintf(_T("GPU #%d (%s) does not support 10bit depth %s encoding.\n"), (*gpu)->id(), (*gpu)->name().c_str(), CodecToStr(prm->codec).c_str());
                        gpu = gpuList.erase(gpu);
                        continue;
                    }
                } else {
                    PrintMes(RGY_LOG_ERROR, _T("Unsupported output bit depth: %d.\n"), encBitdepth);
                    return RGY_ERR_UNSUPPORTED;
                }
            }

            { //レート制御のチェック
                amf::AMFComponentPtr encoder;
                if (m_pFactory->CreateComponent((*gpu)->context(), codec_rgy_to_enc(prm->codec), &encoder) == AMF_OK) {
                    const amf::AMFPropertyInfo* props = nullptr;
                    encoder->GetPropertyInfo(AMF_PARAM_RATE_CONTROL_METHOD(prm->codec), &props);
                    bool rateControlSupported = false;
                    for (auto penum = props->pEnumDescription; !rateControlSupported && penum->name; penum++) {
                        if (penum->value == prm->rateControl) rateControlSupported = true;
                    }
                    if (!rateControlSupported) {
                        message += strsprintf(_T("GPU #%d (%s) does not support %s %s mode.\n"), (*gpu)->id(), (*gpu)->name().c_str(),
                            CodecToStr(prm->codec).c_str(), get_cx_desc(get_rc_method(prm->codec), prm->rateControl));
                        gpu = gpuList.erase(gpu);
                        continue;
                    }
                }
                encoder->Clear();
            }
        }

        if (m_pFileReader->getInputCodec() != RGY_CODEC_UNKNOWN) {
            const auto dec_csp = (*gpu)->getHWDecCodecCsp();
            if (dec_csp.count(prm->input.codec) == 0) {
                message += strsprintf(_T("GPU #%d (%s) does not support %s decoding.\n"), (*gpu)->id(), (*gpu)->name().c_str(), CodecToStr(prm->input.codec).c_str());
                gpu = gpuList.erase(gpu);
                continue;
            }
            const auto targetCsp = RGY_CSP_BIT_DEPTH[prm->input.csp] > 8 ? RGY_CSP_P010 : RGY_CSP_NV12;
            const auto& cuvid_codec_csp = dec_csp.at(prm->input.codec);
            if (std::find(cuvid_codec_csp.begin(), cuvid_codec_csp.end(), targetCsp) == cuvid_codec_csp.end()) {
                message += strsprintf(_T("GPU #%d (%s) does not support %s %s decoding.\n"), (*gpu)->id(), (*gpu)->name().c_str(), CodecToStr(prm->input.codec).c_str(), RGY_CSP_NAMES[targetCsp]);
                gpu = gpuList.erase(gpu);
                continue;
            }
        }

        PrintMes(RGY_LOG_DEBUG, _T("GPU #%d (%s) available for encode.\n"), (*gpu)->id(), (*gpu)->name().c_str());
        gpu++;
    }

    // 10bit深度のフォールバックが有効なとき
    if (encBitdepth > 8 && prm->ctrl.fallbackBitdepth) {
        if (highBitDepthSupportCount > 0) {
            // 10bit深度のサポートがあるGPUがあるときは、10bit深度をサポートしないGPUは外す
            for (auto gpu = gpuList.begin(); gpu != gpuList.end(); ) {
                amf::AMFCapsPtr encoderCaps = (*gpu)->getEncCaps(prm->codec);
                if (encoderCaps == nullptr) {
                    PrintMes(RGY_LOG_ERROR, _T("checkGPUListByEncoder: Unexpected error!.\n"));
                    return RGY_ERR_UNKNOWN;
                }
                bool Support10bitDepth = false;
                if (encoderCaps->GetProperty(VCEDevice::CAP_10BITDEPTH, &Support10bitDepth) != AMF_OK || !Support10bitDepth) {
                    gpu = gpuList.erase(gpu);
                    continue;
                }
                gpu++;
            }
        } else {
            // 10bit深度のサポートがあるGPUがないときは、8bit深度に変更する
            PrintMes(RGY_LOG_WARN, _T("GPU(s) does not support %d bit %s depth encoding, fallback to 8bit.\n"), prm->outputDepth, CodecToStr(prm->codec).c_str());
            prm->outputDepth = 8;
            if (prm->codec == RGY_CODEC_H264) {
                prm->codecParam[prm->codec].nProfile = AMF_VIDEO_ENCODER_PROFILE_HIGH;
            } else if (prm->codec == RGY_CODEC_HEVC) {
                prm->codecParam[prm->codec].nProfile = AMF_VIDEO_ENCODER_HEVC_PROFILE_MAIN;
            }
        }
    }

    PrintMes((gpuList.size() == 0) ? RGY_LOG_ERROR : RGY_LOG_DEBUG, _T("%s\n"), message.c_str());
    if (gpuList.size() == 0) {
#if ENABLE_PROBE_BUILD
        if (!capsFailure.is_null()) {
            rgy_probe::clear_failure();
            rgy_probe::remember_failure(std::move(capsFailure));
        }
#endif
        return RGY_ERR_UNSUPPORTED;
    }
    if (gpuList.size() == 1) {
        return RGY_ERR_NONE;
    }

    if (prm->bframes.value_or(0) > 0) {
        bool support_bframe = false;
        for (auto gpu = gpuList.begin(); gpu != gpuList.end(); gpu++) {
            //コーデックのチェック
            amf::AMFCapsPtr encoderCaps = (*gpu)->getEncCaps(prm->codec);
            if (encoderCaps == nullptr) {
                PrintMes(RGY_LOG_ERROR, _T("checkGPUListByEncoder: Unexpected error!.\n"));
                return RGY_ERR_UNKNOWN;
            }
            if (prm->codec == RGY_CODEC_H264) {
                bool bBPictureSupported = false;
                encoderCaps->GetProperty(AMF_VIDEO_ENCODER_CAP_BFRAMES, &bBPictureSupported);
                support_bframe |= bBPictureSupported;
            }
        }
        //BフレームサポートのあるGPUがあれば、BフレームをサポートしないGPUは除外する
        if (support_bframe) {
            for (auto gpu = gpuList.begin(); gpu != gpuList.end(); ) {
                //コーデックのチェック
                amf::AMFCapsPtr encoderCaps = (*gpu)->getEncCaps(prm->codec);
                if (encoderCaps == nullptr) {
                    PrintMes(RGY_LOG_ERROR, _T("checkGPUListByEncoder: Unexpected error!.\n"));
                    return RGY_ERR_UNKNOWN;
                }
                if (prm->codec == RGY_CODEC_H264) {
                    bool bBPictureSupported = false;
                    encoderCaps->GetProperty(AMF_VIDEO_ENCODER_CAP_BFRAMES, &bBPictureSupported);
                    if (!bBPictureSupported) {
                        PrintMes(RGY_LOG_DEBUG, _T("GPU #%d (%s) [%s] does not support B frame.\n"),
                            (*gpu)->id(), (*gpu)->name().c_str(), CodecToStr(prm->codec).c_str());
                        gpu = gpuList.erase(gpu);
                        continue;
                    }
                }
                gpu++;
            }
        }
    }

    if (prm->pa.enable) {
        //Pre-analysisのチェック
        bool support_preanalysis = false;
        for (auto gpu = gpuList.begin(); gpu != gpuList.end(); gpu++) {
            amf::AMFCapsPtr encoderCaps = (*gpu)->getEncCaps(prm->codec);
            if (encoderCaps == nullptr) {
                PrintMes(RGY_LOG_ERROR, _T("checkGPUListByEncoder: Unexpected error!.\n"));
                return RGY_ERR_UNKNOWN;
            }
            bool preanalysisSupported = false;
            encoderCaps->GetProperty(AMF_PARAM_CAP_PRE_ANALYSIS(prm->codec), &preanalysisSupported);
            support_preanalysis |= preanalysisSupported;
        }
        //Pre-analysisサポートのあるGPUがあれば、Pre-analysisをサポートしないGPUは除外する
        if (support_preanalysis) {
            for (auto gpu = gpuList.begin(); gpu != gpuList.end(); ) {
                amf::AMFCapsPtr encoderCaps = (*gpu)->getEncCaps(prm->codec);
                if (encoderCaps == nullptr) {
                    PrintMes(RGY_LOG_ERROR, _T("checkGPUListByEncoder: Unexpected error!.\n"));
                    return RGY_ERR_UNKNOWN;
                }
                bool preanalysisSupported = false;
                encoderCaps->GetProperty(AMF_PARAM_CAP_PRE_ANALYSIS(prm->codec), &preanalysisSupported);
                if (!preanalysisSupported) {
                    PrintMes(RGY_LOG_DEBUG, _T("GPU #%d (%s) [%s] does not support pre analysis.\n"),
                        (*gpu)->id(), (*gpu)->name().c_str(), CodecToStr(prm->codec).c_str());
                    gpu = gpuList.erase(gpu);
                    continue;
                }
                gpu++;
            }
        }
    }
    return RGY_ERR_NONE;
}

RGY_ERR VCECore::gpuAutoSelect(std::vector<std::unique_ptr<VCEDevice>> &gpuList, const VCEParam *prm, const RGYDeviceUsageLockManager *devUsageLock) {
    if (gpuList.size() <= 1) {
        return RGY_ERR_NONE;
    }
    int maxDeviceUsageCount = 1;
    std::vector<std::pair<int, int64_t>> deviceUsage;
    if (gpuList.size() > 1) {
        deviceUsage = m_deviceUsage->getUsage(devUsageLock);
        for (size_t i = 0; i < deviceUsage.size(); i++) {
            maxDeviceUsageCount = std::max(maxDeviceUsageCount, deviceUsage[i].first);
            if (deviceUsage[i].first > 0) {
                PrintMes(RGY_LOG_DEBUG, _T("Device #%d: %d usage.\n"), i, deviceUsage[i].first);
            }
        }
    }
    const tstring PEPrefix = (prm->ctrl.parallelEnc.isChild()) ? strsprintf(_T("Parallel Enc %d: "), prm->ctrl.parallelEnc.parallelId) : _T("");
#if ENABLE_PERF_COUNTER
    bool counterIsIntialized = m_pPerfMonitor->isPerfCounterInitialized();
    for (int i = 0; i < 4 && !counterIsIntialized; i++) {
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        counterIsIntialized = m_pPerfMonitor->isPerfCounterInitialized();
    }
    std::vector<CounterEntry> entries;
    if (counterIsIntialized) {
        while (!m_pPerfMonitor->isPerfCounterRefreshed()) {
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
        }
        entries = m_pPerfMonitor->GetPerfCountersSystem();
    }
#endif //#if ENABLE_PERF_COUNTER

    std::map<int, double> gpuscore;
    for (const auto &gpu : gpuList) {
#if ENABLE_PERF_COUNTER
        auto counters = RGYGPUCounterWinEntries(entries).filter_luid(gpu->luid()).get();
        auto ve_utilization = std::max(
            RGYGPUCounterWinEntries(counters).filter_type(L"codec").max(), //vce
            RGYGPUCounterWinEntries(counters).filter_type(L"encode").max());
        auto gpu_utilization = std::max(std::max(std::max(
            RGYGPUCounterWinEntries(counters).filter_type(L"cuda").max(), //nvenc
            RGYGPUCounterWinEntries(counters).filter_type(L"compute").max()), //vce-opencl
            RGYGPUCounterWinEntries(counters).filter_type(L"3d").max()), //qsv
            RGYGPUCounterWinEntries(counters).filter_type(L"videoprocessing").max());
        double ve_score = 100.0 * (1.0 - std::pow(ve_utilization / 100.0, 1.0)) * prm->ctrl.gpuSelect.ve;
        double gpu_score = 100.0 * (1.0 - std::pow(gpu_utilization / 100.0, 1.5)) * prm->ctrl.gpuSelect.gpu;
#else
        double ve_score = 0.0;
        double gpu_score = 0.0;
#endif //#if ENABLE_PERF_COUNTER
        const int deviceUsageCount = (int)gpu->id() < (int)deviceUsage.size() ? deviceUsage[gpu->id()].first : 0;
        double usage_score = 100.0 * (maxDeviceUsageCount - deviceUsageCount) / (double)maxDeviceUsageCount;
        double core_score = 0.0;
        double cc_score = 0.0;
        double cl_score = gpu->cl() != nullptr ? 0.0 : -100.0;

        gpuscore[gpu->id()] = usage_score + cc_score + ve_score + gpu_score + core_score + cl_score;
        m_pLog->write(RGY_LOG_DEBUG, RGY_LOGT_CORE_GPU_SELECT, _T("%sGPU #%d (%s) score: %.1f: Use %.1f, VE %.1f, GPU %.1f, CC %.1f, Core %.1f, CL %.1f.\n"), PEPrefix.c_str(), gpu->id(), gpu->name().c_str(),
            gpuscore[gpu->id()], usage_score, ve_score, gpu_score, cc_score, core_score, cl_score);
    }
    std::sort(gpuList.begin(), gpuList.end(), [&](const std::unique_ptr<VCEDevice> &a, const std::unique_ptr<VCEDevice> &b) {
        if (gpuscore.at(a->id()) != gpuscore.at(b->id())) {
            return gpuscore.at(a->id()) > gpuscore.at(b->id());
        }
        return a->id() < b->id();
        });

    PrintMes(RGY_LOG_DEBUG, _T("GPU Priority\n"));
    for (const auto &gpu : gpuList) {
        PrintMes(RGY_LOG_DEBUG, _T("%sGPU #%d (%s): score %.1f\n"), PEPrefix.c_str(), gpu->id(), gpu->name().c_str(), gpuscore[gpu->id()]);
    }
    return RGY_ERR_NONE;
}

#pragma warning(push)
#pragma warning(disable: 4127) //C4127: 条件式が定数です。
RGY_ERR VCECore::initDevice(std::vector<std::unique_ptr<VCEDevice>> &gpuList, int deviceId, const RGYDeviceUsageLockManager *devUsageLock) {
    if (m_backend == VCEBackend::AMF && VULKAN_DEFAULT_DEVICE_ONLY && deviceId > 0) {
        PrintMes(RGY_LOG_ERROR, _T("Currently default device is always used when using vulkan!: selected device = %d\n"), deviceId);
        return RGY_ERR_UNSUPPORTED;
    }
    auto gpu = (deviceId < 0)
        ? gpuList.begin()
        : std::find_if(gpuList.begin(), gpuList.end(), [device_id = deviceId](const std::unique_ptr<VCEDevice> &gpuinfo) {
            return gpuinfo->id() == device_id;
          });
    if (gpu == gpuList.end()) {
        PrintMes(RGY_LOG_ERROR, _T("Selected device #%d not found\n"), deviceId);
        return RGY_ERR_NOT_FOUND;
    }
    PrintMes(RGY_LOG_DEBUG, _T("InitDevice: device #%d (%s) selected.\n"), (*gpu)->id(), (*gpu)->name().c_str());
    m_dev = std::move(*gpu);
    RGY_PROBE(rgy_probe::set_device(m_dev->probeIdentity()));
    if (m_deviceUsage) {
        m_deviceUsage->startProcessMonitor(m_dev->id());
        // 登録を解除するプロセスを起動
        const auto [err_run_proc, child_pid] = m_deviceUsage->startProcessMonitor(m_dev->id());
        if (err_run_proc == RGY_ERR_NONE) {
            // プロセスが起動できたら、その子プロセスのIDを登録する
            m_deviceUsage->add(m_dev->id(), child_pid, devUsageLock);
        }
    }
    return RGY_ERR_NONE;
}
#pragma warning(pop)

RGY_ERR VCECore::initSSIMCalc(VCEParam *prm) {
    if (prm->common.metric.enabled()) {
        if (!m_dev->cl()) {
            if (prm->common.metric.vmaf.enable || prm->common.metric.vshipEnabled()) {
                PrintMes(RGY_LOG_ERROR, _T("OpenCL disabled, %s calculation not supported!\n"), prm->common.metric.enabled_metric().c_str());
                return RGY_ERR_UNSUPPORTED;
            }
            PrintMes(RGY_LOG_WARN, _T("OpenCL disabled, skipping SSIM/PSNR calculation.\n"));
            return RGY_ERR_NONE;
        }
        const auto formatOut = csp_rgy_to_enc(GetEncoderCSP(prm));
        amf::AMFContext::AMFOpenCLLocker locker(m_dev->context());
        unique_ptr<RGYFilterSsim> filterSsim(new RGYFilterSsim(m_dev->cl()));
        shared_ptr<RGYFilterParamSsim> param(new RGYFilterParamSsim());
        param->input = videooutputinfo(
            prm->codec,
            formatOut,
            m_params,
            m_sar,
            m_picStruct,
            m_encVUI
        );
        // VideoSignal未出力時も、エンコーダで解決済みのVUIを評価器へ渡す。
        param->input.vui = m_encVUI;
        param->factory = m_pFactory;
        param->trace = m_pTrace;
        param->context = m_dev->context();
        param->input.srcWidth = m_encWidth;
        param->input.srcHeight = m_encHeight;
        param->bitDepth = prm->outputDepth;
        param->frameIn = (m_pLastFilterParam) ? m_pLastFilterParam->frameOut : RGYFrameInfo(m_encWidth, m_encHeight, GetEncoderCSP(prm), GetEncoderBitdepth(prm), m_picStruct, RGY_MEM_TYPE_GPU_IMAGE);
        param->frameOut = param->frameIn;
        param->frameOut.csp = param->input.csp;
        param->frameIn.mem_type = RGY_MEM_TYPE_GPU;
        param->frameOut.mem_type = RGY_MEM_TYPE_GPU;
        param->baseFps = m_encFps;
        param->bOutOverwrite = false;
        param->threadParam = prm->ctrl.threadParams.get(RGYThreadType::VIDEO_QUALITY);;
        param->metric = prm->common.metric;
        auto sts = filterSsim->init(param, m_pLog);
        if (sts != RGY_ERR_NONE) {
            return sts;
        }
        m_videoQualityMetric = std::move(filterSsim);
    }
    return RGY_ERR_NONE;
}

bool VCECore::VppAfsRffAware() const {
    //vpp-afsのrffが使用されているか
    bool vpp_afs_rff_aware = false;
    for (const auto& filter_block : m_vpFilters) {
        if (filter_block.type == VppFilterType::FILTER_OPENCL) {
            const auto vpp_afs_filter = std::find_if(filter_block.vppcl.begin(), filter_block.vppcl.end(),
                [](const unique_ptr<RGYFilter>& filter) { return typeid(*filter) == typeid(RGYFilterAfs); });
            if (vpp_afs_filter == filter_block.vppcl.end()) continue;
            auto afs_prm = reinterpret_cast<const RGYFilterParamAfs *>((*vpp_afs_filter)->GetFilterParam());
            if (afs_prm != nullptr) {
                vpp_afs_rff_aware |= afs_prm->afs.rff;
            }
        }
    }
    return vpp_afs_rff_aware;
}

// 平均QPを集計するmux出力で、終了時の結果表示が有効な場合だけAMFの統計を回収する。
// 単体ビットストリーム出力はQPを集計しないため、統計のGPU→CPU転送と入力側との競合を省く。
static bool amfNeedsAverageQPStatistics(RGYOutput *writer, RGY_CODEC codec, const RGYLog *log) {
#if ENABLE_AVSW_READER
#if defined(_WIN32)
    const bool codecReturnsAverageQP = codec == RGY_CODEC_H264 || codec == RGY_CODEC_HEVC;
#else
    // Linux(AMF 1.5.0)のH.264は統計を有効にしても平均QPを返さず、回収コストだけがかかるため対象外とする。
    const bool codecReturnsAverageQP = codec == RGY_CODEC_HEVC;
#endif
    return dynamic_cast<RGYOutputAvcodec *>(writer) != nullptr
        && codecReturnsAverageQP
        && (log == nullptr || log->getLogLevel(RGY_LOGT_CORE_RESULT) <= RGY_LOG_INFO);
#else
    return false;
#endif
}

RGY_ERR VCECore::initPipeline(VCEParam *prm) {
    m_pipelineTasks.clear();

    if (m_parallelEnc && m_parallelEnc->id() < 0) {
        // 親プロセスの子プロセスのデータ回収用
        std::unique_ptr<PipelineTaskAudio> taskAudio;
        if (m_pFileWriterListAudio.size() > 0 || hasFilterForStreams(m_vpFilters)) {
            taskAudio = std::make_unique<PipelineTaskAudio>(m_dev->context(), m_pFileReader.get(), m_AudioReaders, m_pFileWriterListAudio, m_vpFilters, 0, m_pLog);
        }
        const auto encOutputTimebase = (ENCODER_QSV) ? to_rgy(HW_NATIVE_TIMEBASE) : m_outputTimebase;
        m_pipelineTasks.push_back(std::make_unique<PipelineTaskParallelEncBitstream>(m_dev->context(), m_pFileReader.get(), m_encTimestamp.get(), m_timecode.get(), m_parallelEnc.get(), m_pStatus.get(), m_encFps, encOutputTimebase, taskAudio, 0, m_pLog));
        return RGY_ERR_NONE;
    }   

    // 並列処理時用の終了時刻 (この時刻は含まないようにする) -1の場合は制限なし(最後まで)
    const auto parallelEncEndPts = (m_parallelEnc) ? m_parallelEnc->getVideoEndKeyPts() : -1ll;
    if (m_pDecoder) {
        m_pipelineTasks.push_back(std::make_unique<PipelineTaskAMFDecode>(m_pDecoder, m_dev->context(), parallelEncEndPts, 1, m_pFileReader.get(), m_pLog));
    } else {
#if defined(__linux__)
        // 停止通知で中断できないパイプ、ネットワーク、スクリプト入力では先読みスレッドを起動しない。
        const auto readerType = m_pFileReader->GetInputFrameInfo().type;
        const bool enableAsyncInputPrefetch =
            (readerType == RGY_INPUT_FMT_RAW || readerType == RGY_INPUT_FMT_Y4M || readerType == RGY_INPUT_FMT_AVSW)
            && !m_pFileReader->isPipe() && m_pFileReader->seekable()
            && rgy_file_exists(prm->common.inputFilename)
            && (prm->common.tcfileIn.empty() || rgy_file_exists(prm->common.tcfileIn))
            && m_pFileWriterListAudio.empty()
            && !hasFilterForStreams(m_vpFilters)
            && parallelEncEndPts < 0
            && !m_pFileReader->previewWindowEnabled();
#else
        const bool enableAsyncInputPrefetch = false;
#endif
        m_pipelineTasks.push_back(std::make_unique<PipelineTaskInput>(m_dev->context(), parallelEncEndPts, 0, m_pFileReader.get(), m_dev->cl(),
            prm->common.adaptResolution.first, prm->common.adaptResolution.second, m_pLog, enableAsyncInputPrefetch));
    }
    if (m_pFileWriterListAudio.size() > 0 || hasFilterForStreams(m_vpFilters)) {
        m_pipelineTasks.push_back(std::make_unique<PipelineTaskAudio>(m_dev->context(), m_pFileReader.get(), m_AudioReaders, m_pFileWriterListAudio, m_vpFilters, 0, m_pLog));
    }
    { // checkpts
        RGYInputAvcodec *pReader = dynamic_cast<RGYInputAvcodec *>(m_pFileReader.get());
        const int64_t outFrameDuration = std::max<int64_t>(1, rational_rescale(1, m_inputFps.inv(), m_outputTimebase)); //固定fpsを仮定した時の1フレームのduration (スケール: m_outputTimebase)
        const auto inputFrameInfo = m_pFileReader->GetInputFrameInfo();
        const auto inputFpsTimebase = rgy_rational<int>((int)inputFrameInfo.fpsD, (int)inputFrameInfo.fpsN);
        const auto srcTimebase = (m_pFileReader->getInputTimebase().n() > 0 && m_pFileReader->getInputTimebase().is_valid()) ? m_pFileReader->getInputTimebase() : inputFpsTimebase;
        if (m_trimParam.list.size() > 0 || prm->common.seekToSec > 0.0f || m_parallelEnc || m_pFileReader->previewWindowEnabled()) {
            m_pipelineTasks.push_back(std::make_unique<PipelineTaskTrim>(m_dev->context(), m_trimParam, m_pFileReader.get(), m_parallelEnc.get(), srcTimebase, 0, m_pLog));
        }
        m_pipelineTasks.push_back(std::make_unique<PipelineTaskCheckPTS>(m_dev->context(), srcTimebase, srcTimebase, m_outputTimebase, outFrameDuration, m_nAVSyncMode, m_timestampPassThrough, VppAfsRffAware() && m_pFileReader->rffAware(), (pReader) ? pReader->GetFramePosList() : nullptr, m_pLog));
    }

    // 入力途中で解像度が変化したときに、元の解像度へ戻すための正規化resizeのパラメータを用意する(実際の生成は
    // PipelineTaskOpenCL::reconstructFilterChain()が解像度変更を検出した時点で行う)。全OpenCL taskで同じものを共有するので生成は1度だけ
    std::shared_ptr<RGYFilterParamResize> normalizeResizeParam;
    auto getNormalizeResizeParam = [&]() {
        if (normalizeResizeParam != nullptr) {
            return normalizeResizeParam;
        }
        normalizeResizeParam = std::make_shared<RGYFilterParamResize>();
        const auto resizeAlgo = prm->vpp.resize_algo;
        // 正規化resizeはOpenCL実装でなければならない(チェーンの途中に差し込むため)。またFSR1/NISは縮小を扱えない等、正規化用途に向かないので除外する
        // VCEEncはAMF_RESIZE(HQScaler)やlibplaceboが選ばれる構成があるぶん、QSVEncよりこのfallbackが効く頻度が高い
        if (resizeAlgo == RGY_VPP_RESIZE_AUTO) {
            normalizeResizeParam->interp = RGY_VPP_RESIZE_SPLINE36;
            PrintMes(RGY_LOG_DEBUG, _T("resolution change: OpenCL normalization resize uses spline36 for auto resize mode.\n"));
        } else if (getVppResizeType(resizeAlgo) != RGY_VPP_RESIZE_TYPE_OPENCL
            || resizeAlgo == RGY_VPP_RESIZE_FSR1
            || resizeAlgo == RGY_VPP_RESIZE_NIS) {
            normalizeResizeParam->interp = RGY_VPP_RESIZE_SPLINE36;
            PrintMes(RGY_LOG_WARN, _T("resolution change: OpenCL normalization resize falls back from %s to spline36.\n"),
                get_chr_from_value(list_vpp_resize, resizeAlgo));
        } else {
            normalizeResizeParam->interp = resizeAlgo;
        }
        normalizeResizeParam->fsr1 = prm->vpp.resize_fsr1;
        normalizeResizeParam->dpid = prm->vpp.resize_dpid;
        normalizeResizeParam->nis = prm->vpp.resize_nis;
        normalizeResizeParam->bicubic = prm->vpp.resize_bicubic;
        normalizeResizeParam->vui = prm->input.vui;
        normalizeResizeParam->baseFps = m_encFps;
        normalizeResizeParam->bOutOverwrite = false;
        return normalizeResizeParam;
    };

    for (auto& filterBlock : m_vpFilters) {
        if (filterBlock.type == VppFilterType::FILTER_AMF) {
            m_pipelineTasks.push_back(std::make_unique<PipelineTaskAMFPreProcess>(m_dev->context(), filterBlock.vppamf, m_dev->cl(), 1, m_pLog));
        } else if (filterBlock.type == VppFilterType::FILTER_OPENCL) {
            if (!m_dev->cl()) {
                PrintMes(RGY_LOG_ERROR, _T("OpenCL not enabled, OpenCL filters cannot be used.\n"));
                return RGY_ERR_UNSUPPORTED;
            }
            auto taskOpenCL = std::make_unique<PipelineTaskOpenCL>(m_dev->context(), filterBlock.vppcl, nullptr, m_dev->cl(), 1, m_dev->dx11interlop(), m_pLog);
            taskOpenCL->setNormalizeResizeParam(getNormalizeResizeParam());
            if (m_clFilterBypassForResChange) { // フィルタゼロ構成のために常設したブロック = 解像度が変わるまで素通しさせる
                taskOpenCL->setBypassUntilResolutionChange();
            }
            m_pipelineTasks.push_back(std::move(taskOpenCL));
        } else {
            PrintMes(RGY_LOG_ERROR, _T("Unknown filter type.\n"));
            return RGY_ERR_UNSUPPORTED;
        }
    }

    if (m_videoQualityMetric) {
        int prevtask = -1;
        for (int itask = (int)m_pipelineTasks.size() - 1; itask >= 0; itask--) {
            if (!m_pipelineTasks[itask]->isPassThrough()) {
                prevtask = itask;
                break;
            }
        }
        if (m_pipelineTasks[prevtask]->taskType() == PipelineTaskType::INPUT) {
            //inputと直接つながる場合はうまく処理できなくなる(うまく同期がとれない)
            //そこで、CopyのOpenCLフィルタを挟んでその中で処理する
            auto err = createOpenCLCopyFilterForPreVideoMetric(prm);
            if (err != RGY_ERR_NONE) {
                PrintMes(RGY_LOG_ERROR, _T("Failed to join mfx vpp session: %s.\n"), get_err_mes(err));
                return err;
            } else if (m_vpFilters.size() != 1) {
                PrintMes(RGY_LOG_ERROR, _T("m_vpFilters.size() != 1.\n"));
                return RGY_ERR_UNDEFINED_BEHAVIOR;
            }
            // metric用に作ったこのブロックはバイパスさせない(素通しするとm_videoMetric->filter()が呼ばれず指標計算が飛ぶ)
            // なおここへ来る構成ではInitFiltersCreateVppList()側でm_clFilterBypassForResChangeがそもそもfalseになっている(二重の防御)
            auto taskOpenCL = std::make_unique<PipelineTaskOpenCL>(m_dev->context(), m_vpFilters.front().vppcl, m_videoQualityMetric.get(), m_dev->cl(), 1, m_dev->dx11interlop(), m_pLog);
            taskOpenCL->setNormalizeResizeParam(getNormalizeResizeParam());
            m_pipelineTasks.push_back(std::move(taskOpenCL));
        } else if (m_pipelineTasks[prevtask]->taskType() == PipelineTaskType::OPENCL) {
            auto taskOpenCL = dynamic_cast<PipelineTaskOpenCL*>(m_pipelineTasks[prevtask].get());
            if (taskOpenCL == nullptr) {
                PrintMes(RGY_LOG_ERROR, _T("taskOpenCL == nullptr.\n"));
                return RGY_ERR_UNDEFINED_BEHAVIOR;
            }
            taskOpenCL->setVideoQualityMetricFilter(m_videoQualityMetric.get());
        } else {
            m_pipelineTasks.push_back(std::make_unique<PipelineTaskVideoQualityMetric>(m_dev->context(), m_videoQualityMetric.get(), m_dev->cl(), 0, m_pLog));
        }
    }
    if (m_pEncoder) {
        // --dynamic-rc 再起動用に、VCECore側へ新コンポーネント生成を依頼するコールバックを渡す
        auto replaceEnc = [this](const VCERCParam *rc, amf::AMFComponentPtr &newEnc) {
            return this->replaceEncoderComponent(rc, newEnc);
        };
        // KFMは複数フレームをまとめて出力するため、HOST転送の待ち行列をこの場合だけ広げる。
        const size_t inputQueueDepth = prm->vpp.kfm.enable ? 16 : 6;
        m_pipelineTasks.push_back(std::make_unique<PipelineTaskAMFEncode>(m_pEncoder, m_encCodec, m_params, m_dev->context(), 1, m_timecode.get(), m_encTimestamp.get(), m_outputTimebase, m_hdr10plus.get(), m_dovirpu.get(), amfNeedsAverageQPStatistics(m_pFileWriter.get(), m_encCodec, m_pLog.get()), m_pLog, replaceEnc, m_dynamicRC, inputQueueDepth));
    } else {
#if ENABLE_VAAPI
        if (m_encVA) {
            m_pipelineTasks.push_back(std::make_unique<PipelineTaskVAAPIEncode>(m_encVA.get(), m_encCodec, m_dev->context(), 1,
                m_timecode.get(), m_encTimestamp.get(), m_outputTimebase, m_hdr10plus.get(), m_dovirpu.get(), m_pLog));
        } else
#endif
        m_pipelineTasks.push_back(std::make_unique<PipelineTaskOutputRaw>(m_dev->context(), m_pFileWriter.get(), m_timecode.get(), m_outputTimebase, m_dev->cl(), 1, m_pLog));
    }

    if (m_pipelineTasks.size() == 0) {
        PrintMes(RGY_LOG_DEBUG, _T("Failed to create pipeline: size = 0.\n"));
        return RGY_ERR_INVALID_OPERATION;
    }

    PrintMes(RGY_LOG_DEBUG, _T("Created pipeline.\n"));
    for (auto& p : m_pipelineTasks) {
        PrintMes(RGY_LOG_DEBUG, _T("  %s\n"), p->print().c_str());
    }
    PrintMes(RGY_LOG_DEBUG, _T("\n"));
    return RGY_ERR_NONE;
}

RGY_ERR VCECore::allocatePiplelineFrames() {
    if (m_pipelineTasks.size() == 0) {
        PrintMes(RGY_LOG_ERROR, _T("allocFrames: pipeline not defined!\n"));
        return RGY_ERR_INVALID_CALL;
    }

    const int asyncdepth = 3;
    PrintMes(RGY_LOG_DEBUG, _T("allocFrames: m_nAsyncDepth - %d frames\n"), asyncdepth);

    PipelineTask *t0 = m_pipelineTasks[0].get();
    for (size_t ip = 1; ip < m_pipelineTasks.size(); ip++) {
        if (t0->isPassThrough()) {
            PrintMes(RGY_LOG_ERROR, _T("allocFrames: t0 cannot be path through task!\n"));
            return RGY_ERR_UNSUPPORTED;
        }
        // 次のtaskを見つける
        PipelineTask *t1 = nullptr;
        for (; ip < m_pipelineTasks.size(); ip++) {
            if (!m_pipelineTasks[ip]->isPassThrough()) { // isPassThroughがtrueなtaskはスキップ
                t1 = m_pipelineTasks[ip].get();
                break;
            }
        }
        if (t1 == nullptr) {
            PrintMes(RGY_LOG_ERROR, _T("AllocFrames: invalid pipeline, t1 not found!\n"));
            return RGY_ERR_UNSUPPORTED;
        }
        PrintMes(RGY_LOG_DEBUG, _T("AllocFrames: %s-%s\n"), t0->print().c_str(), t1->print().c_str());

        const auto t0Alloc = t0->requiredSurfOut();
        const auto t1Alloc = t1->requiredSurfIn();
        int t0RequestNumFrame = 0;
        int t1RequestNumFrame = 0;
        RGYFrameInfo allocateFrameInfo;
        bool allocateOpenCLFrame = false;
        bool allocateSysFrame = false;
        if (t0Alloc.has_value() && t1Alloc.has_value()) {
            t0RequestNumFrame = t0Alloc.value().second;
            t1RequestNumFrame = t1Alloc.value().second;
            allocateFrameInfo = (t0->workSurfacesAllocPriority() >= t1->workSurfacesAllocPriority()) ? t0Alloc.value().first : t1Alloc.value().first;
            allocateFrameInfo.width = std::max(t0Alloc.value().first.width, t1Alloc.value().first.width);
            allocateFrameInfo.height = std::max(t0Alloc.value().first.height, t1Alloc.value().first.height);
        } else if (t0Alloc.has_value()) {
            allocateFrameInfo = t0Alloc.value().first;
            t0RequestNumFrame = t0Alloc.value().second;
        } else if (t1Alloc.has_value()) {
            allocateFrameInfo = t1Alloc.value().first;
            t1RequestNumFrame = t1Alloc.value().second;
        } else {
            PrintMes(RGY_LOG_ERROR, _T("AllocFrames: invalid pipeline: cannot get request from either t0 or t1!\n"));
            return RGY_ERR_UNSUPPORTED;
        }

        if (   (t0->taskType() == PipelineTaskType::OPENCL && t1->taskType() == PipelineTaskType::VAAPIENC)
            || (t0->taskType() == PipelineTaskType::OPENCL && !t1->isAMFTask()) // openclとraw出力がつながっているような場合
            || (t1->taskType() == PipelineTaskType::OPENCL && !t0->isAMFTask()) // inputとopenclがつながっているような場合
            ) {
            if (!m_dev->cl()) {
                PrintMes(RGY_LOG_ERROR, _T("AllocFrames: OpenCL filter not enabled.\n"));
                return RGY_ERR_UNSUPPORTED;
            }
            // 解像度変更対応のために常設したCL_CROPブロックでは、ここでOpenCLフレームを確保しない
            // 確保するとPipelineTaskInputのworkSurfaceTypeがCLになりLoadNextFrameCL()経路に入るため、フィルタゼロ構成でも
            // 常にmap/unmapとcsp往復(nv12->yv12->nv12)のコストがかかってしまう(実測で約29%の速度低下)
            // 確保しなければAMFはHOSTサーフェス、VA-APIはSYSフレームのまま入力から渡るため、常設ブロック導入前の転送コストを維持できる
            // 解像度変更後もAMFはHOSTサーフェスをConvertし、VA-APIはSYSフレームを先頭CspCropでH2D転送してOpenCLフィルタを通す
            const bool vaapiSysInput = m_backend == VCEBackend::VAAPI
                && t0->taskType() == PipelineTaskType::INPUT
                && t1->taskType() == PipelineTaskType::OPENCL;
            if (!m_clFilterBypassForResChange && t1->taskType() != PipelineTaskType::VAAPIENC && !vaapiSysInput) {
                allocateOpenCLFrame = true;
            }
        }
        if (t0->taskType() == PipelineTaskType::OPENCL) {
            t0RequestNumFrame += 4; // 内部でフレームが増える場合に備えて
        }
        if ((t1->taskType() == PipelineTaskType::VAAPIENC && (t0->taskType() == PipelineTaskType::INPUT || t0->taskType() == PipelineTaskType::OPENCL))
            || (m_backend == VCEBackend::VAAPI && t0->taskType() == PipelineTaskType::INPUT && t1->taskType() == PipelineTaskType::OPENCL)) {
            allocateSysFrame = true;
        }
        if (allocateOpenCLFrame) {
            const int requestNumFrames = std::max(1, t0RequestNumFrame + t1RequestNumFrame + t0->additionalOutputSurfaces() + asyncdepth + 1);
            PrintMes(RGY_LOG_DEBUG, _T("AllocFrames: %s-%s, type: CL, %s %dx%d, request %d frames\n"),
                t0->print().c_str(), t1->print().c_str(), RGY_CSP_NAMES[allocateFrameInfo.csp],
                allocateFrameInfo.width, allocateFrameInfo.height, requestNumFrames);
            auto sts = t0->workSurfacesAllocCL(requestNumFrames, allocateFrameInfo, m_dev->cl().get());
            if (sts != RGY_ERR_NONE) {
                PrintMes(RGY_LOG_ERROR, _T("AllocFrames:   Failed to allocate frames for %s-%s: %s."), t0->print().c_str(), t1->print().c_str(), get_err_mes(sts));
                return sts;
            }
        }
        if (allocateSysFrame) {
            // OpenCLフィルタの出力をSYSフレームで受ける場合 (VA-API出力) も、kfm/rtgmcのように1入力で複数フレームを
            // まとめて出すフィルタの分を確保しておかないと、出力をまとめて積む間にwork surfaceが枯渇する
            const int requestNumFrames = std::max(1, t0RequestNumFrame + t1RequestNumFrame + t0->additionalOutputSurfaces() + asyncdepth + 1);
            allocateFrameInfo.mem_type = RGY_MEM_TYPE_CPU;
            PrintMes(RGY_LOG_DEBUG, _T("AllocFrames: %s-%s, type: SYS, %s %dx%d, request %d frames\n"),
                t0->print().c_str(), t1->print().c_str(), RGY_CSP_NAMES[allocateFrameInfo.csp],
                allocateFrameInfo.width, allocateFrameInfo.height, requestNumFrames);
            auto sts = t0->workSurfacesAllocSys(requestNumFrames, allocateFrameInfo,
#if ENABLE_VAAPI
                m_vaDirectSurface && t0->taskType() == PipelineTaskType::INPUT
#else
                false
#endif
            );
            if (sts != RGY_ERR_NONE) {
                PrintMes(RGY_LOG_ERROR, _T("AllocFrames: Failed to allocate system frames: %s.\n"), get_err_mes(sts));
                return sts;
            }
        }
        t0 = t1;
    }
    return RGY_ERR_NONE;
}

DeviceCodecCsp VCECore::getHWDecCodecCsp(bool skipHWDecodeCheck, std::vector<std::unique_ptr<VCEDevice>>& devList) {
    DeviceCodecCsp HWDecCodecCsp;
    for (const auto &gpu : devList) {
        HWDecCodecCsp.push_back(std::make_pair(gpu->id(), gpu->getHWDecCodecCsp(skipHWDecodeCheck)));
    }
    return HWDecCodecCsp;
}

std::vector<std::unique_ptr<VCEDevice>> VCECore::createDeviceList(bool interopD3d9, bool interopD3d11, RGYParamInitVulkan interopVulkan,
    bool enableOpenCL, bool enableVppPerfMonitor, bool enableAV1HWDec, int openCLBuildThreads, int targetDeviceId,
    const tstring& clPerfDumpDir, const double clPerfTimelineSec) {
#if ENABLE_VAAPI
    if (m_backend == VCEBackend::VAAPI) {
        return createDeviceListVA(enableOpenCL, enableVppPerfMonitor, openCLBuildThreads, targetDeviceId, clPerfDumpDir, clPerfTimelineSec);
    }
#endif
    return VCEAMF::createDeviceList(interopD3d9, interopD3d11, interopVulkan, enableOpenCL, enableVppPerfMonitor,
        enableAV1HWDec, openCLBuildThreads, targetDeviceId, clPerfDumpDir, clPerfTimelineSec);
}

#if ENABLE_VAAPI
std::vector<std::unique_ptr<VCEDevice>> VCECore::createDeviceListVA(bool enableOpenCL, bool enableVppPerfMonitor, int openCLBuildThreads,
    int targetDeviceId, const tstring& clPerfDumpDir, double clPerfTimelineSec) {
    RGY_PROBE(rgy_probe::event("enumerate"));
    std::vector<std::unique_ptr<VCEDevice>> devices;
    for (const auto& info : enumerateVADevices(VCE_VA_VENDOR_ID_AMD, 0, m_pLog.get(), nullptr, m_vaPciBusIds)) {
        if (targetDeviceId >= 0 && info.id != targetDeviceId) continue;
        auto device = std::make_unique<VCEDevice>(m_pLog, nullptr, nullptr);
        if (device->initVA(info, enableOpenCL, enableVppPerfMonitor, openCLBuildThreads, clPerfDumpDir, clPerfTimelineSec) == RGY_ERR_NONE) {
            PrintMes(RGY_LOG_DEBUG, _T("Initialized VA-API device #%d (%s).\n"), info.id, info.name.c_str());
            devices.push_back(std::move(device));
        }
    }
    return devices;
}
#endif

#if ENABLE_PROBE_BUILD
RGY_ERR VCECore::probeDeviceList(VCEBackend backend, std::vector<std::unique_ptr<VCEDevice>>& devices) {
    VCEParam prm;
    prm.backend = backend;
    auto status = initLogLevel(prm.ctrl.loglevel);
    if (status != RGY_ERR_NONE) {
        return status;
    }
    status = initBackend(&prm);
    if (status != RGY_ERR_NONE) {
        return status;
    }
    // 番号合わせ用のAMF照会で失敗しても、選択されたバックエンドの列挙を続ける。
    rgy_probe::clear_failure();
#if defined(_WIN32) || defined(_WIN64)
    // --check-hwと同様にWindowsのAMF照会ではOpenCLコンテキストを有効にする。
    constexpr bool enableOpenCLForCaps = true;
#else
    constexpr bool enableOpenCLForCaps = false;
#endif
    devices = createDeviceList(prm.interopD3d9, prm.interopD3d11, prm.ctrl.enableVulkan,
        enableOpenCLForCaps, false, false, 0);
    return devices.empty() ? RGY_ERR_DEVICE_NOT_FOUND : RGY_ERR_NONE;
}
#endif

RGY_ERR VCECore::initBackend(VCEParam *prm) {
    m_amfProbeDevices.clear();
#if !ENABLE_VAAPI
    if (prm->backend == VCEBackend::VAAPI) {
        RGY_PROBE(rgy_probe::remember_failure(rgy_probe::failure("backend_not_built")));
        PrintMes(RGY_LOG_ERROR, _T("VA-API is not available in this build.\n"));
        return RGY_ERR_UNSUPPORTED;
    }
    auto err = initAMFFactory(prm->deviceID);
    if (err != RGY_ERR_NONE) {
        PrintMes(RGY_LOG_ERROR, _T("Failed to initialize VCE factory: %s\n"), get_err_mes(err));
        return err;
    }
    err = initTracer(prm->ctrl.loglevel.get(RGY_LOGT_AMF));
    if (err != RGY_ERR_NONE) {
        PrintMes(RGY_LOG_ERROR, _T("Failed to set up AMF Tracer: %s\n"), get_err_mes(err));
        return err;
    }
    m_backend = VCEBackend::AMF;
#else
    m_vaPciBusIds.clear();
    if (prm->backend == VCEBackend::VAAPI) {
        // 明示 VA でも AMF の物理 GPU 番号を調べ、-d の意味を統一する。
        m_vaPciBusIds = probeAMFDevicePciBusIds();
        m_backend = VCEBackend::VAAPI;
        PrintMes(RGY_LOG_INFO, _T("Selected backend: vaapi.\n"));
        return RGY_ERR_NONE;
    }
    if (prm->backend == VCEBackend::AMF) {
        m_backend = VCEBackend::AMF;
    }
    const bool backendAuto = prm->backend == VCEBackend::Auto;
    auto err = initAMFFactory(prm->deviceID);
    if (err != RGY_ERR_NONE) {
        if (!backendAuto) {
            PrintMes(RGY_LOG_ERROR, _T("Failed to initialize VCE factory: %s\n"), get_err_mes(err));
            return err;
        }
        m_backend = VCEBackend::VAAPI;
        PrintMes(RGY_LOG_WARN, _T("AMF initialization failed; falling back to VA-API.\n"));
        PrintMes(RGY_LOG_INFO, _T("Selected backend: vaapi.\n"));
        return RGY_ERR_NONE;
    }
    err = initTracer(prm->ctrl.loglevel.get(RGY_LOGT_AMF));
    if (err != RGY_ERR_NONE) {
        PrintMes(RGY_LOG_ERROR, _T("Failed to set up AMF Tracer: %s\n"), get_err_mes(err));
        return err;
    }
    if (backendAuto) {
        m_amfProbeDevices = VCEAMF::createDeviceList(prm->interopD3d9, prm->interopD3d11, prm->ctrl.enableVulkan,
            prm->ctrl.enableOpenCL, prm->vpp.checkPerformance, prm->enableAV1HWDec,
            prm->ctrl.parallelEnc.isParent() ? 1 : prm->ctrl.openclBuildThreads, -1, prm->ctrl.clPerfDumpDir, prm->ctrl.clPerfTimelineSec);
        m_vaPciBusIds = getAMFDevicePciBusIds(m_amfProbeDevices);
        if (m_amfProbeDevices.empty()) {
            m_backend = VCEBackend::VAAPI;
            PrintMes(RGY_LOG_WARN, _T("AMF found no usable devices; falling back to VA-API.\n"));
            PrintMes(RGY_LOG_INFO, _T("Selected backend: vaapi.\n"));
            return RGY_ERR_NONE;
        }
        const auto supportsCodec = [prm](const auto& device) {
            return (prm->codec == RGY_CODEC_RAW || prm->codec == RGY_CODEC_AVCODEC)
                || device->getEncCaps(prm->codec) != nullptr;
        };
        const bool supported = std::any_of(m_amfProbeDevices.begin(), m_amfProbeDevices.end(), [prm, &supportsCodec](const auto& device) {
            return (prm->deviceID < 0 || device->id() == prm->deviceID) && supportsCodec(device);
        });
        if (!supported) {
            m_backend = VCEBackend::VAAPI;
            if (prm->deviceID >= 0) {
                PrintMes(RGY_LOG_WARN, _T("AMF does not support %s encoding on device #%d; falling back to VA-API.\n"),
                    CodecToStr(prm->codec).c_str(), prm->deviceID);
            } else {
                PrintMes(RGY_LOG_WARN, _T("No AMF device supports %s encoding; falling back to VA-API.\n"),
                    CodecToStr(prm->codec).c_str());
            }
            m_amfProbeDevices.clear();
            PrintMes(RGY_LOG_INFO, _T("Selected backend: vaapi.\n"));
            return RGY_ERR_NONE;
        }
        if (prm->deviceID >= 0) {
            m_amfProbeDevices.erase(std::remove_if(m_amfProbeDevices.begin(), m_amfProbeDevices.end(), [prm](const auto& device) {
                return device->id() != prm->deviceID;
            }), m_amfProbeDevices.end());
        }
    }
#endif
    m_backend = VCEBackend::AMF;
    PrintMes(RGY_LOG_INFO, _T("Selected backend: amf.\n"));
    return RGY_ERR_NONE;
}

RGY_ERR VCECore::init(VCEParam *prm) {
    RGY_ERR ret = initLog(prm);
    if (ret != RGY_ERR_NONE) {
        PrintMes(RGY_LOG_ERROR, _T("Failed to initalize logger: %s"), get_err_mes(ret));
        return ret;
    }
    if ((ret = rgy_hdr10plus_gen_check(prm->common, prm->codec, *m_pLog)) != RGY_ERR_NONE) {
        return ret;
    }

    if (const auto affinity = prm->ctrl.threadParams.get(RGYThreadType::PROCESS).affinity; affinity.mode != RGYThreadAffinityMode::ALL) {
        SetProcessAffinityMask(GetCurrentProcess(), affinity.getMask());
        PrintMes(RGY_LOG_DEBUG, _T("Set Process Affinity Mask: %s (0x%llx).\n"), affinity.to_string().c_str(), affinity.getMask());
    }
    if (const auto affinity = prm->ctrl.threadParams.get(RGYThreadType::MAIN).affinity; affinity.mode != RGYThreadAffinityMode::ALL) {
        SetThreadAffinityMask(GetCurrentThread(), affinity.getMask());
        PrintMes(RGY_LOG_DEBUG, _T("Set Main thread Affinity Mask: %s (0x%llx).\n"), affinity.to_string().c_str(), affinity.getMask());
    }
    // VCE関連の初期化前にカウンターを起動しないと、COM周りのエラーで正常に取得できなくなる場合がある
    // そのため、AMF関係の初期化前にperf counterを初期化する
    m_pPerfMonitor = std::make_unique<CPerfMonitor>();
#if ENABLE_PERF_COUNTER && !ENABLE_PROBE_BUILD
    // 診断では初期化に失敗してもすぐに結果を返せるよう、カウンターのスレッドを起動しない。
    if (prm->ctrl.parallelEnc.isChild()) {
        // 子スレッドの場合はパフォーマンスカウンタは親と共有するので初期化不要
        m_pPerfMonitor->setCounter(prm->ctrl.parallelEnc.sendData->perfCounter);
    } else {
        m_pPerfMonitor->runCounterThread();
    }
#endif //#if ENABLE_PERF_COUNTER

    ret = initBackend(prm);
    if (ret != RGY_ERR_NONE) {
        return ret;
    }
#if ENABLE_PROBE_BUILD
    rgy_probe::clear_failure();
    rgy_probe::set_backend_used(m_backend == VCEBackend::VAAPI ? "vaapi" : "amf");
#endif

    DeviceCodecCsp HWDecCodecCsp;
    std::shared_ptr<RGYDeviceInfoCache> deviceInfoCache;
    if (m_backend == VCEBackend::AMF) {
        deviceInfoCache = std::make_shared<RGYDeviceInfoCache>();
        if ((ret = deviceInfoCache->loadCacheFile()) != RGY_ERR_NONE) {
            if (ret == RGY_ERR_FILE_OPEN) { // ファイルは存在するが開けない
                deviceInfoCache.reset(); // キャッシュの存在を無視して進める
            }
        } else {
            HWDecCodecCsp = deviceInfoCache->getDeviceDecCodecCsp();
            PrintMes(RGY_LOG_DEBUG, _T("HW dec codec csp support read from cache file.\n"));
        }
    }
    // デバイス指定時は、そのデバイスのデコード能力のみをリーダーに渡す
    // (他GPUのHWデコード対応を見てavhwを選ぶと、後で選択デバイスがデコード非対応で失敗するため)
    if (prm->deviceID >= 0 && HWDecCodecCsp.size() > 0) {
        DeviceCodecCsp filtered;
        for (const auto& devCsp : HWDecCodecCsp) {
            if (devCsp.first == prm->deviceID) {
                filtered.push_back(devCsp);
            }
        }
        if (filtered.size() > 0) {
            HWDecCodecCsp = std::move(filtered);
        } else {
            // キャッシュに対象デバイスが無い場合は空にしてSWデコードへ
            HWDecCodecCsp.clear();
        }
    }
    std::vector<std::unique_ptr<VCEDevice>> devList;
    auto getDevInfo = [&devList]() {
        auto luid_to_string = [](const LUID& luid) {
            return strsprintf("%08x-%08x", (uint32_t)luid.HighPart, (uint32_t)luid.LowPart);
        };
        std::map<int, RGYDeviceInfoCacheKey> devInfo;
        for (const auto& dev : devList) {
            devInfo[(int)dev->id()] = RGYDeviceInfoCacheKey {
                tchar_to_string(dev->name()),
                luid_to_string(dev->luid()),
                std::string(),
                tchar_to_string(dev->getDriverVersion())
            };
        }
        return devInfo;
    };
    if (deviceInfoCache
        && (deviceInfoCache->getDeviceIds().size() == 0
            || (prm->deviceID >= 0 && deviceInfoCache->getDeviceIds().size() <= prm->deviceID))) {
        // キャッシュ更新のため全デバイスを列挙する
        auto allDevs = (prm->deviceID < 0 && !m_amfProbeDevices.empty()) ? std::move(m_amfProbeDevices)
            : createDeviceList(prm->interopD3d9, prm->interopD3d11, prm->ctrl.enableVulkan, prm->ctrl.enableOpenCL, prm->vpp.checkPerformance, prm->enableAV1HWDec, prm->ctrl.parallelEnc.isParent() ? 1 : prm->ctrl.openclBuildThreads, -1, prm->ctrl.clPerfDumpDir, prm->ctrl.clPerfTimelineSec);
        if (allDevs.size() == 0) {
            PrintMes(RGY_LOG_ERROR, _T("Could not find device to run VCE."));
#if ENABLE_PROBE_BUILD
            return RGY_ERR_DEVICE_NOT_FOUND;
#else
            return ret;
#endif
        }
        HWDecCodecCsp = getHWDecCodecCsp(prm->ctrl.skipHWDecodeCheck, allDevs);
        {
            // getDevInfoはdevListを参照するため一時的に差し替え
            std::swap(devList, allDevs);
            const auto devInfo = getDevInfo();
            deviceInfoCache->setDeviceInfos(devInfo);
            deviceInfoCache->setDecCodecCsp(devInfo, HWDecCodecCsp);
            deviceInfoCache->saveCacheFile();
            std::swap(devList, allDevs);
        }
        // 複数GPUのAMF競合を避けるため、指定デバイスがある場合はそれだけを取り直す
        if (prm->deviceID >= 0) {
            allDevs.clear();
            if (!m_amfProbeDevices.empty()) {
                devList = std::move(m_amfProbeDevices);
            } else {
                devList = createDeviceList(prm->interopD3d9, prm->interopD3d11, prm->ctrl.enableVulkan, prm->ctrl.enableOpenCL, prm->vpp.checkPerformance, prm->enableAV1HWDec, prm->ctrl.parallelEnc.isParent() ? 1 : prm->ctrl.openclBuildThreads, prm->deviceID, prm->ctrl.clPerfDumpDir, prm->ctrl.clPerfTimelineSec);
            }
            if (devList.size() == 0) {
                PrintMes(RGY_LOG_ERROR, _T("Could not find device to run VCE."));
#if ENABLE_PROBE_BUILD
                return RGY_ERR_DEVICE_NOT_FOUND;
#else
                return ret;
#endif
            }
        } else {
            devList = std::move(allDevs);
        }
        // キャッシュ更新後も、指定デバイス向けにデコード能力を絞る
        if (prm->deviceID >= 0) {
            DeviceCodecCsp filtered;
            for (const auto& devCsp : HWDecCodecCsp) {
                if (devCsp.first == prm->deviceID) {
                    filtered.push_back(devCsp);
                }
            }
            HWDecCodecCsp = std::move(filtered);
        }
        PrintMes(RGY_LOG_DEBUG, _T("HW dec codec csp support saved to cache file.\n"));
    }

#if ENABLE_VAAPI
    if (m_backend == VCEBackend::VAAPI) {
        devList = createDeviceList(prm->interopD3d9, prm->interopD3d11, prm->ctrl.enableVulkan, prm->ctrl.enableOpenCL,
            prm->vpp.checkPerformance, prm->enableAV1HWDec, prm->ctrl.parallelEnc.isParent() ? 1 : prm->ctrl.openclBuildThreads,
            prm->deviceID, prm->ctrl.clPerfDumpDir, prm->ctrl.clPerfTimelineSec);
        if (devList.empty()) {
            PrintMes(RGY_LOG_ERROR, _T("Could not find device to run VCE.\n"));
#if ENABLE_PROBE_BUILD
            return RGY_ERR_DEVICE_NOT_FOUND;
#else
            return RGY_ERR_NOT_FOUND;
#endif
        }
        HWDecCodecCsp = getHWDecCodecCsp(prm->ctrl.skipHWDecodeCheck, devList);
    }
#endif

    if (hdr2sdr_is_bt2446a(prm->vpp.colorspace.hdr2sdr.tonemap)) {
        if (prm->vpp.libplacebo_tonemapping.enable) {
            PrintMes(RGY_LOG_ERROR, _T("hdr2sdr=bt2446a and --vpp-libplacebo-tonemapping both tone-map the same frames.\n"));
            return RGY_ERR_INVALID_PARAM;
        }
        auto suppressOrReject = [&](std::string &value, const TCHAR *optionName) -> bool {
            if (value == maxCLLSource) {
                PrintMes(RGY_LOG_INFO, _T("%s copy is not applied because hdr2sdr=bt2446a writes SDR.\n"), optionName);
                value.clear();
                return true;
            }
            if (!value.empty()) {
                PrintMes(RGY_LOG_ERROR, _T("%s conflicts with hdr2sdr=bt2446a SDR output.\n"), optionName);
                return false;
            }
            return true;
        };
        if (!suppressOrReject(prm->common.maxCll, _T("--max-cll"))) return RGY_ERR_INVALID_PARAM;
        if (!suppressOrReject(prm->common.masterDisplay, _T("--master-display"))) return RGY_ERR_INVALID_PARAM;
        if (prm->common.hdr10plusMetadataCopy) {
            PrintMes(RGY_LOG_INFO, _T("HDR10+ metadata copy is not applied because hdr2sdr=bt2446a writes SDR.\n"));
            prm->common.hdr10plusMetadataCopy = false;
            m_hdr10plusMetadataCopy = false;
        }
        if (!prm->common.dynamicHdr10plusJson.empty()) {
            PrintMes(RGY_LOG_ERROR, _T("--dhdr10-info conflicts with hdr2sdr=bt2446a SDR output.\n"));
            return RGY_ERR_INVALID_PARAM;
        }
        if (prm->common.doviRpuMetadataCopy) {
            PrintMes(RGY_LOG_INFO, _T("Dolby Vision RPU copy is not applied because hdr2sdr=bt2446a writes SDR.\n"));
            prm->common.doviRpuMetadataCopy = false;
            m_dovirpuMetadataCopy = false;
        }
        if (!prm->common.doviRpuFile.empty()) {
            PrintMes(RGY_LOG_ERROR, _T("--dolby-vision-rpu conflicts with hdr2sdr=bt2446a SDR output.\n"));
            return RGY_ERR_INVALID_PARAM;
        }
        if (prm->common.doviProfile == RGY_DOVI_PROFILE_COPY) {
            PrintMes(RGY_LOG_INFO, _T("Dolby Vision profile copy is not applied because hdr2sdr=bt2446a writes SDR.\n"));
            prm->common.doviProfile = RGY_DOVI_PROFILE_UNSET;
            m_doviProfile = RGY_DOVI_PROFILE_UNSET;
        } else if (prm->common.doviProfile != RGY_DOVI_PROFILE_UNSET) {
            PrintMes(RGY_LOG_ERROR, _T("--dolby-vision-profile conflicts with hdr2sdr=bt2446a SDR output.\n"));
            return RGY_ERR_INVALID_PARAM;
        }
        if (prm->common.atcSei != RGY_TRANSFER_UNKNOWN) {
            PrintMes(RGY_LOG_ERROR, _T("--atc-sei conflicts with hdr2sdr=bt2446a SDR output.\n"));
            return RGY_ERR_INVALID_PARAM;
        }
        auto forceBt709 = [&](int value, int bt709, int unspecified, int unknown, const TCHAR *optionName) -> int {
            if (value == unspecified || value == unknown || value == COLOR_VALUE_AUTO || value == COLOR_VALUE_AUTO_RESOLUTION) {
                if (value == COLOR_VALUE_AUTO_RESOLUTION) {
                    PrintMes(RGY_LOG_INFO, _T("%s auto_res is set to bt709 because hdr2sdr=bt2446a writes BT.709.\n"), optionName);
                }
                return bt709;
            }
            if (value != bt709) {
                PrintMes(RGY_LOG_ERROR, _T("%s must be bt709 when using hdr2sdr=bt2446a.\n"), optionName);
                return -2;
            }
            return value;
        };
        const int matrix = forceBt709(prm->common.out_vui.matrix, RGY_MATRIX_BT709, RGY_MATRIX_UNSPECIFIED, RGY_MATRIX_UNSPECIFIED, _T("--colormatrix"));
        const int colorprim = forceBt709(prm->common.out_vui.colorprim, RGY_PRIM_BT709, RGY_PRIM_UNSPECIFIED, RGY_PRIM_UNKNOWN, _T("--colorprim"));
        const int transfer = forceBt709(prm->common.out_vui.transfer, RGY_TRANSFER_BT709, RGY_TRANSFER_UNSPECIFIED, RGY_TRANSFER_UNKNOWN, _T("--transfer"));
        if (matrix < 0 || colorprim < 0 || transfer < 0) {
            return RGY_ERR_INVALID_PARAM;
        }
        prm->common.out_vui.matrix = (CspMatrix)matrix;
        prm->common.out_vui.colorprim = (CspColorprim)colorprim;
        prm->common.out_vui.transfer = (CspTransfer)transfer;
    }

    m_inputAvhwExplicit = prm->input.type == RGY_INPUT_FMT_AVHW;
    auto input_ret = std::async(std::launch::async, [&] {
        auto sts = initInput(prm, HWDecCodecCsp);
        if (sts == RGY_ERR_NONE) {
            prm->applyDOVIProfile(m_pFileReader->getInputDOVIProfile());
        }
        return sts;
    });

    if (devList.size() == 0) {
        if (m_backend == VCEBackend::AMF && !m_amfProbeDevices.empty()) {
            devList = std::move(m_amfProbeDevices);
        } else {
            devList = createDeviceList(prm->interopD3d9, prm->interopD3d11, prm->ctrl.enableVulkan, prm->ctrl.enableOpenCL, prm->vpp.checkPerformance, prm->enableAV1HWDec, prm->ctrl.parallelEnc.isParent() ? 1 : prm->ctrl.openclBuildThreads, prm->deviceID, prm->ctrl.clPerfDumpDir, prm->ctrl.clPerfTimelineSec);
        }
        if (devList.size() == 0) {
            PrintMes(RGY_LOG_ERROR, _T("Could not find device to run VCE."));
            return ret;
        }
    }

    m_devNames.clear();
    for (const auto& dev : devList) {
        m_devNames.push_back(dev->name());
    }

#if defined(_WIN32) || defined(_WIN64)
    if (prm->bTimerPeriodTuning) {
        m_bTimerPeriodTuning = true;
        timeBeginPeriod(1);
        PrintMes(RGY_LOG_DEBUG, _T("timeBeginPeriod(1)\n"));
    }
#endif //#if defined(_WIN32) || defined(_WIN64)
    if (prm->ctrl.lowLatency) {
        m_pipelineDepth = 1;
        PrintMes(RGY_LOG_DEBUG, _T("lowlatency mode.\n"));
    }

    if (!m_pStatus) {
        m_pStatus = std::make_shared<EncodeStatus>();
    }

    m_nAVSyncMode = prm->common.AVSyncMode;

    ret = input_ret.get();
    if (ret < RGY_ERR_NONE) return ret;
    PrintMes(RGY_LOG_DEBUG, _T("InitInput: Success.\n"));

    if (RGY_ERR_NONE != (ret = checkParam(prm))) {
        return ret;
    }

    {
        std::unique_ptr<RGYDeviceUsageLockManager> devUsageLock;
        if (devList.size() > 1) {
            m_deviceUsage = std::make_unique<RGYDeviceUsage>();
            devUsageLock = m_deviceUsage->lock(); // ロックは親プロセス側でとる
        }
        if (RGY_ERR_NONE != (ret = checkGPUListByEncoder(devList, prm, prm->deviceID))) {
            return ret;
        }

        if (RGY_ERR_NONE != (ret = gpuAutoSelect(devList, prm, devUsageLock.get()))) {
            return ret;
        }
        // 複数GPU環境で他GPUのAMFコンポーネントが先にロードされていると、
        // 選択GPUでのエンコーダ作成に失敗することがあるため、選択デバイスのみ再初期化する
        if (m_backend == VCEBackend::AMF && prm->deviceID < 0 && !devList.empty()) {
            const int selectedId = devList.front()->id();
            if (m_devNames.size() > 1) {
                PrintMes(RGY_LOG_DEBUG, _T("Re-initialize selected device #%d alone to avoid multi-GPU AMF conflict.\n"), selectedId);
                devList.clear();
                devUsageLock.reset();
                m_deviceUsage.reset();
                devList = createDeviceList(prm->interopD3d9, prm->interopD3d11, prm->ctrl.enableVulkan, prm->ctrl.enableOpenCL, prm->vpp.checkPerformance, prm->enableAV1HWDec, prm->ctrl.parallelEnc.isParent() ? 1 : prm->ctrl.openclBuildThreads, selectedId, prm->ctrl.clPerfDumpDir, prm->ctrl.clPerfTimelineSec);
                if (devList.size() == 0) {
                    PrintMes(RGY_LOG_ERROR, _T("Failed to re-initialize selected device #%d.\n"), selectedId);
                    return RGY_ERR_DEVICE_LOST;
                }
                prm->deviceID = selectedId;
                if (devList.size() > 1) {
                    m_deviceUsage = std::make_unique<RGYDeviceUsage>();
                    devUsageLock = m_deviceUsage->lock();
                }
            } else {
                prm->deviceID = selectedId;
            }
        }

        if (RGY_ERR_NONE != (ret = initDevice(devList, prm->deviceID, devUsageLock.get()))) {
            return ret;
        }
    }

#if ENABLE_PROBE_BUILD
    // 列挙中に開けなかった別のGPUの失敗は、選択したGPUの結果に引き継がない。
    rgy_probe::clear_failure();
#endif

    // 並列動作の子は読み込みが終了したらすぐに並列動作を呼び出し
    // ただし、親-子間のデータやり取りを少し遅らせる場合(delayChildSync)は親と同じタイミングで処理する
    if (prm->ctrl.parallelEnc.isChild() && !prm->ctrl.parallelEnc.delayChildSync) {
        ret = InitParallelEncode(prm, (int)m_devNames.size());
        if (ret != RGY_ERR_NONE) return ret;
    }

    if (RGY_ERR_NONE != (ret = initDecoder(prm))) {
        return ret;
    }

    if (RGY_ERR_NONE != (ret = initFilters(prm))) {
        return ret;
    }

    if (RGY_ERR_NONE != (ret = initEncoder(prm))) {
        return ret;
    }

    if (RGY_ERR_NONE != (ret = initPowerThrottoling(prm))) {
        return ret;
    }

    if (RGY_ERR_NONE != (ret = initChapters(prm))) {
        return ret;
    }

    if (RGY_ERR_NONE != (ret = initPerfMonitor(prm))) {
        return ret;
    }

    // 親はエンコード設定が完了してから並列動作を呼び出し
    if (prm->ctrl.parallelEnc.isParent() || (prm->ctrl.parallelEnc.isChild() && prm->ctrl.parallelEnc.delayChildSync)) {
        ret = InitParallelEncode(prm, (int)m_devNames.size());
        if (ret != RGY_ERR_NONE) return ret;
    }

    m_encTimestamp = std::make_unique<RGYTimestamp>(prm->common.timestampPassThrough, prm->ctrl.parallelEnc.isParent() /*durationは子エンコーダで修正済み*/);

    if (RGY_ERR_NONE != (ret = initOutput(prm))) {
        return ret;
    }
    
    m_nProcSpeedLimit = prm->ctrl.procSpeedLimit;
    m_taskPerfMonitor = prm->ctrl.taskPerfMonitor;

    if (RGY_ERR_NONE != (ret = initSSIMCalc(prm))) {
        return ret;
    }

    if (RGY_ERR_NONE != (ret = initPipeline(prm))) {
        return ret;
    }

    if (RGY_ERR_NONE != (ret = allocatePiplelineFrames())) {
        return ret;
    }

    {
        const auto& threadParam = prm->ctrl.threadParams.get(RGYThreadType::MAIN);
        threadParam.apply(GetCurrentThread());
        PrintMes(RGY_LOG_DEBUG, _T("Set main thread param: %s.\n"), threadParam.desc().c_str());
    }

    return ret;
}

RGY_ERR VCECore::run_decode() {
#if THREAD_DEC_USE_FUTURE
    m_thDecoder = std::async(std::launch::async, [this]() {
#else
    m_thDecoder = std::thread([this]() {
#endif //#if THREAD_DEC_USE_FUTURE
        auto pAVCodecReader = std::dynamic_pointer_cast<RGYInputAvcodec>(m_pFileReader);
        if (pAVCodecReader == nullptr) {
            return RGY_ERR_UNKNOWN;
        }
        const auto VCE_TIMEBASE = rgy_rational<int>(1, AMF_SECOND); // In 100 NanoSeconds
        const auto inTimebase = pAVCodecReader->GetInputVideoStream()->time_base;
        RGYBitstream bitstream = RGYBitstreamInit();
        RGY_ERR sts = RGY_ERR_NONE;
        for (int i = 0; sts == RGY_ERR_NONE && m_state == RGY_STATE_RUNNING; i++) {
            if ((  (sts = m_pFileReader->LoadNextFrame(nullptr)) != RGY_ERR_NONE //進捗表示のため
                || (sts = m_pFileReader->GetNextBitstream(&bitstream)) != RGY_ERR_NONE)
                && sts != RGY_ERR_MORE_DATA) {
                m_state = RGY_STATE_ERROR;
                break;
            }

            amf::AMFBufferPtr pictureBuffer;
            if (sts == RGY_ERR_NONE) {
                auto ar = m_dev->context()->AllocBuffer(amf::AMF_MEMORY_HOST, bitstream.size(), &pictureBuffer);
                if (ar != AMF_OK) {
                    return err_to_rgy(ar);
                }
                memcpy(pictureBuffer->GetNative(), bitstream.data(), bitstream.size());

                //const auto duration = rgy_change_scale(bitstream.duration(), to_rgy(inTimebase), VCE_TIMEBASE);
                //const auto pts = rgy_change_scale(bitstream.pts(), to_rgy(inTimebase), VCE_TIMEBASE);
                pictureBuffer->SetDuration(bitstream.duration());
                pictureBuffer->SetPts(bitstream.pts());
            }
            bitstream.setSize(0);
            bitstream.setOffset(0);
            if (pictureBuffer || sts == RGY_ERR_MORE_BITSTREAM /*EOFの場合はDrainを送る*/) {
                auto ar = AMF_OK;
                do {
                    if (sts == RGY_ERR_MORE_BITSTREAM) {
                        ar = m_pDecoder->Drain();
                    } else {
                        ar = m_pDecoder->SubmitInput(pictureBuffer);
                    }
                    if (ar == AMF_NEED_MORE_INPUT) {
                        break;
                    } else if (ar == AMF_RESOLUTION_CHANGED || ar == AMF_RESOLUTION_UPDATED) {
                        PrintMes(RGY_LOG_ERROR, _T("ERROR: Resolution changed during decoding.\n"));
                        break;
                    } else if (ar == AMF_INPUT_FULL  || ar == AMF_DECODER_NO_FREE_SURFACES) {
                        std::this_thread::sleep_for(std::chrono::milliseconds(1));
                    } else if (ar == AMF_REPEAT) {
                        pictureBuffer = nullptr;
                    } else {
                        break;
                    }
                } while (m_state == RGY_STATE_RUNNING);
                if (ar != AMF_OK) {
                    m_state = RGY_STATE_ERROR;
                    return err_to_rgy(ar);
                }
            }
        }
        m_pDecoder->Drain();
        return sts;
    });
    PrintMes(RGY_LOG_DEBUG, _T("Started Decode thread.\n"));
    return RGY_ERR_NONE;
}


RGY_ERR VCECore::run2() {
    RGY_PROBE(rgy_probe::event("encode"));
    PrintMes(RGY_LOG_DEBUG, _T("Encode Thread: RunEncode2...\n"));
    if (m_pipelineTasks.size() == 0) {
        PrintMes(RGY_LOG_DEBUG, _T("Failed to create pipeline: size = 0.\n"));
        return RGY_ERR_INVALID_OPERATION;
    }
    for (auto& task : m_pipelineTasks) {
        if (m_taskPerfMonitor) {
            task->setStopWatch();
        }
    }
    std::unique_ptr<PipelineTaskStopWatch> stopwatchOutput;
    if (m_taskPerfMonitor) {
        stopwatchOutput = std::make_unique<PipelineTaskStopWatch>(
            std::vector<tstring>{ _T("") },
            std::vector<tstring>{_T("")}
        );
    }

#if defined(_WIN32) || defined(_WIN64)
    TCHAR handleEvent[256];
    _stprintf_s(handleEvent, VCEENCC_ABORT_EVENT, GetCurrentProcessId());
    auto heAbort = std::unique_ptr<std::remove_pointer<HANDLE>::type, handle_deleter>((HANDLE)CreateEvent(nullptr, TRUE, FALSE, handleEvent));
    auto checkAbort = [pabort = m_pAbortByUser, previewAbort = m_pPreviewAbort, &heAbort]() { return ((previewAbort && previewAbort->load()) || (pabort != nullptr && *pabort) || WaitForSingleObject(heAbort.get(), 0) == WAIT_OBJECT_0) ? true : false; };
#else
    auto checkAbort = [pabort = m_pAbortByUser, previewAbort = m_pPreviewAbort]() { return (previewAbort && previewAbort->load()) || (pabort != nullptr && *pabort); };
#endif
    m_pStatus->SetStart();

    CProcSpeedControl speedCtrl(m_nProcSpeedLimit);

    auto requireSync = [this](const size_t itask) {
        if (itask + 1 >= m_pipelineTasks.size()) return true; // 次が最後のタスクの時

        size_t srctask = itask;
        if (m_pipelineTasks[srctask]->isPassThrough()) {
            for (size_t prevtask = srctask - 1; prevtask >= 0; prevtask--) {
                if (!m_pipelineTasks[prevtask]->isPassThrough()) {
                    srctask = prevtask;
                    break;
                }
            }
        }
        for (size_t nexttask = itask + 1; nexttask < m_pipelineTasks.size(); nexttask++) {
            if (!m_pipelineTasks[nexttask]->isPassThrough()) {
                return m_pipelineTasks[srctask]->requireSync(m_pipelineTasks[nexttask]->taskType());
            }
        }
        return true;
    };

    RGY_ERR err = RGY_ERR_NONE;
    auto setloglevel = [](RGY_ERR err) {
        if (err == RGY_ERR_NONE || err == RGY_ERR_MORE_DATA || err == RGY_ERR_MORE_SURFACE || err == RGY_ERR_MORE_BITSTREAM) return RGY_LOG_DEBUG;
        if (err > RGY_ERR_NONE) return RGY_LOG_WARN;
        return RGY_LOG_ERROR;
    };
    struct PipelineTaskData {
        size_t task;
        std::unique_ptr<PipelineTaskOutput> data;
        PipelineTaskData(size_t t) : task(t), data() {};
        PipelineTaskData(size_t t, std::unique_ptr<PipelineTaskOutput>& d) : task(t), data(std::move(d)) {};
    };
    std::deque<PipelineTaskData> dataqueue;
    std::vector<char> firstSendFrame(m_pipelineTasks.size(), false);
    {
        auto checkContinue = [&checkAbort, this](RGY_ERR& err) {
            // 常駐時の標準入力は要求受信スレッドだけが読む。
            if (checkAbort() || (!m_pPreviewAbort && stdInAbort())) { err = RGY_ERR_ABORTED; return false; }
            return err >= RGY_ERR_NONE || err == RGY_ERR_MORE_DATA || err == RGY_ERR_MORE_SURFACE;
        };
        while (checkContinue(err)) {
            if (dataqueue.empty()) {
                speedCtrl.wait(m_pipelineTasks.front()->outputFrames());
                dataqueue.push_back(PipelineTaskData(0)); // デコード実行用
            }
            while (!dataqueue.empty()) {
                auto d = std::move(dataqueue.front());
                dataqueue.pop_front();
                if (d.task < m_pipelineTasks.size()) {
                    err = RGY_ERR_NONE;
                    auto& task = m_pipelineTasks[d.task];
                    if (!firstSendFrame[d.task]) {
                        PrintMes(RGY_LOG_DEBUG, _T("First send frame to task %s.\n"), task->print().c_str());
                        firstSendFrame[d.task] = true;
                    }
                    err = task->sendFrame(d.data);
                    if (!checkContinue(err)) {
                        PrintMes(setloglevel(err), _T("Break in task %s: %s.\n"), task->print().c_str(), get_err_mes(err));
                        break;
                    }
                    if (err == RGY_ERR_NONE) {
                        auto output = task->getOutput(requireSync(d.task));
                        if (output.size() == 0) break;
                        //出てきたものは先頭に追加していく
                        std::for_each(output.rbegin(), output.rend(), [itask = d.task, &dataqueue](auto&& o) {
                            dataqueue.push_front(PipelineTaskData(itask + 1, o));
                            });
                    }
                } else { // pipelineの最終的なデータを出力
                    if (stopwatchOutput) stopwatchOutput->set(0);
                    if ((err = d.data->write(m_pFileWriter.get(), (m_dev->cl()) ? &m_dev->cl()->queue() : nullptr, m_videoQualityMetric.get())) != RGY_ERR_NONE) {
                        PrintMes(RGY_LOG_ERROR, _T("failed to write output: %s.\n"), get_err_mes(err));
                        break;
                    }
                    if (stopwatchOutput) stopwatchOutput->add(0, 0);
                }
            }
            if (dataqueue.empty()) {
                // taskを前方からひとつづつ出力が残っていないかチェック(主にcheckptsの処理のため)
                for (size_t itask = 0; itask < m_pipelineTasks.size(); itask++) {
                    auto& task = m_pipelineTasks[itask];
                    auto output = task->getOutput(requireSync(itask));
                    if (output.size() > 0) {
                        //出てきたものは先頭に追加していく
                        std::for_each(output.rbegin(), output.rend(), [itask, &dataqueue](auto&& o) {
                            dataqueue.push_front(PipelineTaskData(itask + 1, o));
                            });
                        //checkptsの処理上、でてきたフレームはすぐに後続処理に渡したいのでbreak
                        break;
                    }
                }
            }
        }
    }
    // flush
    if (err == RGY_ERR_MORE_BITSTREAM) { // 読み込みの完了を示すフラグ
        RGY_PROBE(rgy_probe::event("drain"));
        err = RGY_ERR_NONE;
        for (auto& task : m_pipelineTasks) {
            task->setOutputMaxQueueSize(0); //flushのため
        }
        auto checkContinue = [&checkAbort](RGY_ERR& err) {
            if (checkAbort()) { err = RGY_ERR_ABORTED; return false; }
            return err >= RGY_ERR_NONE || err == RGY_ERR_MORE_SURFACE;
        };
        bool flushFailed = false;
        for (size_t flushedTaskSend = 0, flushedTaskGet = 0; flushedTaskGet < m_pipelineTasks.size(); ) { // taskを前方からひとつづつflushしていく
            err = RGY_ERR_NONE;
            if (flushedTaskSend == flushedTaskGet) {
                dataqueue.push_back(PipelineTaskData(flushedTaskSend)); //flush用
            }
            while (!dataqueue.empty() && checkContinue(err)) {
                auto d = std::move(dataqueue.front());
                dataqueue.pop_front();
                if (d.task < m_pipelineTasks.size()) {
                    err = RGY_ERR_NONE;
                    auto& task = m_pipelineTasks[d.task];
                    err = task->sendFrame(d.data);
                    if (!checkContinue(err)) {
                        if (err != RGY_ERR_MORE_DATA && err != RGY_ERR_MORE_BITSTREAM) {
                            // flush中のエラーを無視すると、処理中のフレームを失ったまま正常終了してしまうので中断する。
                            PrintMes(setloglevel(err), _T("Break in task %s during flush: %s.\n"), task->print().c_str(), get_err_mes(err));
                            flushFailed = true;
                            break;
                        }
                        if (d.task == flushedTaskSend) flushedTaskSend++;
                        break;
                    }
                    auto output = task->getOutput(requireSync(d.task));
                    if (output.size() == 0) break;
                    //出てきたものは先頭に追加していく
                    std::for_each(output.rbegin(), output.rend(), [itask = d.task, &dataqueue](auto&& o) {
                        dataqueue.push_front(PipelineTaskData(itask + 1, o));
                        });
                    if (err == RGY_ERR_MORE_DATA) err = RGY_ERR_NONE; //VPPなどでsendFrameがRGY_ERR_MORE_DATAだったが、フレームが出てくる場合がある
                } else { // pipelineの最終的なデータを出力
                    if (stopwatchOutput) stopwatchOutput->set(0);
                    if ((err = d.data->write(m_pFileWriter.get(), (m_dev->cl()) ? &m_dev->cl()->queue() : nullptr, m_videoQualityMetric.get())) != RGY_ERR_NONE) {
                        PrintMes(RGY_LOG_ERROR, _T("failed to write output: %s.\n"), get_err_mes(err));
                        flushFailed = true;
                        break;
                    }
                    if (stopwatchOutput) stopwatchOutput->add(0, 0);
                }
            }
            // while条件での中断も外側へ伝え、次反復のerr初期化で中断を失わないようにする。
            // 処理が進まないままflush作業を追加し続けると、待ち続けてメモリも増えてしまう。
            if (flushFailed || err == RGY_ERR_ABORTED) {
                break;
            }
            if (dataqueue.empty()) {
                // taskを前方からひとつづつ出力が残っていないかチェック(主にcheckptsの処理のため)
                for (size_t itask = flushedTaskGet; itask < m_pipelineTasks.size(); itask++) {
                    auto& task = m_pipelineTasks[itask];
                    auto output = task->getOutput(requireSync(itask));
                    if (output.size() > 0) {
                        //出てきたものは先頭に追加していく
                        std::for_each(output.rbegin(), output.rend(), [itask, &dataqueue](auto&& o) {
                            dataqueue.push_front(PipelineTaskData(itask + 1, o));
                            });
                        //checkptsの処理上、でてきたフレームはすぐに後続処理に渡したいのでbreak
                        break;
                    } else if (itask == flushedTaskGet && flushedTaskGet < flushedTaskSend) {
                        PrintMes(RGY_LOG_DEBUG, _T("Flush task %s.\n"), task->print().c_str());
                        flushedTaskGet++;
                    }
                }
            }
        }
    }
    // エラー終了の場合も含めキューをすべて開放する (m_pipelineTasksを解放する前に行う)
    dataqueue.clear();

    auto isNormalPipelineStatus = [](const RGY_ERR status) {
        return status == RGY_ERR_NONE || status == RGY_ERR_MORE_DATA || status == RGY_ERR_MORE_SURFACE || status == RGY_ERR_MORE_BITSTREAM || status > RGY_ERR_NONE;
    };
    RGY_ERR metricErr = RGY_ERR_NONE;
    if (m_videoQualityMetric) {
        PrintMes(RGY_LOG_DEBUG, _T("Flushing video quality metric calc.\n"));
        metricErr = m_videoQualityMetric->addBitstream(nullptr);
        const auto finishErr = m_videoQualityMetric->finish();
        if (metricErr == RGY_ERR_NONE) {
            metricErr = finishErr;
        }
        if (metricErr != RGY_ERR_NONE) {
            PrintMes(RGY_LOG_ERROR, _T("Failed to finish video quality metric calculation: %s.\n"), get_err_mes(metricErr));
            if (isNormalPipelineStatus(err)) {
                err = metricErr;
            }
        }
    }

    //vpp-perf-monitor
    std::vector<std::pair<tstring, double>> filter_result;
    for (auto& block : m_vpFilters) {
        if (block.type == VppFilterType::FILTER_OPENCL) {
            for (auto& filter : block.vppcl) {
                auto avgtime = filter->GetAvgTimeElapsed();
                if (avgtime > 0.0) {
                    filter_result.push_back({ filter->name(), avgtime });
                }
            }
        }
    }
    // taskの集計結果を表示
    if (m_taskPerfMonitor) {
        PrintMes(RGY_LOG_INFO, _T("\nTask Performance\n"));
        static const TCHAR *TASK_OUTPUT = _T("OUTPUT");
        const int64_t totalTicks = std::accumulate(m_pipelineTasks.begin(), m_pipelineTasks.end(), 0LL, [](int64_t total, const std::unique_ptr<PipelineTask>& task) {
            return total + task->getStopWatchTotal();
        }) + stopwatchOutput->totalTicks();
        if (totalTicks > 0) {
            const size_t maxWorkStrLenLen = std::max(std::accumulate(m_pipelineTasks.begin(), m_pipelineTasks.end(), (size_t)0, [](size_t maxStrLength, const std::unique_ptr<PipelineTask>& task) {
                return std::max(maxStrLength, task->getStopWatchMaxWorkStrLen());
            }), stopwatchOutput->maxWorkStrLen());
            const size_t maxTaskStrLen = std::max(std::accumulate(m_pipelineTasks.begin(), m_pipelineTasks.end(), (size_t)0, [](size_t maxStrLength, const std::unique_ptr<PipelineTask>& task) {
                return std::max(maxStrLength, _tcslen(getPipelineTaskTypeName(task->taskType())));
            }), _tcslen(TASK_OUTPUT));
            for (auto& task : m_pipelineTasks) {
                task->printStopWatch(totalTicks, maxWorkStrLenLen + maxTaskStrLen - _tcslen(getPipelineTaskTypeName(task->taskType())));
            }
            const auto strlines = split(stopwatchOutput->print(totalTicks, maxWorkStrLenLen + maxTaskStrLen - _tcslen(TASK_OUTPUT)), _T("\n"));
            for (auto& str : strlines) {
                if (str.length() > 0) {
                    PrintMes(RGY_LOG_INFO, _T("%s: %s\n"), TASK_OUTPUT, str.c_str());
                }
            }
        }
    }
    //この中でフレームの解放がなされる
    PrintMes(RGY_LOG_DEBUG, _T("Clear pipeline tasks and allocated frames...\n"));
    // 依存関係があるため、m_pipelineTasksを後ろから解放する
    for (auto it = m_pipelineTasks.rbegin(); it != m_pipelineTasks.rend(); ++it) {
        it->reset();
    }
    m_pipelineTasks.clear();

    // デコードスレッドの終了とサーフェス・OpenCLイベントの解放後にAMFコンポーネントを終了する
    PrintMes(RGY_LOG_DEBUG, _T("Clear vpp filters...\n"));
    m_vpFilters.clear();
    PrintMes(RGY_LOG_DEBUG, _T("Closing AMF Decoder/Encoder/VPP...\n"));

    if (m_pEncoder != nullptr) {
        PrintMes(RGY_LOG_DEBUG, _T("Closing Encoder...\n"));
        m_pEncoder->Terminate();
        m_pEncoder = nullptr;
        PrintMes(RGY_LOG_DEBUG, _T("Closed Encoder.\n"));
    }

    if (m_pDecoder != nullptr) {
        PrintMes(RGY_LOG_DEBUG, _T("Closing Decoder...\n"));
        m_pDecoder->Terminate();
        m_pDecoder = nullptr;
        PrintMes(RGY_LOG_DEBUG, _T("Closed Decoder.\n"));
    }

    PrintMes(RGY_LOG_DEBUG, _T("Waiting for writer to finish...\n"));
    const auto writerErr = m_pFileWriter->WaitFin();
#if ENABLE_AVSW_READER
    // ビットストリームのmuxでは最初の映像フレームでヘッダを書くため、出力スレッド終了後も0件なら正常なファイルにならない。
    if (isNormalPipelineStatus(err) && dynamic_cast<RGYOutputAvcodec *>(m_pFileWriter.get()) != nullptr
        && m_pFileWriter->getOutType() == OUT_TYPE_BITSTREAM && m_pStatus->GetEncodeData().frameOut == 0) {
        PrintMes(RGY_LOG_ERROR, _T("No video frames were written to the output container.\n"));
        err = RGY_ERR_UNKNOWN;
    }
#endif
    if (isNormalPipelineStatus(err) && writerErr != RGY_ERR_NONE) {
        err = writerErr;
    }
    PrintMes(RGY_LOG_DEBUG, _T("Write results...\n"));
    if (m_videoQualityMetric && metricErr == RGY_ERR_NONE && isNormalPipelineStatus(err)) {
        PrintMes(RGY_LOG_DEBUG, _T("Write video quality metric results...\n"));
        m_videoQualityMetric->showResult();
    }
    if (m_deviceUsage) {
        m_deviceUsage->close();
    }
    m_pStatus->WriteResults();
    if (filter_result.size()) {
        PrintMes(RGY_LOG_INFO, _T("\nVpp Filter Performance\n"));
        const auto max_len = std::accumulate(filter_result.begin(), filter_result.end(), 0u, [](uint32_t max_length, std::pair<tstring, double> info) {
            return std::max(max_length, (uint32_t)info.first.length());
            });
        for (const auto& info : filter_result) {
            tstring str = info.first + _T(":");
            for (uint32_t i = (uint32_t)info.first.length(); i < max_len; i++) {
                str += _T(" ");
            }
            PrintMes(RGY_LOG_INFO, _T("%s %8.1f us\n"), str.c_str(), info.second * 1000.0);
        }
    }
    PrintMes(RGY_LOG_DEBUG, _T("RunEncode2: finished.\n"));
    err = (err == RGY_ERR_NONE || err == RGY_ERR_MORE_DATA || err == RGY_ERR_MORE_SURFACE || err == RGY_ERR_MORE_BITSTREAM || err > RGY_ERR_NONE) ? RGY_ERR_NONE : err;
    if (err == RGY_ERR_NONE) {
        err = writerErr;
    }
    if (m_parallelEnc) {
        m_parallelEnc->close(err == RGY_ERR_NONE);
    }
    return err;
}

RGY_ERR VCECore::run_output() {
    m_thOutput = std::async(std::launch::async, [this]() {
        const auto VCE_TIMEBASE = rgy_rational<int>(1, AMF_SECOND);
        while (m_state == RGY_STATE_RUNNING) {
            amf::AMFDataPtr data;
            auto ar = m_pEncoder->QueryOutput(&data);
            if (ar == AMF_REPEAT || (ar == AMF_OK && data == nullptr)) {
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
                continue;
            }
            if (ar == AMF_EOF) break;
            if (ar != AMF_OK) {
                return err_to_rgy(ar);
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
            RGYBitstream output = RGYBitstreamInit();
            output.ref((uint8_t *)buffer->GetNative(), buffer->GetSize(), pts, 0, duration);
            if (buffer->GetProperty(AMF_PARAM_OUTPUT_DATA_TYPE(m_encCodec), &value) == AMF_OK) {
                switch ((AMF_VIDEO_ENCODER_OUTPUT_DATA_TYPE_ENUM)value) {
                case AMF_VIDEO_ENCODER_OUTPUT_DATA_TYPE_IDR: output.setFrametype(RGY_FRAMETYPE_IDR); break;
                case AMF_VIDEO_ENCODER_OUTPUT_DATA_TYPE_I:   output.setFrametype(RGY_FRAMETYPE_I); break;
                case AMF_VIDEO_ENCODER_OUTPUT_DATA_TYPE_P:   output.setFrametype(RGY_FRAMETYPE_P); break;
                case AMF_VIDEO_ENCODER_OUTPUT_DATA_TYPE_B:
                default:
                    output.setFrametype((m_encCodec == RGY_CODEC_AV1) ? RGY_FRAMETYPE_P : RGY_FRAMETYPE_B); break;
                }
            }
            if (m_encCodec == RGY_CODEC_H264 || m_encCodec == RGY_CODEC_HEVC) {
                uint32_t value32 = 0;
                if (buffer->GetProperty(AMF_PARAM_STATISTIC_AVERAGE_QP(m_encCodec), &value32) == AMF_OK) {
                    output.setAvgQP(value32);
                }
            }
            if (m_videoQualityMetric) {
                if (!m_videoQualityMetric->decodeStarted()) {
                    m_videoQualityMetric->initDecode(&output);
                }
                m_videoQualityMetric->addBitstream(&output);
            }
            auto err = m_pFileWriter->WriteNextFrame(&output);
            if (err != RGY_ERR_NONE) {
                return err;
            }
        }
        return RGY_ERR_NONE;
    });
    PrintMes(RGY_LOG_DEBUG, _T("Started Output thread.\n"));
    return RGY_ERR_NONE;
}

void VCECore::PrintEncoderParam() {
    PrintMes(RGY_LOG_INFO, GetEncoderParam().c_str());
}

tstring VCECore::GetEncoderParam() {
    // --dynamic-rc 再起動に失敗していると m_pEncoder が nullptr になっていることがある
    if (m_pEncoder == nullptr) {
        return _T("");
    }
    const amf::AMFPropertyStorage *pProperty = m_pEncoder;

    auto GetPropertyStr = [pProperty](const wchar_t *pName) {
        const wchar_t *pProp = L"";
        return (pProperty->GetPropertyWString(pName, &pProp) == AMF_OK) ? wstring_to_string(pProp) : "";
        };

    auto GetPropertyInt = [pProperty](const wchar_t *pName) {
        int64_t value = 0;
        return (int)((pProperty->GetProperty(pName, &value) == AMF_OK) ? value : 0);
        };

    auto GetPropertyIntOptional = [pProperty](const wchar_t *pName) {
        int64_t value = 0;
        std::optional<int> ret;
        if (pProperty->GetProperty(pName, &value) == AMF_OK) {
            ret = (int)value;
        }
        return ret;
        };

    auto GetPropertyRatio = [pProperty](const wchar_t *pName) {
        AMFRatio value = AMFConstructRatio(0, 0);
        pProperty->GetProperty(pName, &value);
        return value;
        };

    auto GetPropertyRate = [pProperty](const wchar_t *pName) {
        AMFRate value = AMFConstructRate(0, 0);
        pProperty->GetProperty(pName, &value);
        return value;
        };

    auto GetPropertyBool = [pProperty](const wchar_t *pName) {
        bool value = false;
        return (pProperty->GetProperty(pName, &value) == AMF_OK) ? value : false;
        };

    auto GetPropertyBoolOptional = [pProperty](const wchar_t *pName) {
        bool value = false;
        std::optional<bool> ret;
        if (pProperty->GetProperty(pName, &value) == AMF_OK) {
            ret = value;
        }
        return ret;
        };
    auto GetPropertyBoolOptionalOnOffAuto = [pProperty](const wchar_t *pName) {
        bool value = false;
        if (pProperty->GetProperty(pName, &value) == AMF_OK) {
            return value ? _T("on") : _T("off");
        }
        return _T("auto");
        };

    auto getPropertyDesc = [pProperty, GetPropertyInt](const wchar_t *pName, const CX_DESC *list) {
        int64_t value = 0;
        if (pProperty->GetProperty(pName, &value) != AMF_OK) {
            return tstring(_T(""));
        }
        auto ptr = get_cx_desc(list, (int)value);
        return (ptr) ? tstring(ptr) : _T("");
        };

    auto getPropertyDescOptional = [pProperty, GetPropertyInt](const wchar_t *pName, const CX_DESC *list) {
        int64_t value = 0;
        std::optional<tstring> ret;
        if (pProperty->GetProperty(pName, &value) != AMF_OK) {
            return ret;
        }
        if (auto ptr = get_cx_desc(list, (int)value); ptr != nullptr && _tcslen(ptr) > 0) {
            ret = tstring(ptr);
        }
        return ret;
        };

    tstring mes;

    TCHAR cpu_info[256];
    getCPUInfo(cpu_info);
    tstring gpu_info = m_dev->getGPUInfo();

    mes += strsprintf(_T("%s\n"), get_encoder_version());
#if defined(_WIN32) || defined(_WIN64)
    OSVERSIONINFOEXW osversioninfo = { 0 };
    tstring osversionstr = getOSVersion(&osversioninfo);
    mes += strsprintf(_T("OS:            %s %s (%d) [%s]\n"), osversionstr.c_str(), rgy_is_64bit_os() ? _T("x64") : _T("x86"), osversioninfo.dwBuildNumber, getACPCodepageStr().c_str());
#else
    mes += strsprintf(_T("OS:            %s %s\n"), getOSVersion().c_str(), rgy_is_64bit_os() ? _T("x64") : _T("x86"));
#endif
    mes += strsprintf(_T("CPU:           %s\n"), cpu_info);
#if ENABLE_VAAPI
    mes += strsprintf(_T("Backend:       %s\n"), m_backend == VCEBackend::VAAPI ? _T("vaapi") : _T("amf"));
#endif
    {
        if (m_parallelEnc && m_devNames.size() > 1) {
            mes += strsprintf(_T("GPU:           %s"), m_devNames[0].c_str());
#if defined(_WIN32) || defined(_WIN64)
            const auto driverVersion = m_dev->getDriverVersion();
            if (driverVersion.length() > 0) {
                mes += _T(" [") + driverVersion + _T("]");
            }
#endif
            mes += _T("\n");
            for (size_t i = 1; i < m_devNames.size(); i++) {
                mes += strsprintf(_T("               %s\n"), m_devNames[i].c_str());
            }
        } else {
            mes += strsprintf(_T("GPU:           %s"), gpu_info.c_str());
#if defined(_WIN32) || defined(_WIN64)
            const auto driverVersion = m_dev->getDriverVersion();
            if (driverVersion.length() > 0) {
                mes += _T(" [") + driverVersion + _T("]");
            }
#endif
            mes += _T("\n");
        }
    }
#if ENABLE_VAAPI
    if (m_backend == VCEBackend::VAAPI) {
        mes += strsprintf(_T("VA-API:        %s\n"), m_dev->va()->vendorString().c_str());
    } else
#endif
    {
        mes += strsprintf(_T("AMF:           Runtime %d.%d.%d / SDK %d.%d.%d\n"),
            (int)AMF_GET_MAJOR_VERSION(m_AMFRuntimeVersion), (int)AMF_GET_MINOR_VERSION(m_AMFRuntimeVersion), (int)AMF_GET_SUBMINOR_VERSION(m_AMFRuntimeVersion),
            AMF_VERSION_MAJOR, AMF_VERSION_MINOR, AMF_VERSION_RELEASE);
    }

    if (m_backend == VCEBackend::AMF && m_pEncoder) {
        if (GetPropertyBool(AMF_PARAM_ENABLE_SMART_ACCESS_VIDEO(m_encCodec))) {
            mes += _T("Smart Access:  on\n");
        }
        if (m_encCodec == RGY_CODEC_AV1 || m_encCodec == RGY_CODEC_HEVC) {
            if (GetPropertyBool(AMF_PARAM_MULTI_HW_INSTANCE_ENCODE(m_encCodec))) {
                mes += _T("Multi Instance:on\n");
            }
        }
    }
    auto inputInfo = m_pFileReader->GetInputFrameInfo();
    mes += strsprintf(_T("Input Info:    %s%s\n"), m_pFileReader->GetInputMessage(),
#if ENABLE_VAAPI
        m_vaDirectSurface ? _T(" (avhw direct)") : _T("")
#else
        _T("")
#endif
    );
    if (cropEnabled(inputInfo.crop)) {
        mes += strsprintf(_T("Crop:          %d,%d,%d,%d\n"), inputInfo.crop.e.left, inputInfo.crop.e.up, inputInfo.crop.e.right, inputInfo.crop.e.bottom);
    }
    if (m_parallelEnc) {
        tstring parallelEncMes = strsprintf(_T("%d"), m_parallelEnc->parallelCount());
        if (m_parallelEnc->chunks() != m_parallelEnc->parallelCount()) {
            parallelEncMes += strsprintf(_T(" [chunks: %d]"), m_parallelEnc->chunks());
        }
        mes += strsprintf(_T("Parallel Enc   %s\n"), parallelEncMes.c_str());
    }
    if (m_vpFilters.size() > 0 || m_videoQualityMetric) {
        const TCHAR *m = _T("VPP            ");
        if (m_vpFilters.size() > 0) {
            tstring vppstr;
            for (auto& block : m_vpFilters) {
                if (block.type == VppFilterType::FILTER_AMF) {
                    vppstr += str_replace(block.vppamf->GetInputMessage(), _T("\n               "), _T("\n")) + _T("\n");
                } else if (block.type == VppFilterType::FILTER_OPENCL) {
                    for (auto& clfilter : block.vppcl) {
                        vppstr += str_replace(clfilter->GetInputMessage(), _T("\n               "), _T("\n")) + _T("\n");
                    }
                }
            }
            std::vector<TCHAR> vpp_mes(vppstr.length() + 1, _T('\0'));
            memcpy(vpp_mes.data(), vppstr.c_str(), vpp_mes.size() * sizeof(vpp_mes[0]));
            for (TCHAR *p = vpp_mes.data(), *q; (p = _tcstok_s(p, _T("\n"), &q)) != NULL; ) {
                mes += strsprintf(_T("%s%s\n"), m, p);
                m = _T("               ");
                p = NULL;
            }
        }
        if (m_videoQualityMetric) {
            mes += strsprintf(_T("%s%s\n"), m, m_videoQualityMetric->GetInputMessage().c_str());
        }
    }
    bool hasEncoder = m_pEncoder != nullptr;
    tstring outputProfile, outputLevel, outputTier;
    int64_t outWidth = 0, outHeight = 0;
    int frameRateN = 0, frameRateD = 0;
    bool outputInterlaced = false;
#if ENABLE_VAAPI
    if (m_backend == VCEBackend::VAAPI && m_encVA) {
        hasEncoder = true;
        outputProfile = m_encVA->profileString();
        outputLevel = m_encVA->levelString();
        if (m_encCodec == RGY_CODEC_HEVC) outputTier = _T(" (") + m_encVA->tierString() + _T(" tier)");
        outWidth = m_encVA->width();
        outHeight = m_encVA->height();
        frameRateN = m_encFps.n();
        frameRateD = m_encFps.d();
        outputInterlaced = m_picStruct == RGY_PICSTRUCT_INTERLACED;
    } else
#endif
    if (m_pEncoder) {
        outputProfile = getPropertyDesc(AMF_PARAM_PROFILE(m_encCodec), get_profile_list(m_encCodec));
        outputLevel = getPropertyDesc(AMF_PARAM_PROFILE_LEVEL(m_encCodec), get_level_list(m_encCodec));
        if (m_encCodec == RGY_CODEC_HEVC) outputTier = _T(" (") + getPropertyDesc(AMF_VIDEO_ENCODER_HEVC_TIER, get_tier_list(m_encCodec)) + _T(" tier)");
        const auto scanType = (m_encCodec == RGY_CODEC_H264) ? (AMF_VIDEO_ENCODER_SCANTYPE_ENUM)GetPropertyInt(AMF_VIDEO_ENCODER_SCANTYPE) : AMF_VIDEO_ENCODER_SCANTYPE_PROGRESSIVE;
        const auto frameRate = GetPropertyRate(AMF_PARAM_FRAMERATE(m_encCodec));
        frameRateN = frameRate.num;
        frameRateD = frameRate.den;
        outputInterlaced = scanType == AMF_VIDEO_ENCODER_SCANTYPE_INTERLACED;
        m_params.GetParam(VCE_PARAM_KEY_OUTPUT_WIDTH, outWidth);
        m_params.GetParam(VCE_PARAM_KEY_OUTPUT_HEIGHT, outHeight);
    }
    if (hasEncoder) {
        mes += strsprintf(_T("Output:        %s  %s @ Level %s%s\n"),
            CodecToStr(m_encCodec).c_str(), outputProfile.c_str(), outputLevel.c_str(), outputTier.c_str());
        mes += strsprintf(_T("               %dx%d%s %d:%d %0.3ffps (%d/%dfps)\n"),
            (int)outWidth, (int)outHeight,
            outputInterlaced ? _T("i") : _T("p"),
            m_sar.n(), m_sar.d(),
            frameRateN / (double)frameRateD, frameRateN, frameRateD);
    } else {
        auto [err, outputVideoInfo] = GetOutputVideoInfo();
        if (err != RGY_ERR_NONE) {
            PrintMes(RGY_LOG_ERROR, _T("failed to get output video info.\n"));
            return mes;
        }
        mes += strsprintf(_T("Output:        %dx%d%s %d:%d %0.3ffps (%d/%dfps)\n"),
            (int)outputVideoInfo.dstWidth, (int)outputVideoInfo.dstHeight,
            outputVideoInfo.picstruct == RGY_PICSTRUCT_INTERLACED ? _T("i") : _T("p"),
            outputVideoInfo.sar[0], outputVideoInfo.sar[1],
            outputVideoInfo.fpsN / (double)outputVideoInfo.fpsD, outputVideoInfo.fpsN, outputVideoInfo.fpsD);
    }
    if (m_pFileWriter) {
        auto mesSplitted = split(m_pFileWriter->GetOutputMessage(), _T("\n"));
        for (auto line : mesSplitted) {
            if (line.length()) {
                mes += strsprintf(_T("%s%s\n"), _T("               "), line.c_str());
            }
        }
    }
    for (auto pWriter : m_pFileWriterListAudio) {
        if (pWriter && pWriter != m_pFileWriter) {
            auto mesSplitted = split(pWriter->GetOutputMessage(), _T("\n"));
            for (auto line : mesSplitted) {
                if (line.length()) {
                    mes += strsprintf(_T("%s%s\n"), _T("               "), line.c_str());
                }
            }
        }
    }
#if ENABLE_VAAPI
    if (m_backend == VCEBackend::VAAPI) {
        if (m_encVA) mes += m_encVA->paramString();
        return mes;
    }
#endif
    if (!m_pEncoder) {
        return mes;
    }

    mes += strsprintf(_T("Quality:       %s\n"), getPropertyDesc(AMF_PARAM_QUALITY_PRESET(m_encCodec), get_quality_preset(m_encCodec)).c_str());
    if (GetPropertyInt(AMF_PARAM_RATE_CONTROL_METHOD(m_encCodec)) == get_rc_method(m_encCodec)[0].value) {
        mes += strsprintf(_T("CQP:           %s:%d, %s:%d"),
            (m_encCodec == RGY_CODEC_AV1) ? _T("Intra") : _T("I"),
            GetPropertyInt(AMF_PARAM_QP_I(m_encCodec)),
            (m_encCodec == RGY_CODEC_AV1) ? _T("Inter") : _T("P"),
            GetPropertyInt(AMF_PARAM_QP_P(m_encCodec)));
        if (m_encCodec == RGY_CODEC_H264 && GetPropertyInt(AMF_VIDEO_ENCODER_B_PIC_PATTERN)) {
            mes += strsprintf(_T(", B:%d"), GetPropertyInt(AMF_VIDEO_ENCODER_QP_B));
        }
        if (m_encCodec == RGY_CODEC_AV1 && GetPropertyInt(AMF_VIDEO_ENCODER_AV1_B_PIC_PATTERN)) {
            mes += strsprintf(_T(", InterB:%d"), GetPropertyInt(AMF_VIDEO_ENCODER_AV1_Q_INDEX_INTER_B));
        }
        mes += _T("\n");
    } else {
        {
            mes += strsprintf(_T("%s:           %d kbps\n"),
                getPropertyDesc(AMF_PARAM_RATE_CONTROL_METHOD(m_encCodec), get_rc_method(m_encCodec)).c_str(),
                GetPropertyInt(AMF_PARAM_TARGET_BITRATE(m_encCodec)) / 1000);
        }
        if (GetPropertyInt(AMF_PARAM_RATE_CONTROL_METHOD(m_encCodec)) == get_codec_qvbr(m_encCodec)) {
            mes += strsprintf(_T("QVBR level:    %d\n"), GetPropertyInt(AMF_PARAM_QVBR_QUALITY_LEVEL(m_encCodec)));
        }
        mes += strsprintf(_T("Max bitrate:   %d kbps\n"), GetPropertyInt(AMF_PARAM_PEAK_BITRATE(m_encCodec)) / 1000);
        const auto qpmin       = GetPropertyIntOptional(AMF_PARAM_MIN_QP(m_encCodec));
        const auto qpmin_inter = GetPropertyIntOptional(AMF_PARAM_MIN_QP_INTER(m_encCodec));
        const auto qpmax       = GetPropertyIntOptional(AMF_PARAM_MAX_QP(m_encCodec));
        const auto qpmax_inter = GetPropertyIntOptional(AMF_PARAM_MAX_QP_INTER(m_encCodec));
        auto qpminmax_str = [](const decltype(qpmin)& qpminmax) {
            return qpminmax.has_value() ? strsprintf(_T("%d"), qpminmax.value()) : _T("auto");
        };
        mes += strsprintf(_T("QP:            Min: %s:%s, Max: %s:%s\n"),
            qpminmax_str(qpmin).c_str(), qpminmax_str(qpmin_inter).c_str(),
            qpminmax_str(qpmax).c_str(), qpminmax_str(qpmax_inter).c_str());
    }
    mes += strsprintf(_T("VBV Bufsize:   %d kb\n"), GetPropertyInt(AMF_PARAM_VBV_BUFFER_SIZE(m_encCodec)) / 1000);
    if (GetPropertyInt(AMF_VIDEO_ENCODER_B_PIC_PATTERN)) {
        mes += strsprintf(_T("Bframes:       %d frames, b-pyramid: %s\n"),
            GetPropertyInt(AMF_VIDEO_ENCODER_B_PIC_PATTERN),
            (GetPropertyInt(AMF_VIDEO_ENCODER_B_PIC_PATTERN) && GetPropertyInt(AMF_VIDEO_ENCODER_B_REFERENCE_ENABLE) ? _T("on") : _T("off")));
        if (GetPropertyInt(AMF_VIDEO_ENCODER_B_PIC_PATTERN)) {
            mes += strsprintf(_T("Delta QP:      Bframe: %d, RefBframe: %d\n"), GetPropertyInt(AMF_VIDEO_ENCODER_B_PIC_DELTA_QP), GetPropertyInt(AMF_VIDEO_ENCODER_REF_B_PIC_DELTA_QP));
        }
    } else if (m_encCodec == RGY_CODEC_HEVC) {
        mes += strsprintf(_T("Bframes:       0 frames\n"));
    } else if (m_encCodec == RGY_CODEC_AV1) {
        mes += strsprintf(_T("Bframes:       %d frames\n"), GetPropertyInt(AMF_VIDEO_ENCODER_AV1_B_PIC_PATTERN));
    }
    const bool pa_enable = GetPropertyBool(AMF_PARAM_PRE_ANALYSIS_ENABLE(m_encCodec));
    mes += strsprintf(_T("Pre Analysis:  "));
    if (pa_enable) {
        tstring pa_str;
        if (GetPropertyBool(AMF_PA_SCENE_CHANGE_DETECTION_ENABLE)) {
            pa_str += _T("sc ") + getPropertyDesc(AMF_PA_SCENE_CHANGE_DETECTION_SENSITIVITY, list_pa_sc_sensitivity) + _T(", ");
        }
        if (GetPropertyBool(AMF_PA_STATIC_SCENE_DETECTION_ENABLE)) {
            pa_str += _T("ss ") + getPropertyDesc(AMF_PA_STATIC_SCENE_DETECTION_SENSITIVITY, list_pa_ss_sensitivity) + _T(", ");
        }
        pa_str += _T("activity ") + getPropertyDesc(AMF_PA_ACTIVITY_TYPE, list_pa_activity) + _T("\n");
        pa_str += _T("               ");
        pa_str += strsprintf(_T("lookahead %d, "), GetPropertyInt(AMF_PA_LOOKAHEAD_BUFFER_DEPTH));
        pa_str += _T("caq ") + getPropertyDesc(AMF_PA_CAQ_STRENGTH, list_pa_caq_strength) + _T(", ");
        pa_str += _T("paq ") + getPropertyDesc(AMF_PA_PAQ_MODE, list_pa_paq_mode) + _T(", ");
        pa_str += _T("taq ") + getPropertyDesc(AMF_PA_TAQ_MODE, list_pa_taq_mode) + _T(", ");
        pa_str += _T("motion-qual ") + getPropertyDesc(AMF_PA_HIGH_MOTION_QUALITY_BOOST_MODE, list_pa_motion_quality_mode) + _T(", ");
        pa_str += _T("ltr ") + tstring(GetPropertyBool(AMF_PA_LTR_ENABLE) ? _T("on") : _T("off")) + _T(", ");
        mes += pa_str.substr(0, pa_str.length()-2) + _T("\n");
    } else {
        mes += _T("off\n");
    }
    mes += strsprintf(_T("Ref frames:    %d frames\n"), GetPropertyInt(AMF_PARAM_MAX_NUM_REFRAMES(m_encCodec)));
    mes += strsprintf(_T("LTR frames:    %d frames\n"), GetPropertyInt(AMF_PARAM_MAX_LTR_FRAMES(m_encCodec)));

    uint32_t nMotionEst = 0x0;
    nMotionEst |= GetPropertyInt(AMF_PARAM_MOTION_HALF_PIXEL(m_encCodec)) ? VCE_MOTION_EST_HALF : 0;
    nMotionEst |= GetPropertyInt(AMF_PARAM_MOTION_QUARTERPIXEL(m_encCodec)) ? VCE_MOTION_EST_QUATER | VCE_MOTION_EST_HALF : 0;
    mes += strsprintf(_T("Motion Est:    %s\n"), get_cx_desc(list_mv_presicion, nMotionEst));
    if (m_encCodec == RGY_CODEC_H264 || m_encCodec == RGY_CODEC_HEVC) {
        mes += strsprintf(_T("Slices:        %d\n"), GetPropertyInt(AMF_PARAM_SLICES_PER_FRAME(m_encCodec)));
    } else if (m_encCodec == RGY_CODEC_AV1) {
        mes += strsprintf(_T("Tiles:         %d\n"), GetPropertyInt(AMF_VIDEO_ENCODER_AV1_TILES_PER_FRAME));
    }
    mes += strsprintf(_T("GOP Len:       %d frames\n"), GetPropertyInt(AMF_PARAM_GOP_SIZE(m_encCodec)));
    if (m_encCodec == RGY_CODEC_AV1) {
        if (auto ivalue = GetPropertyIntOptional(AMF_VIDEO_ENCODER_AV1_NUM_TEMPORAL_LAYERS); ivalue.has_value()) {
            mes += strsprintf(_T("Temporal Lyrs: %d\n"), ivalue.value());
        }
        mes += strsprintf(_T("ScreenContent: "));
        auto sct = GetPropertyBool(AMF_VIDEO_ENCODER_AV1_SCREEN_CONTENT_TOOLS);
        if (sct) {
            tstring pa_str;
            pa_str += _T("palette-mode ") + tstring(GetPropertyBool(AMF_VIDEO_ENCODER_AV1_PALETTE_MODE) ? _T("on") : _T("off")) + _T(", ");
            pa_str += _T("force-integer-mv ") + tstring(GetPropertyBool(AMF_VIDEO_ENCODER_AV1_FORCE_INTEGER_MV) ? _T("on") : _T("off")) + _T(", ");
            mes += _T("on,") + pa_str.substr(0, pa_str.length() - 2) + _T("\n");
        } else {
            mes += _T("off\n");
        }
    }
    { const auto &vui_str = m_encVUI.print_all();
    if (vui_str.length() > 0) {
        mes += strsprintf(_T("VUI:              %s\n"), vui_str.c_str());
    }
    }
    if (m_hdr10plus) {
        mes += strsprintf( _T("Dynamic HDR10     %s\n"), m_hdr10plus->inputJson().c_str());
    } else if (m_hdr10plusMetadataCopy) {
        mes += strsprintf( _T("Dynamic HDR10     copy\n"));
    }
    if (m_doviProfile != RGY_DOVI_PROFILE_UNSET) {
        tstring profile_copy;
        if (m_doviProfile == RGY_DOVI_PROFILE_COPY) {
            profile_copy = tstring(_T(" (")) + get_cx_desc(list_dovi_profile, m_pFileReader->getInputDOVIProfile()) + tstring(_T(")"));
        }
        mes += strsprintf(_T("dovi profile   %s%s\n"), get_cx_desc(list_dovi_profile, m_doviProfile), profile_copy.c_str());
    }
    if (m_dovirpu) {
        mes += strsprintf(_T("dovi rpu       %s\n"), m_dovirpu->get_filepath().c_str());
    } else if (m_dovirpuMetadataCopy) {
        mes += strsprintf(_T("dovi rpu       copy\n"));
    }
    if (m_hdrseiOut) {
        const auto masterdisplay = m_hdrseiOut->print_masterdisplay();
        const auto maxcll = m_hdrseiOut->print_maxcll();
        if (masterdisplay.length() > 0) {
            const tstring tstr = char_to_tstring(masterdisplay);
            const auto splitpos = tstr.find(_T("WP("));
            if (splitpos == std::string::npos) {
                mes += strsprintf(_T("MasteringDisp: %s\n"), tstr.c_str());
            } else {
                mes += strsprintf(_T("MasteringDisp: %s\n")
                    _T("               %s\n"),
                    tstr.substr(0, splitpos - 1).c_str(), tstr.substr(splitpos).c_str());
            }
        }
        if (maxcll.length() > 0) {
            mes += strsprintf(_T("MaxCLL/MaxFALL:%s\n"), char_to_tstring(maxcll).c_str());
        }
    }
    tstring others;
    if (auto bvalue = GetPropertyBoolOptional(AMF_PARAM_RATE_CONTROL_SKIP_FRAME_ENABLE(m_encCodec)); bvalue.has_value()) {
        others += tstring(_T("skipframe:")) + (bvalue.value() ? _T("on") : _T("off")) + _T(" ");
    }
    bool bDeblock = true;
    switch (m_encCodec) {
    case RGY_CODEC_H264:
        bDeblock = GetPropertyBool(AMF_VIDEO_ENCODER_DE_BLOCKING_FILTER);
        break;
    case RGY_CODEC_HEVC:
        bDeblock = !GetPropertyBool(AMF_VIDEO_ENCODER_HEVC_DE_BLOCKING_FILTER_DISABLE);
        break;
    default:
        break;
    }
    others += (bDeblock) ? _T("deblock ") : _T("no_deblock ");
    if (m_encCodec == RGY_CODEC_H264 || m_encCodec == RGY_CODEC_HEVC) {
        if (GetPropertyBool(AMF_PARAM_INSERT_AUD(m_encCodec))) {
            others += _T("aud ");
        }
        if (m_repeatHeaders) {
            others += _T("repeat-headers ");
        }
        if (GetPropertyBool(AMF_PARAM_LOWLATENCY_MODE(m_encCodec))) {
            others += _T("lowlatency ");
        }
        if (GetPropertyBool(AMF_PARAM_ENABLE_VBAQ(m_encCodec))) {
            others += _T("vbaq ");
        }
    }
    if (m_encCodec == RGY_CODEC_AV1) {
        if (auto val = getPropertyDescOptional(AMF_VIDEO_ENCODER_AV1_AQ_MODE, list_av1_cdef_mode); val.has_value()) {
            others += _T("aq:") + val.value() + _T(" ");
        }
        if (auto val = getPropertyDescOptional(AMF_VIDEO_ENCODER_AV1_CDEF_MODE, list_av1_cdef_mode); val.has_value()) {
            others += _T("cdef:") + val.value() + _T(" ");
        }
        if (auto bvalue = GetPropertyBoolOptional(AMF_VIDEO_ENCODER_AV1_CDF_UPDATE); bvalue.has_value()) {
            others += tstring(_T("cdf-update:")) + (bvalue.value() ? _T("on") : _T("off")) + _T(" ");
        }
        if (auto ivalue = GetPropertyIntOptional(AMF_VIDEO_ENCODER_AV1_CDF_FRAME_END_UPDATE_MODE); ivalue.has_value()) {
            others += tstring(_T("cdf-frame-end-update:")) + ((ivalue.value() != AMF_VIDEO_ENCODER_AV1_CDF_FRAME_END_UPDATE_MODE_DISABLE) ? _T("on") : _T("off")) + _T(" ");
        }
    }
    if (GetPropertyBool(AMF_PARAM_PREENCODE_ENABLE(m_encCodec))) {
        others += _T("pe ");
    }
    if (GetPropertyBool(AMF_PARAM_ENFORCE_HRD(m_encCodec))) {
        others += _T("hrd ");
    }
    if (GetPropertyBool(AMF_PARAM_FILLER_DATA_ENABLE(m_encCodec))) {
        others += _T("filler ");
    }
    if (m_encCodec == RGY_CODEC_H264) {
        if (GetPropertyBool(AMF_VIDEO_ENCODER_FULL_RANGE_COLOR)) {
            others += _T("fullrange ");
        }
    }
    if (GetPropertyBool(AMF_PARAM_ADAPTIVE_MINIGOP(m_encCodec))) {
        others += _T("adaptMiniGOP ");
    }
    if (others.length() > 0) {
        mes += strsprintf(_T("Others:        %s\n"), others.c_str());
    }
    return mes;
}

void VCECore::PrintResult() {
    m_pStatus->WriteResults();
}

RGY_ERR VCEFeatures::init(int deviceId, const RGYParamLogLevel& loglevel) {
    m_core = std::make_unique<VCECore>();
    auto err = RGY_ERR_NONE;
    if (   (err = m_core->initLogLevel(loglevel)) != RGY_ERR_NONE
        || (err = m_core->initAMFFactory(deviceId)) != RGY_ERR_NONE
        || (err = m_core->initTracer(loglevel.get(RGY_LOGT_AMF))) != RGY_ERR_NONE) {
        return err;
    }

#if defined(_WIN32) || defined(_WIN64)
    constexpr bool enableOpenCLForCaps = true;
#else
    // Keep capability probing aligned with AMF's Vulkan sample on native Linux.
    constexpr bool enableOpenCLForCaps = false;
#endif
#if ENABLE_D3D11
    auto devList = m_core->createDeviceList(false, true, RGYParamInitVulkan::Disable, enableOpenCLForCaps, false, false, 0, deviceId);
#else
    auto devList = m_core->createDeviceList(false, false, RGYParamInitVulkan::TargetVendor, enableOpenCLForCaps, false, false, 0, deviceId);
#endif
    int selectedDeviceId = deviceId;
    if (selectedDeviceId < 0) {
        const auto codecs = std::vector<RGY_CODEC>{ RGY_CODEC_H264, RGY_CODEC_HEVC, RGY_CODEC_AV1 };
        for (const auto& dev : devList) {
            if (std::any_of(codecs.begin(), codecs.end(), [&dev](const RGY_CODEC codec) {
                return dev->getEncCaps(codec) != nullptr;
            })) {
                selectedDeviceId = dev->id();
                break;
            }
        }
        if (selectedDeviceId < 0 && devList.size() > 0) {
            selectedDeviceId = devList.front()->id();
        }
    }
    // 複数GPUがある場合は、選択デバイスのみを再初期化してAMFコンポーネント競合を避ける
    if (selectedDeviceId >= 0 && (deviceId < 0 || devList.size() > 1)) {
#if ENABLE_D3D11
        if (devList.size() != 1 || devList.front()->id() != selectedDeviceId) {
            devList = m_core->createDeviceList(false, true, RGYParamInitVulkan::Disable, enableOpenCLForCaps, false, false, 0, selectedDeviceId);
        }
#else
        if (devList.size() != 1 || (devList.size() > 0 && devList.front()->id() != selectedDeviceId)) {
            devList = m_core->createDeviceList(false, false, RGYParamInitVulkan::TargetVendor, enableOpenCLForCaps, false, false, 0, selectedDeviceId);
        }
#endif
    }
#if !defined(_WIN32) && !defined(_WIN64)
#if !ENABLE_D3D11
    if (selectedDeviceId >= 0 && devList.size() > 1) {
        devList = m_core->createDeviceList(false, false, RGYParamInitVulkan::TargetVendor, enableOpenCLForCaps, false, false, 0, selectedDeviceId);
    }
#endif
#endif
    std::unique_ptr<RGYDeviceUsage> devUsage;
    std::unique_ptr<RGYDeviceUsageLockManager> devUsageLock;
    if (devList.size() > 1) {
        devUsage = std::make_unique<RGYDeviceUsage>();
        devUsageLock = devUsage->lock(); // ロックは親プロセス側でとる
    }
    if ((err = m_core->initDevice(devList, selectedDeviceId, devUsageLock.get())) != RGY_ERR_NONE) {
        return err;
    }
    return RGY_ERR_NONE;
}

tstring VCEFeatures::checkEncFeatures(RGY_CODEC codec) {
    tstring str;
    amf::AMFCapsPtr encCaps = m_core->dev()->getEncCaps(codec);
    if (encCaps != nullptr) {
        str = m_core->dev()->QueryEncCaps(codec, encCaps);
    }
    return str;
}

tstring VCEFeatures::checkDecFeatures(RGY_CODEC codec) {
    tstring str;
    amf::AMFCapsPtr decCaps = m_core->dev()->getDecCaps(codec);
    if (decCaps != nullptr) {
        str = m_core->dev()->QueryDecCaps(codec, decCaps);
    }
    return str;
}

tstring VCEFeatures::checkFilterFeatures(const std::wstring& filter) {
    tstring str;
    amf::AMFCapsPtr decCaps = m_core->dev()->getFilterCaps(filter);
    if (decCaps != nullptr) {
        str = m_core->dev()->QueryFilterCaps(decCaps);
    }
    return str;
}

bool check_if_vce_available(int deviceId, const RGYParamLogLevel& loglevel) {
    VCEFeatures vce;
    return vce.init(deviceId, loglevel) == RGY_ERR_NONE;
}

tstring check_vce_enc_features(const std::vector<RGY_CODEC> &codecs, int deviceId, const RGYParamLogLevel& loglevel) {
    VCEFeatures vce;
    if (vce.init(deviceId, loglevel) != RGY_ERR_NONE) {
        return _T("VCE not available.\n");
    }
    tstring str = strsprintf(_T("device #%d: "), vce.devId()) + vce.devName() + _T("\n");
    for (const auto codec : codecs) {
        auto ret = vce.checkEncFeatures(codec);
        if (ret.length() > 0) {
            str += CodecToStr(codec) + _T(" encode features\n");
            str += ret + _T("\n");
        }
    }
    return str;
}

tstring check_vce_dec_features(int deviceId, const RGYParamLogLevel& loglevel) {
    VCEFeatures vce;
    if (vce.init(deviceId, loglevel) != RGY_ERR_NONE) {
        return _T("VCE not available.\n");
    }
    tstring str = strsprintf(_T("device #%d: "), vce.devId()) + vce.devName() + _T("\n");
    for (size_t i = 0; i < _countof(HW_DECODE_LIST); i++) {
        const auto codec = HW_DECODE_LIST[i].rgy_codec;
        auto ret = vce.checkDecFeatures(codec);
        if (ret.length() > 0) {
            str += CodecToStr(codec) + _T(" decode features\n");
            str += ret + _T("\n");
        }
    }
    return str;
}

tstring check_vce_filter_features(int deviceId, const RGYParamLogLevel& loglevel) {
    VCEFeatures vce;
    if (vce.init(deviceId, loglevel) != RGY_ERR_NONE) {
        return _T("VCE not available.\n");
    }
    tstring str = strsprintf(_T("device #%d: "), vce.devId()) + vce.devName() + _T("\n");
    for (auto& filter : { AMFVideoConverter, AMFPreProcessing, AMFHQScaler, AMFVQEnhancer, AMFPreAnalysis }) {
        auto ret = vce.checkFilterFeatures(filter);
        if (ret.length() > 0) {
            str += wstring_to_tstring(filter) + tstring(_T(" features\n"));
            str += ret + _T("\n");
        }
    }
    return str;
}
