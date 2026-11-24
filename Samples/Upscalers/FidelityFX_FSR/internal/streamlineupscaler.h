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

#include "dlssupscaler.h"

#include <cstdint>

/**
* @class StreamlineUpscaler
*
* NVIDIA DLSS super resolution through Streamline 2, hooked manually: the production sl.interposer.dll and its plugins
* are loaded by path at run time. The Streamline headers are part of the build only where VRTF_HAVE_STREAMLINE is
* defined; without them Configure() fails. One viewport.
*/
class StreamlineUpscaler
{
public:

    using QualityMode = DlssUpscaler::QualityMode;

    /**
    * @brief   One evaluate. Color, depth and motion vectors are in a non-pixel shader resource state, the output in unordered access.
    *          The render size is a rectangle at the top left of each input. Matrices are row major, without jitter.
    */
    struct EvaluateDesc
    {
        void*       pColor             = nullptr;   ///< ID3D12Resource*
        void*       pDepth             = nullptr;
        void*       pMotionVectors     = nullptr;
        void*       pOutput            = nullptr;
        float       JitterOffsetX      = 0.f;       ///< The jitter of the projection, in render pixels.
        float       JitterOffsetY      = 0.f;
        float       MotionVectorScaleX = 1.f;       ///< What turns a stored motion vector into a [-1, 1] offset of the render extent.
        float       MotionVectorScaleY = 1.f;
        uint32_t    RenderWidth        = 0;
        uint32_t    RenderHeight       = 0;
        uint32_t    TargetWidth        = 0;         ///< The size the feature upscales to.
        uint32_t    TargetHeight       = 0;
        QualityMode Quality            = QualityMode::Performance;
        bool        DepthInverted      = false;     ///< Depth is 1 at the near plane.
        float       ViewToClip[16]     = {};
        float       ClipToView[16]     = {};
        float       CameraNear         = 0.f;
        float       CameraFar          = 0.f;
        float       CameraVerticalFov  = 0.f;       ///< In radians.
        uint32_t    FrameIndex         = 0;
        bool        Reset              = false;     ///< The feature drops its history.
    };

    /**
    * @brief   Loads sl.interposer.dll from the plugin directory and initializes Streamline with manual hooking and the DLSS plugin.
    *          Streamline is to be initialized before the process makes any DXGI or D3D12 call, so this runs before the device is created.
    *          Returns false when the DLL, one of its exports or slInit fails. Once called, a later call returns the first answer.
    */
    static bool Configure(const wchar_t* pPluginDirectory);

    /**
    * @brief   Returns whether Configure() initialized Streamline.
    */
    static bool Configured();

    /**
    * @brief   Hands Streamline the device (an ID3D12Device*) and checks DLSS super resolution on its adapter. Returns whether DLSS runs there.
    *          Once called, a later call returns the first answer.
    */
    bool Init(void* pDevice);

    /**
    * @brief   Shuts Streamline down.
    */
    void Shutdown();

    /**
    * @brief   Returns whether DLSS super resolution runs on the adapter.
    */
    bool Supported() const { return m_Supported; }

    /**
    * @brief   DLSS's optimal render size for a target size and a quality mode. Returns false when Streamline gives none.
    */
    bool OptimalRenderSize(uint32_t targetWidth, uint32_t targetHeight, QualityMode quality, uint32_t& renderWidth, uint32_t& renderHeight) const;

    /**
    * @brief   Records the evaluate on the command list (an ID3D12GraphicsCommandList*): the options, the resource tags and the frame's constants first.
    */
    bool Evaluate(void* pCmdList, const EvaluateDesc& desc);

private:
    bool m_InitCalled = false;
    bool m_Supported  = false;
};
