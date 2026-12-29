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

#include "vce_device.h"
#if ENABLE_VAAPI && ENABLE_VULKAN
#include "rgy_gpu_inventory.h"
#endif
#include "vce_amf.h"
#include "vce_util.h"
#include "VideoDecoderUVD.h"
#include "rgy_avutil.h"
#include "rgy_opencl_perf.h"
#include <algorithm>
#include <array>
#include <cstring>

const wchar_t *VCEDevice::CAP_10BITDEPTH = L"CAP_10BITDEPTH";

namespace {

bool clUUIDValid(const std::array<uint8_t, CL_UUID_SIZE_KHR>& uuid) {
    return std::find_if(uuid.begin(), uuid.end(), [](const uint8_t v) { return v != 0; }) != uuid.end();
}

bool getOpenCLDeviceIdentity(std::shared_ptr<RGYLog> log, const int deviceId, std::array<uint8_t, CL_UUID_SIZE_KHR>& uuid, int& devicePciId, tstring& deviceName) {
    RGYOpenCL cl(log);
    auto platforms = cl.getPlatforms("AMD");
    int totalDevices = 0;
    for (auto& platform : platforms) {
        if (platform->createDeviceList(CL_DEVICE_TYPE_GPU) != RGY_ERR_NONE) {
            continue;
        }
        const auto& devices = platform->devs();
        if (deviceId < totalDevices + (int)devices.size()) {
            const auto info = RGYOpenCLDevice(devices[deviceId - totalDevices]).info();
            std::memcpy(uuid.data(), info.uuid, uuid.size());
            devicePciId = info.pcie_id_amd;
            deviceName = char_to_tstring((info.board_name_amd.length() > 0) ? info.board_name_amd : info.name);
            return true;
        }
        totalDevices += (int)devices.size();
    }
    return false;
}

bool useInteropDeviceForOpenCLSelection(const bool interopD3d9, const bool interopD3d11) {
    bool useInteropDevice = false;
#if ENABLE_D3D9
    useInteropDevice |= interopD3d9;
#endif
#if ENABLE_D3D11
    useInteropDevice |= interopD3d11;
#endif
    return useInteropDevice;
}

} // namespace

VCEDevice::VCEDevice(shared_ptr<RGYLog> &log, amf::AMFFactory *factory, amf::AMFTrace *trace) :
    m_log(log),
    m_backend(VCEBackend::AMF),
#if ENABLE_VAAPI
    m_va(),
#endif
    m_id(-1),
    m_devName(),
    m_d3d9interlop(false),
#if ENABLE_D3D9
    m_dx9(),
#endif //#if ENABLE_D3D9
    m_d3d11interlop(false),
#if ENABLE_D3D11
    m_dx11(),
#endif //#if ENABLE_D3D11
    m_vulkaninterlop(RGYParamInitVulkan::Disable),
#if ENABLE_VULKAN
    m_vk(),
#endif
    m_enableAV1HWDec(false),
    m_cl(),
    m_context(),
    m_factory(factory),
    m_trace(trace),
    m_gotCaps(false),
    m_encCaps(),
    m_decCaps() {

}

VCEDevice::~VCEDevice() {
    if (m_context) {
        // AMFが参照するOpenCLとVulkanのデバイスが有効なうちに、コンテキストを終了する。
        PrintMes(RGY_LOG_DEBUG, _T("Closing AMF capabilities...\n"));
        m_filterCaps.clear();
        m_decCaps.clear();
        m_encCaps.clear();
        PrintMes(RGY_LOG_DEBUG, _T("Terminating AMF context...\n"));
        const auto res = m_context->Terminate();
        if (res != AMF_OK) {
            PrintMes(RGY_LOG_DEBUG, _T("AMF context termination returned %s.\n"), AMFRetString(res));
        }
        m_context = nullptr;
        PrintMes(RGY_LOG_DEBUG, _T("Closed AMF context.\n"));
    }
}

#if (ENABLE_PROBE_BUILD || ENABLE_VAAPI) && ENABLE_VULKAN
std::string VCEDevice::vulkanPciBusId() {
#ifdef VK_EXT_PCI_BUS_INFO_EXTENSION_NAME
    if (m_vk.GetPhysicalDevice() != VK_NULL_HANDLE && m_vk.GetVulkan()->vkGetPhysicalDeviceProperties2) {
        uint32_t count = 0;
        auto *vk = m_vk.GetVulkan();
        if (vk->vkEnumerateDeviceExtensionProperties(m_vk.GetPhysicalDevice(), nullptr, &count, nullptr) == VK_SUCCESS) {
            std::vector<VkExtensionProperties> extensions(count);
            if (vk->vkEnumerateDeviceExtensionProperties(m_vk.GetPhysicalDevice(), nullptr, &count, extensions.data()) == VK_SUCCESS
                && std::any_of(extensions.begin(), extensions.end(), [](const auto& ext) {
                    return std::strcmp(ext.extensionName, VK_EXT_PCI_BUS_INFO_EXTENSION_NAME) == 0;
                })) {
                VkPhysicalDevicePCIBusInfoPropertiesEXT pci = { VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PCI_BUS_INFO_PROPERTIES_EXT };
                VkPhysicalDeviceProperties2 properties = { VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2 };
                properties.pNext = &pci;
                vk->vkGetPhysicalDeviceProperties2(m_vk.GetPhysicalDevice(), &properties);
                const auto id = rgy_gpu_inventory::format_pci_bdf(pci.pciDomain, pci.pciBus, pci.pciDevice, pci.pciFunction).value_or(std::string());
                PrintMes(RGY_LOG_DEBUG, _T("PCI bus ID from Vulkan: %s.\n"), char_to_tstring(id).c_str());
                return id;
            }
        }
    }
#endif
    return {};
}
#endif

#if ENABLE_PROBE_BUILD
rgy_probe::Json VCEDevice::probeEncoderCapsFailure(RGY_CODEC codec) const {
    const auto it = m_probeEncoderCapsFailures.find(codec);
    return it == m_probeEncoderCapsFailures.end() ? rgy_probe::Json(nullptr) : it->second;
}

rgy_probe::Json VCEDevice::probeIdentity() {
    rgy_probe::Json device = {
        {"encoder_device_index", m_id}, {"pci_bdf", nullptr}, {"luid", nullptr}, {"drm_render_node", nullptr}
    };
#if ENABLE_VAAPI
    if (m_backend == VCEBackend::VAAPI && m_va) {
        const auto fd = m_va->fd();
        device["pci_bdf"] = rgy_probe::pci_bdf_from_drm_fd(fd);
        device["drm_render_node"] = rgy_probe::drm_render_node_from_fd(fd);
        return device;
    }
#endif
#if ENABLE_D3D11
    if (m_dx11.isValid()) {
        const auto luid = m_dx11.getLUID();
        device["luid"] = rgy_probe::luid_string(luid);
        device["pci_bdf"] = rgy_probe::pci_bdf_from_luid(luid);
    }
#elif ENABLE_VULKAN
    const auto bdf = vulkanPciBusId();
    if (!bdf.empty()) {
        device["pci_bdf"] = bdf;
    }
#endif
    return device;
}
#endif

#if ENABLE_VAAPI
std::string VCEDevice::pciBusId() {
    if (m_backend == VCEBackend::VAAPI) {
        return m_va ? m_va->info().pciBusId : std::string();
    }
#if ENABLE_VULKAN
    if (auto bdf = vulkanPciBusId(); !bdf.empty()) {
        return bdf;
    }
#endif
    // Vulkan で PCI ID が得られない環境では、選択済み OpenCL デバイスの ID を使う。
    if (m_cl && m_cl->platform() && !m_cl->platform()->devs().empty()) {
        const auto id = m_cl->platform()->dev(0).info().topology_amd;
        PrintMes(RGY_LOG_DEBUG, _T("PCI bus ID from OpenCL: %s.\n"), char_to_tstring(id).c_str());
        return id;
    }
    RGYOpenCL cl(m_log);
    const auto selected = selectOpenCLDeviceAMF(cl, m_id, m_d3d9interlop, m_d3d11interlop);
    if (selected.first && selected.second >= 0 && selected.second < (int)selected.first->devs().size()) {
        const auto id = selected.first->dev(selected.second).info().topology_amd;
        PrintMes(RGY_LOG_DEBUG, _T("PCI bus ID from OpenCL probe: %s.\n"), char_to_tstring(id).c_str());
        return id;
    }
    return {};
}

std::map<int, std::string> getAMFDevicePciBusIds(const std::vector<std::unique_ptr<VCEDevice>>& devices) {
    std::map<int, std::string> ids;
    for (const auto& device : devices) {
        const auto pciBusId = device->pciBusId();
        // 1台でも特定できなければ、VA の番号を部分的に AMF に合わせない。
        if (pciBusId.empty()) return {};
        ids.emplace(device->id(), pciBusId);
    }
    return ids;
}

std::map<int, std::string> probeAMFDevicePciBusIds() {
    VCEAMF amfProbe;
    if (amfProbe.initLogLevel(RGY_LOG_QUIET) != RGY_ERR_NONE
        || amfProbe.initAMFFactory(-1) != RGY_ERR_NONE
        || amfProbe.initTracer(RGY_LOG_QUIET) != RGY_ERR_NONE) return {};
    auto devices = amfProbe.createDeviceList(false, false, RGYParamInitVulkan::TargetVendor,
        false, false, false, 1, -1);
    return getAMFDevicePciBusIds(devices);
}
#endif

RGY_ERR VCEDevice::CreateContext() {
    RGY_PROBE(rgy_probe::event("session_open"));
    auto res = m_factory->CreateContext(&m_context);
    if (res != AMF_OK) {
#if ENABLE_PROBE_BUILD
        rgy_probe::remember_failure(rgy_probe::failure("session_open_failed", "AMFFactory::CreateContext",
            static_cast<int>(res), rgy_probe::utf8(AMFRetString(res))));
#endif
        PrintMes(RGY_LOG_ERROR, _T("Failed to CreateContext(): %s.\n"), get_err_mes(err_to_rgy(res)));
        return err_to_rgy(res);
    }
    PrintMes(RGY_LOG_DEBUG, _T("CreateContext() Success.\n"));
    return RGY_ERR_NONE;
}

RGY_ERR VCEDevice::init(const int deviceId, const bool interopD3d9, const bool interopD3d11, const RGYParamInitVulkan interopVulkan, const bool enableOpenCL, const bool enableVppPerfMonitor, const bool enableAV1HWDec, const int openCLBuildThreads, const tstring& clPerfDumpDir, const double clPerfTimelineSec) {
    m_backend = VCEBackend::AMF;
    m_devName = strsprintf(_T("device #%d"), deviceId);
    m_id = deviceId;
    {
        auto err = CreateContext();
        if (err != RGY_ERR_NONE) {
            return err;
        }
    }
    m_d3d9interlop = interopD3d9;
    m_d3d11interlop = interopD3d11;
    m_vulkaninterlop = interopVulkan;
#if ENABLE_VULKAN
    if (interopVulkan != RGYParamInitVulkan::Disable) {
        auto amferr = AMF_OK;
        if (VULKAN_DEFAULT_DEVICE_ONLY) {
            amferr = amf::AMFContext1Ptr(m_context)->InitVulkan(NULL);
        } else {
            amf::AMFContext1Ptr pContext1(m_context);
            amf_size nCount = 0;
            pContext1->GetVulkanDeviceExtensions(&nCount, NULL);
            std::vector<const char*> deviceExtensions;
            if (nCount > 0) { 
                deviceExtensions.resize(nCount);
                pContext1->GetVulkanDeviceExtensions(&nCount, deviceExtensions.data());
            }
            const auto vulkanDeviceId = deviceId;
            PrintMes(RGY_LOG_DEBUG, _T("Initializing Vulkan context for adapter #%d (requested device #%d).\n"), vulkanDeviceId, deviceId);
            RGY_PROBE(rgy_probe::event("open_device"));
            auto err = m_vk.Init(vulkanDeviceId, {}, deviceExtensions, m_log, false, m_context);
            if (err != RGY_ERR_NONE) {
                PrintMes(RGY_LOG_ERROR, _T("Failed to get vulkan device.\n"));
                return RGY_ERR_DEVICE_LOST;
            }
            PrintMes(RGY_LOG_DEBUG, _T("Initialized Vulkan device #%d: %s [vendor=0x%04x, device=0x%04x].\n"),
                vulkanDeviceId,
                char_to_tstring(m_vk.GetDisplayDeviceName()).c_str(),
                m_vk.GetVendorID(),
                m_vk.GetDeviceID());
            if (interopVulkan == RGYParamInitVulkan::TargetVendor && m_vk.GetVendorID() != 0x1002) {
                PrintMes(RGY_LOG_DEBUG, _T("Skipping non-AMD Vulkan adapter #%d.\n"), vulkanDeviceId);
                return RGY_ERR_DEVICE_NOT_FOUND;
            }
            RGY_PROBE(rgy_probe::event("session_open"));
            amferr = amf::AMFContext1Ptr(m_context)->InitVulkan(m_vk.GetAMFDevice());
        }
        if (amferr != AMF_OK) {
#if ENABLE_PROBE_BUILD
            rgy_probe::remember_failure(rgy_probe::failure("session_open_failed", "AMFContext1::InitVulkan",
                static_cast<int>(amferr), rgy_probe::utf8(AMFRetString(amferr))));
#endif
            PrintMes(RGY_LOG_ERROR, _T("Failed to init AMF context by vulkan.\n"));
            return err_to_rgy(amferr);
        }
    }
#endif
#if ENABLE_D3D9
    if (interopD3d9) {
        auto err = m_dx9.Init(true, deviceId, false, 1280, 720, m_log);
        if (err != RGY_ERR_NONE) {
            PrintMes(RGY_LOG_ERROR, _T("Failed to get directX9 device.\n"));
            return RGY_ERR_DEVICE_LOST;
        }
        PrintMes(RGY_LOG_DEBUG, _T("dx9.Init() Success.\n"));

        auto amferr = m_context->InitDX9(m_dx9.GetDevice());
        if (amferr != AMF_OK) {
            PrintMes(RGY_LOG_ERROR, _T("Failed to init AMF context by directX9.\n"));
            return err_to_rgy(amferr);
        }
        PrintMes(RGY_LOG_DEBUG, _T("init AMF context by directX9: Success.\n"));
    }
#endif //#if ENABLE_D3D9
#if ENABLE_D3D11
    if (interopD3d11 || !interopD3d9) {
        RGY_PROBE(rgy_probe::event("open_device"));
        auto err = m_dx11.Init(deviceId, m_log);
        if (err != RGY_ERR_NONE) {
            PrintMes(RGY_LOG_ERROR, _T("Failed to get directX11 device.\n"));
            return RGY_ERR_DEVICE_LOST;
        }
        PrintMes(RGY_LOG_DEBUG, _T("dx11.Init() Success.\n"));

        RGY_PROBE(rgy_probe::event("session_open"));
        auto amferr = m_context->InitDX11(m_dx11.GetDevice());
        if (amferr != AMF_OK) {
#if ENABLE_PROBE_BUILD
            rgy_probe::remember_failure(rgy_probe::failure("session_open_failed", "AMFContext::InitDX11",
                static_cast<int>(amferr), rgy_probe::utf8(AMFRetString(amferr))));
#endif
            PrintMes(RGY_LOG_ERROR, _T("Failed to init AMF context by directX11.\n"));
            return err_to_rgy(amferr);
        }
        PrintMes(RGY_LOG_DEBUG, _T("init AMF context by directX11: Success.\n"));
        
        auto info = m_dx11.getDeviceInfo();
        if (info) {
            PrintMes(RGY_LOG_DEBUG, _T("Device %s [ID:0x%04x], driver version: %s, driver date %s.\n"),
                wstring_to_tstring(info->name).c_str(),
                info->deviceID,
                wstring_to_tstring(info->DriverVersion).c_str(),
                wstring_to_tstring(info->DriverDate).c_str());
        }
    }
#endif //#if ENABLE_D3D11

    if (enableOpenCL) {
        const auto openclerr = initOpenCLContext(deviceId, interopD3d9, interopD3d11, enableVppPerfMonitor, openCLBuildThreads, clPerfDumpDir, clPerfTimelineSec);
        //OpenCLの初期化に失敗してもOpenCL無効のまま処理を継続してみる
        if (openclerr != RGY_ERR_NONE) {
            const auto openclDLLCheck = checkOpenCLDLL();
            PrintMes(RGY_LOG_WARN, _T("OpenCL dll check...\n"));
            PrintMes(RGY_LOG_WARN, openclDLLCheck);
        }
    }
    m_enableAV1HWDec = enableAV1HWDec;
    m_devName = getGPUInfo();
    return RGY_ERR_NONE;
}

#if ENABLE_VAAPI
RGY_ERR VCEDevice::initVA(const VCEVADeviceInfo& info, const bool enableOpenCL, const bool enableVppPerfMonitor, const int openCLBuildThreads, const tstring& clPerfDumpDir, const double clPerfTimelineSec) {
    m_backend = VCEBackend::VAAPI;
    m_id = info.id;
    m_devName = info.name;
    m_va = std::make_unique<VCEDeviceVA>();
    RGY_PROBE(rgy_probe::event("open_device"));
    const auto openStatus = m_va->open(info, m_log);
    if (openStatus != RGY_ERR_NONE) {
        return openStatus;
    }
    if (enableOpenCL) {
        const auto openclerr = initOpenCLContext(info.id, false, false, enableVppPerfMonitor, openCLBuildThreads, clPerfDumpDir, clPerfTimelineSec);
        if (openclerr != RGY_ERR_NONE) {
            PrintMes(RGY_LOG_WARN, _T("OpenCL is disabled for VA-API device #%d; continuing without OpenCL.\n"), info.id);
        }
    }
    m_devName = getGPUInfo();
    return RGY_ERR_NONE;
}
#endif

RGY_ERR VCEDevice::initOpenCLContext(const int deviceId, const bool interopD3d9, const bool interopD3d11, const bool enableVppPerfMonitor, const int openCLBuildThreads, const tstring& clPerfDumpDir, const double clPerfTimelineSec) {
    const auto loglevelOpenCLError = RGY_LOG_WARN;
    RGYOpenCL cl(m_log);
    auto selectedDevice = std::pair<std::shared_ptr<RGYOpenCLPlatform>, int>();
#if ENABLE_VAAPI
    if (m_backend == VCEBackend::VAAPI) {
        selectedDevice = selectOpenCLDeviceVA(cl, deviceId);
    }
#endif
    if (m_backend != VCEBackend::VAAPI) {
        selectedDevice = selectOpenCLDeviceAMF(cl, deviceId, interopD3d9, interopD3d11);
    }
    auto selectedPlatform = selectedDevice.first;
    const auto selectCLDevice = selectedDevice.second;
    if (!selectedPlatform) {
        return RGY_ERR_DEVICE_LOST;
    }
    const auto selectedCLDeviceId = selectedPlatform->devs()[selectCLDevice];
    selectedPlatform->setDev(selectedCLDeviceId,
#if ENABLE_D3D9
        (interopD3d9) ? m_dx9.GetDevice() :
#endif //#if ENABLE_D3D9
        nullptr,
#if ENABLE_D3D11
        (interopD3d11) ? m_dx11.GetDevice() :
#endif //#if ENABLE_D3D11
        nullptr);

    m_cl = std::make_shared<RGYOpenCLContext>(selectedPlatform, openCLBuildThreads, m_log);
    const bool enableProfiling = enableVppPerfMonitor || !clPerfDumpDir.empty();
    if (m_cl->createContext(enableProfiling ? CL_QUEUE_PROFILING_ENABLE : 0) != CL_SUCCESS) {
        PrintMes(loglevelOpenCLError, _T("Failed to create OpenCL context.\n"));
        return RGY_ERR_UNKNOWN;
    }
    if (!clPerfDumpDir.empty()) {
        RGYOpenCLPerfCollector::instance().enable(clPerfDumpDir);
        PrintMes(RGY_LOG_DEBUG, _T("OpenCL perf collector enabled: %s\n"), clPerfDumpDir.c_str());
        if (clPerfTimelineSec != 0.0) {
            const uint64_t window_ns = (clPerfTimelineSec < 0.0) ? 0
                : (uint64_t)(clPerfTimelineSec * 1e9);
            // setDev後にdevs()は選択済み1件のみになるため、退避しておいたIDを渡す。
            RGYOpenCLPerfCollector::instance().enableTimeline(window_ns, selectedCLDeviceId);
            PrintMes(RGY_LOG_DEBUG, _T("OpenCL perf timeline enabled: %.1f sec\n"), clPerfTimelineSec);
        }
    }
    if (m_log && RGY_LOG_DEBUG >= m_log->getLogLevel(RGY_LOGT_DEV)) {
        PrintMes(RGY_LOG_DEBUG, _T("Created OpenCL context.\n"));
        PrintMes(RGY_LOG_DEBUG, _T("Selected OpenCL device...\n%s\n"), m_cl->platform()->dev(0).infostr().c_str());
    }

    if (m_backend == VCEBackend::AMF) {
        auto amferr = m_context->InitOpenCL(m_cl->queue().get());
        if (amferr != AMF_OK) {
            PrintMes(loglevelOpenCLError, _T("Failed to init AMF context by OpenCL.\n"));
            m_cl.reset();
            return err_to_rgy(amferr);
        }
    }
    return RGY_ERR_NONE;
}

std::pair<std::shared_ptr<RGYOpenCLPlatform>, int> VCEDevice::selectOpenCLDeviceAMF(RGYOpenCL& cl, const int deviceId, const bool interopD3d9, const bool interopD3d11) {
    const auto loglevelOpenCLError = RGY_LOG_WARN;
    auto platforms = cl.getPlatforms("AMD");
    if (platforms.size() == 0) {
        PrintMes(RGY_LOG_WARN, _T("Failed to find AMD OpenCL platforms.\n"));
        return {};
    }
    int totalDevices = 0;
    int selectCLDevice = 0;
    std::shared_ptr<RGYOpenCLPlatform> selectedPlatform;
#if ENABLE_VULKAN
    const bool matchOpenCLToVulkan = !useInteropDeviceForOpenCLSelection(interopD3d9, interopD3d11)
        && m_vulkaninterlop != RGYParamInitVulkan::Disable
        && m_vk.GetDevice() != VK_NULL_HANDLE;
    std::array<uint8_t, CL_UUID_SIZE_KHR> vulkanUUID = {};
    if (matchOpenCLToVulkan) {
        std::memcpy(vulkanUUID.data(), m_vk.GetUUID(), std::min<size_t>(vulkanUUID.size(), VK_UUID_SIZE));
    }
#endif
    const bool multiPlatform = platforms.size() > 1;
    bool usedInteropDeviceList = false;
    for (size_t ip = 0; ip < platforms.size(); ip++) {
        auto& platform = platforms[ip];
        const bool tryNextPlatformOnInteropFail = multiPlatform && (ip + 1 < platforms.size());
        PrintMes(RGY_LOG_DEBUG, _T("Checking platform %s...\n"), char_to_tstring(platform->info().name).c_str());
        usedInteropDeviceList = false;
#if ENABLE_D3D9
        if (interopD3d9) {
            // 複数のAMD OpenCL platformがある場合、D3D9デバイスと対応しないplatformでは失敗しうるため次を試す
            if (platform->createDeviceListD3D9(CL_DEVICE_TYPE_GPU, (void *)m_dx9.GetDevice(), tryNextPlatformOnInteropFail) != RGY_ERR_NONE || platform->devs().size() == 0) {
                PrintMes(tryNextPlatformOnInteropFail ? RGY_LOG_DEBUG : loglevelOpenCLError, _T("Failed to find d3d9 device on platform %s.\n"), char_to_tstring(platform->info().name).c_str());
                if (tryNextPlatformOnInteropFail) {
                    continue;
                }
                return {};
            }
            usedInteropDeviceList = true;
        } else
#endif //#if ENABLE_D3D9
#if ENABLE_D3D11
            if (interopD3d11 || !interopD3d9) {
                // 複数のAMD OpenCL platformがある場合、D3D11デバイスと対応しないplatformでは失敗しうるため次を試す
                if (platform->createDeviceListD3D11(CL_DEVICE_TYPE_GPU, (void *)m_dx11.GetDevice(), tryNextPlatformOnInteropFail) != RGY_ERR_NONE || platform->devs().size() == 0) {
                    PrintMes(tryNextPlatformOnInteropFail ? RGY_LOG_DEBUG : loglevelOpenCLError, _T("Failed to find d3d11 device on platform %s.\n"), char_to_tstring(platform->info().name).c_str());
                    if (tryNextPlatformOnInteropFail) {
                        continue;
                    }
                    return {};
                }
                usedInteropDeviceList = true;
            } else
#endif //#if ENABLE_D3D11
            {
                auto ret = platform->createDeviceList(CL_DEVICE_TYPE_GPU);
                if (ret != RGY_ERR_NONE || platform->devs().size() == 0) {
                    if (ret == RGY_ERR_DEVICE_NOT_FOUND) {
                        PrintMes(RGY_LOG_INFO, _T("GPU device not found on platform %s.\n"), char_to_tstring(platform->info().name).c_str());
                        continue;
                    }
                    PrintMes(loglevelOpenCLError, _T("Failed to find gpu device.\n"));
                    return {};
                }
            }
            auto devices = platform->devs();
#if ENABLE_VULKAN
            if (matchOpenCLToVulkan) {
                for (int idev = 0; idev < (int)devices.size(); idev++) {
                    const auto info = RGYOpenCLDevice(devices[idev]).info();
                    if ((clUUIDValid(vulkanUUID) && std::memcmp(info.uuid, vulkanUUID.data(), vulkanUUID.size()) == 0)
                        || (m_vk.GetDeviceID() != 0 && info.pcie_id_amd == (int)m_vk.GetDeviceID())) {
                        selectCLDevice = idev;
                        selectedPlatform = platform;
                        break;
                    }
                }
                if (selectedPlatform) {
                    break;
                }
                continue;
            }
#endif
            // D3D11/D3D9 interopで得たデバイスリストは対象GPUのみなので常にindex 0
            selectCLDevice = (usedInteropDeviceList || useInteropDeviceForOpenCLSelection(interopD3d9, interopD3d11))
                ? 0 : deviceId - totalDevices;
            totalDevices += (int)devices.size();
            if (selectCLDevice < (int)devices.size()) {
                selectedPlatform = platform;
                break;
            }
            PrintMes(RGY_LOG_DEBUG, _T("Target device #%d not found in platform %s.\n"), deviceId, char_to_tstring(platform->info().name).c_str());
    }
    if (!selectedPlatform) {
        PrintMes(loglevelOpenCLError, _T("Failed to find OpenCL device #%d.\n"), deviceId);
        return {};
    }
    return { selectedPlatform, selectCLDevice };
}

#if ENABLE_VAAPI
std::pair<std::shared_ptr<RGYOpenCLPlatform>, int> VCEDevice::selectOpenCLDeviceVA(RGYOpenCL& cl, const int deviceId) {
    const auto& pciBusId = m_va->info().pciBusId;
    if (pciBusId.empty()) {
        PrintMes(RGY_LOG_WARN, _T("VA-API device #%d has no PCI bus ID; OpenCL is disabled.\n"), deviceId);
        return {};
    }
    const auto platforms = cl.getPlatforms(nullptr);
    for (const auto preferAMD : { true, false }) {
        for (auto& platform : platforms) {
            const bool isAMD = platform->isVendor("AMD");
            const bool isRusticl = platform->info().name.find("rusticl") != std::string::npos;
            if (preferAMD ? !isAMD : !isRusticl) continue;
            if (isRusticl) {
                // rusticl は RUSTICL_ENABLE でドライバを有効にしないと GPU のデバイスが0個になり、
                // createDeviceList() が ERROR を出してしまう。ここで先に数えて、ヒント付きの WARN にする
                cl_uint deviceCount = 0;
                if (clGetDeviceIDs(platform->get(), CL_DEVICE_TYPE_GPU, 0, nullptr, &deviceCount) != CL_SUCCESS || deviceCount == 0) {
                    PrintMes(RGY_LOG_WARN, _T("OpenCL platform %s has no GPU device; set RUSTICL_ENABLE=radeonsi to use it.\n"), char_to_tstring(platform->info().name).c_str());
                    continue;
                }
            }
            if (platform->createDeviceList(CL_DEVICE_TYPE_GPU) != RGY_ERR_NONE) continue;
            const auto devices = platform->devs();
            for (int idev = 0; idev < (int)devices.size(); idev++) {
                const auto info = RGYOpenCLDevice(devices[idev]).info();
                if (info.topology_amd == pciBusId) {
                    PrintMes(RGY_LOG_INFO, _T("Using OpenCL platform %s for VA-API device #%d.\n"), char_to_tstring(platform->info().name).c_str(), deviceId);
                    return { platform, idev };
                }
            }
        }
    }
    PrintMes(RGY_LOG_WARN, _T("Could not match VA-API PCI bus ID %s to an OpenCL device; OpenCL is disabled.\n"), char_to_tstring(pciBusId).c_str());
    return {};
}
#endif

void VCEDevice::getAllCaps() {
    if (m_backend == VCEBackend::VAAPI) return;
    //エンコーダの情報
    for (int i = 0; list_codec[i].desc; i++) {
        const auto codec = (RGY_CODEC)list_codec[i].value;
        getEncCaps(codec);
    }
    //デコーダの情報
    for (size_t i = 0; i < _countof(HW_DECODE_LIST); i++) {
        const auto codec = HW_DECODE_LIST[i].rgy_codec;
        getDecCaps(codec);
    }
    //フィルタの情報
    for (auto& filter : { AMFVideoConverter, AMFPreProcessing, AMFHQScaler, AMFVQEnhancer, AMFPreAnalysis }) {
        getFilterCaps(filter);
    }
}

amf::AMFCapsPtr VCEDevice::getEncCapsImpl(AMF_RESULT& initRes, RGY_CODEC codec, bool for10bit, bool useInit) {
    if (m_backend == VCEBackend::VAAPI) return nullptr;
#if ENABLE_PROBE_BUILD
    rgy_probe::event("encoder_init");
    const auto saveFailure = [this, codec](const char *api, AMF_RESULT error) {
        const bool unsupported = error == AMF_CODEC_NOT_SUPPORTED || error == AMF_NOT_SUPPORTED;
        m_probeEncoderCapsFailures[codec] = rgy_probe::failure(unsupported ? "unsupported_codec" : "encoder_init_failed",
            api, static_cast<int>(error), rgy_probe::utf8(AMFRetString(error)));
    };
#endif
    initRes = AMF_OK;
    useInit |= for10bit; //10bitが可能かをチェックするには、P010で初期化してみる必要がある
    PrintMes(RGY_LOG_DEBUG, _T("Getting caps for %s%s encoding.\n"), codec_rgy_to_enc(codec), (for10bit) ? _T(" 10bit") : _T(""));
    amf::AMFComponentPtr p_encoder;
    amf::AMFContextPtr activeContext = m_context;
    auto ret = m_factory->CreateComponent(activeContext, codec_rgy_to_enc(codec), &p_encoder);
#if ENABLE_VULKAN
    amf::AMFContextPtr fallbackContext;
    if (ret != AMF_OK && m_vulkaninterlop != RGYParamInitVulkan::Disable) {
        if (m_factory->CreateContext(&fallbackContext) == AMF_OK) {
            auto fallbackInit = amf::AMFContext1Ptr(fallbackContext)->InitVulkan(m_vk.GetAMFDevice());
            if (fallbackInit == AMF_OK) {
                ret = m_factory->CreateComponent(fallbackContext, codec_rgy_to_enc(codec), &p_encoder);
                if (ret == AMF_OK) {
                    activeContext = fallbackContext;
                    PrintMes(RGY_LOG_DEBUG, _T("Created component for %s%s encoding using Vulkan-only fallback context.\n"), codec_rgy_to_enc(codec), (for10bit) ? _T(" 10bit") : _T(""));
                }
            }
        }
    }
#endif
    if (ret != AMF_OK) {
        initRes = ret;
        RGY_PROBE(saveFailure("AMFFactory::CreateComponent", ret));
        PrintMes(RGY_LOG_DEBUG, _T("Failed to create component for %s%s encoding.\n"), codec_rgy_to_enc(codec), (for10bit) ? _T(" 10bit") : _T(""));
        return nullptr;
    }
    if (activeContext == m_context) {
        PrintMes(RGY_LOG_DEBUG, _T("Created component for %s%s encoding.\n"), codec_rgy_to_enc(codec), (for10bit) ? _T(" 10bit") : _T(""));
    }
    amf::AMFCapsPtr encoderCaps;
    try {
        if (useInit) {
            const int dummy_width = 1920;
            const int dummy_height = 1080;

            AMFParams params;
            params.SetParamTypeCodec(codec);
            params.SetParam(VCE_PARAM_KEY_INPUT_WIDTH, dummy_width);
            params.SetParam(VCE_PARAM_KEY_INPUT_HEIGHT, dummy_height);
            params.SetParam(VCE_PARAM_KEY_OUTPUT_WIDTH, dummy_width);
            params.SetParam(VCE_PARAM_KEY_OUTPUT_HEIGHT, dummy_height);
            params.SetParam(AMF_PARAM_FRAMESIZE(codec), AMFConstructSize(dummy_width, dummy_height));
            params.SetParam(AMF_PARAM_FRAMERATE(codec), AMFConstructRate(30, 1));
            params.SetParam(AMF_PARAM_COLOR_BIT_DEPTH(codec), (amf_int64)10);
            if (codec == RGY_CODEC_AV1) {
                //これをいれないと、1920x1080などの解像度が正常に扱えない
                params.SetParam(AMF_VIDEO_ENCODER_AV1_ALIGNMENT_MODE, (amf_int64)AMF_VIDEO_ENCODER_AV1_ALIGNMENT_MODE_NO_RESTRICTIONS);
            }

            // Usage is preset that will set many parameters
            params.Apply(p_encoder, AMF_PARAM_ENCODER_USAGE);
            // override some usage parameters
            params.Apply(p_encoder, AMF_PARAM_STATIC);
            initRes = p_encoder->Init((for10bit) ? amf::AMF_SURFACE_P010 : amf::AMF_SURFACE_NV12, dummy_width, dummy_height);
            if (initRes != AMF_OK) {
                RGY_PROBE(saveFailure("AMFComponent::Init", initRes));
                PrintMes(RGY_LOG_DEBUG, _T("Failed to init component for %s%s encoding.\n"), codec_rgy_to_enc(codec), (for10bit) ? _T(" 10bit") : _T(""));
                return nullptr;
            }
            PrintMes(RGY_LOG_DEBUG, _T("Initialized component for %s%s encoding.\n"), codec_rgy_to_enc(codec), (for10bit) ? _T(" 10bit") : _T(""));
        }
        ret = p_encoder->GetCaps(&encoderCaps);
        if (ret != AMF_OK) {
            initRes = ret;
            RGY_PROBE(saveFailure("AMFComponent::GetCaps", ret));
            PrintMes(RGY_LOG_DEBUG, _T("Failed to get caps for %s%s encoding.\n"), codec_rgy_to_enc(codec), (for10bit) ? _T(" 10bit") : _T(""));
        }
        PrintMes(RGY_LOG_DEBUG, _T("Got caps for %s%sencoding.\n"), codec_rgy_to_enc(codec), (for10bit) ? _T(" 10bit") : _T(""));
    } catch (...) {
        initRes = AMF_FAIL;
        PrintMes(RGY_LOG_WARN, _T("Crushed while getting caps for %s%s encoding (init=%s).\n"), codec_rgy_to_enc(codec), (for10bit) ? _T(" 10bit") : _T(""), (useInit) ? _T("true") : _T("false"));
    }
    return encoderCaps;
}

amf::AMFCapsPtr VCEDevice::getEncCaps(RGY_CODEC codec, bool for10bit) {
    AMF_RESULT initResDummy = AMF_OK;
    return getEncCapsImpl(initResDummy, codec, for10bit, false);
}

amf::AMFCapsPtr VCEDevice::getEncCapsWithInit(AMF_RESULT& initRes, RGY_CODEC codec, bool for10bit) {
    return getEncCapsImpl(initRes, codec, for10bit, true);
}

amf::AMFCapsPtr VCEDevice::getEncCaps(RGY_CODEC codec) {
    if (m_encCaps.count(codec) == 0) {
        m_encCaps[codec] = amf::AMFCapsPtr();
        amf::AMFCapsPtr encoderCaps = getEncCaps(codec, false);
        if (encoderCaps == nullptr) {
            // ダメだったらuseInit=trueで再試行
            AMF_RESULT initResDummy = AMF_OK;
            encoderCaps = getEncCapsWithInit(initResDummy, codec, false);
        }
        if (encoderCaps != nullptr && (codec == RGY_CODEC_HEVC || codec == RGY_CODEC_AV1)) {
            encoderCaps->SetProperty(CAP_10BITDEPTH, false);
            AMF_RESULT initResDummy = AMF_OK;
            amf::AMFCapsPtr encoderCaps10bit = getEncCapsWithInit(initResDummy, codec, true);
            if (initResDummy == AMF_OK || encoderCaps10bit != nullptr) {
                encoderCaps->SetProperty(CAP_10BITDEPTH, true);
            }
        }
        m_encCaps[codec] = encoderCaps;
    }
    return m_encCaps[codec];
}

amf::AMFCapsPtr VCEDevice::getDecCaps(RGY_CODEC codec) {
    if (m_backend == VCEBackend::VAAPI) return nullptr;
    if (m_decCaps.count(codec) == 0) {
        const auto codec_uvd_name = codec_rgy_to_dec(codec);
        m_decCaps[codec] = amf::AMFCapsPtr();
        if (codec_uvd_name != nullptr && (codec != RGY_CODEC_AV1 || m_enableAV1HWDec)) { // AV1 decodeはうまく動作しないので無効化し、swデコーダを使用するようにする
            amf::AMFCapsPtr decodeCaps;
            amf::AMFComponentPtr p_decode;
            if (m_factory->CreateComponent(m_context, codec_uvd_name, &p_decode) == AMF_OK
                && p_decode->GetCaps(&decodeCaps) == AMF_OK) {
                // 10bit深度のサポートのチェック
                decodeCaps->SetProperty(CAP_10BITDEPTH, false);
                const auto codec_uvd_10bit_name = codec_rgy_to_dec_10bit(codec);
                if (codec_uvd_10bit_name != nullptr) {
                    amf::AMFCapsPtr decodeCaps10bit;
                    amf::AMFComponentPtr p_decode10bit;
                    if (m_factory->CreateComponent(m_context, codec_uvd_10bit_name, &p_decode10bit) == AMF_OK
                        && p_decode10bit->GetCaps(&decodeCaps10bit) == AMF_OK) {
                        decodeCaps->SetProperty(CAP_10BITDEPTH, true);
                        p_decode10bit->Terminate();
                    }
                }
                m_decCaps[codec] = decodeCaps;
                p_decode->Terminate();
            }
        }
    }
    return m_decCaps[codec];
}

amf::AMFCapsPtr VCEDevice::getFilterCaps(const std::wstring& filter) {
    if (m_backend == VCEBackend::VAAPI) return nullptr;
    amf::AMFComponentPtr p_filter;
    amf::AMFCapsPtr caps;
    if (m_factory->CreateComponent(m_context, filter.c_str(), &p_filter) == AMF_OK
        && p_filter->GetCaps(&caps) == AMF_OK) {
        p_filter->Terminate();
        m_filterCaps[filter] = caps;
    }
    return m_filterCaps[filter];
}

std::vector<RGY_CSP> VCEDevice::getIOCspSupport(amf::AMFIOCapsPtr& ioCaps) const {
    std::vector<RGY_CSP> csps;
    const auto numOfFormats = ioCaps->GetNumOfFormats();
    for (int ifmt = 0; ifmt < numOfFormats; ifmt++) {
        amf::AMF_SURFACE_FORMAT format = amf::AMF_SURFACE_UNKNOWN;
        amf_bool native = false;
        if (ioCaps->GetFormatAt(ifmt, &format, &native) == AMF_OK && native) {
            auto csp = csp_enc_to_rgy(format);
            if (csp != RGY_CSP_NA) {
                csps.push_back(csp);
            }
        }
    }
    return csps;
}

tstring VCEDevice::QueryIOCaps(amf::AMFIOCapsPtr& ioCaps) {
    tstring str;
    bool result = true;
    if (ioCaps != NULL) {
        amf_int32 minWidth, maxWidth;
        ioCaps->GetWidthRange(&minWidth, &maxWidth);
        str += strsprintf(_T("Width:       %d - %d\n"), minWidth, maxWidth);

        amf_int32 minHeight, maxHeight;
        ioCaps->GetHeightRange(&minHeight, &maxHeight);
        str += strsprintf(_T("Height:      %d - %d\n"), minHeight, maxHeight);

        amf_int32 vertAlign = ioCaps->GetVertAlign();
        str += strsprintf(_T("alignment:   %d\n"), vertAlign);

        amf_bool interlacedSupport = ioCaps->IsInterlacedSupported();
        str += strsprintf(_T("Interlace:   %s\n"), interlacedSupport ? _T("yes") : _T("no"));

        amf_int32 numOfFormats = ioCaps->GetNumOfFormats();
        str += _T("pix format:  ");
        for (amf_int32 i = 0; i < numOfFormats; i++) {
            amf::AMF_SURFACE_FORMAT format = amf::AMF_SURFACE_UNKNOWN;
            amf_bool native = false;
            if (ioCaps->GetFormatAt(i, &format, &native) == AMF_OK) {
                if (i) str += _T(", ");
                str += wstring_to_tstring(m_trace->SurfaceGetFormatName(format)) + strsprintf(_T("[%d]"), (int)format) + ((native) ? _T("(native)") : _T(""));
            }
        }
        str += _T("\n");

        if (result == true) {
            amf_int32 numOfMemTypes = ioCaps->GetNumOfMemoryTypes();
            str += _T("memory type: ");
            for (amf_int32 i = 0; i < numOfMemTypes; i++) {
                amf::AMF_MEMORY_TYPE memType = amf::AMF_MEMORY_UNKNOWN;
                amf_bool native = false;
                if (ioCaps->GetMemoryTypeAt(i, &memType, &native) == AMF_OK) {
                    if (i) str += _T(", ");
                    str += wstring_to_tstring(m_trace->GetMemoryTypeName(memType)) + ((native) ? _T("(native)") : _T(""));
                }
            }
        }
        str += _T("\n");
    } else {
        str += _T("failed to get io capability\n");
    }
    return str;
}

tstring VCEDevice::QueryInputCaps(RGY_CODEC codec, amf::AMFCapsPtr& caps) {
    tstring str;
    if (caps == NULL) {
        str += _T("failed to get input capability\n");
    }
    str += strsprintf(_T("\n%s input:\n"), CodecToStr(codec).c_str());
    amf::AMFIOCapsPtr inputCaps;
    if (caps->GetInputCaps(&inputCaps) == AMF_OK) {
        str += QueryIOCaps(inputCaps);
    }
    return str;
}

tstring VCEDevice::QueryOutputCaps(RGY_CODEC codec, amf::AMFCapsPtr& caps) {
    tstring str;
    if (caps == NULL) {
        str += _T("failed to get output capability\n");
    }

    str += strsprintf(_T("\n%s output:\n"), CodecToStr(codec).c_str());
    amf::AMFIOCapsPtr outputCaps;
    if (caps->GetOutputCaps(&outputCaps) == AMF_OK) {
        str += QueryIOCaps(outputCaps);
    }
    return str;
}

tstring VCEDevice::QueryIOCaps(RGY_CODEC codec, amf::AMFCapsPtr& caps) {
    return QueryInputCaps(codec, caps) + QueryOutputCaps(codec, caps);
}

tstring VCEDevice::QueryEncCaps(RGY_CODEC codec, amf::AMFCapsPtr& encoderCaps) {
    tstring str;
    if (encoderCaps == NULL) {
        str += _T("failed to get encoder capability\n");
    }

    bool Support10bitDepth = false;
    if (encoderCaps->GetProperty(CAP_10BITDEPTH, &Support10bitDepth) == AMF_OK) {
        str += strsprintf(_T("10bit depth:     %s\n"), (Support10bitDepth) ? _T("yes") : _T("no"));
    }

    amf::AMF_ACCELERATION_TYPE accelType = encoderCaps->GetAccelerationType();
    str += _T("acceleration:    ") + AccelTypeToString(accelType) + _T("\n");

    amf_uint32 maxProfile = 0;
    encoderCaps->GetProperty(AMF_PARAM_CAP_MAX_PROFILE(codec), &maxProfile);
    auto profile_desc = get_cx_desc(get_profile_list(codec), maxProfile);
    str += _T("max profile:     ") + tstring(profile_desc ? profile_desc : _T("unknown")) + _T("\n");

    amf_uint32 maxLevel = 0;
    encoderCaps->GetProperty(AMF_PARAM_CAP_MAX_LEVEL(codec), &maxLevel);
    auto level_desc = get_cx_desc(get_profile_list(codec), maxLevel);
    str += _T("max level:       ") + tstring(level_desc ? level_desc : _T("unknown")) + _T("\n");

    amf_uint32 maxBitrate = 0;
    encoderCaps->GetProperty(AMF_PARAM_CAP_MAX_BITRATE(codec), &maxBitrate);
    str += strsprintf(_T("max bitrate:     %d kbps\n"), maxBitrate / 1000);

    if (codec == RGY_CODEC_H264 || codec == RGY_CODEC_HEVC) {
        amf_uint32 maxRef = 0, minRef = 0;
        encoderCaps->GetProperty(AMF_PARAM_CAP_MIN_REFERENCE_FRAMES(codec), &minRef);
        encoderCaps->GetProperty(AMF_PARAM_CAP_MAX_REFERENCE_FRAMES(codec), &maxRef);
        str += strsprintf(_T("ref frames:      %d-%d\n"), minRef, maxRef);
    }

    if (codec == RGY_CODEC_H264) {
        //amf_uint32 maxTemporalLayers = 0;
        //encoderCaps->GetProperty(AMF_VIDEO_ENCODER_CAP_MAX_TEMPORAL_LAYERS, &maxTemporalLayers);
        //str += strsprintf(_T("max temp layers:  %d\n"), maxTemporalLayers);

        bool bBPictureSupported = false;
        encoderCaps->GetProperty(AMF_VIDEO_ENCODER_CAP_BFRAMES, &bBPictureSupported);
        str += strsprintf(_T("Bframe support:  %s\n"), (bBPictureSupported) ? _T("yes") : _T("no"));

        amf_uint32 NumOfHWInstances = 0;
        encoderCaps->GetProperty(AMF_VIDEO_ENCODER_CAP_NUM_OF_HW_INSTANCES, &NumOfHWInstances);
        str += strsprintf(_T("HW instances:    %d\n"), NumOfHWInstances);
    } else if (codec == RGY_CODEC_HEVC) {
        //いまは特になし
    } else if (codec == RGY_CODEC_AV1) {
        amf_uint32 maxTemporalLayers = 0;
        encoderCaps->GetProperty(AMF_VIDEO_ENCODER_AV1_CAP_MAX_NUM_TEMPORAL_LAYERS, &maxTemporalLayers);
        str += strsprintf(_T("Temporal layers: %d\n"), maxTemporalLayers);

        bool bBPictureSupported = false;
        encoderCaps->GetProperty(AMF_VIDEO_ENCODER_AV1_CAP_BFRAMES, &bBPictureSupported);
        str += strsprintf(_T("Bframe support:  %s\n"), (bBPictureSupported) ? _T("yes") : _T("no"));
    }

    amf_bool preAnalysis = 0;
    encoderCaps->GetProperty(AMF_PARAM_CAP_PRE_ANALYSIS(codec), &preAnalysis);
    str += strsprintf(_T("pre analysis:    %s\n"), (preAnalysis) ? _T("yes") : _T("no"));

    amf_uint32 maxNumOfStreams = 0;
    encoderCaps->GetProperty(AMF_PARAM_CAP_NUM_OF_STREAMS(codec), &maxNumOfStreams);
    str += strsprintf(_T("max streams:     %d\n"), maxNumOfStreams);

    //amf_uint32 throughputMax = 0;
    //encoderCaps->GetProperty(AMF_PARAM_CAP_MAX_THROUGHPUT(codec), &throughputMax);
    //str += strsprintf(_T("max throughput:    %d 16x16MB\n"), throughputMax);

    //amf_uint32 throughputRequested = 0;
    //encoderCaps->GetProperty(AMF_PARAM_CAP_REQUESTED_THROUGHPUT(codec), &throughputRequested);
    //str += strsprintf(_T("requested throughput:    %d 16x16 MB\n"), throughputRequested);

    bool queryTimeout = false;
    encoderCaps->GetProperty(AMF_PARAM_CAPS_QUERY_TIMEOUT_SUPPORT(codec), &queryTimeout);
    str += strsprintf(_T("timeout support: %s\n"), (queryTimeout) ? _T("yes") : _T("no"));

    bool smartAccessVideo = false;
    encoderCaps->GetProperty(AMF_PARAM_CAP_SUPPORT_SMART_ACCESS_VIDEO(codec), &smartAccessVideo);
    str += strsprintf(_T("smart access:    %s\n"), (smartAccessVideo) ? _T("yes") : _T("no"));

    str += QueryIOCaps(codec, encoderCaps);

    return str;
}

tstring VCEDevice::QueryDecCaps(RGY_CODEC codec, amf::AMFCapsPtr& decoderCaps) {
    tstring str;
    if (decoderCaps == NULL) {
        str += _T("failed to get decoder capability\n");
    }

    bool Support10bitDepth = false;
    if (decoderCaps->GetProperty(CAP_10BITDEPTH, &Support10bitDepth) == AMF_OK) {
        str += strsprintf(_T("10bit depth:     %s\n"), (Support10bitDepth) ? _T("yes") : _T("no"));
    }

    amf::AMF_ACCELERATION_TYPE accelType = decoderCaps->GetAccelerationType();
    str += _T("acceleration:    ") + AccelTypeToString(accelType) + _T("\n");

    amf_uint32 maxNumOfStreams = 0;
    decoderCaps->GetProperty(AMF_PARAM_CAP_NUM_OF_STREAMS(codec), &maxNumOfStreams);
    str += strsprintf(_T("max streams:     %d\n"), maxNumOfStreams);

    //amf_uint32 throughputMax = 0;
    //encoderCaps->GetProperty(AMF_PARAM_CAP_MAX_THROUGHPUT(codec), &throughputMax);
    //str += strsprintf(_T("max throughput:    %d 16x16MB\n"), throughputMax);

    //amf_uint32 throughputRequested = 0;
    //encoderCaps->GetProperty(AMF_PARAM_CAP_REQUESTED_THROUGHPUT(codec), &throughputRequested);
    //str += strsprintf(_T("requested throughput:    %d 16x16 MB\n"), throughputRequested);

    bool smartAccessVideo = false;
    decoderCaps->GetProperty(AMF_VIDEO_DECODER_CAP_SUPPORT_SMART_ACCESS_VIDEO, &smartAccessVideo);
    str += strsprintf(_T("smart access:    %s\n"), (smartAccessVideo) ? _T("yes") : _T("no"));

    str += QueryOutputCaps(codec, decoderCaps);

    return str;
}

tstring VCEDevice::QueryFilterCaps(amf::AMFCapsPtr& filterCaps) {
    tstring str;
    if (filterCaps == NULL) {
        str += _T("failed to get decoder capability\n");
    }

    bool Support10bitDepth = false;
    if (filterCaps->GetProperty(CAP_10BITDEPTH, &Support10bitDepth) == AMF_OK) {
        str += strsprintf(_T("10bit depth:     %s\n"), (Support10bitDepth) ? _T("yes") : _T("no"));
    }

    amf::AMF_ACCELERATION_TYPE accelType = filterCaps->GetAccelerationType();
    str += _T("acceleration:    ") + AccelTypeToString(accelType) + _T("\n");

    str += strsprintf(_T("\ninput:\n"));
    amf::AMFIOCapsPtr inputCaps;
    if (filterCaps->GetInputCaps(&inputCaps) == AMF_OK) {
        str += QueryIOCaps(inputCaps);
    }

    str += strsprintf(_T("\noutput:\n"));
    amf::AMFIOCapsPtr outputCaps;
    if (filterCaps->GetOutputCaps(&outputCaps) == AMF_OK) {
        str += QueryIOCaps(outputCaps);
    }

    return str;
}

tstring VCEDevice::getGPUInfo() const {
#if ENABLE_VAAPI
    if (m_backend == VCEBackend::VAAPI && m_va) {
        return m_va->info().name;
    }
#endif
#if ENABLE_D3D11
    if (m_dx11.isValid()) {
        auto str = m_dx11.GetDisplayDeviceName();
        str = str_replace(str, L"(TM)", L"");
        str = str_replace(str, L"(R)", L"");
        str = str_replace(str, L" Series", L"");
        str = str_replace(str, L" Graphics", L"");
        return wstring_to_tstring(str);
    }
#endif //#if ENABLE_D3D11
#if ENABLE_VULKAN
    if (m_vk.GetPhysicalDevice() != VK_NULL_HANDLE && !m_vk.GetDisplayDeviceName().empty()) {
        auto str = char_to_tstring(m_vk.GetDisplayDeviceName());
        str = str_replace(str, _T("(TM)"), _T(""));
        str = str_replace(str, _T("(R)"), _T(""));
        str = str_replace(str, _T(" Series"), _T(""));
        str = str_replace(str, _T(" Graphics"), _T(""));
        return str;
    }
#endif
    if (m_cl) {
        return RGYOpenCLDevice(m_cl->platform()->dev(0)).infostr();
    }
    return _T("");
}

CodecCsp VCEDevice::getHWDecCodecCsp(bool skipHWDecodeCheck) {
#if ENABLE_VAAPI
    if (m_backend == VCEBackend::VAAPI) {
        return m_va ? m_va->decCaps() : CodecCsp();
    }
#endif
    if (skipHWDecodeCheck) {
        CodecCsp codecCsp;
        for (int i = 0; i < _countof(HW_DECODE_LIST); i++) {
            auto codec = HW_DECODE_LIST[i].rgy_codec;
            if (codec != RGY_CODEC_AV1 || m_enableAV1HWDec) {
                std::vector<RGY_CSP> csps;
                csps.push_back(RGY_CSP_NV12);
                csps.push_back(RGY_CSP_YV12);
                if (codec == RGY_CODEC_HEVC || codec == RGY_CODEC_AV1) {
                    csps.push_back(RGY_CSP_P010);
                    csps.push_back(RGY_CSP_YV12_10);
                }
                codecCsp[codec] = csps;
            }
        }
        return codecCsp;
    }
#if ENABLE_AVSW_READER
    CodecCsp codecCsp;
    for (int i = 0; i < _countof(HW_DECODE_LIST); i++) {
        amf::AMFCapsPtr decCaps = getDecCaps(HW_DECODE_LIST[i].rgy_codec);
        if (decCaps != nullptr) {
#if defined(_WIN32) || defined(_WIN64)
            amf::AMFIOCapsPtr outputCaps;
            if (decCaps->GetOutputCaps(&outputCaps) == AMF_OK) {
                auto csps = getIOCspSupport(outputCaps);
                // 10bitサポートのチェック
                if (std::find(csps.begin(), csps.end(), RGY_CSP_P010) != csps.end()) {
                    bool Support10bitDepth = false;
                    if (decCaps->GetProperty(CAP_10BITDEPTH, &Support10bitDepth) == AMF_OK && Support10bitDepth) {
                        csps.push_back(RGY_CSP_P010);
                        csps.push_back(RGY_CSP_YV12_10);
                    }
                }
                if (std::find(csps.begin(), csps.end(), RGY_CSP_NV12) != csps.end()) {
                    csps.push_back(RGY_CSP_YV12);
                }
                codecCsp[HW_DECODE_LIST[i].rgy_codec] = csps;
            }
#else
            //現状まともにoutputCapsが得られないので、適当に作る
            std::vector<RGY_CSP> csps = { RGY_CSP_NV12, RGY_CSP_YV12 };
            bool Support10bitDepth = false;
            if (decCaps->GetProperty(CAP_10BITDEPTH, &Support10bitDepth) == AMF_OK && Support10bitDepth) {
                csps.push_back(RGY_CSP_P010);
                csps.push_back(RGY_CSP_YV12_10);
            }
            codecCsp[HW_DECODE_LIST[i].rgy_codec] = csps;
#endif
        }
    }
    return codecCsp;
#else
    return CodecCsp();
#endif
}

LUID VCEDevice::luid() const {
    return
#if ENABLE_D3D11
    (m_dx11.isValid()) ? m_dx11.getLUID() :
#endif //#if ENABLE_D3D11
#if ENABLE_D3D9
    m_dx9.getLUID();
#else
    LUID();
#endif
}


tstring VCEDevice::getDriverVersion() {
#if ENABLE_D3D11
    if (m_dx11.isValid()) {
        return m_dx11.getDriverVersion();
    }
#endif //#if ENABLE_D3D11
    return _T("");
}
