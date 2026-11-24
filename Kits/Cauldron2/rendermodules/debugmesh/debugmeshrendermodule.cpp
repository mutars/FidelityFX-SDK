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

#include "debugmeshrendermodule.h"

#include "../../framework/core/framework.h"
#include "../../framework/core/scene.h"
#include "../../framework/render/commandlist.h"
#include "../../framework/render/dynamicbufferpool.h"
#include "../../framework/render/parameterset.h"
#include "../../framework/render/pipelinedesc.h"
#include "../../framework/render/pipelineobject.h"
#include "../../framework/render/profiler.h"
#include "../../framework/render/rasterview.h"
#include "../../framework/render/rootsignature.h"
#include "../../framework/render/rootsignaturedesc.h"
#include "../../framework/render/texture.h"

#include <cstddef>
#include <cstring>
#include <utility>

using namespace cauldron;

namespace
{
    struct DebugMeshConstants
    {
        Mat4  ViewProjection;
        float LightDirAndAmbient[4];
        float Intensity[4];
    };

    constexpr float g_LightDirection[3] = {0.35f, 0.85f, 0.40f};
    constexpr float g_Ambient           = 0.35f;
}  // namespace

DebugMeshRenderModule::~DebugMeshRenderModule()
{
    delete m_pParameterSet;
    delete m_pPipeline;
    delete m_pRootSignature;
}

void DebugMeshRenderModule::Init(const json&)
{
    m_pColorTarget = GetFramework()->GetColorTargetForCallback(GetName());
    m_pDepthTarget = GetFramework()->GetRenderTexture(L"DepthTarget");
    CauldronAssert(ASSERT_CRITICAL, m_pColorTarget != nullptr && m_pDepthTarget != nullptr, L"Couldn't find the render targets for DebugMeshRenderModule.");

    m_pColorRasterView = GetRasterViewAllocator()->RequestRasterView(m_pColorTarget, ViewDimension::Texture2D);
    m_pDepthRasterView = GetRasterViewAllocator()->RequestRasterView(m_pDepthTarget, ViewDimension::Texture2D);

    RootSignatureDesc signatureDesc;
    signatureDesc.AddConstantBufferView(0, ShaderBindStage::VertexAndPixel, 1);
    m_pRootSignature = RootSignature::CreateRootSignature(L"DebugMesh_RootSignature", signatureDesc);

    m_pParameterSet = ParameterSet::CreateParameterSet(m_pRootSignature);
    m_pParameterSet->SetRootConstantBufferResource(GetDynamicBufferPool()->GetResource(), sizeof(DebugMeshConstants), 0);

    PipelineDesc psoDesc;
    psoDesc.SetRootSignature(m_pRootSignature);

    ShaderBuildDesc vertexDesc = ShaderBuildDesc::Vertex(L"debugmesh.hlsl", L"MainVS", ShaderModel::SM6_0);
    ShaderBuildDesc pixelDesc  = ShaderBuildDesc::Pixel(L"debugmesh.hlsl", L"MainPS", ShaderModel::SM6_0);
    psoDesc.AddShaderDesc(vertexDesc);
    psoDesc.AddShaderDesc(pixelDesc);

    std::vector<InputLayoutDesc> inputLayout = {
        InputLayoutDesc(VertexAttributeType::Position, ResourceFormat::RGB32_FLOAT, 0, static_cast<uint32_t>(offsetof(DebugMeshVertex, Position))),
        InputLayoutDesc(VertexAttributeType::Normal, ResourceFormat::RGB32_FLOAT, 0, static_cast<uint32_t>(offsetof(DebugMeshVertex, Normal))),
        InputLayoutDesc(VertexAttributeType::Color0, ResourceFormat::RGB32_FLOAT, 0, static_cast<uint32_t>(offsetof(DebugMeshVertex, Color)))};
    psoDesc.AddInputLayout(inputLayout);
    psoDesc.AddPrimitiveTopology(PrimitiveTopologyType::Triangle);

    RasterDesc rasterDesc;
    rasterDesc.CullingMode = CullMode::None;
    psoDesc.AddRasterStateDescription(&rasterDesc);

    DepthDesc depthDesc;
    depthDesc.DepthEnable      = true;
    depthDesc.DepthWriteEnable = false;
    depthDesc.DepthFunc        = ComparisonFunc::LessEqual;
    psoDesc.AddDepthState(&depthDesc);

    psoDesc.AddRasterFormats(m_pColorTarget->GetFormat(), m_pDepthTarget->GetFormat());
    psoDesc.AddBlendStates({BlendDesc()}, false, false);

    m_pPipeline = PipelineObject::CreatePipelineObject(L"DebugMesh_PipelineObj", psoDesc);

    SetModuleEnabled(false);
    SetModuleReady(true);
}

void DebugMeshRenderModule::SetMesh(std::vector<DebugMeshVertex> vertices, float intensity)
{
    m_Vertices  = std::move(vertices);
    m_Intensity = intensity;
    SetModuleEnabled(!m_Vertices.empty());
}

void DebugMeshRenderModule::Execute(double, CommandList* pCmdList)
{
    GPUScopedProfileCapture debugMeshMarker(pCmdList, L"DebugMesh");

    Barrier barriers[2] = {
        Barrier::Transition(m_pColorTarget->GetResource(),
                            ResourceState::NonPixelShaderResource | ResourceState::PixelShaderResource,
                            ResourceState::RenderTargetResource),
        Barrier::Transition(m_pDepthTarget->GetResource(),
                            ResourceState::NonPixelShaderResource | ResourceState::PixelShaderResource,
                            ResourceState::DepthRead | ResourceState::NonPixelShaderResource | ResourceState::PixelShaderResource)};
    ResourceBarrier(pCmdList, 2, barriers);

    BeginRaster(pCmdList, 1, &m_pColorRasterView, m_pDepthRasterView);

    const UpscalerState   upscalerState = GetFramework()->GetUpscalingState();
    const ResolutionInfo& resolution    = GetFramework()->GetResolutionInfo();
    const bool            renderSized   = upscalerState != UpscalerState::None && upscalerState != UpscalerState::PostUpscale;
    SetViewportScissorRect(pCmdList,
                           0,
                           0,
                           renderSized ? resolution.RenderWidth : resolution.UpscaleWidth,
                           renderSized ? resolution.RenderHeight : resolution.UpscaleHeight,
                           0.f,
                           1.f);

    DebugMeshConstants constants;
    constants.ViewProjection        = GetScene()->GetSceneInfo().CameraInfo.ViewProjectionMatrix;
    constants.LightDirAndAmbient[0] = g_LightDirection[0];
    constants.LightDirAndAmbient[1] = g_LightDirection[1];
    constants.LightDirAndAmbient[2] = g_LightDirection[2];
    constants.LightDirAndAmbient[3] = g_Ambient;
    constants.Intensity[0]          = m_Intensity;
    constants.Intensity[1]          = 0.f;
    constants.Intensity[2]          = 0.f;
    constants.Intensity[3]          = 0.f;
    BufferAddressInfo constantsInfo = GetDynamicBufferPool()->AllocConstantBuffer(sizeof(DebugMeshConstants), &constants);
    m_pParameterSet->UpdateRootConstantBuffer(&constantsInfo, 0);

    const uint32_t    vertexCount = static_cast<uint32_t>(m_Vertices.size());
    void*             pVertices   = nullptr;
    BufferAddressInfo vertexInfo  = GetDynamicBufferPool()->AllocVertexBuffer(vertexCount, sizeof(DebugMeshVertex), &pVertices);
    memcpy(pVertices, m_Vertices.data(), m_Vertices.size() * sizeof(DebugMeshVertex));

    m_pParameterSet->Bind(pCmdList, m_pPipeline);
    SetPipelineState(pCmdList, m_pPipeline);
    SetPrimitiveTopology(pCmdList, PrimitiveTopology::TriangleList);
    SetVertexBuffers(pCmdList, 0, 1, &vertexInfo);
    DrawInstanced(pCmdList, vertexCount);

    EndRaster(pCmdList);

    barriers[0] = Barrier::Transition(m_pColorTarget->GetResource(),
                                      ResourceState::RenderTargetResource,
                                      ResourceState::NonPixelShaderResource | ResourceState::PixelShaderResource);
    barriers[1] = Barrier::Transition(m_pDepthTarget->GetResource(),
                                      ResourceState::DepthRead | ResourceState::NonPixelShaderResource | ResourceState::PixelShaderResource,
                                      ResourceState::NonPixelShaderResource | ResourceState::PixelShaderResource);
    ResourceBarrier(pCmdList, 2, barriers);
}
