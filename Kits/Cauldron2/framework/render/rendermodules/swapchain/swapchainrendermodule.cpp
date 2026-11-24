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

#include "../../../core/framework.h"
#include "../../rendermodules/swapchain/swapchainrendermodule.h"
#include "../../parameterset.h"
#include "../../pipelineobject.h"
#include "../../profiler.h"
#include "../../rasterview.h"
#include "../../rootsignature.h"
#include "../../swapchain.h"
#include "../../texture.h"

#include <utility>

namespace cauldron
{
    void SwapChainRenderModule::Init(const json&)
    {
        // Setup the texture to be the swapchain render target input
        m_pTexture = GetFramework()->GetRenderTexture(L"SwapChainProxy");

        // root signature
        RootSignatureDesc signatureDesc;
        signatureDesc.AddConstantBufferView(0, ShaderBindStage::Pixel, 1);
        signatureDesc.AddTextureSRVSet(0, ShaderBindStage::Pixel, 1);

        m_pRootSignature = RootSignature::CreateRootSignature(L"SampleRenderPass_RootSignature", signatureDesc);

        m_pRenderTarget = GetFramework()->GetSwapChain()->GetBackBufferRT();
        CauldronAssert(ASSERT_CRITICAL, m_pRenderTarget != nullptr, L"Couldn't get the swapchain render target when initializing SwapChainRenderModule.");

        CauldronAssert(ASSERT_ERROR, m_pRenderTarget->GetDesc().Width == m_pTexture->GetDesc().Width && m_pRenderTarget->GetDesc().Height == m_pTexture->GetDesc().Height, L"Final Render Resource and SwapChain width does not match.");

        // Get a raster view
        m_pRasterView = GetRasterViewAllocator()->RequestRasterView(m_pRenderTarget, ViewDimension::Texture2D);

        // Setup the pipeline object
        PipelineDesc psoDesc;
        psoDesc.SetRootSignature(m_pRootSignature);

        // Setup the shaders to build on the pipeline object
        ShaderBuildDesc vertexDesc = ShaderBuildDesc::Vertex(L"fullscreen.hlsl", L"FullscreenVS", ShaderModel::SM6_0, nullptr);
        psoDesc.AddShaderDesc(vertexDesc);
        ShaderBuildDesc pixelDesc = ShaderBuildDesc::Pixel(L"copytexture.hlsl", L"CopyTextureToSwapChainPS", ShaderModel::SM6_0, nullptr);
        psoDesc.AddShaderDesc(pixelDesc);

        // Setup remaining information and build
        psoDesc.AddPrimitiveTopology(PrimitiveTopologyType::Triangle);
        psoDesc.AddRasterFormats(m_pRenderTarget->GetFormat());

        m_pPipelineObj = PipelineObject::CreatePipelineObject(L"SwapChainCopyPass_PipelineObj", psoDesc);

        m_pParameters = ParameterSet::CreateParameterSet(m_pRootSignature);
        m_pParameters->SetRootConstantBufferResource(GetDynamicBufferPool()->GetResource(), sizeof(SwapchainCBData), 0);

        // Set our texture to the right parameter slot
        m_pParameters->SetTextureSRV(m_pTexture, ViewDimension::Texture2D, 0);

        // We are now ready for use
        SetModuleReady(true);
    }

    SwapChainRenderModule::~SwapChainRenderModule()
    {
        delete m_pRootSignature;
        delete m_pPipelineObj;
        delete m_pParameters;

        delete m_pOverlayRootSignature;
        delete m_pOverlayPipelineObj;
        delete m_pOverlayParameters;

        delete m_pSourceParameters;
        delete m_pSourceOverlayParameters;
        delete m_pProxyPipelineObj;
    }

    void SwapChainRenderModule::SetOverlayTexture(const Texture* pOverlay, ResourceState overlayState)
    {
        if (pOverlay != nullptr)
        {
            CauldronAssert(ASSERT_CRITICAL, pOverlay->GetDesc().Width == m_pTexture->GetDesc().Width && pOverlay->GetDesc().Height == m_pTexture->GetDesc().Height,
                L"The swap chain overlay texture must have the display size.");
            if (m_pOverlayPipelineObj == nullptr)
                InitOverlayPipeline();
            m_pOverlayParameters->SetTextureSRV(pOverlay, ViewDimension::Texture2D, 1);
            if (m_pSourceOverlayParameters != nullptr)
                m_pSourceOverlayParameters->SetTextureSRV(pOverlay, ViewDimension::Texture2D, 1);
        }
        m_pOverlayTexture = pOverlay;
        m_OverlayState    = overlayState;
    }

    void SwapChainRenderModule::SetSourceTexture(const Texture* pSource)
    {
        CauldronAssert(ASSERT_CRITICAL, m_pSourceTexture == nullptr, L"The swap chain source texture is set once.");
        CauldronAssert(ASSERT_CRITICAL,
            pSource != nullptr && pSource->GetDesc().Width == m_pTexture->GetDesc().Width && pSource->GetDesc().Height == m_pTexture->GetDesc().Height,
            L"The swap chain source texture must have the display size.");
        m_pSourceTexture = pSource;

        m_pSourceParameters = ParameterSet::CreateParameterSet(m_pRootSignature);
        m_pSourceParameters->SetRootConstantBufferResource(GetDynamicBufferPool()->GetResource(), sizeof(SwapchainCBData), 0);
        m_pSourceParameters->SetTextureSRV(m_pSourceTexture, ViewDimension::Texture2D, 0);

        if (m_pOverlayPipelineObj != nullptr)
        {
            m_pSourceOverlayParameters = CreateOverlayParameters(m_pSourceTexture);
            if (m_pOverlayTexture != nullptr)
                m_pSourceOverlayParameters->SetTextureSRV(m_pOverlayTexture, ViewDimension::Texture2D, 1);
        }

        m_pProxyRasterView = GetRasterViewAllocator()->RequestRasterView(m_pTexture, ViewDimension::Texture2D);

        PipelineDesc psoDesc;
        psoDesc.SetRootSignature(m_pRootSignature);
        ShaderBuildDesc vertexDesc = ShaderBuildDesc::Vertex(L"fullscreen.hlsl", L"FullscreenVS", ShaderModel::SM6_0, nullptr);
        psoDesc.AddShaderDesc(vertexDesc);
        ShaderBuildDesc pixelDesc = ShaderBuildDesc::Pixel(L"copytexture.hlsl", L"CopyTextureToSwapChainPS", ShaderModel::SM6_0, nullptr);
        psoDesc.AddShaderDesc(pixelDesc);
        psoDesc.AddPrimitiveTopology(PrimitiveTopologyType::Triangle);
        psoDesc.AddRasterFormats(m_pTexture->GetFormat());

        m_pProxyPipelineObj = PipelineObject::CreatePipelineObject(L"SwapChainProxyFillPass_PipelineObj", psoDesc);
    }

    void SwapChainRenderModule::SetPreCopyRecorder(Recorder recorder)
    {
        m_PreCopyRecorder = std::move(recorder);
    }

    void SwapChainRenderModule::InitOverlayPipeline()
    {
        RootSignatureDesc signatureDesc;
        signatureDesc.AddConstantBufferView(0, ShaderBindStage::Pixel, 1);
        signatureDesc.AddTextureSRVSet(0, ShaderBindStage::Pixel, 2);

        m_pOverlayRootSignature = RootSignature::CreateRootSignature(L"SwapChainOverlayPass_RootSignature", signatureDesc);

        PipelineDesc psoDesc;
        psoDesc.SetRootSignature(m_pOverlayRootSignature);
        ShaderBuildDesc vertexDesc = ShaderBuildDesc::Vertex(L"fullscreen.hlsl", L"FullscreenVS", ShaderModel::SM6_0, nullptr);
        psoDesc.AddShaderDesc(vertexDesc);
        ShaderBuildDesc pixelDesc = ShaderBuildDesc::Pixel(L"copytextureoverlay.hlsl", L"CopyTextureWithOverlayToSwapChainPS", ShaderModel::SM6_0, nullptr);
        psoDesc.AddShaderDesc(pixelDesc);
        psoDesc.AddPrimitiveTopology(PrimitiveTopologyType::Triangle);
        psoDesc.AddRasterFormats(m_pRenderTarget->GetFormat());

        m_pOverlayPipelineObj = PipelineObject::CreatePipelineObject(L"SwapChainOverlayPass_PipelineObj", psoDesc);

        m_pOverlayParameters = CreateOverlayParameters(m_pTexture);
        if (m_pSourceTexture != nullptr)
            m_pSourceOverlayParameters = CreateOverlayParameters(m_pSourceTexture);
    }

    ParameterSet* SwapChainRenderModule::CreateOverlayParameters(const Texture* pImage) const
    {
        ParameterSet* pParameters = ParameterSet::CreateParameterSet(m_pOverlayRootSignature);
        pParameters->SetRootConstantBufferResource(GetDynamicBufferPool()->GetResource(), sizeof(SwapchainCBData), 0);
        pParameters->SetTextureSRV(pImage, ViewDimension::Texture2D, 0);
        return pParameters;
    }

    void SwapChainRenderModule::FillProxyFromSource(CommandList* pCmdList)
    {
        Barrier barrier = Barrier::Transition(m_pTexture->GetResource(), ResourceState::NonPixelShaderResource | ResourceState::PixelShaderResource, ResourceState::RenderTargetResource);
        ResourceBarrier(pCmdList, 1, &barrier);

        BeginRaster(pCmdList, 1, &m_pProxyRasterView);

        BufferAddressInfo bufferInfo = GetDynamicBufferPool()->AllocConstantBuffer(sizeof(SwapchainCBData), &m_ConstantData);
        m_pSourceParameters->UpdateRootConstantBuffer(&bufferInfo, 0);
        m_pSourceParameters->Bind(pCmdList, m_pProxyPipelineObj);

        const ResolutionInfo& resInfo = GetFramework()->GetResolutionInfo();
        SetViewportScissorRect(pCmdList, 0, 0, resInfo.DisplayWidth, resInfo.DisplayHeight, 0.f, 1.f);

        SetPrimitiveTopology(pCmdList, PrimitiveTopology::TriangleList);
        SetPipelineState(pCmdList, m_pProxyPipelineObj);

        DrawInstanced(pCmdList, 3);

        EndRaster(pCmdList);

        barrier = Barrier::Transition(m_pTexture->GetResource(), ResourceState::RenderTargetResource, ResourceState::NonPixelShaderResource | ResourceState::PixelShaderResource);
        ResourceBarrier(pCmdList, 1, &barrier);
    }

    void SwapChainRenderModule::Execute(double, CommandList* pCmdList)
    {
        GPUScopedProfileCapture SwapchainMarker(pCmdList, L"SwapChain");

        m_ConstantData.displayMode = GetFramework()->GetSwapChain()->GetSwapChainDisplayMode();

        if (m_PreCopyRecorder)
        {
            if (m_pSourceTexture != nullptr)
                FillProxyFromSource(pCmdList);
            m_PreCopyRecorder(pCmdList);
            SetAllResourceViewHeaps(pCmdList);
        }

        // Cauldron resources need to be transitioned app-side to avoid confusion in states internally
        // Render modules expect resources coming in/going out to be in a shader read state
        Barrier barrier = Barrier::Transition(m_pRenderTarget->GetCurrentResource(), ResourceState::NonPixelShaderResource | ResourceState::PixelShaderResource, ResourceState::RenderTargetResource);
        ResourceBarrier(pCmdList, 1, &barrier);

        ResourceViewInfo viewInfo = GetFramework()->GetSwapChain()->GetBackBufferRTV();
        ClearRenderTarget(pCmdList, &viewInfo, m_pBackbufferClearColor);

        const ResourceState shaderReadState = ResourceState::NonPixelShaderResource | ResourceState::PixelShaderResource;
        if (m_pOverlayTexture != nullptr && m_OverlayState != shaderReadState)
        {
            Barrier overlayBarrier = Barrier::Transition(m_pOverlayTexture->GetResource(), m_OverlayState, shaderReadState);
            ResourceBarrier(pCmdList, 1, &overlayBarrier);
        }

        BeginRaster(pCmdList, 1, &m_pRasterView);

        // With an overlay set, the compose pass replaces the plain copy
        const bool      presentsSource = m_pSourceTexture != nullptr && !m_PreCopyRecorder;
        PipelineObject* pPipelineObj   = m_pOverlayTexture != nullptr ? m_pOverlayPipelineObj : m_pPipelineObj;
        ParameterSet*   pParameters    = m_pOverlayTexture != nullptr ? (presentsSource ? m_pSourceOverlayParameters : m_pOverlayParameters)
                                                                      : (presentsSource ? m_pSourceParameters : m_pParameters);

        // Allocate a dynamic constant buffers and set
        BufferAddressInfo bufferInfo  = GetDynamicBufferPool()->AllocConstantBuffer(sizeof(SwapchainCBData), &m_ConstantData);

        // Update constant buffers
        pParameters->UpdateRootConstantBuffer(&bufferInfo, 0);

        // Bind all the parameters
        pParameters->Bind(pCmdList, pPipelineObj);

        // Swap chain RM always done at display res
        const ResolutionInfo& resInfo = GetFramework()->GetResolutionInfo();
        SetViewportScissorRect(pCmdList, 0, 0, resInfo.DisplayWidth, resInfo.DisplayHeight, 0.f, 1.f);

        // Set pipeline and draw
        SetPrimitiveTopology(pCmdList, PrimitiveTopology::TriangleList);
        SetPipelineState(pCmdList, pPipelineObj);

        DrawInstanced(pCmdList, 3);

        EndRaster(pCmdList);

        // Render modules expect resources coming in/going out to be in a shader read state
        barrier = Barrier::Transition(m_pRenderTarget->GetCurrentResource(), ResourceState::RenderTargetResource, ResourceState::NonPixelShaderResource | ResourceState::PixelShaderResource);
        ResourceBarrier(pCmdList, 1, &barrier);
    }

} // namespace cauldron
