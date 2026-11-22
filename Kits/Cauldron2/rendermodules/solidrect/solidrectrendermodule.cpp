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

#include "solidrectrendermodule.h"

#include "../../framework/core/framework.h"
#include "../../framework/render/commandlist.h"
#include "../../framework/render/profiler.h"
#include "../../framework/render/rasterview.h"
#include "../../framework/render/texture.h"

#include <algorithm>
#include <utility>

using namespace cauldron;

void SolidRectRenderModule::Init(const json&)
{
    // The rectangles go into the image the swap chain render module copies to the back buffer
    m_pRenderTarget = GetFramework()->GetRenderTexture(L"SwapChainProxy");
    CauldronAssert(ASSERT_CRITICAL, m_pRenderTarget != nullptr, L"Couldn't find the render target for SolidRectRenderModule.");

    m_pRasterView = GetRasterViewAllocator()->RequestRasterView(m_pRenderTarget, ViewDimension::Texture2D);

    // Nothing to fill until a host supplies rectangles
    SetModuleEnabled(false);

    // We are now ready for use
    SetModuleReady(true);
}

void SolidRectRenderModule::SetRects(std::vector<SolidRect> rects)
{
    m_Rects = std::move(rects);
    SetModuleEnabled(!m_Rects.empty());
}

void SolidRectRenderModule::Execute(double, CommandList* pCmdList)
{
    GPUScopedProfileCapture solidRectMarker(pCmdList, L"SolidRects");

    // Render modules expect resources coming in/going out to be in a shader read state
    Barrier barrier = Barrier::Transition(m_pRenderTarget->GetResource(),
        ResourceState::NonPixelShaderResource | ResourceState::PixelShaderResource,
        ResourceState::RenderTargetResource);
    ResourceBarrier(pCmdList, 1, &barrier);

    BeginRaster(pCmdList, 1, &m_pRasterView);

    const uint32_t   width    = m_pRenderTarget->GetDesc().Width;
    const uint32_t   height   = m_pRenderTarget->GetDesc().Height;
    ResourceViewInfo viewInfo = m_pRasterView->GetResourceView();
    for (const SolidRect& rect : m_Rects)
    {
        // Only the part of a rectangle inside the target is filled
        const uint32_t left   = (std::min)(rect.Bounds.Left, width);
        const uint32_t top    = (std::min)(rect.Bounds.Top, height);
        const uint32_t right  = (std::min)(rect.Bounds.Right, width);
        const uint32_t bottom = (std::min)(rect.Bounds.Bottom, height);
        if (right <= left || bottom <= top)
            continue;

#if defined(_DX12)
        const Vec4 clearRect(static_cast<float>(left), static_cast<float>(top), static_cast<float>(right), static_cast<float>(bottom));
#elif defined(_VK)
        const Vec4 clearRect(static_cast<float>(left), static_cast<float>(top), static_cast<float>(right - left), static_cast<float>(bottom - top));
#endif // defined(_DX12)
        ClearRenderTargetRects(pCmdList, &viewInfo, rect.Color, 1, &clearRect);
    }

    EndRaster(pCmdList);

    // Render modules expect resources coming in/going out to be in a shader read state
    barrier = Barrier::Transition(m_pRenderTarget->GetResource(),
        ResourceState::RenderTargetResource,
        ResourceState::NonPixelShaderResource | ResourceState::PixelShaderResource);
    ResourceBarrier(pCmdList, 1, &barrier);
}
