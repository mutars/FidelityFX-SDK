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

#include "../../framework/render/rendermodule.h"

#include <vector>

namespace cauldron
{
    class RasterView;
    class Texture;
}  // namespace cauldron

/**
* @struct SolidRect
*
* A rectangle of display pixels and the color that fills it.
*
* @ingroup CauldronRender
*/
struct SolidRect
{
    cauldron::Rect Bounds   = {0, 0, 0, 0};          ///< The pixels filled, right and bottom exclusive.
    float          Color[4] = {0.f, 0.f, 0.f, 1.f};  ///< The RGBA value the pixels take, written as is.
};

/**
* @class SolidRectRenderModule
*
* The solid rect render module fills the rectangles a host supplies with solid colors, in the
* display resolution image the swap chain presents (SwapChainProxy). Listed after the tone mapper,
* the colors reach the presented buffer unchanged.
*
* @ingroup CauldronRender
*/
class SolidRectRenderModule : public cauldron::RenderModule
{
public:

    /**
    * @brief   Construction.
    */
    SolidRectRenderModule() : RenderModule(L"SolidRectRenderModule") {}

    /**
    * @brief   Destruction.
    */
    virtual ~SolidRectRenderModule() = default;

    /**
    * @brief   Initialization function. Sets up the target and its raster view. The module starts with no rectangles.
    */
    void Init(const json& initData) override;

    /**
    * @brief   Fills the rectangles in list order, each one over the ones before it.
    */
    void Execute(double deltaTime, cauldron::CommandList* pCmdList) override;

    /**
    * @brief   Replaces the rectangles filled from the next frame on. An empty list fills nothing and leaves the module disabled.
    */
    void SetRects(std::vector<SolidRect> rects);

private:
    // No copy, No move
    NO_COPY(SolidRectRenderModule)
    NO_MOVE(SolidRectRenderModule)

private:

    const cauldron::Texture*    m_pRenderTarget = nullptr;
    const cauldron::RasterView* m_pRasterView   = nullptr;
    std::vector<SolidRect>      m_Rects         = {};
};
