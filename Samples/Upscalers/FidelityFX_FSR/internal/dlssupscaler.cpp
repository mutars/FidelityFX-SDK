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

#include "dlssupscaler.h"

#include <cauldron2/framework/misc/assert.h>

using namespace cauldron;

bool DlssUpscaler::Init(void* pDevice)
{
    if (m_Shim)
        return m_Supported;

    // The shim and the DLSS feature library it loads (nvngx_dlss.dll) are deployed beside the application
    m_Shim = LoadLibraryA("ngx_shim.dll");
    if (!m_Shim)
    {
        CauldronWarning(L"DLSS: ngx_shim.dll could not be loaded (%lu).", GetLastError());
        return false;
    }

    m_Init           = reinterpret_cast<InitFn>(GetProcAddress(m_Shim, "vrtf_ngx_init"));
    m_Optimal        = reinterpret_cast<OptimalFn>(GetProcAddress(m_Shim, "vrtf_ngx_optimal"));
    m_Create         = reinterpret_cast<CreateFn>(GetProcAddress(m_Shim, "vrtf_ngx_create"));
    m_Evaluate       = reinterpret_cast<EvaluateFn>(GetProcAddress(m_Shim, "vrtf_ngx_evaluate"));
    m_ReleaseFeature = reinterpret_cast<ReleaseFeatureFn>(GetProcAddress(m_Shim, "vrtf_ngx_release_feature"));
    m_Shutdown       = reinterpret_cast<ShutdownFn>(GetProcAddress(m_Shim, "vrtf_ngx_shutdown"));
    if (!m_Init || !m_Optimal || !m_Create || !m_Evaluate || !m_ReleaseFeature || !m_Shutdown)
    {
        CauldronWarning(L"DLSS: ngx_shim.dll lacks one of its exports.");
        return false;
    }

    m_Supported = m_Init(pDevice) != 0;
    if (!m_Supported)
        CauldronWarning(L"DLSS: NGX has no DLSS super resolution on this adapter and driver.");
    return m_Supported;
}

void DlssUpscaler::Shutdown(void* pDevice)
{
    if (!m_Shim)
        return;

    ReleaseFeature();
    if (m_Shutdown)
        m_Shutdown(pDevice);
    FreeLibrary(m_Shim);

    m_Shim           = nullptr;
    m_Init           = nullptr;
    m_Optimal        = nullptr;
    m_Create         = nullptr;
    m_Evaluate       = nullptr;
    m_ReleaseFeature = nullptr;
    m_Shutdown       = nullptr;
    m_Supported      = false;
}

bool DlssUpscaler::OptimalRenderSize(uint32_t targetWidth, uint32_t targetHeight, QualityMode quality, uint32_t& renderWidth, uint32_t& renderHeight) const
{
    unsigned width  = 0;
    unsigned height = 0;
    if (!m_Supported || !m_Optimal(targetWidth, targetHeight, static_cast<int>(quality), &width, &height) || width == 0 || height == 0)
        return false;

    renderWidth  = width;
    renderHeight = height;
    return true;
}

bool DlssUpscaler::CreateFeature(void* pCmdList, const FeatureDesc& desc)
{
    if (!m_Supported)
        return false;

    m_HasFeature = m_Create(pCmdList, desc.RenderWidth, desc.RenderHeight, desc.TargetWidth, desc.TargetHeight, static_cast<int>(desc.Quality),
                            desc.HighDynamicRange ? 1 : 0, desc.DepthInverted ? 1 : 0, desc.RenderSizeMotionVectors ? 1 : 0) != 0;
    return m_HasFeature;
}

void DlssUpscaler::ReleaseFeature()
{
    if (!m_HasFeature)
        return;

    m_ReleaseFeature();
    m_HasFeature = false;
}

bool DlssUpscaler::Evaluate(void* pCmdList, const EvaluateDesc& desc)
{
    if (!m_HasFeature)
        return false;

    return m_Evaluate(pCmdList, desc.pColor, desc.pDepth, desc.pMotionVectors, desc.pOutput, desc.JitterOffsetX, desc.JitterOffsetY, desc.Reset ? 1 : 0,
                      desc.MotionVectorScaleX, desc.MotionVectorScaleY, desc.RenderWidth, desc.RenderHeight) != 0;
}
