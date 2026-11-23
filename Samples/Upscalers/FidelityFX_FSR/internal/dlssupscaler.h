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

#pragma once

#include <windows.h>

#include <cstdint>

/**
* @class DlssUpscaler
*
* NVIDIA DLSS super resolution through ngx_shim.dll, a flat C interface over NGX that takes raw D3D12 pointers.
* The shim is bound by name at run time: no NVIDIA SDK header or library is part of this build. One feature at a time.
*/
class DlssUpscaler
{
public:

    /**
    * @brief   The DLSS quality modes, numbered as the shim takes them.
    */
    enum class QualityMode : int32_t
    {
        UltraPerformance = 0,
        Performance,
        Balanced,
        Quality,
        DLAA,
    };

    /**
    * @brief   What a feature is created for.
    */
    struct FeatureDesc
    {
        uint32_t    RenderWidth             = 0;                          ///< The largest render size the feature takes.
        uint32_t    RenderHeight            = 0;
        uint32_t    TargetWidth             = 0;                          ///< The size the feature upscales to.
        uint32_t    TargetHeight            = 0;
        QualityMode Quality                 = QualityMode::Performance;
        bool        HighDynamicRange        = false;                      ///< The color is linear HDR.
        bool        DepthInverted           = false;                      ///< Depth is 1 at the near plane.
        bool        RenderSizeMotionVectors = false;                      ///< The motion vectors are at the render size, not the target size.
    };

    /**
    * @brief   One evaluate. Color, depth and motion vectors are in a non-pixel shader resource state, the output in unordered access.
    *          The render size is a rectangle at the top left of each input.
    */
    struct EvaluateDesc
    {
        void*    pColor             = nullptr;   ///< ID3D12Resource*
        void*    pDepth             = nullptr;
        void*    pMotionVectors     = nullptr;
        void*    pOutput            = nullptr;
        float    JitterOffsetX      = 0.f;       ///< The jitter of the projection, in render pixels.
        float    JitterOffsetY      = 0.f;
        float    MotionVectorScaleX = 1.f;       ///< What turns a stored motion vector into render pixels.
        float    MotionVectorScaleY = 1.f;
        uint32_t RenderWidth        = 0;
        uint32_t RenderHeight       = 0;
        bool     Reset              = false;     ///< The feature drops its history.
    };

    /**
    * @brief   Loads ngx_shim.dll and initializes NGX on the device (an ID3D12Device*). Returns whether DLSS super resolution runs on the adapter.
    *          Once the shim is loaded, a later call returns the first answer.
    */
    bool Init(void* pDevice);

    /**
    * @brief   Releases the feature, shuts NGX down on the device and unloads ngx_shim.dll.
    */
    void Shutdown(void* pDevice);

    /**
    * @brief   Returns whether DLSS super resolution runs on the adapter.
    */
    bool Supported() const { return m_Supported; }

    /**
    * @brief   NGX's optimal render size for a target size and a quality mode. Returns false when NGX gives none.
    */
    bool OptimalRenderSize(uint32_t targetWidth, uint32_t targetHeight, QualityMode quality, uint32_t& renderWidth, uint32_t& renderHeight) const;

    /**
    * @brief   Creates the feature, recording its setup on the command list (an ID3D12GraphicsCommandList*).
    */
    bool CreateFeature(void* pCmdList, const FeatureDesc& desc);

    /**
    * @brief   Returns whether a feature exists.
    */
    bool HasFeature() const { return m_HasFeature; }

    /**
    * @brief   Releases the feature. The command lists that evaluated it must have finished on the GPU.
    */
    void ReleaseFeature();

    /**
    * @brief   Records the feature's evaluate on the command list.
    */
    bool Evaluate(void* pCmdList, const EvaluateDesc& desc);

private:
    typedef int (*InitFn)(void* device);
    typedef int (*OptimalFn)(unsigned displayWidth, unsigned displayHeight, int quality, unsigned* renderWidth, unsigned* renderHeight);
    typedef int (*CreateFn)(void* cmdList, unsigned renderWidth, unsigned renderHeight, unsigned displayWidth, unsigned displayHeight, int quality, int hdr, int depthInverted, int mvLowRes);
    typedef int (*EvaluateFn)(void* cmdList, void* color, void* depth, void* motion, void* output, float jitterX, float jitterY, int reset, float mvScaleX, float mvScaleY,
                              unsigned renderWidth, unsigned renderHeight);
    typedef void (*ReleaseFeatureFn)();
    typedef void (*ShutdownFn)(void* device);

    HMODULE          m_Shim           = nullptr;
    InitFn           m_Init           = nullptr;
    OptimalFn        m_Optimal        = nullptr;
    CreateFn         m_Create         = nullptr;
    EvaluateFn       m_Evaluate       = nullptr;
    ReleaseFeatureFn m_ReleaseFeature = nullptr;
    ShutdownFn       m_Shutdown       = nullptr;
    bool             m_Supported      = false;
    bool             m_HasFeature     = false;
};
