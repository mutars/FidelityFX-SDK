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

#include "../../rendermodule.h"
#include "../../../shaders/shadercommon.h"

#include <functional>

namespace cauldron
{
    class RasterView;
    class SwapChainRenderTarget;
    class RootSignature;
    class PipelineObject;
    class ParameterSet;
    class Texture;

    class SwapChainRenderModule : public RenderModule
    {
    public:
        SwapChainRenderModule() 
            : RenderModule(L"SwapChainRenderModule"),
              m_pBackbufferClearColor{0.f,0.f,0.f,1.0f}
        {}
        virtual ~SwapChainRenderModule();

        virtual void Init(const json& initData) override;
        virtual void Execute(double deltaTime, CommandList* pCmdList) override;

        /**
         * @brief   Composes the given display-size texture, premultiplied, over the image the module copies to
         *          the back buffer, from the next frame on: rgb = overlay.rgb + image.rgb * (1 - overlay.a).
         *          The texture comes in in overlayState; the module transitions it to a shader read state before it
         *          reads it and leaves it there. Nullptr returns the module to the plain copy.
         *          Call it outside a frame; the first texture builds the compose pipeline.
         */
        void SetOverlayTexture(const Texture* pOverlay, ResourceState overlayState = ResourceState::NonPixelShaderResource | ResourceState::PixelShaderResource);

        /**
         * @brief   Presents the given display-size texture in place of SwapChainProxy: the copy to the back buffer, and
         *          the overlay compose, read it. While a pre-copy recorder is set, the module first draws the texture
         *          into SwapChainProxy in its own list, so the recorder draws over it, and copies SwapChainProxy.
         *          The texture is read in a shader read state. Call it once, before the first frame.
         */
        void SetSourceTexture(const Texture* pSource);

        using Recorder = std::function<void(CommandList*)>;

        /**
         * @brief   Replaces the recorder the module calls with its own command list from the next frame on, before it
         *          copies SwapChainProxy to the back buffer, so what the recorder draws on SwapChainProxy reaches the
         *          back buffer in the same list. SwapChainProxy comes in, and must go out, in a shader read state.
         *          The module sets the framework's resource view heaps again after the recorder, and every other
         *          state its copy reads. An empty recorder records nothing.
         */
        void SetPreCopyRecorder(Recorder recorder);

    private:
        // No copy, No move
        NO_COPY(SwapChainRenderModule)
        NO_MOVE(SwapChainRenderModule)

        void InitOverlayPipeline();
        ParameterSet* CreateOverlayParameters(const Texture* pImage) const;
        void FillProxyFromSource(CommandList* pCmdList);

    private:

        SwapchainCBData                 m_ConstantData;

        RootSignature*                  m_pRootSignature = nullptr;
        const RasterView*               m_pRasterView    = nullptr;
        PipelineObject*                 m_pPipelineObj   = nullptr;
        ParameterSet*                   m_pParameters    = nullptr;
        const SwapChainRenderTarget*    m_pRenderTarget  = nullptr;
        const Texture*                  m_pTexture       = nullptr;
        float                           m_pBackbufferClearColor[4];

        RootSignature*                  m_pOverlayRootSignature = nullptr;
        PipelineObject*                 m_pOverlayPipelineObj   = nullptr;
        ParameterSet*                   m_pOverlayParameters    = nullptr;
        const Texture*                  m_pOverlayTexture       = nullptr;
        ResourceState                   m_OverlayState          = ResourceState::NonPixelShaderResource | ResourceState::PixelShaderResource;

        const Texture*                  m_pSourceTexture           = nullptr;
        ParameterSet*                   m_pSourceParameters        = nullptr;
        ParameterSet*                   m_pSourceOverlayParameters = nullptr;
        PipelineObject*                 m_pProxyPipelineObj        = nullptr;
        const RasterView*               m_pProxyRasterView         = nullptr;

        Recorder                        m_PreCopyRecorder       = {};
    };

} // namespace cauldron
