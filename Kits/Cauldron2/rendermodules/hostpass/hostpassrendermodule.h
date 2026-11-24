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

#include <functional>

/**
* @class HostPassRenderModule
*
* The host pass render module hands its command list to a recorder a host supplies, at the module's
* place in the render module order. The recorder records into the list as it is given, with the
* framework's resource view heaps set; every render module records its own list, so nothing it binds
* reaches another module. Without a recorder the module is disabled and records no list.
*
* @ingroup CauldronRender
*/
class HostPassRenderModule : public cauldron::RenderModule
{
public:

    using Recorder = std::function<void(cauldron::CommandList*)>;

    /**
    * @brief   Construction.
    */
    HostPassRenderModule() : RenderModule(L"HostPassRenderModule") {}

    /**
    * @brief   Destruction.
    */
    virtual ~HostPassRenderModule() = default;

    /**
    * @brief   Initialization function. The module starts with no recorder.
    */
    void Init(const json& initData) override;

    /**
    * @brief   Calls the recorder with the module's command list.
    */
    void Execute(double deltaTime, cauldron::CommandList* pCmdList) override;

    /**
    * @brief   Replaces the recorder called from the next frame on. An empty recorder leaves the module disabled.
    */
    void SetRecorder(Recorder recorder);

    /**
    * @brief   While on, the module keeps the command list it records alive after the frame's submission, until it records its
    *          next list or holding is turned off, so the list can be submitted once more. Off by default.
    */
    void SetHoldCommandList(bool hold);

    /**
    * @brief   The next frame the module records submits the held command list once more, right after that frame's own list,
    *          preceded by a list the entry recorder records when one is given. Returns false when no list is held.
    */
    bool ResubmitHeldCommandListOnce(Recorder entryRecorder);

    /**
    * @brief   Returns whether the held command list is to be submitted once more.
    */
    bool HeldCommandListResubmitPending() const { return m_ResubmitHeldCmdList; }

private:
    // No copy, No move
    NO_COPY(HostPassRenderModule)
    NO_MOVE(HostPassRenderModule)

    void HandBackHeldCommandList();

private:

    Recorder               m_Recorder              = {};
    bool                   m_HoldCmdList           = false;
    cauldron::CommandList* m_pHeldCmdList          = nullptr;
    bool                   m_ResubmitHeldCmdList   = false;
    Recorder               m_ResubmitEntryRecorder = {};
};
