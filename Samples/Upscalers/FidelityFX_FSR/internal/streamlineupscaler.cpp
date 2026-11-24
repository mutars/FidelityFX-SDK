// This file is part of the FidelityFX SDK.
//
// Copyright (C) 2026 Advanced Micro Devices, Inc.
//
// Permission is hereby granted, free of charge, to any person obtaining a copy
// of this software and associated documentation files(the "Software"), to deal
// in the Software without restriction, including without limitation the rights
// to use, copy, modify, merge, publish, distribute, sublicense, and /or sell
// copies of the Software, and to permit persons to whom the Software is
// furnished to do so, subject to the following conditions :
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

#include "streamlineupscaler.h"

#include <cstdio>

#if defined(VRTF_HAVE_STREAMLINE)
#include <d3d12.h>

#include <sl.h>
#include <sl_consts.h>
#include <sl_dlss.h>

#include <iterator>
#include <string>

namespace
{
    struct StreamlineApi
    {
        PFun_slInit*                   init{};
        PFun_slShutdown*               shutdown{};
        PFun_slSetD3DDevice*           setD3DDevice{};
        PFun_slIsFeatureSupported*     isFeatureSupported{};
        PFun_slGetFeatureFunction*     getFeatureFunction{};
        PFun_slSetTag*                 setTag{};
        PFun_slSetConstants*           setConstants{};
        PFun_slGetNewFrameToken*       getNewFrameToken{};
        PFun_slEvaluateFeature*        evaluateFeature{};
        PFun_slDLSSGetOptimalSettings* dlssGetOptimalSettings{};
        PFun_slDLSSSetOptions*         dlssSetOptions{};
    };

    StreamlineApi            s_Api;
    bool                     s_ConfigureCalled = false;
    bool                     s_Initialized     = false;
    std::wstring             s_PluginDirectory;
    const wchar_t*           s_PluginPaths[1]{};
    const sl::Feature        s_Features[] = { sl::kFeatureDLSS };
    const sl::ViewportHandle s_Viewport{ 0u };

    void LogMessage(sl::LogType type, const char* message)
    {
        if (type != sl::LogType::eInfo)
            std::printf("[Streamline] %s", message);
    }

    template <class Function>
    bool Resolve(HMODULE module, const char* name, Function*& out)
    {
        out = reinterpret_cast<Function*>(GetProcAddress(module, name));
        if (!out)
            std::printf("[Streamline] sl.interposer.dll exports no %s\n", name);
        return out != nullptr;
    }

    template <class Function>
    bool ResolveFeatureFunction(const char* name, Function*& out)
    {
        void*            function = nullptr;
        const sl::Result result   = s_Api.getFeatureFunction(sl::kFeatureDLSS, name, function);
        out                       = result == sl::Result::eOk ? reinterpret_cast<Function*>(function) : nullptr;
        if (!out)
            std::printf("[Streamline] slGetFeatureFunction(%s) failed (%d)\n", name, static_cast<int>(result));
        return out != nullptr;
    }

    sl::DLSSMode DlssMode(StreamlineUpscaler::QualityMode quality)
    {
        switch (quality)
        {
        case StreamlineUpscaler::QualityMode::UltraPerformance:
            return sl::DLSSMode::eUltraPerformance;
        case StreamlineUpscaler::QualityMode::Performance:
            return sl::DLSSMode::eMaxPerformance;
        case StreamlineUpscaler::QualityMode::Balanced:
            return sl::DLSSMode::eBalanced;
        case StreamlineUpscaler::QualityMode::Quality:
            return sl::DLSSMode::eMaxQuality;
        default:
            return sl::DLSSMode::eDLAA;
        }
    }

    sl::DLSSOptions DlssOptions(uint32_t targetWidth, uint32_t targetHeight, StreamlineUpscaler::QualityMode quality)
    {
        sl::DLSSOptions options{};
        options.mode            = DlssMode(quality);
        options.outputWidth     = targetWidth;
        options.outputHeight    = targetHeight;
        options.colorBuffersHDR = sl::Boolean::eTrue;
        return options;
    }

    sl::float4x4 RowMajor(const float (&matrix)[16])
    {
        sl::float4x4 out;
        for (uint32_t row = 0; row < 4; ++row)
            out.setRow(row, sl::float4(matrix[row * 4 + 0], matrix[row * 4 + 1], matrix[row * 4 + 2], matrix[row * 4 + 3]));
        return out;
    }

    sl::float4x4 Identity()
    {
        sl::float4x4 out;
        out.setRow(0, sl::float4(1.f, 0.f, 0.f, 0.f));
        out.setRow(1, sl::float4(0.f, 1.f, 0.f, 0.f));
        out.setRow(2, sl::float4(0.f, 0.f, 1.f, 0.f));
        out.setRow(3, sl::float4(0.f, 0.f, 0.f, 1.f));
        return out;
    }

    sl::Constants ConstantsOf(const StreamlineUpscaler::EvaluateDesc& desc)
    {
        sl::Constants constants{};
        constants.cameraViewToClip     = RowMajor(desc.ViewToClip);
        constants.clipToCameraView     = RowMajor(desc.ClipToView);
        constants.clipToLensClip       = Identity();
        constants.clipToPrevClip       = Identity();
        constants.prevClipToClip       = Identity();
        constants.jitterOffset         = sl::float2(desc.JitterOffsetX, desc.JitterOffsetY);
        constants.mvecScale            = sl::float2(desc.MotionVectorScaleX, desc.MotionVectorScaleY);
        constants.cameraPinholeOffset  = sl::float2(0.f, 0.f);
        constants.cameraPos            = sl::float3(0.f, 0.f, 0.f);
        constants.cameraUp             = sl::float3(0.f, 1.f, 0.f);
        constants.cameraRight          = sl::float3(1.f, 0.f, 0.f);
        constants.cameraFwd            = sl::float3(0.f, 0.f, -1.f);
        constants.cameraNear           = desc.CameraNear;
        constants.cameraFar            = desc.CameraFar;
        constants.cameraFOV            = desc.CameraVerticalFov;
        constants.cameraAspectRatio    = static_cast<float>(desc.RenderWidth) / static_cast<float>(desc.RenderHeight);
        constants.depthInverted        = desc.DepthInverted ? sl::Boolean::eTrue : sl::Boolean::eFalse;
        constants.cameraMotionIncluded = sl::Boolean::eTrue;
        constants.motionVectors3D      = sl::Boolean::eFalse;
        constants.reset                = desc.Reset ? sl::Boolean::eTrue : sl::Boolean::eFalse;
        return constants;
    }
} // namespace

bool StreamlineUpscaler::Configure(const wchar_t* pPluginDirectory)
{
    if (s_ConfigureCalled)
        return s_Initialized;
    s_ConfigureCalled = true;

    s_PluginDirectory              = pPluginDirectory;
    const std::wstring interposer  = s_PluginDirectory + L"\\sl.interposer.dll";
    const HMODULE      module      = LoadLibraryExW(interposer.c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
    if (!module)
    {
        std::printf("[Streamline] %ls not loaded (%lu)\n", interposer.c_str(), GetLastError());
        return false;
    }
    const bool resolved = Resolve(module, "slInit", s_Api.init) && Resolve(module, "slShutdown", s_Api.shutdown)
        && Resolve(module, "slSetD3DDevice", s_Api.setD3DDevice) && Resolve(module, "slIsFeatureSupported", s_Api.isFeatureSupported)
        && Resolve(module, "slGetFeatureFunction", s_Api.getFeatureFunction) && Resolve(module, "slSetTag", s_Api.setTag)
        && Resolve(module, "slSetConstants", s_Api.setConstants) && Resolve(module, "slGetNewFrameToken", s_Api.getNewFrameToken)
        && Resolve(module, "slEvaluateFeature", s_Api.evaluateFeature);
    if (!resolved)
        return false;

    s_PluginPaths[0] = s_PluginDirectory.c_str();
    sl::Preferences preferences{};
    preferences.logLevel           = sl::LogLevel::eDefault;
    preferences.logMessageCallback = LogMessage;
    preferences.pathsToPlugins     = s_PluginPaths;
    preferences.numPathsToPlugins  = 1;
    preferences.flags              = sl::PreferenceFlags::eDisableCLStateTracking | sl::PreferenceFlags::eUseManualHooking;
    preferences.featuresToLoad     = s_Features;
    preferences.numFeaturesToLoad  = 1;
    preferences.engine             = sl::EngineType::eCustom;
    preferences.engineVersion      = "Cauldron";
    preferences.projectId          = "5c1e7d2a-93b4-4f60-8e1d-2a7b9c4f6e30";
    preferences.renderAPI          = sl::RenderAPI::eD3D12;
    const sl::Result result        = s_Api.init(preferences, sl::kSDKVersion);
    if (result != sl::Result::eOk)
    {
        std::printf("[Streamline] slInit failed (%d)\n", static_cast<int>(result));
        return false;
    }
    s_Initialized = true;
    return true;
}

bool StreamlineUpscaler::Configured()
{
    return s_Initialized;
}

bool StreamlineUpscaler::Init(void* pDevice)
{
    if (m_InitCalled)
        return m_Supported;
    m_InitCalled = true;
    if (!s_Initialized)
        return false;

    ID3D12Device* const device       = static_cast<ID3D12Device*>(pDevice);
    const sl::Result    deviceResult = s_Api.setD3DDevice(device);
    if (deviceResult != sl::Result::eOk)
    {
        std::printf("[Streamline] slSetD3DDevice failed (%d)\n", static_cast<int>(deviceResult));
        return false;
    }

    LUID            luid = device->GetAdapterLuid();
    sl::AdapterInfo adapter{};
    adapter.deviceLUID            = reinterpret_cast<uint8_t*>(&luid);
    adapter.deviceLUIDSizeInBytes = sizeof(luid);
    const sl::Result supported    = s_Api.isFeatureSupported(sl::kFeatureDLSS, adapter);
    if (supported != sl::Result::eOk)
    {
        std::printf("[Streamline] DLSS not supported on this adapter (%d)\n", static_cast<int>(supported));
        return false;
    }

    if (!ResolveFeatureFunction("slDLSSGetOptimalSettings", s_Api.dlssGetOptimalSettings) || !ResolveFeatureFunction("slDLSSSetOptions", s_Api.dlssSetOptions))
        return false;
    std::printf("[Streamline] Initialized; DLSS supported (manual hooking).\n");
    m_Supported = true;
    return true;
}

void StreamlineUpscaler::Shutdown()
{
    m_Supported = false;
    if (!s_Initialized)
        return;
    s_Api.shutdown();
    s_Initialized = false;
}

bool StreamlineUpscaler::OptimalRenderSize(uint32_t targetWidth, uint32_t targetHeight, QualityMode quality, uint32_t& renderWidth, uint32_t& renderHeight) const
{
    sl::DLSSOptimalSettings settings{};
    if (!m_Supported || s_Api.dlssGetOptimalSettings(DlssOptions(targetWidth, targetHeight, quality), settings) != sl::Result::eOk || settings.optimalRenderWidth == 0
        || settings.optimalRenderHeight == 0)
        return false;
    renderWidth  = settings.optimalRenderWidth;
    renderHeight = settings.optimalRenderHeight;
    return true;
}

bool StreamlineUpscaler::Evaluate(void* pCmdList, const EvaluateDesc& desc)
{
    if (!m_Supported)
        return false;

    const sl::Result optionsResult = s_Api.dlssSetOptions(s_Viewport, DlssOptions(desc.TargetWidth, desc.TargetHeight, desc.Quality));
    if (optionsResult != sl::Result::eOk)
    {
        std::printf("[Streamline] slDLSSSetOptions failed (%d)\n", static_cast<int>(optionsResult));
        return false;
    }

    sl::Resource          color{ sl::ResourceType::eTex2d, desc.pColor, nullptr, nullptr, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE };
    sl::Resource          depth{ sl::ResourceType::eTex2d, desc.pDepth, nullptr, nullptr, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE };
    sl::Resource          motionVectors{ sl::ResourceType::eTex2d, desc.pMotionVectors, nullptr, nullptr, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE };
    sl::Resource          output{ sl::ResourceType::eTex2d, desc.pOutput, nullptr, nullptr, D3D12_RESOURCE_STATE_UNORDERED_ACCESS };
    const sl::Extent      renderExtent{ 0, 0, desc.RenderWidth, desc.RenderHeight };
    const sl::Extent      targetExtent{ 0, 0, desc.TargetWidth, desc.TargetHeight };
    const sl::ResourceTag tags[] = {
        { &color, sl::kBufferTypeScalingInputColor, sl::ResourceLifecycle::eValidUntilPresent, &renderExtent },
        { &depth, sl::kBufferTypeDepth, sl::ResourceLifecycle::eValidUntilPresent, &renderExtent },
        { &motionVectors, sl::kBufferTypeMotionVectors, sl::ResourceLifecycle::eValidUntilPresent, &renderExtent },
        { &output, sl::kBufferTypeScalingOutputColor, sl::ResourceLifecycle::eValidUntilPresent, &targetExtent },
    };
    sl::CommandBuffer* const commandList = static_cast<ID3D12GraphicsCommandList*>(pCmdList);
    const sl::Result         tagResult   = s_Api.setTag(s_Viewport, tags, static_cast<uint32_t>(std::size(tags)), commandList);
    if (tagResult != sl::Result::eOk)
    {
        std::printf("[Streamline] slSetTag failed (%d)\n", static_cast<int>(tagResult));
        return false;
    }

    sl::FrameToken*  token       = nullptr;
    uint32_t         frameIndex  = desc.FrameIndex;
    const sl::Result tokenResult = s_Api.getNewFrameToken(token, &frameIndex);
    if (tokenResult != sl::Result::eOk || !token)
    {
        std::printf("[Streamline] slGetNewFrameToken failed (%d)\n", static_cast<int>(tokenResult));
        return false;
    }

    const sl::Result constantsResult = s_Api.setConstants(ConstantsOf(desc), *token, s_Viewport);
    if (constantsResult != sl::Result::eOk)
    {
        std::printf("[Streamline] slSetConstants failed (%d)\n", static_cast<int>(constantsResult));
        return false;
    }

    const sl::BaseStructure* inputs[] = { &s_Viewport };
    const sl::Result         result   = s_Api.evaluateFeature(sl::kFeatureDLSS, *token, inputs, static_cast<uint32_t>(std::size(inputs)), commandList);
    if (result != sl::Result::eOk)
    {
        std::printf("[Streamline] slEvaluateFeature failed (%d)\n", static_cast<int>(result));
        return false;
    }
    return true;
}
#else
bool StreamlineUpscaler::Configure(const wchar_t*)
{
    std::printf("[Streamline] this build has no Streamline headers\n");
    return false;
}

bool StreamlineUpscaler::Configured()
{
    return false;
}

bool StreamlineUpscaler::Init(void*)
{
    return false;
}

void StreamlineUpscaler::Shutdown()
{
}

bool StreamlineUpscaler::OptimalRenderSize(uint32_t, uint32_t, QualityMode, uint32_t&, uint32_t&) const
{
    return false;
}

bool StreamlineUpscaler::Evaluate(void*, const EvaluateDesc&)
{
    return false;
}
#endif
