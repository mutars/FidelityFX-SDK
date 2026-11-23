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

#include "../framework.h"

#define WIN32_LEAN_AND_MEAN    // Exclude rarely-used stuff from Windows headers
#include <windows.h>

namespace cauldron
{
    struct FrameworkInitParamsInternal
    {
        HINSTANCE InstanceHandle;
        int       CmdShow;
    };

    enum PresentationMode
    {
        PRESENTATIONMODE_WINDOWED,
        PRESENTATIONMODE_BORDERLESS_FULLSCREEN
    };

    enum class ResizeSource
    {
        ClientRect,
        SizeMessage,
        WindowPosMessage
    };

    class WindowSizeListener
    {
    public:
        virtual ~WindowSizeListener() = default;

        virtual void OnFitTested(const MONITORINFO& monitorInfo, uint32_t windowWidth, uint32_t windowHeight) = 0;
        virtual void OnSizeCeilingChanged(const POINT& ceiling) = 0;
        virtual void OnWindowPosCommitted(const SIZE& screen, const SIZE& client, const WINDOWPOS& windowPos) = 0;
        virtual void OnWindowPosDiscarded(const WINDOWPOS& windowPos) = 0;
        virtual void OnCommitReverted(const SIZE& client) = 0;
        virtual void OnWindowResizeRequested(uint32_t windowWidth, uint32_t windowHeight, UINT flags, bool accepted) = 0;
    };

    class FrameworkInternal : public FrameworkImpl
    {
    public:
        FrameworkInternal(Framework* pFramework, const FrameworkInitParams* pInitParams);
        virtual ~FrameworkInternal() = default;

        virtual void Init() override;
        virtual int32_t Run() override;
        virtual void RunBegin() override;
        virtual bool PumpMessages() override;
        virtual void RunEnd() override;
        virtual void ResizeDisplay(uint32_t width, uint32_t height) override { OnResize(width, height); }

        virtual void PreRun() override {}
        virtual void PostRun() override {}
        virtual void Shutdown() override {}

        const HWND GetHWND() const { return m_WindowHandle; }
        void SetHWND(HWND windowHandle);
        HWND CreateAdditionalWindow(const RECT& windowRect) const;
        const PresentationMode GetPresentationMode() const { return m_PresentationMode; }
        ResizeSource GetResizeSource() const { return m_ResizeSource; }

        static void SetWindowSizeListener(WindowSizeListener* pListener) { s_pWindowSizeListener = pListener; }

    private:
        FrameworkInternal() = delete;

        static LRESULT CALLBACK WindowProc(HWND wndHandle, UINT message, WPARAM wParam, LPARAM lParam);
        bool UpdateAllowed() const;
        void ToggleFullscreen();
        void OnWindowMove();
        void OnResize(uint32_t width, uint32_t height);
        void OnFocusLost();
        void OnFocusGained();
        void CommitDisplaySize(uint32_t width, uint32_t height);
        void CommitSizeMessage();
        void OnSizeCeiling(const MINMAXINFO& minMaxInfo);
        void OnWindowPosChanged(const WINDOWPOS& windowPos);
        void CommitWindowPos(const WINDOWPOS& windowPos);
        void RevertWindowPosCommit();
        void ResizeWindowToDisplay(const SIZE& client, const SIZE& frame, UINT flags);
        SIZE WindowFrame() const;

        // Internal members
        HWND             m_WindowHandle = 0;
        HMONITOR         m_Monitor = 0;
        HINSTANCE        m_InstanceHandle;
        int              m_CmdShow = 0;
        RECT             m_WindowRect = {};
        UINT             m_WindowStyle = 0;
        PresentationMode m_PresentationMode = PRESENTATIONMODE_WINDOWED;
        bool             m_sendResizeEvent = false;
        bool             m_Minimized = false;
        bool             m_Quitting = false;
        int32_t          m_ExitCode = 0;

        ResizeSource     m_ResizeSource = ResizeSource::ClientRect;
        uint32_t         m_SizeMessageWidth = 0;
        uint32_t         m_SizeMessageHeight = 0;
        POINT            m_SizeCeiling = {};
        SIZE             m_CommittedClient = {};
        SIZE             m_PreviousClient = {};
        WINDOWPOS        m_CommittedWindowPos = {};
        bool             m_HasCommittedWindowPos = false;

        static WindowSizeListener* s_pWindowSizeListener;
    };

} // namespace cauldron
