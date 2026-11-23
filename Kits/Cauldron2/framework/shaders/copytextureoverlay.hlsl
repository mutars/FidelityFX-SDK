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

#include "shadercommon.h"
#include "fullscreen.hlsl"

cbuffer CBSwapchain : register(b0)
{
    SwapchainCBData swapchainCBData;
}

Texture2D<float4> TextureImg : register(t0);
Texture2D<float4> OverlayImg : register(t1);

// The overlay is premultiplied: its color is already scaled by its alpha
float4 CopyTextureWithOverlayToSwapChainPS(VertexOut VertexIn) : SV_Target
{
    float4 color   = TextureImg[VertexIn.PosOut.xy];
    float4 overlay = OverlayImg[VertexIn.PosOut.xy];
    return float4(overlay.rgb + color.rgb * (1.0 - overlay.a), color.a);
}
