// -----------------------------------------------------------------------------------------
// VCEEnc by rigaya
// -----------------------------------------------------------------------------------------
//
// The MIT License
//
// Copyright (c) 2014-2016 rigaya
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
// LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
// OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
// THE SOFTWARE.
//
// ------------------------------------------------------------------------------------------

#include <set>
#include <sstream>
#include <iomanip>
#include <numeric>
#include "rgy_osdep.h"
#include "rgy_version.h"
#include "rgy_perf_monitor.h"
#include "vce_param.h"
#include "core/Version.h"
#include "rgy_cmd.h"
#include "vce_cmd.h"
#include "rgy_avutil.h"
#if ENABLE_VPP_FILTER_ONNX
#include "rgy_filesystem.h"
#include "rgy_log.h"
#include "rgy_model_registry.h"
#endif

tstring GetVCEEncVersion() {
    static const TCHAR *const ENABLED_INFO[] = { _T("disabled"), _T("enabled") };
    tstring version = get_encoder_version() + tstring(_T("\n"));
    version += strsprintf(_T("AMF Version %d.%d.%d\n"), AMF_VERSION_MAJOR, AMF_VERSION_MINOR, AMF_VERSION_RELEASE);
    version += _T("reader: raw");
    if (ENABLE_AVISYNTH_READER)    version += _T(", avs");
    if (ENABLE_VAPOURSYNTH_READER) version += _T(", vpy");
#if ENABLE_AVSW_READER
    version += strsprintf(_T(", avsw, avhw"));
#endif //#if ENABLE_AVSW_READER
    return version;
}

typedef struct ListData {
    const TCHAR *name;
    const CX_DESC *list;
    int default_index;
} ListData;

static tstring PrintMultipleListOptions(const TCHAR *option_name, const TCHAR *option_desc, const vector<ListData>& listDatas) {
    tstring str;
    const TCHAR *indent_space = _T("                                ");
    const int indent_len = (int)_tcslen(indent_space);
    const int max_len = 79;
    str += strsprintf(_T("   %s "), option_name);
    while ((int)str.length() < indent_len) {
        str += _T(" ");
    }
    str += strsprintf(_T("%s\n"), option_desc);
    const auto data_name_max_len = indent_len + 4 + std::accumulate(listDatas.begin(), listDatas.end(), 0,
        [](const int max_len, const ListData data) { return (std::max)(max_len, (int)_tcslen(data.name)); });

    for (const auto& data : listDatas) {
        tstring line = strsprintf(_T("%s- %s: "), indent_space, data.name);
        while ((int)line.length() < data_name_max_len) {
            line += strsprintf(_T(" "));
        }
        for (int i = 0; data.list[i].desc; i++) {
            if (i > 0 && data.list[i].value == data.list[i - 1].value) {
                continue; //連続で同じ値を示す文字列があるときは、先頭のみ表示する
            }
            const int desc_len = (int)(_tcslen(data.list[i].desc) + _tcslen(_T(", ")) + ((i == data.default_index) ? _tcslen(_T("(default)")) : 0));
            if (line.length() + desc_len >= max_len) {
                str += line + _T("\n");
                line = indent_space;
                while ((int)line.length() < data_name_max_len) {
                    line += strsprintf(_T(" "));
                }
            } else {
                if (i) {
                    line += strsprintf(_T(", "));
                }
            }
            line += strsprintf(_T("%s%s"), data.list[i].desc, (i == data.default_index) ? _T("(default)") : _T(""));
        }
        str += line + _T("\n");
    }
    return str;
}

tstring gen_cmd_help_vppamf() {
    tstring str;
    str += strsprintf(_T("\n  [resize] Resize and geometry\n")
        _T("   --vpp-scaler-sharpness <float> AMF HQ-scaler sharpness (default: %.1f, range: 0.0..2.0)\n"),
        VCE_FILTER_HQ_SCALER_SHARPNESS_DEFAULT);
    str += strsprintf(_T("\n  [denoise] Denoise\n")
        _T("   --vpp-preprocess [<param1>=<value>][,<param2>=<value>][...]\n")
        _T("     JND-based edge-adaptive denoising.\n    params\n")
        _T("      enable=<bool> Enable preprocessing (default: true)\n")
        _T("      strength=<int> Denoising strength (default: %d, range: 0..10)\n")
        _T("      sensitivity=<int> Edge sensitivity (default: %d, range: 0..10)\n")
        _T("      adapt-filter=<bool> Adapt the filter to local detail (default: %s)\n"),
        VCE_FILTER_PP_STRENGTH_DEFAULT, VCE_FILTER_PP_SENSITIVITY_DEFAULT,
        VCE_FILTER_PP_ADAPT_FILTER_DEFAULT ? _T("true") : _T("false"));
    str += strsprintf(_T("\n  [edge] Edge enhancement\n")
        _T("   --vpp-enhance [<param1>=<value>][,<param2>=<value>][...]\n    params\n")
        _T("      enable=<bool> Enable enhancement (default: true)\n")
        _T("      attenuation=<float> False-contour reduction strength (default: %.2f, range: 0.02..0.4)\n")
        _T("      fcr-radius=<int> False-contour reduction radius (default: %d, range: 1..4)\n"),
        VE_FCR_DEFAULT_ATTENUATION, VppAMFVQEnhancer().fcrRadius);
    str += strsprintf(_T("\n  [framerate] Frame rate and interpolation\n")
        _T("   --vpp-frc [<param1>=<value>][,<param2>=<value>][...]\n    params\n")
        _T("      enable=<bool> Enable frame-rate conversion (default: true)\n")
        _T("      profile=<string> Conversion quality profile (default: %s)\n"),
        get_cx_desc(list_frc_profile, VCE_FILTER_FRC_PROFILE_DEFAULT));
    str += rgy_cmd_help_values(list_frc_profile);
    str += strsprintf(_T("      search=<string> Motion-vector search mode (default: %s)\n"),
        get_cx_desc(list_frc_mv_search, VCE_FILTER_FRC_MV_SEARCH_DEFAULT));
    str += rgy_cmd_help_values(list_frc_mv_search);
    return str;
}

tstring encoder_help() {
    tstring str;
    str += _T("Usage: VCEEncC [Options] -i <filename> -o <filename>\n");
    str += strsprintf(_T("\n")
#if ENABLE_AVSW_READER
        _T("When video codec could be decoded by VCE, any format or protocol supported\n")
        _T("by ffmpeg library could be used as a input.\n")
#endif
        _T("%s input can be %s%s%sraw YUV or YUV4MPEG2(y4m) format.\n")
        _T("when raw, fps, input-res are also necessary.\n")
        _T("\n")
        _T("output format will be automatically set by the output extension.\n")
        _T("when output filename is set to \"-\", ES output is thrown to stdout.\n")
        _T("\n")
        _T("Example:\n")
        _T("  VCEEncC -i \"<infilename>\" -o \"<outfilename>\"\n")
        _T("  avs2pipemod -y4mp \"<avsfile>\" | VCEEncC --y4m -i - -o \"<outfilename>\"\n")
        ,
        (ENABLE_AVSW_READER) ? _T("Also, ") : _T(""),
        (ENABLE_AVI_READER)         ? _T("avi, ") : _T(""),
        (ENABLE_AVISYNTH_READER)    ? _T("avs, ") : _T(""),
        (ENABLE_VAPOURSYNTH_READER) ? _T("vpy, ") : _T(""));
    str += strsprintf(_T("\n")
        _T("Information Options: \n")
        _T("-h,-? --help                    show help\n")
        _T("-v,--version                    show version info\n")
        _T("\n")
        _T("   --check-hw [<int>]           check for vce support for default device.\n")
        _T("                                 as an option, you can specify device id to check.\n")
        _T("   --check-device [<int>]       show list of devices which will support vce.\n")
        _T("   --check-features [<int>]     check features of vce support for default device.\n")
        _T("                                 as an option, you can specify device id to check.\n")
        _T("   --check-clinfo               check OpenCL info\n")
#if ENABLE_AVSW_READER
        _T("   --check-avversion            show dll version\n")
        _T("   --check-codecs               show codecs available\n")
        _T("   --check-encoders             show audio encoders available\n")
        _T("   --check-decoders             show audio decoders available\n")
        _T("   --check-profiles <string>    show profile names available for specified codec\n")
        _T("   --check-formats              show in/out formats available\n")
        _T("   --check-protocols            show in/out protocols available\n")
        _T("   --check-avdevices            show in/out avdvices available\n")
        _T("   --check-filters              show filters available\n")
        _T("   --option-list                show option list\n")
#endif
        _T("\n"));
    str += strsprintf(_T("\n")
        _T("Basic Encoding Options: \n")
        _T("-d,--device <int>               set device id to use, default = 0\n"));
#if ENABLE_VAAPI
    str += _T("   --backend <auto|amf|vaapi>   select encoding backend (default: auto) [Linux]\n");
#endif
    str += gen_cmd_help_input();
    str += strsprintf(_T("\n")
        _T("-c,--codec <string>             set encode codec\n")
        _T("                                 - h264(default), hevc, av1\n")
        _T("                                 - av_xxx to use avcodec encoder\n")
        _T("-u,--preset <string>            set quality preset\n")
        _T("                                 balanced(default), fast, slow, slower\n")
        _T("   --cqp <int> or               encode in Constant QP, default %d:%d:%d\n")
        _T("         <int>:<int>:<int>      set qp value for i:p:b frame\n")
        _T("   --cbr <int>                  set bitrate in CBR mode (kbps)\n")
        _T("   --vbr <int>                  set bitrate in VBR mode (kbps)\n")
        _T("   --cbrhq <int>                set bitrate in High Quality CBR mode (kbps)\n")
        _T("   --vbrhq <int>                set bitrate in High Quality VBR mode (kbps)\n")
        _T("   --qvbr <int>                 encode in QVBR mode, set QVBR level (0 - 51)\n")
        _T("   --output-depth <int>         set output bit depth\n")
        _T("   --qp-max <int>               set max qp\n")
        _T("   --qp-min <int>               set min qp\n")
        _T("   --qvbr-quality <int>         set QVBR level (0 - 51)\n")
        _T("   --dynamic-rc <range>,<param>=<value>[,...]\n")
        _T("                                change rate control in an input frame or timestamp range\n")
        _T("      start=<int>,end=<int>      inclusive input frame range\n")
        _T("      start-time=<float>,end-time=<float>\n")
        _T("                                half-open timestamp range in seconds\n")
        _T("      cqp=<int>[:<int>[:<int>]]  set QP (i[:p[:b]]) in CQP mode\n")
        _T("      cbr=,vbr=,vbr-lat=,vbrhq=,cbrhq=<int>\n")
        _T("                                set bitrate (kbps) in each mode\n")
        _T("      qvbr=<int>                set QVBR level (0 - 51)\n")
        _T("      qvbr-quality=<int>        set QVBR level (0 - 51)\n")
        _T("      max-bitrate=<int>         set max bitrate (kbps)\n")
        _T("-b,--bframes <int>              set consecutive b frames (default: %d)\n")
        _T("   --(no-)b-pyramid             enable b-pyramid feature (default: auto)\n")
        _T("   --b-deltaqp <int>            set qp offset for non-ref b frames (default: auto)\n")
        _T("   --bref-deltaqp <int>         set qp offset for ref b frames (default: auto)\n")
        _T("   --adapt-minigop              enable adaptive mini-gop [H.264/AV1]\n")
        _T("   --ref <int>                  set num of reference frames (default: auto)\n")
        _T("   --ltr <int>                  set num of long term reference frames (default: auto)\n")
        _T("   --max-bitrate <int>          set max bitrate (kbps) (default: %d)\n")
        _T("   --vbv-bufsize <int>          set vbv buffer size (kbps) (default: auto)\n")
        _T("   --gop-len <int>              set length of gop (default: auto)\n")
        _T("   --(no-)skip-frame            [H.264/HEVC] enable skip frame feature\n")
        _T("   --slices <int>               [H.264/HEVC] num of slices per frame (default: %d)\n")
        _T("   --no-deblock <int>           [H.264/HEVC] disable deblock filter\n")
        _T("   --motion-est                 [H.264/HEVC] motion estimation precision\n")
        _T("                                 - full-pel (fast)\n")
        _T("                                 - half-pel\n")
        _T("                                 - q-pel (best) = default\n")
        _T("   --vbaq                       [H.264/HEVC] enable VBAQ (default: auto)\n")
        _T("   --tiles <int>                [AV1] set num of tiles per frame\n")
        _T("   --temporal-layers <int>      [HEVC/AV1] set num of temporal layers\n")
        _T("   --aq-mode <string>           [AV1] set AQ mode\n")
        _T("                                 - none\n")
        _T("                                 - caq\n")
        _T("   --cdef-mode <string>         [AV1] set CDEF mode (default: auto)\n")
        _T("                                 - off\n")
        _T("                                 - on\n")
        _T("   --screen-content-tools  [<param1>=<value>][,<param2>=<value>][...] [AV1]\n")
        _T("     set screen content tools. (default: auto)\n")
        _T("    params\n")
        _T("      palette-mode=<bool>       enable palette mode\n")
        _T("      force-integer-mv=<bool>   enable force integer MV\n")
        _T("   --cdf-update                 [AV1] enable CDF update (default: auto)\n")
        _T("   --cdf-frame-end-update       [AV1] enable CDF frame end update (default: auto)\n")
        _T("   --pe                         enable Pre Encode\n")
        _T("   --pa [<param1>=<value>][,<param2>=<value>][...]\n")
        _T("     enable Pre Analysis\n")
        _T("    params\n")
        _T("      sc=<string>               sensitivity of scenechange detection\n")
        _T("                                 - none, low, medium(default), high\n")
        _T("      ss=<string>               sensitivity of static scene detection\n")
        _T("                                 - none, low, medium(default), high\n")
        _T("      activity-type=<string>    block activity calcualtion mode\n")
        _T("                                 - y (default), yuv\n")
        _T("      caq-strength=<string>     Content Adaptive Quantization (CAQ) strength\n")
        _T("                                 - low, medium(default), high\n")
        _T("      initqpsc=<int>            initial qp after scene change\n")
        _T("      fskip-maxqp=<int>         threshold to insert skip frame on static scene\n")
        _T("      lookahead=<int>           lookahead buffer size\n")
        _T("      ltr=<bool>                enable automatic LTR frame management\n")
        _T("      paq=<string>              perceptual AQ mode\n")
        _T("                                 - none, caq\n")
        _T("      taq=<string>              temporal AQ mode\n")
        _T("                                 - 0, 1, 2\n")
        _T("      motion-quality=<string>   high motion quality boost mode\n")
        _T("                                 - none, auto\n"),
        VCE_DEFAULT_QPI, VCE_DEFAULT_QPP, VCE_DEFAULT_QPB, VCE_DEFAULT_BFRAMES,
        VCE_DEFAULT_MAX_BITRATE, VCE_DEFAULT_SLICES
    );

    str += PrintMultipleListOptions(_T("--level <string>"), _T("set codec level"),
        { { _T("H.264"), list_avc_level,   0 },
          { _T("HEVC"),  list_hevc_level,  0 },
          { _T("AV1"),   list_av1_level,  0 },
        });
    str += PrintMultipleListOptions(_T("--profile <string>"), _T("set codec profile"),
        { { _T("H.264"), list_avc_profile,   0 },
          { _T("HEVC"),  list_hevc_profile,  0 },
          { _T("AV1"),   list_av1_profile,   0 },
        });
    str += PrintMultipleListOptions(_T("--tier <string>"), _T("set codec tier"),
        { { _T("HEVC"),  list_hevc_tier, 0 },
        });

    str += strsprintf(_T("\n")
        _T("   --sar <int>:<int>            set Sample Aspect Ratio\n")
        _T("   --dar <int>:<int>            set Display Aspect Ratio\n")
        _T("\n")
        _T("   --crop <int>,<int>,<int>,<int>\n")
        _T("                                set crop pixels of left, up, right, bottom.\n")
        _T("\n")
        _T("   --enforce-hrd                enforce hrd compatibility of bitstream\n")
        _T("   --filler                     use filler data\n")
        _T("\n")
        _T("   --smart-access-video         enables smart access video feature.\n")
        _T("   --multi-instance             [HEVC/AV1] enables multi instance encode.\n")
    );
    str += _T("\n");
    str += gen_cmd_help_common();
    str += _T("\n");
    str += _T("\nVPP Options:\n");
    str += rgy_cmd_help_vpp_sections(gen_cmd_help_vpp() + gen_cmd_help_vppamf());
    str += _T("\n");
    str += gen_cmd_help_ctrl();
    return str;
}

const TCHAR *cmd_short_opt_to_long(TCHAR short_opt) {
    const TCHAR *option_name = nullptr;
    switch (short_opt) {
    case _T('b'):
        option_name = _T("bframes");
        break;
    case _T('c'):
        option_name = _T("codec");
        break;
    case _T('d'):
        option_name = _T("device");
        break;
    case _T('f'):
        option_name = _T("format");
        break;
    case _T('u'):
        option_name = _T("preset");
        break;
    case _T('i'):
        option_name = _T("input");
        break;
    case _T('o'):
        option_name = _T("output");
        break;
    case _T('m'):
        option_name = _T("mux-option");
        break;
    case _T('v'):
        option_name = _T("version");
        break;
    case _T('h'):
    case _T('?'):
        option_name = _T("help");
        break;
    default:
        break;
    }
    return option_name;
}

#if 0
struct sArgsData {
    tstring cachedlevel, cachedprofile, cachedtier;
    uint32_t nParsedAudioFile = 0;
    uint32_t nParsedAudioEncode = 0;
    uint32_t nParsedAudioCopy = 0;
    uint32_t nParsedAudioBitrate = 0;
    uint32_t nParsedAudioSamplerate = 0;
    uint32_t nParsedAudioSplit = 0;
    uint32_t nParsedAudioFilter = 0;
    uint32_t nTmpInputBuf = 0;
    int nBframes = -1;
};
#endif

int parse_one_vppamf_option(const TCHAR *option_name, const TCHAR *strInput[], int &i, int nArgNum, VCEFilterParam *vpp, [[maybe_unused]] sArgsData *argData) {
    if (IS_OPTION("vpp-scaler-sharpness")) {
        i++;
        try {
            vpp->scaler.sharpness = std::stof(strInput[i]);
        } catch (...) {
            print_cmd_error_invalid_value(option_name, strInput[i]);
            return 1;
        }
        return 0;
    }
    if (IS_OPTION("vpp-preprocess")) {
        vpp->pp.enable = true;
        if (i + 1 >= nArgNum || strInput[i + 1][0] == _T('-')) {
            return 0;
        }
        i++;

        const auto paramList = std::vector<std::string>{
            "strength", "sensitivity", "adapt-filter" };

        for (const auto& param : split(strInput[i], _T(","))) {
            auto pos = param.find_first_of(_T("="));
            if (pos != std::string::npos) {
                auto param_arg = param.substr(0, pos);
                auto param_val = param.substr(pos + 1);
                param_arg = tolowercase(param_arg);
                if (param_arg == _T("enable")) {
                    bool b = false;
                    if (!cmd_string_to_bool(&b, param_val)) {
                        vpp->pp.enable = b;
                    } else {
                        print_cmd_error_invalid_value(tstring(option_name) + _T(" ") + param_arg + _T("="), param_val);
                        return 1;
                    }
                    continue;
                }
                if (param_arg == _T("strength")) {
                    try {
                        vpp->pp.strength = std::stoi(param_val);
                    } catch (...) {
                        print_cmd_error_invalid_value(tstring(option_name) + _T(" ") + param_arg + _T("="), param_val);
                        return 1;
                    }
                    continue;
                }
                if (param_arg == _T("sensitivity")) {
                    try {
                        vpp->pp.sensitivity = std::stoi(param_val);
                    } catch (...) {
                        print_cmd_error_invalid_value(tstring(option_name) + _T(" ") + param_arg + _T("="), param_val);
                        return 1;
                    }
                    continue;
                }
                if (param_arg == _T("adapt-filter")) {
                    bool b = false;
                    if (!cmd_string_to_bool(&b, param_val)) {
                        vpp->pp.adaptiveFilter = b;
                    } else {
                        print_cmd_error_invalid_value(tstring(option_name) + _T(" ") + param_arg + _T("="), param_val);
                        return 1;
                    }
                    continue;
                }
                print_cmd_error_unknown_opt_param(option_name, param_arg, paramList);
                return 1;
            } else {
                print_cmd_error_unknown_opt_param(option_name, param, paramList);
                return 1;
            }
        }
        return 0;
    }
    if (IS_OPTION("vpp-enhance")) {
        vpp->enhancer.enable = true;
        if (i + 1 >= nArgNum || strInput[i + 1][0] == _T('-')) {
            return 0;
        }
        i++;

        const auto paramList = std::vector<std::string>{
            "attenuation", "fcr-radius" };

        for (const auto& param : split(strInput[i], _T(","))) {
            auto pos = param.find_first_of(_T("="));
            if (pos != std::string::npos) {
                auto param_arg = param.substr(0, pos);
                auto param_val = param.substr(pos + 1);
                param_arg = tolowercase(param_arg);
                if (param_arg == _T("enable")) {
                    bool b = false;
                    if (!cmd_string_to_bool(&b, param_val)) {
                        vpp->enhancer.enable = b;
                    } else {
                        print_cmd_error_invalid_value(tstring(option_name) + _T(" ") + param_arg + _T("="), param_val);
                        return 1;
                    }
                    continue;
                }
                if (param_arg == _T("attenuation")) {
                    try {
                        vpp->enhancer.attenuation = std::stof(param_val);
                    } catch (...) {
                        print_cmd_error_invalid_value(tstring(option_name) + _T(" ") + param_arg + _T("="), param_val);
                        return 1;
                    }
                    continue;
                }
                if (param_arg == _T("fcr-radius")) {
                    try {
                        vpp->enhancer.fcrRadius = std::stoi(param_val);
                    } catch (...) {
                        print_cmd_error_invalid_value(tstring(option_name) + _T(" ") + param_arg + _T("="), param_val);
                        return 1;
                    }
                    continue;
                }
                print_cmd_error_unknown_opt_param(option_name, param_arg, paramList);
                return 1;
            } else {
                print_cmd_error_unknown_opt_param(option_name, param, paramList);
                return 1;
            }
        }
        return 0;
    }

    if (IS_OPTION("vpp-frc")) {
        vpp->frc.enable = true;
        if (i + 1 >= nArgNum || strInput[i + 1][0] == _T('-')) {
            return 0;
        }
        i++;

        const auto paramList = std::vector<std::string>{
            "profile", "search" /*, "blend"*/};

        for (const auto& param : split(strInput[i], _T(","))) {
            auto pos = param.find_first_of(_T("="));
            if (pos != std::string::npos) {
                auto param_arg = param.substr(0, pos);
                auto param_val = param.substr(pos + 1);
                param_arg = tolowercase(param_arg);
                if (param_arg == _T("enable")) {
                    bool b = false;
                    if (!cmd_string_to_bool(&b, param_val)) {
                        vpp->frc.enable = b;
                    } else {
                        print_cmd_error_invalid_value(tstring(option_name) + _T(" ") + param_arg + _T("="), param_val);
                        return 1;
                    }
                    continue;
                }
                if (param_arg == _T("profile")) {
                    int value = 0;
                    if (get_list_value(list_frc_profile, param_val.c_str(), &value)) {
                    vpp->frc.profile = (AMF_FRC_PROFILE_TYPE)value;
                    } else {
                        print_cmd_error_invalid_value(tstring(option_name) + _T(" ") + param_arg + _T("="), param_val, list_frc_profile);
                        return 1;
                    }
                    continue;
                }
                if (param_arg == _T("search")) {
                    int value = 0;
                    if (get_list_value(list_frc_mv_search, param_val.c_str(), &value)) {
                        vpp->frc.mvSearchMode = (AMF_FRC_MV_SEARCH_MODE_TYPE)value;
                    } else {
                        print_cmd_error_invalid_value(tstring(option_name) + _T(" ") + param_arg + _T("="), param_val, list_frc_mv_search);
                        return 1;
                    }
                    continue;
                }
                if (param_arg == _T("blend")) {
                    bool b = false;
                    if (!cmd_string_to_bool(&b, param_val)) {
                        vpp->frc.enableBlend = b;
                    } else {
                        print_cmd_error_invalid_value(tstring(option_name) + _T(" ") + param_arg + _T("="), param_val);
                        return 1;
                    }
                    continue;
                }
                print_cmd_error_unknown_opt_param(option_name, param_arg, paramList);
                return 1;
            } else {
                print_cmd_error_unknown_opt_param(option_name, param, paramList);
                return 1;
            }
        }
        return 0;
    }

    return -1;
}

int parse_one_option(const TCHAR *option_name, const TCHAR* strInput[], int& i, int nArgNum, VCEParam *pParams, sArgsData *argData) {

    if (IS_OPTION("device")) {
        i++;
        int value = 0;
        if (1 != _stscanf_s(strInput[i], _T("%d"), &value)) {
            print_cmd_error_invalid_value(option_name, strInput[i]);
            return 1;
        }
        pParams->deviceID = value;
        return 0;
    }
    if (IS_OPTION("backend")) {
        i++;
        const int value = get_value_from_chr(list_vce_backend, strInput[i]);
        if (PARSE_ERROR_FLAG == value) {
            print_cmd_error_invalid_value(option_name, strInput[i], list_vce_backend);
            return 1;
        }
        pParams->backend = (VCEBackend)value;
        return 0;
    }
    if (IS_OPTION("interop-d3d9")) {
        pParams->interopD3d9 = true;
        return 0;
    }
    if (IS_OPTION("no-interop-d3d9")) {
        pParams->interopD3d9 = false;
        return 0;
    }
    if (IS_OPTION("interop-d3d11")) {
        pParams->interopD3d11 = true;
        return 0;
    }
    if (IS_OPTION("no-interop-d3d11")) {
        pParams->interopD3d11 = false;
        return 0;
    }
    if (IS_OPTION("preset") || IS_OPTION("quality")) {
        i++;
        int value = AMF_VIDEO_ENCODER_QUALITY_PRESET_BALANCED;
        if (PARSE_ERROR_FLAG == (value = get_value_from_chr(list_vce_quality_preset_h264, strInput[i]))) {
            print_cmd_error_invalid_value(option_name, strInput[i], list_vce_quality_preset_h264);
            return 1;
        }
        pParams->qualityPreset = value;
        return 0;
    }
    if (IS_OPTION("codec")) {
        i++;
        int value = 0;
        if (PARSE_ERROR_FLAG != (value = get_value_from_chr(list_codec_all, strInput[i]))) {
            pParams->codec = (RGY_CODEC)value;
        } else {
            if (0 == _tcsncmp(strInput[i], _T("av_"), _tcslen(_T("av_")))) {
                pParams->common.avVideoCodec = tchar_to_string(strInput[i] + _tcslen(_T("av_")));
                pParams->codec = RGY_CODEC_AVCODEC;
            } else {
                print_cmd_error_invalid_value(option_name, strInput[i], list_codec_all);
                return 1;
            }
        }
        return 0;
    }
    if (IS_OPTION("output-depth")) {
        i++;
        int value = 0;
        if (1 != _stscanf_s(strInput[i], _T("%d"), &value)) {
            print_cmd_error_invalid_value(option_name, strInput[i]);
            return 1;
        } else if (value < 0) {
            print_cmd_error_invalid_value(option_name, strInput[i], _T("output-depth should be positive value."));
            return 1;
        }
        pParams->outputDepth = value;
        return 0;
    }
    if (IS_OPTION("level")) {
        if (i+1 < nArgNum) {
            i++;
            argData->cachedlevel = strInput[i];
        } else {
            print_cmd_error_invalid_value(option_name, strInput[i]);
            return 1;
        }
        return 0;
    }
    if (IS_OPTION("profile")) {
        if (i+1 < nArgNum) {
            i++;
            argData->cachedprofile = strInput[i];
        } else {
            print_cmd_error_invalid_value(option_name, strInput[i]);
            return 1;
        }
        return 0;
    }
    if (IS_OPTION("tier")) {
        if (i+1 < nArgNum) {
            i++;
            argData->cachedtier = strInput[i];
        } else {
            print_cmd_error_invalid_value(option_name, strInput[i]);
            return 1;
        }
        return 0;
    }
    if (IS_OPTION("sar") || IS_OPTION("dar")) {
        i++;
        int value[2] = { 0 };
        if (   2 != _stscanf_s(strInput[i], _T("%dx%d"), &value[0], &value[1])
            && 2 != _stscanf_s(strInput[i], _T("%d,%d"), &value[0], &value[1])
            && 2 != _stscanf_s(strInput[i], _T("%d/%d"), &value[0], &value[1])
            && 2 != _stscanf_s(strInput[i], _T("%d:%d"), &value[0], &value[1])) {
            pParams->par[0] = 0;
            pParams->par[1] = 0;
            print_cmd_error_invalid_value(option_name, strInput[i]);
            return 1;
        }
        if (IS_OPTION("dar")) {
            value[0] = -value[0];
            value[1] = -value[1];
        }
        pParams->par[0] = value[0];
        pParams->par[1] = value[1];
        return 0;
    }
    if (IS_OPTION("cqp")) {
        i++;
        int ret = pParams->qp.parse(strInput[i]);
        if (ret != 0) {
            print_cmd_error_invalid_value(option_name, strInput[i]);
            return 1;
        }
        pParams->rateControl = AMF_VIDEO_ENCODER_RATE_CONTROL_METHOD_CONSTANT_QP;
        return 0;
    }
    if (IS_OPTION("vbr")) {
        i++;
        int value = 0;
        if (1 != _stscanf_s(strInput[i], _T("%d"), &value)) {
            print_cmd_error_invalid_value(option_name, strInput[i]);
            return 1;
        } else if (value < 0) {
            print_cmd_error_invalid_value(option_name, strInput[i], _T("bitrate should be positive value."));
            return 1;
        }
        pParams->rateControl = AMF_VIDEO_ENCODER_RATE_CONTROL_METHOD_PEAK_CONSTRAINED_VBR;
        pParams->nBitrate = value;
        return 0;
    }
    if (IS_OPTION("cbr")) {
        i++;
        int value = 0;
        if (1 != _stscanf_s(strInput[i], _T("%d"), &value)) {
            print_cmd_error_invalid_value(option_name, strInput[i]);
            return 1;
        } else if (value < 0) {
            print_cmd_error_invalid_value(option_name, strInput[i], _T("bitrate should be positive value."));
            return 1;
        }
        pParams->rateControl = AMF_VIDEO_ENCODER_RATE_CONTROL_METHOD_CBR;
        pParams->nBitrate = value;
        return 0;
    }
    if (IS_OPTION("vbrhq")) {
        i++;
        int value = 0;
        if (1 != _stscanf_s(strInput[i], _T("%d"), &value)) {
            print_cmd_error_invalid_value(option_name, strInput[i]);
            return 1;
        } else if (value < 0) {
            print_cmd_error_invalid_value(option_name, strInput[i], _T("bitrate should be positive value."));
            return 1;
        }
        pParams->rateControl = AMF_VIDEO_ENCODER_RATE_CONTROL_METHOD_HIGH_QUALITY_VBR;
        pParams->nBitrate = value;
        return 0;
    }
    if (IS_OPTION("cbrhq")) {
        i++;
        int value = 0;
        if (1 != _stscanf_s(strInput[i], _T("%d"), &value)) {
            print_cmd_error_invalid_value(option_name, strInput[i]);
            return 1;
        } else if (value < 0) {
            print_cmd_error_invalid_value(option_name, strInput[i], _T("bitrate should be positive value."));
            return 1;
        }
        pParams->rateControl = AMF_VIDEO_ENCODER_RATE_CONTROL_METHOD_HIGH_QUALITY_CBR;
        pParams->nBitrate = value;
        return 0;
    }
    if (IS_OPTION("qvbr")) {
        i++;
        int value = 0;
        if (1 != _stscanf_s(strInput[i], _T("%d"), &value)) {
            print_cmd_error_invalid_value(option_name, strInput[i]);
            return 1;
        } else if (value < 0) {
            print_cmd_error_invalid_value(option_name, strInput[i], _T("qvbr should be positive value."));
            return 1;
        }
        pParams->rateControl = AMF_VIDEO_ENCODER_RATE_CONTROL_METHOD_QUALITY_VBR;
        pParams->nBitrate = 0;
        pParams->qvbrLevel = value;
        return 0;
    }
    if (IS_OPTION("qvbr-quality")) {
        i++;
        int value = 0;
        if (1 != _stscanf_s(strInput[i], _T("%d"), &value)) {
            print_cmd_error_invalid_value(option_name, strInput[i]);
            return 1;
        } else if (value < 0) {
            print_cmd_error_invalid_value(option_name, strInput[i], _T("qvbr-quality should be positive value."));
            return 1;
        }
        pParams->rateControl = AMF_VIDEO_ENCODER_RATE_CONTROL_METHOD_QUALITY_VBR;
        pParams->qvbrLevel = value;
        return 0;
    }
    if (IS_OPTION("dynamic-rc")) {
        // 値がない(または値が '-' 始まりの)場合は静かに無視して続行する
        // (QSVEnc/NVEncと同じ挙動。selftestのフラグ形式探索もこれに依存する)
        if (i + 1 >= nArgNum || strInput[i + 1][0] == _T('-')) {
            return 0;
        }
        i++;
        bool rc_mode_defined = false;
        bool frame_range_defined = false;
        bool time_range_defined = false;
        // サブパラメータ名はCLIオプション名と揃える (vbrhq/cbrhq等)。
        // vbr-latはCLIオプションはないがRCリストに存在するモード。
        // RCモード値はH264ベースで受け取り、parse_cmdの後処理でコーデック固有値へ変換する。
        auto paramList = std::vector<std::string>{ "start", "end", "start-time", "end-time", "cqp", "qvbr-quality", "max-bitrate" };
        for (int j = 0; list_vce_dynamic_rc_mode_names[j].name; j++) {
            paramList.push_back(tchar_to_string(list_vce_dynamic_rc_mode_names[j].name));
        }
        VCERCParam rcPrm;
        for (const auto& param : split(strInput[i], _T(","))) {
            auto pos = param.find_first_of(_T("="));
            if (pos != std::string::npos) {
                auto param_arg = param.substr(0, pos);
                auto param_val = param.substr(pos + 1);
                param_arg = tolowercase(param_arg);
                if (param_arg == _T("start")) {
                    try {
                        rcPrm.start = std::stoi(param_val);
                        frame_range_defined = true;
                    } catch (...) {
                        print_cmd_error_invalid_value(tstring(option_name) + _T(" ") + param_arg + _T("="), param_val);
                        return 1;
                    }
                    continue;
                }
                if (param_arg == _T("end")) {
                    try {
                        rcPrm.end = std::stoi(param_val);
                        frame_range_defined = true;
                    } catch (...) {
                        print_cmd_error_invalid_value(tstring(option_name) + _T(" ") + param_arg + _T("="), param_val);
                        return 1;
                    }
                    continue;
                }
                if (param_arg == _T("start-time") || param_arg == _T("end-time")) {
                    try {
                        const auto value = std::stod(param_val);
                        if (!std::isfinite(value) || value < 0.0) {
                            throw std::invalid_argument("time");
                        }
                        ((param_arg == _T("start-time")) ? rcPrm.startTime : rcPrm.endTime) = value;
                        time_range_defined = true;
                    } catch (...) {
                        print_cmd_error_invalid_value(tstring(option_name) + _T(" ") + param_arg + _T("="), param_val);
                        return 1;
                    }
                    continue;
                }
                if (param_arg == _T("cqp")) {
                    int ret = rcPrm.qp.parse(param_val.c_str());
                    if (ret != 0) {
                        print_cmd_error_invalid_value(tstring(option_name) + _T(" ") + param_arg + _T("="), param_val);
                        return 1;
                    }
                    rcPrm.rateControl = AMF_VIDEO_ENCODER_RATE_CONTROL_METHOD_CONSTANT_QP;
                    rc_mode_defined = true;
                    continue;
                }
                if (param_arg == _T("qvbr-quality")) {
                    int value = 0;
                    try {
                        value = std::stoi(param_val);
                    } catch (...) {
                        print_cmd_error_invalid_value(tstring(option_name) + _T(" ") + param_arg + _T("="), param_val);
                        return 1;
                    }
                    if (value < 0) {
                        print_cmd_error_invalid_value(tstring(option_name) + _T(" ") + param_arg + _T("="), param_val, _T("qvbr-quality should be positive value."));
                        return 1;
                    }
                    // --qvbr-qualityと同じ挙動: モードをQVBRにして品質レベルを設定 (ビットレートは変更しない)
                    rcPrm.rateControl = AMF_VIDEO_ENCODER_RATE_CONTROL_METHOD_QUALITY_VBR;
                    rcPrm.qvbrLevel = value;
                    rc_mode_defined = true;
                    continue;
                }
                if (param_arg == _T("qvbr")) {
                    int value = 0;
                    try {
                        value = std::stoi(param_val);
                    } catch (...) {
                        print_cmd_error_invalid_value(tstring(option_name) + _T(" ") + param_arg + _T("="), param_val);
                        return 1;
                    }
                    if (value < 0) {
                        print_cmd_error_invalid_value(tstring(option_name) + _T(" ") + param_arg + _T("="), param_val, _T("qvbr should be positive value."));
                        return 1;
                    }
                    // --qvbrと同じ挙動: 値は品質レベルで、ビットレート指定を無効化する
                    rcPrm.rateControl = AMF_VIDEO_ENCODER_RATE_CONTROL_METHOD_QUALITY_VBR;
                    rcPrm.nBitrate = 0;
                    rcPrm.qvbrLevel = value;
                    rc_mode_defined = true;
                    continue;
                }
                if (param_arg == _T("max-bitrate")) {
                    int value = 0;
                    try {
                        value = std::stoi(param_val);
                    } catch (...) {
                        print_cmd_error_invalid_value(tstring(option_name) + _T(" ") + param_arg + _T("="), param_val);
                        return 1;
                    }
                    if (value < 0) {
                        print_cmd_error_invalid_value(tstring(option_name) + _T(" ") + param_arg + _T("="), param_val, _T("max-bitrate should be positive value."));
                        return 1;
                    }
                    rcPrm.nMaxBitrate = value;
                    continue;
                }
                // その他のRCモード (cbr/vbr/vbr-lat/vbrhq/cbrhq): 値はビットレート(kbps)
                {
                    int h264RateControl = -1;
                    for (int j = 0; list_vce_dynamic_rc_mode_names[j].name; j++) {
                        // パース時はコーデック未確定でも名前で照合できるためH264ベースの値を使う
                        // (tstringとconst TCHAR*の比較に揃える。UNICODEビルドでも安全)
                        if (param_arg == list_vce_dynamic_rc_mode_names[j].name) {
                            h264RateControl = list_vce_dynamic_rc_mode_names[j].h264RateControl;
                            break;
                        }
                    }
                    if (h264RateControl >= 0) {
                        int value = 0;
                        try {
                            value = std::stoi(param_val);
                        } catch (...) {
                            print_cmd_error_invalid_value(tstring(option_name) + _T(" ") + param_arg + _T("="), param_val);
                            return 1;
                        }
                        if (value < 0) {
                            print_cmd_error_invalid_value(tstring(option_name) + _T(" ") + param_arg + _T("="), param_val, _T("bitrate should be positive value."));
                            return 1;
                        }
                        rcPrm.rateControl = h264RateControl;
                        rcPrm.nBitrate = value;
                        rc_mode_defined = true;
                        continue;
                    }
                }
                print_cmd_error_unknown_opt_param(option_name, param_arg, paramList);
                return 1;
            } else {
                // 位置指定形: <start>:<end> (フレーム範囲)
                pos = param.find_first_of(_T(":"));
                if (pos != std::string::npos) {
                    auto param_val0 = param.substr(0, pos);
                    auto param_val1 = param.substr(pos + 1);
                    try {
                        rcPrm.start = std::stoi(param_val0);
                        rcPrm.end = std::stoi(param_val1);
                        frame_range_defined = true;
                    } catch (...) {
                        print_cmd_error_invalid_value(option_name, param);
                        return 1;
                    }
                    continue;
                }
                print_cmd_error_unknown_opt_param(option_name, param, paramList);
                return 1;
            }
        }
        // パース後検証 (QSVEnc/NVEncと同じ項目)
        if (!rc_mode_defined) {
            print_cmd_error_invalid_value(option_name, strInput[i], _T("rate control mode unspecified!"));
            return 1;
        }
        if (frame_range_defined && time_range_defined) {
            print_cmd_error_invalid_value(option_name, strInput[i], _T("frame and time ranges cannot be specified together!"));
            return 1;
        }
        if (!time_range_defined && rcPrm.start < 0) {
            print_cmd_error_invalid_value(option_name, strInput[i], _T("start frame ID unspecified!"));
            return 1;
        }
        if (rcPrm.end > 0 && rcPrm.start > rcPrm.end) {
            print_cmd_error_invalid_value(option_name, strInput[i], _T("start frame ID must be smaller than end frame ID!"));
            return 1;
        }
        if (time_range_defined && rcPrm.startTime >= 0.0 && rcPrm.endTime >= 0.0 && rcPrm.startTime > rcPrm.endTime) {
            print_cmd_error_invalid_value(option_name, strInput[i], _T("start time must be smaller than end time!"));
            return 1;
        }
        pParams->dynamicRC.push_back(rcPrm);
        return 0;
    }
    if (IS_OPTION("qp-max")) {
        i++;
        int value1 = 0, value2 = 0;
        if (2 == _stscanf_s(strInput[i], _T("%d:%d"), &value1, &value2)) {
            ;
        } else if (1 == _stscanf_s(strInput[i], _T("%d"), &value1)) {
            value2 = value1;
        } else {
            print_cmd_error_invalid_value(option_name, strInput[i]);
            return 1;
        }
        if (value1 < 0 || value2 < 0) {
            print_cmd_error_invalid_value(option_name, strInput[i], _T("qp-max should be positive value."));
            return 1;
        }
        pParams->nQPMax = value1;
        pParams->nQPMaxInter = value2;
        return 0;
    }
    if (IS_OPTION("qp-min")) {
        i++;
        int value1 = 0, value2 = 0;
        if (2 == _stscanf_s(strInput[i], _T("%d:%d"), &value1, &value2)) {
            ;
        } else if (1 == _stscanf_s(strInput[i], _T("%d"), &value1)) {
            value2 = value1;
        } else {
            print_cmd_error_invalid_value(option_name, strInput[i]);
            return 1;
        }
        if (value1 < 0 || value2 < 0) {
            print_cmd_error_invalid_value(option_name, strInput[i], _T("qp-min should be positive value."));
            return 1;
        }
        pParams->nQPMin = value1;
        pParams->nQPMinInter = value2;
        return 0;
    }
    if (IS_OPTION("bframes")) {
        i++;
        int value = 0;
        if (1 != _stscanf_s(strInput[i], _T("%d"), &value)) {
            print_cmd_error_invalid_value(option_name, strInput[i]);
            return 1;
        } else if (value < 0) {
            print_cmd_error_invalid_value(option_name, strInput[i], _T("bframes should be positive value."));
            return 1;
        }
        pParams->bframes = value;
        return 0;
    }
    if (IS_OPTION("b-pyramid")) {
        pParams->bPyramid = true;
        return 0;
    }
    if (IS_OPTION("no-b-pyramid")) {
        pParams->bPyramid = false;
        return 0;
    }
    if (IS_OPTION("b-deltaqp")) {
        i++;
        int value = 0;
        if (1 != _stscanf_s(strInput[i], _T("%d"), &value)) {
            print_cmd_error_invalid_value(option_name, strInput[i]);
            return 1;
        }
        pParams->deltaQPBFrame = value;
        return 0;
    }
    if (IS_OPTION("bref-deltaqp")) {
        i++;
        int value = 0;
        if (1 != _stscanf_s(strInput[i], _T("%d"), &value)) {
            print_cmd_error_invalid_value(option_name, strInput[i]);
            return 1;
        }
        pParams->deltaQPBFrameRef = value;
        return 0;
    }
    if (IS_OPTION("adapt-minigop")) {
        pParams->adaptMiniGOP = true;
        return 0;
    }
    if (IS_OPTION("no-adapt-minigop")) {
        pParams->adaptMiniGOP = false;
        return 0;
    }
    if (IS_OPTION("ref")) {
        i++;
        int value = 0;
        if (1 != _stscanf_s(strInput[i], _T("%d"), &value)) {
            print_cmd_error_invalid_value(option_name, strInput[i]);
            return 1;
        }
        pParams->refFrames = value;
        return 0;
    }
    if (IS_OPTION("ltr")) {
        i++;
        int value = 0;
        if (1 != _stscanf_s(strInput[i], _T("%d"), &value)) {
            print_cmd_error_invalid_value(option_name, strInput[i]);
            return 1;
        }
        pParams->LTRFrames = value;
        return 0;
    }
    if (IS_OPTION("max-bitrate")) {
        i++;
        int value = 0;
        if (1 != _stscanf_s(strInput[i], _T("%d"), &value)) {
            print_cmd_error_invalid_value(option_name, strInput[i]);
            return 1;
        } else if (value < 0) {
            print_cmd_error_invalid_value(option_name, strInput[i], _T("max-bitrate should be positive value."));
            return 1;
        }
        pParams->nMaxBitrate = value;
        return 0;
    }
    if (IS_OPTION("vbv-bufsize")) {
        i++;
        int value = 0;
        if (1 != _stscanf_s(strInput[i], _T("%d"), &value)) {
            print_cmd_error_invalid_value(option_name, strInput[i]);
            return 1;
        } else if (value < 0) {
            print_cmd_error_invalid_value(option_name, strInput[i], _T("vbv-bufsize should be positive value."));
            return 1;
        }
        pParams->nVBVBufferSize = value;
        return 0;
    }
    if (IS_OPTION("slices")) {
        i++;
        int value = 0;
        if (1 != _stscanf_s(strInput[i], _T("%d"), &value)) {
            print_cmd_error_invalid_value(option_name, strInput[i]);
            return 1;
        } else if (value < 0) {
            print_cmd_error_invalid_value(option_name, strInput[i], _T("slices should be positive value."));
            return 1;
        }
        pParams->nSlices = value;
        return 0;
    }
    if (IS_OPTION("skip-frame")) {
        pParams->enableSkipFrame = true;
        return 0;
    }
    if (IS_OPTION("no-skip-frame")) {
        pParams->enableSkipFrame = false;
        return 0;
    }
    if (IS_OPTION("motion-est")) {
        i++;
        int value = VCE_MOTION_EST_QUATER | VCE_MOTION_EST_HALF;
        if (PARSE_ERROR_FLAG == (value = get_value_from_chr(list_mv_presicion, strInput[i]))) {
            print_cmd_error_invalid_value(option_name, strInput[i], list_mv_presicion);
            return 1;
        }
        pParams->nMotionEst = value;
        return 0;
    }
    if (IS_OPTION("no-vbaq")) {
        pParams->bVBAQ = false;
        return 0;
    }
    if (IS_OPTION("vbaq")) {
        pParams->bVBAQ = true;
        return 0;
    }
    if (IS_OPTION("gop-len")) {
        i++;
        int value = 0;
        if (_tcscmp(strInput[i], _T("auto")) == 0) {
            value = 0;
        } else if (1 != _stscanf_s(strInput[i], _T("%d"), &value)) {
            print_cmd_error_invalid_value(option_name, strInput[i]);
            return 1;
        } else if (value < 0) {
            print_cmd_error_invalid_value(option_name, strInput[i], _T("gop-len should be positive value."));
            return 1;
        }
        pParams->nGOPLen = value;
        return 0;
    }
    if (IS_OPTION("tff")) {
        pParams->input.picstruct = RGY_PICSTRUCT_FRAME_TFF;
        return 0;
    }
    if (IS_OPTION("bff")) {
        pParams->input.picstruct = RGY_PICSTRUCT_FRAME_BFF;
        return 0;
    }
    if (IS_OPTION("interlace") || IS_OPTION("interlaced")) {
        i++;
        int value = 0;
        if (get_list_value(list_interlaced, strInput[i], &value)) {
            pParams->input.picstruct = (RGY_PICSTRUCT)value;
        } else {
            print_cmd_error_invalid_value(option_name, strInput[i], list_interlaced);
            return 1;
        }
        return 0;
    }
    if (IS_OPTION("no-filler")) {
        pParams->bFiller = false;
        return 0;
    }
    if (IS_OPTION("filler")) {
        pParams->bFiller = true;
        return 0;
    }
    if (IS_OPTION("aud")) {
        pParams->aud = true;
        return 0;
    }
    if (IS_OPTION("no-aud")) {
        pParams->aud = false;
        return 0;
    }
    if (IS_OPTION("repeat-headers")) {
        pParams->repeatHeaders = true;
        return 0;
    }
    if (IS_OPTION("no-repeat-headers")) {
        pParams->repeatHeaders = false;
        return 0;
    }
    if (IS_OPTION("deblock")) {
        pParams->deblockFilter = true;
        return 0;
    }
    if (IS_OPTION("no-deblock")) {
        pParams->deblockFilter = false;
        return 0;
    }
    if (IS_OPTION("no-enforce-hrd")) {
        pParams->bEnforceHRD = false;
        return 0;
    }
    if (IS_OPTION("enforce-hrd")) {
        pParams->bEnforceHRD = true;
        return 0;
    }
    if (IS_OPTION("tiles")) {
        i++;
        int value = 0;
        if (1 != _stscanf_s(strInput[i], _T("%d"), &value)) {
            print_cmd_error_invalid_value(option_name, strInput[i]);
            return 1;
        } else if (value < 0) {
            print_cmd_error_invalid_value(option_name, strInput[i], _T("tiles should be positive value."));
            return 1;
        }
        pParams->tiles = value;
        return 0;
    }
    if (IS_OPTION("cdef-mode")) {
        i++;
        int value = 0;
        if (get_list_value(list_av1_cdef_mode, strInput[i], &value)) {
            pParams->cdefMode = value;
        } else {
            print_cmd_error_invalid_value(option_name, strInput[i], list_av1_cdef_mode);
            return 1;
        }
        return 0;
    }
    if (IS_OPTION("screen-content-tools")) {
        pParams->screenContentTools = true;
        if (i + 1 >= nArgNum || strInput[i + 1][0] == _T('-')) {
            return 0;
        }
        i++;
        const auto paramList = std::vector<std::string>{ "palette-mode", "force-integer-mv"};
        for (const auto &param : split(strInput[i], _T(","))) {
            auto pos = param.find_first_of(_T("="));
            if (pos != std::string::npos) {
                auto param_arg = param.substr(0, pos);
                auto param_val = param.substr(pos + 1);
                param_arg = tolowercase(param_arg);
                if (param_arg == _T("palette-mode")) {
                    bool b = false;
                    if (!cmd_string_to_bool(&b, param_val)) {
                        pParams->paletteMode = b;
                    } else {
                        print_cmd_error_invalid_value(tstring(option_name) + _T(" ") + param_arg + _T("="), param_val);
                        return 1;
                    }
                    continue;
                }
                if (param_arg == _T("force-integer-mv")) {
                    bool b = false;
                    if (!cmd_string_to_bool(&b, param_val)) {
                        pParams->forceIntegerMV = b;
                    } else {
                        print_cmd_error_invalid_value(tstring(option_name) + _T(" ") + param_arg + _T("="), param_val);
                        return 1;
                    }
                    continue;
                }
                print_cmd_error_unknown_opt_param(option_name, param_arg, paramList);
                return 1;
            } else {
                print_cmd_error_unknown_opt_param(option_name, param, paramList);
                return 1;
            }
        }
        return 0;
    }
    if (IS_OPTION("no-screen-content-tools")) {
        pParams->screenContentTools = false;
        return 0;
    }
    if (IS_OPTION("cdf-update")) {
        pParams->cdfUpdate = true;
        return 0;
    }
    if (IS_OPTION("no-cdf-update")) {
        pParams->cdfUpdate = false;
        return 0;
    }
    if (IS_OPTION("cdf-frame-end-update")) {
        pParams->cdfFrameEndUpdate = true;
        return 0;
    }
    if (IS_OPTION("no-cdf-frame-end-update")) {
        pParams->cdfFrameEndUpdate = false;
        return 0;
    }
    if (IS_OPTION("temporal-layers")) {
        i++;
        int value = 0;
        if (1 != _stscanf_s(strInput[i], _T("%d"), &value)) {
            print_cmd_error_invalid_value(option_name, strInput[i]);
            return 1;
        } else if (value < 0) {
            print_cmd_error_invalid_value(option_name, strInput[i], _T("temporal-layers should be positive value."));
            return 1;
        }
        pParams->temporalLayers = value;
        return 0;
    }
    if (IS_OPTION("aq-mode")) {
        i++;
        int value = 0;
        if (get_list_value(list_av1_aq_mode, strInput[i], &value)) {
            pParams->aqMode = value;
        } else {
            print_cmd_error_invalid_value(option_name, strInput[i], list_av1_aq_mode);
            return 1;
        }
        return 0;
    }
    if (IS_OPTION("no-pe")) {
        pParams->pe = false;
        return 0;
    }
    if (IS_OPTION("pe")) {
        pParams->pe = true;
        return 0;
    }
    if (IS_OPTION("no-pa")
        || IS_OPTION("no-pre-analysis")) {
        pParams->pa.enable = false;
        return 0;
    }
    if (IS_OPTION("pa") && ENABLE_VPP_FILTER_SMOOTH) {
        pParams->pa.enable = true;
        if (i + 1 >= nArgNum || strInput[i + 1][0] == _T('-')) {
            return 0;
        }
        i++;
        const auto paramList = std::vector<std::string>{
            "sc", "ss", "activity-type", "caq-strength", "initqpsc", "fskip-maxqp", "paq", "taq", "motion-quality", "lookahead" };
        for (const auto &param : split(strInput[i], _T(","))) {
            auto pos = param.find_first_of(_T("="));
            if (pos != std::string::npos) {
                auto param_arg = param.substr(0, pos);
                auto param_val = param.substr(pos + 1);
                param_arg = tolowercase(param_arg);
                if (param_arg == _T("enable")) {
                    if (param_val == _T("true")) {
                        pParams->pa.enable = true;
                    } else if (param_val == _T("false")) {
                        pParams->pa.enable = false;
                    } else {
                        print_cmd_error_invalid_value(tstring(option_name) + _T(" ") + param_arg + _T("="), param_val);
                        return 1;
                    }
                    continue;
                }
                if (param_arg == _T("sc")) {
                    int value = 0;
                    if (get_list_value(list_pa_sc_sensitivity, param_val.c_str(), &value)) {
                        if (value == AMF_PA_STATIC_SCENE_DETECTION_NONE) {
                            pParams->pa.sc = false;
                        } else {
                            pParams->pa.sc = true;
                            pParams->pa.scSensitivity = (AMF_PA_SCENE_CHANGE_DETECTION_SENSITIVITY_ENUM)value;
                        }
                    } else {
                        print_cmd_error_invalid_value(tstring(option_name) + _T(" ") + param_arg + _T("="), param_val, list_pa_sc_sensitivity);
                        return 1;
                    }
                    continue;
                }
                if (param_arg == _T("ss")) {
                    int value = 0;
                    if (get_list_value(list_pa_ss_sensitivity, param_val.c_str(), &value)) {
                        if (value == AMF_PA_STATIC_SCENE_DETECTION_NONE) {
                            pParams->pa.ss = false;
                        } else {
                            pParams->pa.ss = true;
                            pParams->pa.ssSensitivity = (AMF_PA_STATIC_SCENE_DETECTION_SENSITIVITY_ENUM)value;
                        }
                    } else {
                        print_cmd_error_invalid_value(tstring(option_name) + _T(" ") + param_arg + _T("="), param_val, list_pa_ss_sensitivity);
                        return 1;
                    }
                    continue;
                }
                if (param_arg == _T("activity-type")) {
                    int value = 0;
                    if (get_list_value(list_pa_activity, param_val.c_str(), &value)) {
                        pParams->pa.activityType = (AMF_PA_ACTIVITY_TYPE_ENUM)value;
                    } else {
                        print_cmd_error_invalid_value(tstring(option_name) + _T(" ") + param_arg + _T("="), param_val, list_pa_activity);
                        return 1;
                    }
                    continue;
                }
                if (param_arg == _T("caq-strength")) {
                    int value = 0;
                    if (get_list_value(list_pa_caq_strength, param_val.c_str(), &value)) {
                        pParams->pa.CAQStrength = (AMF_PA_CAQ_STRENGTH_ENUM)value;
                    } else {
                        print_cmd_error_invalid_value(tstring(option_name) + _T(" ") + param_arg + _T("="), param_val, list_pa_caq_strength);
                        return 1;
                    }
                    continue;
                }
                if (param_arg == _T("initqpsc")) {
                    try {
                        pParams->pa.initQPSC = std::stoi(param_val);
                    } catch (...) {
                        print_cmd_error_invalid_value(tstring(option_name) + _T(" ") + param_arg + _T("="), param_val);
                        return 1;
                    }
                    continue;
                }
                if (param_arg == _T("fskip-maxqp")) {
                    try {
                        pParams->pa.maxQPBeforeForceSkip = std::stoi(param_val);
                    } catch (...) {
                        print_cmd_error_invalid_value(tstring(option_name) + _T(" ") + param_arg + _T("="), param_val);
                        return 1;
                    }
                    continue;
                }
                if (param_arg == _T("ltr")) {
                    bool b = false;
                    if (!cmd_string_to_bool(&b, param_val)) {
                        pParams->pa.ltrEnable = b;
                    } else {
                        print_cmd_error_invalid_value(tstring(option_name) + _T(" ") + param_arg + _T("="), param_val);
                        return 1;
                    }
                    continue;
                }
                if (param_arg == _T("paq")) {
                    int value = 0;
                    if (get_list_value(list_pa_paq_mode, param_val.c_str(), &value)) {
                        pParams->pa.PAQMode = (AMF_PA_PAQ_MODE_ENUM)value;
                    } else {
                        print_cmd_error_invalid_value(tstring(option_name) + _T(" ") + param_arg + _T("="), param_val, list_pa_paq_mode);
                        return 1;
                    }
                    continue;
                }
                if (param_arg == _T("taq")) {
                    int value = 0;
                    if (get_list_value(list_pa_taq_mode, param_val.c_str(), &value)) {
                        pParams->pa.TAQMode = (AMF_PA_TAQ_MODE_ENUM)value;
                    } else {
                        print_cmd_error_invalid_value(tstring(option_name) + _T(" ") + param_arg + _T("="), param_val, list_pa_taq_mode);
                        return 1;
                    }
                    continue;
                }
                if (param_arg == _T("motion-quality")) {
                    int value = 0;
                    if (get_list_value(list_pa_motion_quality_mode, param_val.c_str(), &value)) {
                        pParams->pa.motionQualityBoost = (AMF_PA_HIGH_MOTION_QUALITY_BOOST_MODE_ENUM)value;
                    } else {
                        print_cmd_error_invalid_value(tstring(option_name) + _T(" ") + param_arg + _T("="), param_val, list_pa_motion_quality_mode);
                        return 1;
                    }
                    continue;
                }
                if (param_arg == _T("lookahead")) {
                    try {
                        pParams->pa.lookaheadDepth = std::stoi(param_val);
                    } catch (...) {
                        print_cmd_error_invalid_value(tstring(option_name) + _T(" ") + param_arg + _T("="), param_val);
                        return 1;
                    }
                    continue;
                }
                print_cmd_error_unknown_opt_param(option_name, param_arg, paramList);
                return 1;
            } else {
                print_cmd_error_unknown_opt_param(option_name, param, paramList);
                return 1;
            }
        }
        return 0;
    }

    if (IS_OPTION("pa-sc")) {
        i++;
        int value;
        if (PARSE_ERROR_FLAG == (value = get_value_from_chr(list_pa_sc_sensitivity, strInput[i]))) {
            print_cmd_error_invalid_value(option_name, strInput[i], list_pa_sc_sensitivity);
            return 1;
        }
        if (value == AMF_PA_STATIC_SCENE_DETECTION_NONE) {
            pParams->pa.sc = false;
        } else {
            pParams->pa.sc = true;
            pParams->pa.scSensitivity = (AMF_PA_SCENE_CHANGE_DETECTION_SENSITIVITY_ENUM)value;
        }
        return 0;
    }
    if (IS_OPTION("pa-ss")) {
        i++;
        int value;
        if (PARSE_ERROR_FLAG == (value = get_value_from_chr(list_pa_ss_sensitivity, strInput[i]))) {
            print_cmd_error_invalid_value(option_name, strInput[i], list_pa_ss_sensitivity);
            return 1;
        }
        if (value == AMF_PA_STATIC_SCENE_DETECTION_NONE) {
            pParams->pa.ss = false;
        } else {
            pParams->pa.ss = true;
            pParams->pa.ssSensitivity = (AMF_PA_STATIC_SCENE_DETECTION_SENSITIVITY_ENUM)value;
        }
        return 0;
    }
    if (IS_OPTION("pa-activity-type")) {
        i++;
        int value;
        if (PARSE_ERROR_FLAG == (value = get_value_from_chr(list_pa_activity, strInput[i]))) {
            print_cmd_error_invalid_value(option_name, strInput[i], list_pa_activity);
            return 1;
        }
        pParams->pa.activityType = (AMF_PA_ACTIVITY_TYPE_ENUM)value;
        return 0;
    }
    if (IS_OPTION("pa-caq-strength")) {
        i++;
        int value;
        if (PARSE_ERROR_FLAG == (value = get_value_from_chr(list_pa_caq_strength, strInput[i]))) {
            print_cmd_error_invalid_value(option_name, strInput[i], list_pa_caq_strength);
            return 1;
        }
        pParams->pa.CAQStrength = (AMF_PA_CAQ_STRENGTH_ENUM)value;
        return 0;
    }
    if (IS_OPTION("pa-initqpsc")) {
        i++;
        int value = 0;
        if (1 != _stscanf_s(strInput[i], _T("%d"), &value)) {
            print_cmd_error_invalid_value(option_name, strInput[i]);
            return 1;
        } else if (value < 0) {
            print_cmd_error_invalid_value(option_name, strInput[i], _T("pa-initqpsc should be positive value."));
            return 1;
        }
        pParams->pa.initQPSC = value;
        return 0;
    }
    if (IS_OPTION("pa-fskip-maxqp")) {
        i++;
        int value = 0;
        if (1 != _stscanf_s(strInput[i], _T("%d"), &value)) {
            print_cmd_error_invalid_value(option_name, strInput[i]);
            return 1;
        } else if (value < 0) {
            print_cmd_error_invalid_value(option_name, strInput[i], _T("pa-fskip-maxqp should be positive value."));
            return 1;
        }
        pParams->pa.maxQPBeforeForceSkip = value;
        return 0;
    }
    if (IS_OPTION("no-smart-access-video")) {
        pParams->smartAccessVideo = false;
        return 0;
    }
    if (IS_OPTION("smart-access-video")) {
        pParams->smartAccessVideo = true;
        return 0;
    }
    if (IS_OPTION("enable-av1-hwdec")) {
        pParams->enableAV1HWDec = true;
        return 0;
    }
    if (IS_OPTION("no-av1-hwdec")) {
        pParams->enableAV1HWDec = false;
        return 0;
    }
    if (IS_OPTION("multi-instance")) {
        pParams->multiInstance = true;
        return 0;
    }
    if (IS_OPTION("no-multi-instance")) {
        pParams->multiInstance = false;
        return 0;
    }

    auto ret = parse_one_input_option(option_name, strInput, i, nArgNum, &pParams->input, &pParams->inprm, argData);
    if (ret >= 0) return ret;

    ret = parse_one_common_option(option_name, strInput, i, nArgNum, &pParams->common, argData);
    if (ret >= 0) return ret;

    ret = parse_one_ctrl_option(option_name, strInput, i, nArgNum, &pParams->ctrl, argData);
    if (ret >= 0) return ret;

    ret = parse_one_vpp_option(option_name, strInput, i, nArgNum, &pParams->vpp, argData);
    if (ret >= 0) return ret;

    ret = parse_one_vppamf_option(option_name, strInput, i, nArgNum, &pParams->vppamf, argData);
    if (ret >= 0) return ret;

    print_cmd_error_unknown_opt(strInput[i]);
    return 1;
}
#undef IS_OPTION

int parse_cmd(VCEParam *pParams, int nArgNum, const TCHAR **strInput, bool ignore_parse_err) {
    sArgsData argsData;

    bool debug_cmd_parser = false;
    for (int i = 1; i < nArgNum; i++) {
        if (tstring(strInput[i]) == _T("--debug-cmd-parser")) {
            debug_cmd_parser = true;
            break;
        }
    }

    if (debug_cmd_parser) {
        for (int i = 1; i < nArgNum; i++) {
            _ftprintf(stderr, _T("arg[%3d]: %s\n"), i, strInput[i]);
        }
    }

    for (int i = 1; i < nArgNum; i++) {
        if (strInput[i] == nullptr) {
            return 1;
        }
        const TCHAR *option_name = nullptr;
        if (strInput[i][0] == _T('-')) {
            if (strInput[i][1] == _T('-')) {
                option_name = &strInput[i][2];
            } else if (strInput[i][2] == _T('\0')) {
                if (nullptr == (option_name = cmd_short_opt_to_long(strInput[i][1]))) {
                    print_cmd_error_invalid_value(tstring(), tstring(), strsprintf(_T("Unknown option: \"%s\""), strInput[i]));
                    return 1;
                }
            } else {
                if (ignore_parse_err) continue;
                print_cmd_error_invalid_value(tstring(), tstring(), strsprintf(_T("Invalid option: \"%s\""), strInput[i]));
                return 1;
            }
        }

        if (option_name == nullptr) {
            if (ignore_parse_err) continue;
            print_cmd_error_unknown_opt(strInput[i]);
            return 1;
        }
        if (debug_cmd_parser) {
            _ftprintf(stderr, _T("parsing %3d: %s: "), i, strInput[i]);
        }
        auto sts = parse_one_option(option_name, strInput, i, nArgNum, pParams, &argsData);
        if (debug_cmd_parser) {
            _ftprintf(stderr, _T("%s\n"), (sts == 0) ? _T("OK") : _T("ERR"));
        }
        if (!ignore_parse_err && sts != 0) {
            return sts;
        }
    }

    //parse cached profile and level
    if (argsData.cachedlevel.length() > 0) {
        const auto desc = get_level_list(pParams->codec);
        if (is_list_empty(desc)) {
            print_cmd_error_msg(strsprintf(_T("--level unsupported for %s encoding!"), CodecToStr(pParams->codec).c_str()).c_str());
            return 1;
        }
        int value = 0;
        bool bParsed = false;
        if (desc != nullptr) {
            if (PARSE_ERROR_FLAG != (value = get_value_from_chr(desc, argsData.cachedlevel.c_str()))) {
                pParams->codecParam[pParams->codec].nLevel = value;
                bParsed = true;
            } else {
                double val_float = 0.0;
                if (1 == _stscanf_s(argsData.cachedlevel.c_str(), _T("%lf"), &val_float)) {
                    for (int i = 0; desc[i].desc; i++) {
                        try {
                            const int target_val = (int)(std::stod(desc[i].desc) * 1000 + 0.5);
                            if (   (int)(val_float * 1000 + 0.5) == target_val
                                || (int)(val_float * 100 + 0.5) == target_val) {
                                pParams->codecParam[pParams->codec].nLevel = desc[i].value;
                                bParsed = true;
                                break;
                            }
                        } catch (...) {
                            continue;
                        }
                    }
                }
            }
        }
        if (!bParsed) {
            print_cmd_error_invalid_value(_T("level"), argsData.cachedlevel.c_str(), std::vector<std::pair<RGY_CODEC, const CX_DESC *>>{
                { RGY_CODEC_H264, list_avc_level  },
                { RGY_CODEC_HEVC, list_hevc_level },
                { RGY_CODEC_AV1,  list_av1_level  }
            });
            return 1;
        }
    }
    if (argsData.cachedprofile.length() > 0) {
        const auto desc = get_profile_list(pParams->codec);
        if (is_list_empty(desc)) {
            print_cmd_error_msg(strsprintf(_T("--profile unsupported for %s encoding!"), CodecToStr(pParams->codec).c_str()).c_str());
            return 1;
        }
        int value = 0;
        if (desc != nullptr && PARSE_ERROR_FLAG != (value = get_value_from_chr(desc, argsData.cachedprofile.c_str()))) {
            pParams->codecParam[pParams->codec].nProfile = value;
        } else {
            print_cmd_error_invalid_value(_T("profile"), argsData.cachedprofile.c_str(), std::vector<std::pair<RGY_CODEC, const CX_DESC *>>{
                { RGY_CODEC_H264, list_avc_profile  },
                { RGY_CODEC_HEVC, list_hevc_profile },
                { RGY_CODEC_AV1,  list_av1_profile  }
            });
            return 1;
        }
    }
    if (argsData.cachedtier.length() > 0) {
        const auto desc = get_tier_list(pParams->codec);
        if (is_list_empty(desc)) {
            print_cmd_error_msg(strsprintf(_T("--tier unsupported for %s encoding!"), CodecToStr(pParams->codec).c_str()).c_str());
            return 1;
        }
        int value = 0;
        if (desc != nullptr && PARSE_ERROR_FLAG != (value = get_value_from_chr(desc, argsData.cachedtier.c_str()))) {
            pParams->codecParam[pParams->codec].nTier = value;
        } else {
            print_cmd_error_invalid_value(_T("tier"), argsData.cachedtier.c_str(), std::vector<std::pair<RGY_CODEC, const CX_DESC *>>{
                { RGY_CODEC_HEVC, list_hevc_tier }
            });
            return 1;
        }
    }
    if (pParams->codec == RGY_CODEC_H264) {
        //if (pParams->qualityPreset == AMF_VIDEO_ENCODER_QUALITY_PRESET_HIGH_QUALITY) {
        //    pParams->qualityPreset = AMF_VIDEO_ENCODER_QUALITY_PRESET_QUALITY;
        //}
    } else if (pParams->codec == RGY_CODEC_HEVC) {
        pParams->rateControl = convert_rc_method(RGY_CODEC_HEVC, pParams->rateControl);
        int h264qualityPreset = pParams->qualityPreset;
        switch (h264qualityPreset) {
        case AMF_VIDEO_ENCODER_QUALITY_PRESET_SPEED:
            pParams->qualityPreset = AMF_VIDEO_ENCODER_HEVC_QUALITY_PRESET_SPEED;
            break;
        case AMF_VIDEO_ENCODER_QUALITY_PRESET_QUALITY:
            pParams->qualityPreset = AMF_VIDEO_ENCODER_HEVC_QUALITY_PRESET_QUALITY;
            break;
        case AMF_VIDEO_ENCODER_QUALITY_PRESET_HIGH_QUALITY:
            pParams->qualityPreset = AMF_VIDEO_ENCODER_HEVC_QUALITY_PRESET_HIGH_QUALITY;
            break;
        case AMF_VIDEO_ENCODER_QUALITY_PRESET_BALANCED:
        default:
            pParams->qualityPreset = AMF_VIDEO_ENCODER_HEVC_QUALITY_PRESET_BALANCED;
            break;
        }
    } else if (pParams->codec == RGY_CODEC_AV1) {
        pParams->rateControl = convert_rc_method(RGY_CODEC_AV1, pParams->rateControl);
        int h264qualityPreset = pParams->qualityPreset;
        switch (h264qualityPreset) {
        case AMF_VIDEO_ENCODER_QUALITY_PRESET_SPEED:
            pParams->qualityPreset = AMF_VIDEO_ENCODER_AV1_QUALITY_PRESET_SPEED;
            break;
        case AMF_VIDEO_ENCODER_QUALITY_PRESET_QUALITY:
            pParams->qualityPreset = AMF_VIDEO_ENCODER_AV1_QUALITY_PRESET_QUALITY;
            break;
        case AMF_VIDEO_ENCODER_QUALITY_PRESET_HIGH_QUALITY:
            pParams->qualityPreset = AMF_VIDEO_ENCODER_AV1_QUALITY_PRESET_HIGH_QUALITY;
            break;
        case AMF_VIDEO_ENCODER_QUALITY_PRESET_BALANCED:
        default:
            pParams->qualityPreset = AMF_VIDEO_ENCODER_AV1_QUALITY_PRESET_BALANCED;
            break;
        }
    } else if (pParams->codec == RGY_CODEC_RAW || pParams->codec == RGY_CODEC_AVCODEC) {
        ; // 何もしない
    } else {
        print_cmd_error_msg(_T("Unsupported codec!"));
        return 1;
    }
    // --dynamic-rc のゾーンも基本設定と同じコーデック固有値へ変換する
    // (H264は変換不要。RAW/AVCODECはエンコードしないのでH264ベースのままでも無害)
    if (pParams->codec == RGY_CODEC_HEVC || pParams->codec == RGY_CODEC_AV1) {
        for (auto& rc : pParams->dynamicRC) {
            rc.rateControl = convert_rc_method(pParams->codec, rc.rateControl);
        }
    }

#if ENABLE_VPP_FILTER_ONNX
    if (pParams->vpp.onnxListModels) {
        if (pParams->vpp.onnxModelDir.empty()) {
            print_cmd_error_msg(_T("Error: --vpp-onnx-model-dir must be specified with --vpp-onnx list."));
            return 1;
        }
        const auto jsonPath = PathCombineS(pParams->vpp.onnxModelDir, _T("models.json"));
        RGYModelRegistry reg;
        auto log = std::make_shared<RGYLog>(nullptr, RGY_LOG_QUIET);
        if (reg.load(jsonPath, log) != RGY_ERR_NONE) {
            _ftprintf(stderr, _T("Error: failed to load models.json from %s\n"), pParams->vpp.onnxModelDir.c_str());
            return 1;
        }
        _ftprintf(stdout, _T("Available ONNX models:\n"));
        for (const auto& [name, entry] : reg.models()) {
            const auto fullPath = PathCombineS(reg.baseDir(), entry.path);
            const bool exists = rgy_file_exists(fullPath);
            _ftprintf(stdout, _T("  %-24s  %s%s\n"), name.c_str(), entry.path.c_str(),
                exists ? _T("") : _T(" [not found]"));
        }
        return 1;
    }
#endif

    return 0;
}

#if defined(_WIN32) || defined(_WIN64)
int parse_cmd(VCEParam *pParams, const wchar_t *cmdw, bool ignore_parse_err) {
    if (cmdw == nullptr) {
        return 0;
    }
    int argc = 0;
    auto argvw = CommandLineToArgvW(cmdw, &argc);
    if (argc <= 1) {
        return 0;
    }
    vector<tstring> argv_tstring;
    if (wcslen(argvw[0]) != 0) {
        argv_tstring.push_back(_T("")); // 最初は実行ファイルのパスが入っているのを模擬するため、空文字列を入れておく
    }
    for (int i = 0; i < argc; i++) {
        argv_tstring.push_back(wstring_to_tstring(argvw[i]));
    }
    LocalFree(argvw);

    vector<TCHAR *> argv_tchar;
    for (int i = 0; i < argc; i++) {
        argv_tchar.push_back((TCHAR *)argv_tstring[i].data());
    }
    argv_tchar.push_back(_T("")); // 最後に空白を追加
    const TCHAR **strInput = (const TCHAR **)argv_tchar.data();
    int ret = parse_cmd(pParams, (int)argv_tchar.size() - 1 /*最後の空白の分*/, strInput, ignore_parse_err);
    return ret;
}

int parse_cmd(VCEParam *pParams, const char *cmda, bool ignore_parse_err) {
    if (cmda == nullptr) {
        return 0;
    }
    std::wstring cmd = char_to_wstring(cmda);
    return parse_cmd(pParams, cmd.c_str(), ignore_parse_err);
}
#endif //#if defined(_WIN32) || defined(_WIN64)

tstring gen_cmd(const VCEFilterParam *param, const VCEFilterParam *defaultPrm, bool save_disabled_prm, RGYDisableGenCmdFlags disable_flags) {
    std::basic_stringstream<TCHAR> cmd;
    std::basic_stringstream<TCHAR> tmp;

#define OPT_FLOAT(str, opt, prec) if ((param->opt) != (defaultPrm->opt)) cmd << _T(" ") << (str) << _T(" ") << std::setprecision(prec) << (param->opt);
#define ADD_NUM(str, opt) if ((param->opt) != (defaultPrm->opt)) tmp << _T(",") << (str) << _T("=") << (param->opt);
#define ADD_FLOAT(str, opt, prec) if ((param->opt) != (defaultPrm->opt)) tmp << _T(",") << (str) << _T("=") << std::setprecision(prec) << (param->opt);
#define ADD_BOOL(str, opt) if ((param->opt) != (defaultPrm->opt)) tmp << _T(",") << (str) << _T("=") << ((param->opt) ? (_T("true")) : (_T("false")));
#define ADD_LST(str, opt, list) if ((param->opt) != (defaultPrm->opt)) tmp << _T(",") << (str) << _T("=") << get_chr_from_value(list, (int)(param->opt));

    OPT_FLOAT(_T("--vpp-scaler-sharpness"), scaler.sharpness, 2);

    if (param->pp != defaultPrm->pp) {
        tmp.str(tstring());
        if (!param->pp.enable && save_disabled_prm) {
            tmp << _T(",enable=false");
        }
        if (param->pp.enable || save_disabled_prm) {
            ADD_NUM(_T("strength"), pp.strength);
            ADD_NUM(_T("sensitivity"), pp.sensitivity);
            ADD_BOOL(_T("adapt-filter"), pp.adaptiveFilter);
        }
        if (!tmp.str().empty()) {
            cmd << _T(" --vpp-preprocess ") << tmp.str().substr(1);
        } else if (param->pp.enable) {
            cmd << _T(" --vpp-preprocess");
        }
    }
    if (param->enhancer != defaultPrm->enhancer) {
        tmp.str(tstring());
        if (!param->enhancer.enable && save_disabled_prm) {
            tmp << _T(",enable=false");
        }
        if (param->enhancer.enable || save_disabled_prm) {
            ADD_FLOAT(_T("attenuation"), enhancer.attenuation, 2);
            ADD_NUM(_T("fcr-radius"), enhancer.fcrRadius);
        }
        if (!tmp.str().empty()) {
            cmd << _T(" --vpp-enhance ") << tmp.str().substr(1);
        } else if (param->enhancer.enable) {
            cmd << _T(" --vpp-enhance");
        }
    }
    // frc
    if (param->frc != defaultPrm->frc) {
        tmp.str(tstring());
        if (!param->frc.enable && save_disabled_prm) {
            tmp << _T(",enable=false");
        }
        if (param->frc.enable || save_disabled_prm) {
            ADD_LST(_T("profile"), frc.profile, list_frc_profile);
            ADD_LST(_T("search"), frc.mvSearchMode, list_frc_mv_search);
            ADD_BOOL(_T("blend"), frc.enableBlend);
        }
        if (!tmp.str().empty()) {
            cmd << _T(" --vpp-frc ") << tmp.str().substr(1);
        } else if (param->frc.enable) {
            cmd << _T(" --vpp-frc");
        }
    }
    return cmd.str();
#undef OPT_FLOAT
#undef ADD_NUM
#undef ADD_FLOAT
#undef ADD_BOOL
#undef ADD_LST

}

#pragma warning (push)
#pragma warning (disable: 4127)
tstring gen_cmd(const VCEParam *pParams, bool save_disabled_prm, RGYDisableGenCmdFlags disable_flags) {
    std::basic_stringstream<TCHAR> cmd;
    std::basic_stringstream<TCHAR> tmp;
    VCEParam encPrmDefault;

#define OPT_NUM(str, opt) if ((pParams->opt) != (encPrmDefault.opt)) cmd << _T(" ") << (str) << _T(" ") << (int)(pParams->opt);
#define OPT_NUM_OPTIONAL(str, opt) if ((pParams->opt) != (encPrmDefault.opt)) cmd << _T(" ") << (str) << _T(" ") << (int)(pParams->opt.value());
#define OPT_NUM_HEVC(str, codec, opt) if ((pParams->codecParam[RGY_CODEC_HEVC].opt) != (encPrmDefault.codecParam[RGY_CODEC_HEVC].opt)) cmd << _T(" ") << (str) << ((save_disabled_prm) ? codec : _T("")) << _T(" ") << (int)(pParams->codecParam[RGY_CODEC_HEVC].opt);
#define OPT_NUM_H264(str, codec, opt) if ((pParams->codecParam[RGY_CODEC_H264].opt) != (encPrmDefault.codecParam[RGY_CODEC_H264].opt)) cmd << _T(" ") << (str) << ((save_disabled_prm) ? codec : _T("")) << _T(" ") << (int)(pParams->codecParam[RGY_CODEC_H264].opt);
#define OPT_GUID(str, opt, list) if ((pParams->opt) != (encPrmDefault.opt)) cmd << _T(" ") << (str) << _T(" ") << get_name_from_guid((pParams->opt), list);
#define OPT_GUID_HEVC(str, codec, opt, list) if ((pParams->codecParam[RGY_CODEC_HEVC].opt) != (encPrmDefault.codecParam[RGY_CODEC_HEVC].opt)) cmd << _T(" ") << (str) << ((save_disabled_prm) ? codec : _T("")) << _T(" ") << get_name_from_value((pParams->codecParam[RGY_CODEC_HEVC].opt), list);
#define OPT_LST(str, opt, list) if ((pParams->opt) != (encPrmDefault.opt)) cmd << _T(" ") << (str) << _T(" ") << get_chr_from_value(list, (pParams->opt));
#define OPT_LST_OPTIONAL(str, opt, list) if ((pParams->opt) != (encPrmDefault.opt)) cmd << _T(" ") << (str) << _T(" ") << get_chr_from_value(list, (pParams->opt.value()));
#define OPT_LST_AV1(str, codec, opt, list) if ((pParams->codecParam[RGY_CODEC_AV1].opt) != (encPrmDefault.codecParam[RGY_CODEC_AV1].opt)) cmd << _T(" ") << (str) << ((save_disabled_prm) ? codec : _T("")) << _T(" ") << get_chr_from_value(list, (pParams->codecParam[RGY_CODEC_AV1].opt));
#define OPT_LST_HEVC(str, codec, opt, list) if ((pParams->codecParam[RGY_CODEC_HEVC].opt) != (encPrmDefault.codecParam[RGY_CODEC_HEVC].opt)) cmd << _T(" ") << (str) << ((save_disabled_prm) ? codec : _T("")) << _T(" ") << get_chr_from_value(list, (pParams->codecParam[RGY_CODEC_HEVC].opt));
#define OPT_LST_H264(str, codec, opt, list) if ((pParams->codecParam[RGY_CODEC_H264].opt) != (encPrmDefault.codecParam[RGY_CODEC_H264].opt)) cmd << _T(" ") << (str) << ((save_disabled_prm) ? codec : _T("")) << _T(" ") << get_chr_from_value(list, (pParams->codecParam[RGY_CODEC_H264].opt));
#define OPT_QP(str, qpi, qpp, qpb, enable, force) { \
    if ((force) || (enable) \
    || (pParams->qpi) != (encPrmDefault.qpi) \
    || (pParams->qpp) != (encPrmDefault.qpp) \
    || (pParams->qpb) != (encPrmDefault.qpb)) { \
        if (enable) { \
            cmd << _T(" ") << (str) << _T(" "); \
        } else { \
            cmd << _T(" ") << (str) << _T(" 0;"); \
        } \
        if ((pParams->qpi) == (pParams->qpp) && (pParams->qpi) == (pParams->qpb)) { \
            cmd << (int)(pParams->qpi); \
        } else { \
            cmd << (int)(pParams->qpi) << _T(":") << (int)(pParams->qpp) << _T(":") << (int)(pParams->qpb); \
        } \
    } \
}
#define OPT_BOOL(str_true, str_false, opt) if ((pParams->opt) != (encPrmDefault.opt)) cmd << _T(" ") << ((pParams->opt) ? (str_true) : (str_false));
#define OPT_BOOL_OPTIONAL(str_true, str_false, opt) if ((pParams->opt) != (encPrmDefault.opt)) cmd << _T(" ") << ((pParams->opt.value()) ? (str_true) : (str_false));
#define OPT_BOOL_HEVC(str_true, str_false, codec, opt) \
    if ((pParams->codecParam[RGY_CODEC_HEVC].opt) != (encPrmDefault.codecParam[RGY_CODEC_HEVC].opt)) { \
        cmd << _T(" "); \
        if ((pParams->codecParam[RGY_CODEC_HEVC].opt)) { \
            if (_tcslen(str_true)) { cmd << (str_true) << ((save_disabled_prm) ? (codec) : _T("")); } \
        } else { \
            if (_tcslen(str_false)) { cmd << (str_false) << ((save_disabled_prm) ? (codec) : _T("")); } \
        } \
    }
#define OPT_BOOL_H264(str_true, str_false, codec, opt) \
    if ((pParams->codecParam[RGY_CODEC_H264].opt) != (encPrmDefault.codecParam[RGY_CODEC_H264].opt)) { \
        cmd << _T(" "); \
        if ((pParams->codecParam[RGY_CODEC_H264].opt)) { \
            if (_tcslen(str_true)) { cmd << (str_true) << ((save_disabled_prm) ? (codec) : _T("")); }\
        } else { \
            if (_tcslen(str_false)) { cmd << (str_false) << ((save_disabled_prm) ? (codec) : _T("")); }\
        } \
    }
#define OPT_CHAR(str, opt) if ((pParams->opt) && _tcslen(pParams->opt)) cmd << _T(" ") << str << _T(" ") << (pParams->opt);
#define OPT_STR(str, opt) if (pParams->opt.length() > 0) cmd << _T(" ") << str << _T(" ") << (pParams->opt.c_str());
#define OPT_CHAR_PATH(str, opt) if (!rgy_disable_gen_cmd(disable_flags, RGYDisableGenCmdFlags::FilePath) && (pParams->opt) && _tcslen(pParams->opt)) cmd << _T(" ") << str << _T(" \"") << (pParams->opt) << _T("\"");
#define OPT_STR_PATH(str, opt) if (!rgy_disable_gen_cmd(disable_flags, RGYDisableGenCmdFlags::FilePath) && pParams->opt.length() > 0) cmd << _T(" ") << str << _T(" \"") << (pParams->opt.c_str()) << _T("\"");

#define ADD_NUM(str, opt) if ((pParams->opt) != (encPrmDefault.opt)) tmp << _T(",") << (str) << _T("=") << (pParams->opt);
#define ADD_FLOAT(str, opt, prec) if ((pParams->opt) != (encPrmDefault.opt)) tmp << _T(",") << (str) << _T("=") << std::setprecision(prec) << (pParams->opt);
#define ADD_LST(str, opt, list) if ((pParams->opt) != (encPrmDefault.opt)) tmp << _T(",") << (str) << _T("=") << get_chr_from_value(list, (int)(pParams->opt));
#define ADD_BOOL(str, opt) if ((pParams->opt) != (encPrmDefault.opt)) tmp << _T(",") << (str) << _T("=") << ((pParams->opt) ? (_T("true")) : (_T("false")));
#define ADD_BOOL_OPTIONAL(str, opt) if ((pParams->opt) != (encPrmDefault.opt)) tmp << _T(",") << (str) << _T("=") << ((pParams->opt.value()) ? (_T("true")) : (_T("false")));


    OPT_NUM(_T("-d"), deviceID);
    if (pParams->backend != encPrmDefault.backend) {
        cmd << _T(" --backend ") << get_chr_from_value(list_vce_backend, (int)pParams->backend);
    }
    if (pParams->codec == RGY_CODEC_AVCODEC) {
        cmd << _T(" -c av_") << char_to_tstring(pParams->common.avVideoCodec);
    } else {
        cmd << _T(" -c ") << get_chr_from_value(list_codec, pParams->codec);
    }

    cmd << gen_cmd(&pParams->input, &encPrmDefault.input, &pParams->inprm, &encPrmDefault.inprm, save_disabled_prm, disable_flags);
    if (save_disabled_prm) {
        if (pParams->rateControl == get_codec_cqp(pParams->codec)) {
            cmd << _T(" --vbr ") << pParams->nBitrate;
        } else {
            OPT_QP(_T("--cqp"), qp.qpI, qp.qpP, qp.qpB, true, true);
        }
    }
    cmd << _T(" --preset ") << get_chr_from_value(get_quality_preset(pParams->codec), (pParams->qualityPreset));
    if (pParams->rateControl == get_codec_cbr(pParams->codec)) {
        cmd << _T(" --cbr ") << pParams->nBitrate;
    } else if (pParams->rateControl == get_codec_vbr(pParams->codec)
        || pParams->rateControl == get_codec_vbr_lat(pParams->codec)) {
        cmd << _T(" --vbr ") << pParams->nBitrate;
    } else if (pParams->rateControl == get_codec_hqcbr(pParams->codec)) {
        cmd << _T(" --cbrhq ") << pParams->nBitrate;
    } else if (pParams->rateControl == get_codec_hqvbr(pParams->codec)) {
        cmd << _T(" --vbrhq ") << pParams->nBitrate;
    } else if (pParams->rateControl == get_codec_cqp(pParams->codec)) {
        OPT_QP(_T("--cqp"), qp.qpI, qp.qpP, qp.qpB, true, true);
    } else if (pParams->rateControl == get_codec_qvbr(pParams->codec)) {
        // --qvbr は品質値の指定で、同時にビットレート指定を無効化(nBitrate = 0)する
        // ビットレートが指定されている場合は、それを保持できる --vbr + --qvbr-quality の形で出力する
        if (pParams->nBitrate != 0) {
            cmd << _T(" --vbr ") << pParams->nBitrate;
            cmd << _T(" --qvbr-quality ") << pParams->qvbrLevel;
        } else {
            cmd << _T(" --qvbr ") << pParams->qvbrLevel;
        }
    }
    // 動的レート制御は要素ごとに1つの --dynamic-rc として出力する
    // サブパラメータ名はパーサが受理する名前 (list_vce_dynamic_rc_mode_names) と一致させる
    for (const auto& rc : pParams->dynamicRC) {
        cmd << _T(" --dynamic-rc ");
        if (rc.startTime >= 0.0 || rc.endTime >= 0.0) {
            if (rc.startTime >= 0.0) {
                cmd << _T("start-time=") << rc.startTime;
            }
            if (rc.endTime >= 0.0) {
                if (rc.startTime >= 0.0) cmd << _T(",");
                cmd << _T("end-time=") << rc.endTime;
            }
        } else {
            cmd << _T("start=") << rc.start;
            if (rc.end >= 0) {
                cmd << _T(",end=") << rc.end;
            }
        }
        if (rc.rateControl == get_codec_cqp(pParams->codec)) {
            cmd << _T(",cqp=") << rc.qp.qpI << _T(":") << rc.qp.qpP << _T(":") << rc.qp.qpB;
        } else if (rc.rateControl == get_codec_qvbr(pParams->codec)) {
            // 基本設定の --qvbr と同じ: ビットレートが指定されている場合は
            // vbr= + qvbr-quality= の形で保持する (qvbr-quality= を最後にしてモードをQVBRにする)
            if (rc.nBitrate != 0) {
                cmd << _T(",vbr=") << rc.nBitrate;
                cmd << _T(",qvbr-quality=") << rc.qvbrLevel;
            } else {
                cmd << _T(",qvbr=") << rc.qvbrLevel;
            }
        } else {
            cmd << _T(",") << get_dynamic_rc_mode_name(pParams->codec, rc.rateControl) << _T("=") << rc.nBitrate;
        }
        if (rc.nMaxBitrate > 0) {
            cmd << _T(",max-bitrate=") << rc.nMaxBitrate;
        }
    }
    OPT_NUM(_T("--output-depth"), outputDepth);
    if (pParams->rateControl != get_codec_cqp(pParams->codec) || save_disabled_prm) {
        OPT_NUM(_T("--vbv-bufsize"), nVBVBufferSize);
        OPT_NUM(_T("--max-bitrate"), nMaxBitrate);
    }
    OPT_NUM_OPTIONAL(_T("--qp-min"), nQPMin);
    OPT_NUM_OPTIONAL(_T("--qp-max"), nQPMax);
    if (pParams->nGOPLen == 0) {
        cmd << _T(" --gop-len auto");
    } else {
        OPT_NUM(_T("--gop-len"), nGOPLen);
    }
    OPT_NUM_OPTIONAL(_T("-b"), bframes);
    if (pParams->bframes.value_or(VCE_DEFAULT_B_FRAMES) || save_disabled_prm) {
        OPT_BOOL_OPTIONAL(_T("--b-pyramid"), _T("--no-b-pyramid"), bPyramid);
        OPT_NUM_OPTIONAL(_T("--b-deltaqp"), deltaQPBFrame);
        OPT_NUM_OPTIONAL(_T("--bref-deltaqp"), deltaQPBFrameRef);
    }
    OPT_BOOL_OPTIONAL(_T("--adapt-minigop"), _T("--no-adapt-minigop"), adaptMiniGOP);
    OPT_NUM_OPTIONAL(_T("--ref"), refFrames);
    OPT_NUM_OPTIONAL(_T("--ltr"), LTRFrames);
    OPT_NUM(_T("--slices"), nSlices);
    OPT_BOOL_OPTIONAL(_T("--deblock"), _T("--no-deblock"), deblockFilter);
    OPT_BOOL_OPTIONAL(_T("--skip-frame"), _T("--no-skip-frame"), enableSkipFrame);
    OPT_BOOL_OPTIONAL(_T("--vbaq"), _T("--no-vbaq"), bVBAQ);
    OPT_LST(_T("--motion-est"), nMotionEst, list_mv_presicion);
    if (pParams->par[0] > 0 && pParams->par[1] > 0) {
        cmd << _T(" --sar ") << pParams->par[0] << _T(":") << pParams->par[1];
    } else if (pParams->par[0] < 0 && pParams->par[1] < 0) {
        cmd << _T(" --dar ") << -1 * pParams->par[0] << _T(":") << -1 * pParams->par[1];
    }
    OPT_BOOL(_T("--filler"), _T("--no-filler"), bFiller);
    OPT_BOOL(_T("--enforce-hrd"), _T("--no-enforce-hrd"), bEnforceHRD);
    OPT_BOOL(_T("--aud"), _T("--no-aud"), aud);
    OPT_BOOL(_T("--repeat-headers"), _T("--no-repeat-headers"), repeatHeaders);

    OPT_NUM(_T("--tiles"), tiles);
    OPT_NUM_OPTIONAL(_T("--temporal-layers"), temporalLayers);
    OPT_LST_OPTIONAL(_T("--cdef-mode"), cdefMode, list_av1_cdef_mode);
    if (pParams->screenContentTools) {
        tmp.str(tstring());
        ADD_BOOL(_T("palette-mode"), paletteMode);
        ADD_BOOL(_T("force-integer-mv"), forceIntegerMV);
        if (!tmp.str().empty()) {
            cmd << _T(" --screen-content-tools ") << tmp.str().substr(1);
        } else if (pParams->screenContentTools != encPrmDefault.screenContentTools) {
            cmd << _T(" --screen-content-tools");
        }
    } else if (pParams->screenContentTools != encPrmDefault.screenContentTools) {
        cmd << _T(" --no-screen-content-tools");
    }
    OPT_BOOL_OPTIONAL(_T("--cdf-update"), _T("--no-cdf-update"), cdfUpdate);
    OPT_BOOL_OPTIONAL(_T("--cdf-frame-end-update"), _T("--no-cdf-frame-end-update"), cdfFrameEndUpdate);
    OPT_LST_OPTIONAL(_T("--aq-mode"), aqMode, list_av1_aq_mode);

    if (pParams->codec == RGY_CODEC_H264) {
        OPT_LST_H264(_T("--level"), _T(""), nLevel, list_avc_level);
        OPT_LST_H264(_T("--profile"), _T(""), nProfile, list_avc_profile);
    } else if (pParams->codec == RGY_CODEC_HEVC) {
        OPT_LST_HEVC(_T("--level"), _T(""), nLevel, list_hevc_level);
        OPT_LST_HEVC(_T("--profile"), _T(""), nProfile, list_hevc_profile);
        OPT_LST_HEVC(_T("--tier"), _T(""), nTier, list_hevc_tier);
    } else if (pParams->codec == RGY_CODEC_AV1) {
        OPT_LST_AV1(_T("--level"), _T(""), nLevel, list_av1_level);
        OPT_LST_AV1(_T("--profile"), _T(""), nProfile, list_av1_profile);
    }

    OPT_BOOL(_T("--pe"), _T("--no-pe"), pe);

    if (pParams->pa != encPrmDefault.pa) {
        tmp.str(tstring());
        if (!pParams->pa.enable && save_disabled_prm) {
            tmp << _T(",enable=false");
        }
        if (pParams->pa.enable || save_disabled_prm) {
            if (pParams->pa.sc) {
                ADD_LST(_T("sc"), pa.scSensitivity, list_pa_sc_sensitivity);
            } else if (pParams->pa.sc != encPrmDefault.pa.sc || save_disabled_prm) {
                tmp << _T(",sc=") << get_chr_from_value(list_pa_sc_sensitivity, AMF_PA_SCENE_CHANGE_DETECTION_NONE);
            }
            if (pParams->pa.ss) {
                ADD_LST(_T("ss"), pa.ssSensitivity, list_pa_ss_sensitivity);
            } else if (pParams->pa.ss != encPrmDefault.pa.ss || save_disabled_prm) {
                tmp << _T(",ss=") << get_chr_from_value(list_pa_ss_sensitivity, AMF_PA_STATIC_SCENE_DETECTION_NONE);
            }
            ADD_LST(_T("activity-type"), pa.activityType, list_pa_activity);
            ADD_LST(_T("caq-strength"), pa.CAQStrength, list_pa_caq_strength);
            ADD_NUM(_T("initqpsc"), pa.initQPSC);
            ADD_NUM(_T("fskip-maxqp"), pa.maxQPBeforeForceSkip);
            ADD_BOOL(_T("ltr"), pa.ltrEnable);
            ADD_LST(_T("paq"), pa.PAQMode, list_pa_paq_mode);
            ADD_LST(_T("taq"), pa.TAQMode, list_pa_taq_mode);
            ADD_LST(_T("motion-quality"), pa.motionQualityBoost, list_pa_motion_quality_mode);
            ADD_NUM(_T("lookahead"), pa.lookaheadDepth);
        }
        if (!tmp.str().empty()) {
            cmd << _T(" --pa ") << tmp.str().substr(1);
        } else if (pParams->pa.enable) {
            cmd << _T(" --pa");
        }
    }

    OPT_BOOL(_T("--smart-access-video"), _T("--no-smart-access-video"), smartAccessVideo);
    OPT_BOOL(_T("--multi-instance"), _T("--no-multi-instance"), multiInstance);

    cmd << gen_cmd(&pParams->common, &encPrmDefault.common, save_disabled_prm, disable_flags);

    if (!rgy_disable_gen_cmd(disable_flags, RGYDisableGenCmdFlags::CtrlPrms)) {
        cmd << gen_cmd(&pParams->ctrl, &encPrmDefault.ctrl, save_disabled_prm, disable_flags);
    }

    cmd << gen_cmd(&pParams->vpp, &encPrmDefault.vpp, save_disabled_prm, disable_flags);

    cmd << gen_cmd(&pParams->vppamf, &encPrmDefault.vppamf, save_disabled_prm, disable_flags);

    return cmd.str();
}
#pragma warning (pop)

#undef CMD_PARSE_SET_ERR
