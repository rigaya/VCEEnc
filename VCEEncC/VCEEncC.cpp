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

#include <array>
#include <algorithm>
#include <vector>
#include <set>
#include <numeric>
#include <filesystem>
#include <cstdio>
#include <cassert>
#include <signal.h>
#include "rgy_version.h"
#if ENABLE_PROBE_BUILD
#include "rgy_probe_cli.h"
#include "rgy_rev.h"
#endif
#include "rgy_codepage.h"
#include "rgy_resource.h"
#include "rgy_env.h"
#include "vce_param.h"
#include "vce_core.h"
#include "vce_cmd.h"
#include "rgy_cmd_selftest.h"
#include "convert_csp_selftest.h"
#include "rgy_filter_crop_selftest.h"
#include "rgy_help_selftest_cases.h"
#include "vce_help_codegen_cases.h"
#include "rgy_preview_server.h"
#include "rgy_preview_history.h"
#include "rgy_util.h"
#include "rgy_filesystem.h"
#include "rgy_avutil.h"
#include "rgy_opencl.h"
#include "rgy_opencl_perf.h"
#include "vce_vaapi.h"

static void show_version() {
    _ftprintf(stdout, _T("%s\n"), GetVCEEncVersion().c_str());
}

static void show_help() {
    _ftprintf(stdout, _T("%s\n"), encoder_help().c_str());
}

#if ENABLE_VAAPI
template<typename DisplayFunc>
static void for_each_va_device(int deviceid, const RGYParamLogLevel& loglevel, const bool printAvailable, DisplayFunc display) {
    auto log = std::make_shared<RGYLog>(nullptr, loglevel);
    const auto amfPciBusIds = probeAMFDevicePciBusIds();
    // 表示系のログの既定は ERROR のため、enumerateVADevices() の WARN は出ない。開けなかった理由はここで表示する
    tstring openErrorMessage;
    const auto devices = enumerateVADevices(VCE_VA_VENDOR_ID_AMD, 0, log.get(), &openErrorMessage, amfPciBusIds);
    if (devices.empty()) {
        _ftprintf(stdout, _T("VA-API unavailable.\n%s"), openErrorMessage.c_str());
        exit(1);
    }
    if (printAvailable) {
        _ftprintf(stdout, _T("VA-API available\n"));
    }
    bool selected = false;
    for (const auto& info : devices) {
        if (deviceid >= 0 && info.id != deviceid) continue;
        selected = true;
        VCEDeviceVA dev;
        const auto openStatus = dev.open(info, log);
        display(info, dev, openStatus);
    }
    if (!selected) {
        _ftprintf(stdout, _T("No VA-API device #%d found.\n"), deviceid);
        exit(1);
    }
}
#endif

#if ENABLE_VAAPI
static void show_hw_vaapi(int deviceid, const RGYParamLogLevel& loglevel) {
    for_each_va_device(deviceid, loglevel, true, [](const VCEVADeviceInfo& info, VCEDeviceVA& dev, const RGY_ERR openStatus) {
        _ftprintf(stdout, _T("device #%d: %s (%s)\n"), info.id, info.name.c_str(), info.renderNode.c_str());
        _ftprintf(stdout, _T("Supported Codecs:\n"));
        bool codecFound = false;
        if (openStatus == RGY_ERR_NONE) {
            for (const auto codec : { RGY_CODEC_H264, RGY_CODEC_HEVC, RGY_CODEC_AV1 }) {
                if (dev.encCaps(codec).available) {
                    _ftprintf(stdout, _T("%s\n"), CodecToStr(codec).c_str());
                    codecFound = true;
                }
            }
        }
        if (!codecFound) _ftprintf(stdout, _T("(none)\n"));
    });
    exit(0);
}
#endif

static void show_hw_amf(int deviceid, const RGYParamLogLevel& loglevel) {
    auto core = std::make_unique<VCEAMF>();
    auto err = RGY_ERR_NONE;
    if ((err = core->initLogLevel(loglevel)) == RGY_ERR_NONE
        && (err = core->initAMFFactory(deviceid)) == RGY_ERR_NONE
        && (err = core->initTracer(loglevel.get(RGY_LOGT_AMF))) == RGY_ERR_NONE) {
#if defined(_WIN32) || defined(_WIN64)
        constexpr bool enableOpenCLForCaps = true;
#else
        // Linux capability probing is stable with a Vulkan-only AMF context.
        constexpr bool enableOpenCLForCaps = false;
#endif
#if ENABLE_D3D11
        const auto devList = core->createDeviceList(false, true, RGYParamInitVulkan::Disable, enableOpenCLForCaps, false, false, 0, deviceid);
#else
        const auto devList = core->createDeviceList(false, false, ENABLE_VULKAN ? RGYParamInitVulkan::TargetVendor : RGYParamInitVulkan::Disable, enableOpenCLForCaps, false, false, 0, deviceid);
#endif
        if (devList.size() > 0) {
            _ftprintf(stdout, _T("VCE available\n"));
            const auto codecs = std::vector<RGY_CODEC>{ RGY_CODEC_H264, RGY_CODEC_HEVC, RGY_CODEC_AV1 };
            int selectedDeviceId = deviceid;
            if (selectedDeviceId < 0) {
                for (auto& dev : devList) {
                    if (std::any_of(codecs.begin(), codecs.end(), [&dev](const RGY_CODEC codec) {
                        return dev->getEncCaps(codec) != nullptr;
                    })) {
                        selectedDeviceId = dev->id();
                        break;
                    }
                }
                if (selectedDeviceId < 0) {
                    selectedDeviceId = devList.front()->id();
                }
            }
            for (auto &dev : devList) {
                if (dev->id() == selectedDeviceId) {
                    _ftprintf(stdout, _T("device #%d: %s\n"), dev->id(), dev->name().c_str());
                    _ftprintf(stdout, _T("Supported Codecs:\n"));
                    bool codecFound = false;
                    AMF_RESULT probeErr = AMF_OK;
                    for (auto c : codecs) {
                        if (dev->getEncCaps(c) != nullptr) {
                            _ftprintf(stdout, _T("%s\n"), CodecToStr(c).c_str());
                            codecFound = true;
                        }
                    }
                    if (!codecFound) {
                        for (auto c : codecs) {
                            AMF_RESULT initRes = AMF_OK;
                            if (dev->getEncCapsWithInit(initRes, c, false) != nullptr) {
                                _ftprintf(stdout, _T("%s\n"), CodecToStr(c).c_str());
                                codecFound = true;
                            } else if (probeErr == AMF_OK && initRes != AMF_OK) {
                                probeErr = initRes;
                            }
                        }
                    }
                    if (!codecFound) {
                        _ftprintf(stdout, _T("(none)\n"));
                        if (probeErr != AMF_OK) {
                            _ftprintf(stderr, _T("AMF encoder init failed while probing this device (%s).\n"), get_err_mes(err_to_rgy(probeErr)));
                        } else {
                            _ftprintf(stderr, _T("AMF did not report any supported codecs for this device.\n"));
                        }
                    }
                }
            }
            exit(0);
        }
    }
    _ftprintf(stdout, _T("VCE unavailable.\n"));
    exit(1);
}

static VCEBackend info_backend(VCEBackend backend, int deviceid, const RGYParamLogLevel& loglevel) {
#if ENABLE_VAAPI
    if (backend == VCEBackend::Auto) {
        auto core = std::make_unique<VCEAMF>();
        if (core->initLogLevel(loglevel) != RGY_ERR_NONE || core->initAMFFactory(deviceid) != RGY_ERR_NONE) {
            _ftprintf(stderr, _T("AMF initialization failed; showing VA-API devices.\n"));
            return VCEBackend::VAAPI;
        }
        return VCEBackend::AMF;
    }
#else
    UNREFERENCED_PARAMETER(deviceid);
    UNREFERENCED_PARAMETER(loglevel);
#endif
    return backend;
}

static void show_hw(int deviceid, VCEBackend backend, const RGYParamLogLevel& loglevel) {
    show_version();
#if ENABLE_VAAPI
    if (info_backend(backend, deviceid, loglevel) == VCEBackend::VAAPI) {
        show_hw_vaapi(deviceid, loglevel);
    }
#endif
    show_hw_amf(deviceid, loglevel);
}

static void show_device(int deviceid, VCEBackend backend, const RGYParamLogLevel& loglevel) {
    show_version();
#if ENABLE_VAAPI
    if (info_backend(backend, deviceid, loglevel) == VCEBackend::VAAPI) {
        for_each_va_device(deviceid, loglevel, true, [](const VCEVADeviceInfo& info, VCEDeviceVA&, const RGY_ERR openStatus) {
            if (openStatus == RGY_ERR_NONE) {
                _ftprintf(stdout, _T("device #%d: %s (%s)\n"), info.id, info.name.c_str(), info.renderNode.c_str());
            }
        });
        exit(0);
    }
#endif
    auto core = std::make_unique<VCEAMF>();
    auto err = RGY_ERR_NONE;
    if ((err = core->initLogLevel(loglevel)) == RGY_ERR_NONE
        && (err = core->initAMFFactory(deviceid)) == RGY_ERR_NONE
        && (err = core->initTracer(loglevel.get(RGY_LOGT_AMF))) == RGY_ERR_NONE) {
#if defined(_WIN32) || defined(_WIN64)
        constexpr bool enableOpenCLForCaps = true;
#else
        constexpr bool enableOpenCLForCaps = false;
#endif
#if ENABLE_D3D11
        const auto devList = core->createDeviceList(false, true, RGYParamInitVulkan::Disable, enableOpenCLForCaps, false, false, 0, deviceid);
#else
        const auto devList = core->createDeviceList(false, false, ENABLE_VULKAN ? RGYParamInitVulkan::TargetVendor : RGYParamInitVulkan::Disable, enableOpenCLForCaps, false, false, 0, deviceid);
#endif
        if (devList.size() > 0) {
            _ftprintf(stdout, _T("VCE available\n"));
            for (auto &dev : devList) {
                if (deviceid < 0 || dev->id() == deviceid) {
                    _ftprintf(stdout, _T("device #%d: %s\n"), dev->id(), dev->name().c_str());
                }
            }
            exit(0);
        }
    }
    _ftprintf(stdout, _T("VCE unavailable.\n"));
    exit(1);
}

#if ENABLE_VAAPI
static void show_vce_features_vaapi(int deviceid, const RGYParamLogLevel& loglevel) {
    for_each_va_device(deviceid, loglevel, false, [](const VCEVADeviceInfo& info, VCEDeviceVA& dev, const RGY_ERR openStatus) {
        _ftprintf(stdout, _T("device #%d: %s (%s)\n"), info.id, info.name.c_str(), info.renderNode.c_str());
        for (const auto codec : { RGY_CODEC_H264, RGY_CODEC_HEVC, RGY_CODEC_AV1 }) {
            _ftprintf(stdout, _T("%s encode features\n"), CodecToStr(codec).c_str());
            if (openStatus == RGY_ERR_NONE) {
                _ftprintf(stdout, _T("%s\n"), dev.capsString(codec).c_str());
            } else {
                _ftprintf(stdout, _T("  available: no\n"));
            }
            _ftprintf(stdout, _T("\n"));
        }
        _ftprintf(stdout, _T("Decode features:\n"));
        for (size_t i = 0; i < _countof(HW_DECODE_LIST); i++) {
            const auto codec = HW_DECODE_LIST[i].rgy_codec;
            _ftprintf(stdout, _T("%s decode features\n"), CodecToStr(codec).c_str());
            if (openStatus == RGY_ERR_NONE) {
                _ftprintf(stdout, _T("%s\n"), dev.decCapsString(codec).c_str());
            } else {
                _ftprintf(stdout, _T("  available:     no\n  8bit depth:    no\n  10bit depth:   no\n  output format: none\n"));
            }
            _ftprintf(stdout, _T("\n"));
        }
    });
    exit(0);
}
#endif

static void show_vce_features_amf(int deviceid, const RGYParamLogLevel& loglevel) {
    const auto codecs = std::vector<RGY_CODEC>{RGY_CODEC_H264, RGY_CODEC_HEVC, RGY_CODEC_AV1 };
    _ftprintf(stdout, _T("%s\n"), check_vce_enc_features(codecs, deviceid, loglevel).c_str());
    _ftprintf(stdout, _T("\n%s\n"), check_vce_dec_features(deviceid, loglevel).c_str());
    _ftprintf(stdout, _T("\n%s\n"), check_vce_filter_features(deviceid, loglevel).c_str());
    exit(0);
}

static void show_vce_features(int deviceid, VCEBackend backend, const RGYParamLogLevel& loglevel) {
#if ENABLE_VAAPI
    if (info_backend(backend, deviceid, loglevel) == VCEBackend::VAAPI) {
        show_vce_features_vaapi(deviceid, loglevel);
    }
#endif
    show_vce_features_amf(deviceid, loglevel);
}

static void show_environment_info() {
    _ftprintf(stderr, _T("%s\n"), getEnviromentInfo().c_str());
}

static void show_option_list() {
    show_version();

    std::vector<std::string> optList;
    for (const auto &optHelp : createOptionList()) {
        optList.push_back(optHelp.first);
    }
    std::sort(optList.begin(), optList.end());

    _ftprintf(stdout, _T("Option List:\n"));
    for (const auto &optHelp : optList) {
        _ftprintf(stdout, _T("--%s\n"), char_to_tstring(optHelp).c_str());
    }
}

int parse_print_options(const TCHAR *option_name, const TCHAR *arg1, const RGYParamLogLevel& loglevel, const int deviceidFromOption, const VCEBackend backendFromOption) {

#define IS_OPTION(x) (0 == _tcscmp(option_name, _T(x)))

    if (IS_OPTION("help")) {
        show_version();
        show_help();
        return 1;
    }
    if (IS_OPTION("version")) {
        show_version();
        return 1;
    }
    if (IS_OPTION("option-list")) {
        show_option_list();
        return 1;
    }
#if 0
    if (IS_OPTION("check-device")) {
        show_device_list();
        return 1;
    }
#endif
    if (IS_OPTION("check-hw")) {
        int deviceid = deviceidFromOption;
        if (arg1 && arg1[0] != '-') {
            int value = 0;
            if (1 == _stscanf_s(arg1, _T("%d"), &value)) {
                deviceid = value;
            }
        }
        show_hw(deviceid, backendFromOption, loglevel);
        return 1;
    }
    if (IS_OPTION("check-device")) {
        int deviceid = deviceidFromOption;
        if (arg1 && arg1[0] != '-') {
            int value = 0;
            if (1 == _stscanf_s(arg1, _T("%d"), &value)) {
                deviceid = value;
            }
        }
        show_device(deviceid, backendFromOption, loglevel);
        return 1;
    }
    if (IS_OPTION("check-environment")) {
        show_environment_info();
        return 1;
    }
    if (IS_OPTION("check-csp")) {
        return csp_selftest::run(arg1[0] == _T('-') ? _T("") : arg1);
    }
    if (IS_OPTION("check-cropcsp")) {
        return rgy_cropcsp_selftest_run(arg1[0] == _T('-') ? _T("") : arg1);
    }
    if (IS_OPTION("check-cmd-parse")) {
        // コマンドラインのパーサと生成の対応関係を自己診断する
        const tstring filter = (arg1[0] != _T('-')) ? arg1 : _T("");
        if (filter == _T("help-test")) return rgy_help_selftest_cases();
        if (filter == _T("help-codegen-test")) return rgy_help_codegen_cases();
        const bool helpMode = filter == _T("help") || filter.compare(0, 5, _T("help:")) == 0;
        RGYCmdSelfTest<VCEParam> selftest(
            [](VCEParam *prm, const std::vector<tstring>& args) {
                auto argv = rgy_cmd_selftest_argv(args);
                return parse_cmd(prm, (int)argv.size() - 1, argv.data());
            },
            // help診断では無効なフィルタの保存値も比較する。
            [helpMode](const VCEParam *prm) { return gen_cmd(prm, helpMode); });
        if (helpMode) {
            return selftest.runHelpValidation(encoder_help(), filter == _T("help") ? tstring() : filter.substr(5));
        }
        if (filter == _T("metric")) {
#if ENABLE_VMAF && ENABLE_LIBVSHIP
            return selftest.runRoundTripCases({
                {
                    _T("VMAF: 無効化状態と保存パラメータ"),
                    { _T("--vmaf"), _T("enable=false,model=\"vmaf model.json\",threads=3,subsample=2,phone_model=true,enable_transform") },
                    true,
                    { _T("--vmaf"), _T("enable=false"), _T("model=\"vmaf model.json\""), _T("threads=3"), _T("subsample=2"), _T("phone_model=true"), _T("enable_transform=true") },
                    {}
                },
                {
                    _T("libvship: 有効時のパラメータ"),
                    { _T("--vship-ssimulacra2"), _T("--vship-butteraugli"), _T("Qnorm=3,intensity_multiplier=12.5"), _T("--vship-cvvdp"), _T("model=standard_4k,model_config_json=\"metric config.json\",resize=true") },
                    false,
                    { _T("--vship-ssimulacra2"), _T("--vship-butteraugli Qnorm=3"), _T("intensity_multiplier=12.5"), _T("--vship-cvvdp"), _T("model_config_json=\"metric config.json\""), _T("resize=true") },
                    {}
                },
                {
                    _T("VMAF/libvship: 既定パラメータでの有効化"),
                    { _T("--vmaf"), _T("--vship-butteraugli"), _T("--vship-cvvdp") },
                    false,
                    { _T("--vmaf"), _T("--vship-butteraugli"), _T("--vship-cvvdp") },
                    {}
                },
                {
                    _T("libvship: 全指標の無効化状態と保存パラメータ"),
                    { _T("--vship-ssimulacra2"), _T("--no-vship-ssimulacra2"), _T("--vship-butteraugli"), _T("Qnorm=3,intensity_multiplier=12.5"), _T("--no-vship-butteraugli"), _T("--vship-cvvdp"), _T("model_config_json=\"metric config.json\",resize=true"), _T("--no-vship-cvvdp") },
                    true,
                    { _T("--vship-butteraugli enable=false"), _T("Qnorm=3"), _T("intensity_multiplier=12.5"), _T("--vship-cvvdp enable=false"), _T("model_config_json=\"metric config.json\""), _T("resize=true") },
                    { _T("--vship-ssimulacra2") }
                }
            }, [](const VCEParam *prm, bool saveDisabledPrm) { return gen_cmd(prm, saveDisabledPrm); });
#else
            _ftprintf(stdout, _T("メトリクス往復テストにはVMAFとlibvshipの両方が必要です。\n"));
            return 1;
#endif
        }
        return selftest.run(filter);
    }
    if (IS_OPTION("check-features")) {
        int deviceid = deviceidFromOption;
        if (arg1 && arg1[0] != '-') {
            int value = 0;
            if (1 == _stscanf_s(arg1, _T("%d"), &value)) {
                deviceid = value;
            }
        }
        show_vce_features(deviceid, backendFromOption, loglevel);
        return 1;
    }
    if (0 == _tcscmp(option_name, _T("check-clinfo"))) {
        tstring str = getOpenCLInfo(CL_DEVICE_TYPE_GPU);
        _ftprintf(stdout, _T("%s\n"), str.c_str());
        return 1;
    }
#if ENABLE_AVSW_READER
    if (0 == _tcscmp(option_name, _T("check-avcodec-dll"))) {
        const auto ret = check_avcodec_dll();
        _ftprintf(stdout, _T("%s\n"), ret ? _T("yes") : _T("no"));
        if (!ret) {
            _ftprintf(stdout, _T("%s\n"), error_mes_avcodec_dll_not_found().c_str());
        }
        return ret ? 1 : -1;
    }
    if (0 == _tcscmp(option_name, _T("check-avversion"))) {
        _ftprintf(stdout, _T("%s\n"), getAVVersions().c_str());
        return 1;
    }
    if (0 == _tcscmp(option_name, _T("check-codecs"))) {
        _ftprintf(stdout, _T("Video\n"));
        _ftprintf(stdout, _T("%s\n"), getAVCodecs((RGYAVCodecType)(RGY_AVCODEC_DEC | RGY_AVCODEC_ENC), { AVMEDIA_TYPE_VIDEO }).c_str());
        _ftprintf(stdout, _T("\nAudio\n"));
        _ftprintf(stdout, _T("%s\n"), getAVCodecs((RGYAVCodecType)(RGY_AVCODEC_DEC | RGY_AVCODEC_ENC), { AVMEDIA_TYPE_AUDIO }).c_str());
        _ftprintf(stdout, _T("\nSbutitles\n"));
        _ftprintf(stdout, _T("%s\n"), getAVCodecs((RGYAVCodecType)(RGY_AVCODEC_DEC | RGY_AVCODEC_ENC), { AVMEDIA_TYPE_SUBTITLE }).c_str());
        _ftprintf(stdout, _T("\nData / Attachment\n"));
        _ftprintf(stdout, _T("%s\n"), getAVCodecs((RGYAVCodecType)(RGY_AVCODEC_DEC | RGY_AVCODEC_ENC), { AVMEDIA_TYPE_DATA, AVMEDIA_TYPE_ATTACHMENT }).c_str());
        return 1;
    }
    if (0 == _tcscmp(option_name, _T("check-encoders"))) {
        _ftprintf(stdout, _T("Video\n"));
        _ftprintf(stdout, _T("%s\n"), getAVCodecs((RGYAVCodecType)(RGY_AVCODEC_ENC), { AVMEDIA_TYPE_VIDEO }).c_str());
        _ftprintf(stdout, _T("Audio\n"));
        _ftprintf(stdout, _T("%s\n"), getAVCodecs((RGYAVCodecType)(RGY_AVCODEC_ENC), { AVMEDIA_TYPE_AUDIO }).c_str());
        _ftprintf(stdout, _T("\nSbutitles\n"));
        _ftprintf(stdout, _T("%s\n"), getAVCodecs((RGYAVCodecType)(RGY_AVCODEC_ENC), { AVMEDIA_TYPE_SUBTITLE }).c_str());
        _ftprintf(stdout, _T("\nData / Attachment\n"));
        _ftprintf(stdout, _T("%s\n"), getAVCodecs((RGYAVCodecType)(RGY_AVCODEC_ENC), { AVMEDIA_TYPE_DATA, AVMEDIA_TYPE_ATTACHMENT }).c_str());
        return 1;
    }
    if (0 == _tcscmp(option_name, _T("check-decoders"))) {
        _ftprintf(stdout, _T("Video\n"));
        _ftprintf(stdout, _T("%s\n"), getAVCodecs((RGYAVCodecType)(RGY_AVCODEC_DEC), { AVMEDIA_TYPE_VIDEO }).c_str());
        _ftprintf(stdout, _T("\nAudio\n"));
        _ftprintf(stdout, _T("%s\n"), getAVCodecs((RGYAVCodecType)(RGY_AVCODEC_DEC), { AVMEDIA_TYPE_AUDIO }).c_str());
        _ftprintf(stdout, _T("\nSbutitles\n"));
        _ftprintf(stdout, _T("%s\n"), getAVCodecs((RGYAVCodecType)(RGY_AVCODEC_DEC), { AVMEDIA_TYPE_SUBTITLE }).c_str());
        _ftprintf(stdout, _T("\nData / Attachment\n"));
        _ftprintf(stdout, _T("%s\n"), getAVCodecs((RGYAVCodecType)(RGY_AVCODEC_DEC), { AVMEDIA_TYPE_DATA, AVMEDIA_TYPE_ATTACHMENT }).c_str());
        return 1;
    }
    if (0 == _tcscmp(option_name, _T("check-profiles"))) {
        auto list = getAudioPofileList(arg1);
        if (list.size() == 0) {
            _ftprintf(stdout, _T("Failed to find codec name \"%s\"\n"), arg1);
        } else {
            _ftprintf(stdout, _T("profile name for \"%s\"\n"), arg1);
            for (const auto &name : list) {
                _ftprintf(stdout, _T("  %s\n"), name.c_str());
            }
        }
        return 1;
    }
    if (0 == _tcscmp(option_name, _T("check-protocols"))) {
        _ftprintf(stdout, _T("%s\n"), getAVProtocols().c_str());
        return 1;
    }
    if (0 == _tcscmp(option_name, _T("check-formats"))) {
        _ftprintf(stdout, _T("%s\n"), getAVFormats((RGYAVFormatType)(RGY_AVFORMAT_DEMUX | RGY_AVFORMAT_MUX)).c_str());
        return 1;
    }
    if (0 == _tcscmp(option_name, _T("check-avdevices"))) {
        _ftprintf(stdout, _T("%s\n"), getAVDevices().c_str());
        return 1;
    }
    if (0 == _tcscmp(option_name, _T("check-filters"))) {
        _ftprintf(stdout, _T("%s\n"), getAVFilters().c_str());
        return 1;
    }
#endif //#if ENABLE_AVSW_READER
#undef IS_OPTION
    return 0;
}

//Ctrl + C ハンドラ
static bool g_signal_abort = false;
#pragma warning(push)
#pragma warning(disable:4100)
static void sigcatch(int sig) {
    g_signal_abort = true;
}
#pragma warning(pop)
static int set_signal_handler() {
    int ret = 0;
    if (SIG_ERR == signal(SIGINT, sigcatch)) {
        _ftprintf(stderr, _T("failed to set signal handler.\n"));
    }
    return ret;
}

#if defined(_WIN32) || defined(_WIN64)
static bool check_locale_is_ja() {
    const WORD LangID_ja_JP = MAKELANGID(LANG_JAPANESE, SUBLANG_JAPANESE_JAPAN);
    return GetUserDefaultLangID() == LangID_ja_JP;
}

static tstring getErrorFmtStr(uint32_t err) {
    TCHAR errmes[4097];
    FormatMessage(FORMAT_MESSAGE_FROM_SYSTEM, NULL, err, NULL, errmes, _countof(errmes), NULL);
    return errmes;
}

static int run_on_os_codepage() {
    auto exepath = getExePath();
    auto tmpexe = std::filesystem::path(PathRemoveExtensionS(exepath));
    tmpexe += strsprintf(_T("A_%x"), GetCurrentProcessId());
    tmpexe += std::filesystem::path(exepath).extension();
    std::filesystem::copy_file(exepath, tmpexe, std::filesystem::copy_options::overwrite_existing);

    SetLastError(0);
    HANDLE handle = BeginUpdateResourceW(tmpexe.wstring().c_str(), FALSE);
    if (handle == NULL) {
        auto lasterr = GetLastError();
        _ftprintf(stderr, _T("Failed to create temporary exe file: [%d] %s.\n"), lasterr, getErrorFmtStr(lasterr).c_str());
        return 1;
    }
    void *manifest = nullptr;
    int size = getEmbeddedResource(&manifest,_T("APP_OSCODEPAGE_MANIFEST"), _T("EXE_DATA"), NULL);
    if (size == 0) {
        _ftprintf(stderr, _T("Failed to load manifest for OS codepage mode.\n"));
        return 1;
    }
    SetLastError(0);
    if (!UpdateResourceW(handle, RT_MANIFEST, CREATEPROCESS_MANIFEST_RESOURCE_ID, MAKELANGID(LANG_NEUTRAL, SUBLANG_DEFAULT), manifest, size)) {
        auto lasterr = GetLastError();
        _ftprintf(stderr, _T("Failed to update manifest for ansi mode: [%d] %s.\n"), lasterr, getErrorFmtStr(lasterr).c_str());
        return 1;
    }
    SetLastError(0);
    if (!EndUpdateResourceW(handle, FALSE)) {
        auto lasterr = GetLastError();
        _ftprintf(stderr, _T("Failed to finish update manifest for OS codepage mode: [%d] %s.\n"), lasterr, getErrorFmtStr(lasterr).c_str());
        return 1;
    }

    const auto commandline = str_replace(str_replace(GetCommandLineW(),
        std::filesystem::path(exepath).filename(), std::filesystem::path(tmpexe).filename()),
        CODEPAGE_CMDARG, CODEPAGE_CMDARG_APPLIED);

    int ret = 0;
    try {
        DWORD flags = 0; // CREATE_NO_WINDOW;

        HANDLE hStdIn, hStdOut, hStdErr;
        DuplicateHandle(GetCurrentProcess(), GetStdHandle(STD_INPUT_HANDLE),  GetCurrentProcess(), &hStdIn,  0, TRUE, DUPLICATE_SAME_ACCESS);
        DuplicateHandle(GetCurrentProcess(), GetStdHandle(STD_OUTPUT_HANDLE), GetCurrentProcess(), &hStdOut, 0, TRUE, DUPLICATE_SAME_ACCESS);
        DuplicateHandle(GetCurrentProcess(), GetStdHandle(STD_ERROR_HANDLE),  GetCurrentProcess(), &hStdErr, 0, TRUE, DUPLICATE_SAME_ACCESS);

        SECURITY_ATTRIBUTES sa;
        memset(&sa, 0, sizeof(SECURITY_ATTRIBUTES));
        sa.nLength = sizeof(sa);
        sa.lpSecurityDescriptor = NULL;
        sa.bInheritHandle = TRUE; //TRUEでハンドルを引き継ぐ

        STARTUPINFO si;
        memset(&si, 0, sizeof(STARTUPINFO));
        si.cb = sizeof(STARTUPINFO);
        //si.dwFlags |= STARTF_USESHOWWINDOW;
        si.dwFlags |= STARTF_USESTDHANDLES;
        //si.wShowWindow |= SW_SHOWMINNOACTIVE;
        si.hStdInput = hStdIn;
        si.hStdOutput = hStdOut;
        si.hStdError = hStdErr;

        PROCESS_INFORMATION pi;
        memset(&pi, 0, sizeof(PROCESS_INFORMATION));

        SetLastError(0);
        if (CreateProcess(nullptr, (LPWSTR)commandline.c_str(), &sa, nullptr, TRUE, flags, nullptr, nullptr, &si, &pi) == 0) {
            auto lasterr = GetLastError();
            _ftprintf(stderr, _T("Failed to run process in OS codepage mode: [%d] %s.\n"), lasterr, getErrorFmtStr(lasterr).c_str());
            ret = 1;
        } else {
            WaitForSingleObject(pi.hProcess, INFINITE);
            DWORD proc_ret = 0;
            if (GetExitCodeProcess(pi.hProcess, &proc_ret)) {
                ret = (int)proc_ret;
            }
            CloseHandle(pi.hProcess);
            CloseHandle(pi.hThread);
        }
    } catch (...) {
        ret = 1;
    }
    std::filesystem::remove(tmpexe);
    return ret;
}
#endif //#if defined(_WIN32) || defined(_WIN64)

static RGY_ERR run_encode_params(VCEParam *pParams, std::atomic<bool> *previewAbort = nullptr) {
    const auto clPerfDumpDir = pParams->ctrl.clPerfDumpDir;
    const auto clPerfDisasmTool = pParams->ctrl.clPerfDisasmTool;
    const auto clPerfOclocPath = pParams->ctrl.clPerfOclocPath;
    const auto clPerfRgaPath = pParams->ctrl.clPerfRgaPath;
    const auto pythonPath = pParams->ctrl.pythonPath;
    const bool clPerfGenerateReport = !pParams->ctrl.parallelEnc.isChild();
    unique_ptr<VCECore> vce(new VCECore());
    const auto initStatus = vce->init(pParams);
    if (initStatus != RGY_ERR_NONE) {
        return initStatus;
    }
    vce->PrintEncoderParam();
    if (previewAbort) {
        vce->SetPreviewAbortFlagPointer(previewAbort);
    } else {
        vce->SetAbortFlagPointer(&g_signal_abort);
        set_signal_handler();
    }

    try {
        const auto runStatus = vce->run2();
        if (runStatus != RGY_ERR_NONE) {
            vce.reset();
            if (clPerfGenerateReport) {
                cl_perf_generate_report(clPerfDumpDir, clPerfDisasmTool, clPerfOclocPath, clPerfRgaPath, pythonPath);
            }
            return runStatus;
        }
    } catch (...) {
        _ftprintf(stderr, _T("fatal error in encoding pipeline.\n"));
        vce.reset();
        if (clPerfGenerateReport) {
            cl_perf_generate_report(clPerfDumpDir, clPerfDisasmTool, clPerfOclocPath, clPerfRgaPath, pythonPath);
        }
        return RGY_ERR_UNKNOWN;
    }
    vce.reset();
    if (clPerfGenerateReport) {
        cl_perf_generate_report(clPerfDumpDir, clPerfDisasmTool, clPerfOclocPath, clPerfRgaPath, pythonPath);
    }
    return RGY_ERR_NONE;
}

int vce_run(VCEParam *pParams) {
    return run_encode_params(pParams) == RGY_ERR_NONE ? 0 : 1;
}

#include "rgy_delay_load_hook.h"

#if ENABLE_PROBE_BUILD
static int vce_cli_main(int argc, TCHAR **argv) {
#else
int _tmain(int argc, TCHAR **argv) {
#endif
#if defined(_WIN32) || defined(_WIN64)
    _tsetlocale(LC_CTYPE, _T(".UTF8"));
#else
    // MesaのOpenCL (rusticl) は、既定ではRadeon (radeonsi) が無効で、GPUのデバイスが見つからない。
    // VA-APIでOpenCLフィルタを使えるよう、利用者が指定していない場合に限り、OpenCLの初期化前に有効にしておく。
    setenv("RUSTICL_ENABLE", "radeonsi", 0);
#endif //#if defined(_WIN32) || defined(_WIN64)

    bool previewServer = false;
    for (int iarg = 1; iarg < argc; iarg++) {
        if (_tcscmp(argv[iarg], _T("--preview-server")) == 0) previewServer = true;
    }
    if (previewServer) {
        std::vector<tstring> defaults;
        for (int iarg = 1; iarg < argc; iarg++) {
            if (_tcscmp(argv[iarg], _T("--preview-server")) == 0) continue;
            if (_tcscmp(argv[iarg], _T("--log-level")) != 0 || iarg + 1 >= argc) {
                _ftprintf(stderr, _T("--preview-server: Invalid startup arguments.\n"));
                return 1;
            }
            defaults.push_back(argv[iarg]);
            defaults.push_back(argv[++iarg]);
        }
        rgy_output_set_preview_server_mode(true);
        auto callback = [defaults](const std::vector<tstring>& args, std::atomic<bool> *abort, bool windowSeek, int64_t outputStartUs) -> RGY_ERR {
            RGYPreviewInputScope windowScope(windowSeek, abort, outputStartUs);
            auto mergedArgs = defaults;
            mergedArgs.insert(mergedArgs.end(), args.begin(), args.end());
            auto previewArgv = rgy_cmd_selftest_argv(mergedArgs);
            VCEParam params;
            if (parse_cmd(&params, (int)previewArgv.size() - 1, previewArgv.data()) != 0) {
                return RGY_ERR_INVALID_PARAM;
            }
            // 出力開始時刻(outputStartUs)は入力の絶対時刻なので、出力の時刻が入力の絶対時刻になる場合だけ受け付ける。
            // 窓の読み込みと--timestamp-passthroughが必要で、--trimや割合指定の--seekとは組み合わせない。
            // --seekなし(先頭から読む)の要求は、先頭のフレームから表示に使うので、出力開始時刻を指定する対象にしない。
            if (outputStartUs != INT64_MIN && (!windowSeek || !params.common.timestampPassThrough
                || params.common.seekSec <= 0 || params.common.seekRatio > 0
                || params.common.nTrimCount > 0)) return RGY_ERR_INVALID_PARAM;
            const auto result = run_encode_params(&params, abort);
            // 入力初期化中の取消も、一般の入力エラーではなくrunの取消として返す。
            return windowSeek && abort && abort->load() && result != RGY_ERR_NONE ? RGY_ERR_ABORTED : result;
        };
        auto probe = [defaults](const std::vector<tstring>& args, bool& history) -> RGY_ERR {
            history = true;
            auto mergedArgs = defaults;
            mergedArgs.insert(mergedArgs.end(), args.begin(), args.end());
            auto previewArgv = rgy_cmd_selftest_argv(mergedArgs);
            VCEParam params;
            if (parse_cmd(&params, (int)previewArgv.size() - 1, previewArgv.data()) != 0) return RGY_ERR_INVALID_PARAM;
            if (rgy_preview_external_history(params)) return RGY_ERR_NONE;
            const auto filters = VCECore::CreateVppFilterOrder(&params, false, cropEnabled(params.input.crop), rgy_preview_resize_type(params.input, params.vpp));
            for (const auto type : filters) {
                if (rgy_preview_filter_depends_on_history(type, params.vpp)) return RGY_ERR_NONE;
            }
            history = false;
            return RGY_ERR_NONE;
        };
        return rgy_preview_server_main(callback, "VCEEnc", VER_STR_FILEVERSION, probe, true, true);
    }

    if (argc == 1) {
        show_version();
        show_help();
        return 1;
    }

#if defined(_WIN32) || defined(_WIN64)
    if (GetACP() == CODE_PAGE_UTF8) {
        bool switch_to_os_cp = false;
        for (int iarg = 1; iarg < argc; iarg++) {
            if (iarg + 1 < argc
                && _tcscmp(argv[iarg + 0], CODEPAGE_CMDARG) == 0) {
                if (_tcscmp(argv[iarg + 1], _T("os")) == 0) {
                    switch_to_os_cp = true;
                } else if (_tcscmp(argv[iarg + 1], _T("utf8")) == 0) {
                    switch_to_os_cp = false;
                } else {
                    _ftprintf(stderr, _T("Unknown option for %s.\n"), CODEPAGE_CMDARG);
                    return 1;
                }
            }
        }
        if (switch_to_os_cp) {
            return run_on_os_codepage();
        }
    }
#endif //#if defined(_WIN32) || defined(_WIN64)

    RGYParamLogLevel loglevelPrint(RGY_LOG_ERROR);
    int deviceidPrint = -1;
#if !ENABLE_VAAPI
    constexpr
#endif
    VCEBackend backendPrint = VCEBackend::Auto;

    for (int iarg = 1; iarg < argc; iarg++) {
        if (iarg + 1 < argc && tstring(argv[iarg]) == _T("--log-level")) {
            parse_log_level_param(argv[iarg], argv[iarg+1], loglevelPrint);
        } else if (iarg + 1 < argc && (tstring(argv[iarg]) == _T("-d") || tstring(argv[iarg]) == _T("--device"))) {
            int value = 0;
            if (1 == _stscanf_s(argv[iarg+1], _T("%d"), &value)) {
                deviceidPrint = value;
            }
#if ENABLE_VAAPI
        } else if (tstring(argv[iarg]) == _T("--backend")) {
            if (iarg + 1 >= argc) {
                print_cmd_error_invalid_value(_T("backend"), _T(""), list_vce_backend);
                return 1;
            }
            const int value = get_value_from_chr(list_vce_backend, argv[iarg+1]);
            if (value == PARSE_ERROR_FLAG) {
                print_cmd_error_invalid_value(_T("backend"), argv[iarg+1], list_vce_backend);
                return 1;
            }
            backendPrint = (VCEBackend)value;
#endif
        }
    }
    for (int iarg = 1; iarg < argc; iarg++) {
        const TCHAR *option_name = nullptr;
        if (argv[iarg][0] == _T('-')) {
            if (argv[iarg][1] == _T('\0')) {
                continue;
            } else if (argv[iarg][1] == _T('-')) {
                option_name = &argv[iarg][2];
            } else if (argv[iarg][2] == _T('\0')) {
                if (nullptr == (option_name = cmd_short_opt_to_long(argv[iarg][1]))) {
                    continue;
                }
            }
        }
        if (option_name != nullptr) {
            int ret = parse_print_options(option_name, (iarg+1 < argc) ? argv[iarg+1] : _T(""), loglevelPrint, deviceidPrint, backendPrint);
            if (ret != 0) {
                return ret == 1 ? 0 : 1;
            }
        }
    }

    //optionファイルの読み取り
    std::vector<tstring> argvCnfFile;
    for (int iarg = 1; iarg < argc; iarg++) {
        const TCHAR *option_name = nullptr;
        if (argv[iarg][0] == _T('-')) {
            if (argv[iarg][1] == _T('\0')) {
                continue;
            } else if (argv[iarg][1] == _T('-')) {
                option_name = &argv[iarg][2];
            }
        }
        if (option_name != nullptr
            && tstring(option_name) == _T("option-file")) {
            if (iarg + 1 >= argc) {
                _ftprintf(stderr, _T("option file name is not specified.\n"));
                return -1;
            }
            tstring cnffile = argv[iarg + 1];
            vector_cat(argvCnfFile, cmd_from_config_file(argv[iarg + 1]));
        }
    }

    VCEParam prm;
    std::vector<const TCHAR *> argvCopy(argv, argv + argc);
    //optionファイルのパラメータを追加
    for (size_t i = 0; i < argvCnfFile.size(); i++) {
        if (argvCnfFile[i].length() > 0) {
            argvCopy.push_back(argvCnfFile[i].c_str());
        }
    }
    argvCopy.push_back(_T(""));
    if (parse_cmd(&prm, (int)argvCopy.size()-1, argvCopy.data())) {
        return 1;
    }
#if ENABLE_PROBE_BUILD
    const auto backend = rgy_probe::utf8(get_chr_from_value(list_vce_backend, (int)prm.backend));
    rgy_probe::set_backends(backend.c_str(), nullptr);
    switch (prm.codec) {
    case RGY_CODEC_H264: rgy_probe::set_codec("h264"); break;
    case RGY_CODEC_HEVC: rgy_probe::set_codec("hevc"); break;
    case RGY_CODEC_AV1: rgy_probe::set_codec("av1"); break;
    default: break;
    }
#endif

    // 標準入力や Windows 名前付きパイプに rgy_path_is_same を呼ばない。
    // equivalent() が待機中のパイプへ接続し、インスタンスを消費するため。
    if (prm.common.inputFilename != _T("-")
        && prm.common.outputFilename != _T("-")
        && !rgy_path_is_windows_named_pipe(prm.common.inputFilename)
        && !rgy_path_is_windows_named_pipe(prm.common.outputFilename)
        && rgy_path_is_same(prm.common.inputFilename, prm.common.outputFilename)) {
        _ftprintf(stderr, _T("destination file is equal to source file!"));
        return 1;
    }
    if (prm.ctrl.processMonitorDevUsageReset) {
        return processMonitorRGYDeviceResetEntry();
    }
    if (prm.ctrl.processMonitorDevUsage) {
        return processMonitorRGYDeviceUsage(prm.deviceID);
    }

#if ENABLE_PROBE_BUILD
    const auto status = run_encode_params(&prm);
    rgy_probe::finish_report(status);
    if (status != RGY_ERR_NONE) {
#else
    if (vce_run(&prm)) {
#endif
        fprintf(stderr, "Finished with error in VCEEncC.\n");
        return 1;
    }
    return 0;
}

#if ENABLE_PROBE_BUILD
static void vce_probe_encode_caps(rgy_probe::Json& item, VCEDevice& device) {
    constexpr std::array codecs = { RGY_CODEC_H264, RGY_CODEC_HEVC, RGY_CODEC_AV1 };
#if ENABLE_VAAPI
    if (device.va()) {
        rgy_probe::set_encode_caps(item, device.va()->encCaps(codecs[0]).available,
            device.va()->encCaps(codecs[1]).available, device.va()->encCaps(codecs[2]).available);
        return;
    }
#endif
    // --check-hwと同じAMFのcapsを照会し、非対応と照会失敗を区別する。
    std::array<bool, codecs.size()> available{};
    for (size_t index = 0; index < codecs.size(); ++index) {
        const auto codec = codecs[index];
        available[index] = device.getEncCaps(codec) != nullptr;
        if (!available[index]) {
            auto failure = device.probeEncoderCapsFailure(codec);
            if (!failure.is_null() && failure.at("reason") == "unsupported_codec") continue;
            if (failure.is_null()) {
                failure = rgy_probe::failure("encoder_init_failed", "AMFComponent::GetCaps",
                    nullptr, "Could not query encode capabilities for this device.");
            }
            rgy_probe::set_encode_failure(item, std::move(failure));
            return;
        }
    }
    rgy_probe::set_encode_caps(item, available[0], available[1], available[2]);
}

static int vce_probe_devices(const char *backend) {
    VCECore core;
    std::vector<std::unique_ptr<VCEDevice>> devList;
    const auto status = core.probeDeviceList(std::strcmp(backend, "vaapi") == 0 ? VCEBackend::VAAPI : VCEBackend::AMF, devList);
    auto devices = rgy_probe::Json::array();
    for (auto& dev : devList) {
        auto device = dev->probeIdentity();
        device["name"] = rgy_probe::utf8(dev->name().c_str());
        vce_probe_encode_caps(device, *dev);
        devices.push_back(std::move(device));
    }
    auto failure = status == RGY_ERR_NONE ? rgy_probe::Json(nullptr) : rgy_probe::get_failure();
    if (status != RGY_ERR_NONE && failure.is_null()) {
        failure = rgy_probe::failure("device_not_visible", nullptr, static_cast<int>(status), rgy_probe::utf8(get_err_mes(status)));
    }
    rgy_probe::finish_list(std::move(devices), std::move(failure));
    return status == RGY_ERR_NONE ? 0 : 1;
}

int _tmain(int argc, TCHAR **argv) {
    return rgy_probe_main(argc, argv, "VCEEnc", VER_STR_FILEVERSION, ENCODER_REV, "amf",
#if ENABLE_VAAPI
        { "amf", "vaapi" },
#else
        { "amf" },
#endif
        nullptr, vce_probe_devices, vce_cli_main, "auto");
}
#endif
