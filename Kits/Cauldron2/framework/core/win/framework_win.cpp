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

#if defined(_WINDOWS)

#include "framework_win.h"
#include "uibackend_win.h"
#include "inputmanager_win.h"
#include "../uimanager.h"

#include "../../render/device.h"
#include "../../render/swapchain.h"

#include <dbt.h>
#include <windowsx.h>

using namespace std::experimental;

namespace cauldron
{
    static const wchar_t* const s_WINDOW_CLASS_NAME = L"CauldronSample";

    WindowSizeListener* FrameworkInternal::s_pWindowSizeListener = nullptr;

    FrameworkInternal::FrameworkInternal(Framework* pFramework, const FrameworkInitParams* pInitParams) :
        FrameworkImpl(pFramework),
        m_InstanceHandle(((FrameworkInitParamsInternal*)pInitParams->AdditionalParams)->InstanceHandle),
        m_CmdShow(((FrameworkInitParamsInternal*)pInitParams->AdditionalParams)->CmdShow)
    {
        // Do Windows specific initialization
        WNDCLASSEXW windowClass;

        ZeroMemory(&windowClass, sizeof(WNDCLASSEXW));
        windowClass.cbSize = sizeof(WNDCLASSEXW);
        windowClass.style = CS_HREDRAW | CS_VREDRAW;
        windowClass.lpfnWndProc = FrameworkInternal::WindowProc;
        windowClass.hInstance = m_InstanceHandle;
        windowClass.hCursor = LoadCursor(NULL, IDC_ARROW);
        windowClass.lpszClassName = s_WINDOW_CLASS_NAME;
        windowClass.hIcon = LoadIcon(m_InstanceHandle, MAKEINTRESOURCE(101)); // '#define ICON_IDI 101' is assumed to be included with resource.h
        RegisterClassExW(&windowClass);
    }

    void FrameworkInternal::Init()
    {
        const std::string& resizeSource = m_pFramework->m_Config.ResizeSource;
        if (resizeSource == "SizeMessage")
            m_ResizeSource = ResizeSource::SizeMessage;
        else if (resizeSource == "WindowPosMessage")
            m_ResizeSource = ResizeSource::WindowPosMessage;
        else
            CauldronAssert(ASSERT_CRITICAL, resizeSource == "ClientRect", L"ResizeSource \"%ls\": the display size is taken from \"ClientRect\", \"SizeMessage\" or \"WindowPosMessage\".", StringToWString(resizeSource).c_str());

        // Store the exe name for identifier purposes (used in benchmark gathering)
        wchar_t buf[MAX_PATH];
        GetModuleFileNameW(nullptr, buf, MAX_PATH);
        filesystem::path filePath = buf;
        m_pFramework->m_Config.AppName = filePath.filename();

        // Setup the window for the sample
        m_WindowRect = { 0, 0, (LONG)m_pFramework->m_Config.Width, (LONG)m_pFramework->m_Config.Height };
        m_WindowStyle = WS_OVERLAPPEDWINDOW;
        AdjustWindowRect(&m_WindowRect, m_WindowStyle, FALSE);

        // This makes sure that in a multi-monitor setup with different resolutions, get monitor info returns correct dimensions
        SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);

        // Create the window and store a handle to it
        m_WindowHandle = CreateWindowExW(0,
            s_WINDOW_CLASS_NAME,         // name of the window class
            m_pFramework->m_Name.c_str(),
            m_WindowStyle,
            0,
            0,
            m_WindowRect.right - m_WindowRect.left,
            m_WindowRect.bottom - m_WindowRect.top,
            0,                           // we have no parent window, 0
            0,                           // we aren't using menus, 0
            m_InstanceHandle,            // application handle
            0);                          // used with multiple windows, 0

        // Save the old window rect so we can restore it when moving across monitors when hdr is on.
        GetWindowRect(m_WindowHandle, &m_WindowRect);

        // Get the monitor
        m_Monitor = MonitorFromWindow(m_WindowHandle, MONITOR_DEFAULTTONEAREST);
    }

    void FrameworkInternal::SetHWND(HWND windowHandle)
    {
        m_WindowHandle = windowHandle;
        m_Monitor = MonitorFromWindow(m_WindowHandle, MONITOR_DEFAULTTONEAREST);
    }

    HWND FrameworkInternal::CreateAdditionalWindow(const RECT& windowRect) const
    {
        return CreateWindowExW(0,
            s_WINDOW_CLASS_NAME,
            m_pFramework->m_Name.c_str(),
            m_WindowStyle,
            windowRect.left,
            windowRect.top,
            windowRect.right - windowRect.left,
            windowRect.bottom - windowRect.top,
            0,
            0,
            m_InstanceHandle,
            0);
    }

    LRESULT CALLBACK FrameworkInternal::WindowProc(HWND wndHandle, UINT message, WPARAM wParam, LPARAM lParam)
    {
        const HWND frameworkWindow = GetFramework()->m_pImpl->m_WindowHandle;
        if (frameworkWindow != 0 && wndHandle != frameworkWindow)
            return DefWindowProcW(wndHandle, message, wParam, lParam);

        // foveaed lab, "IgnoreUserInput" (keyboardless mode): keyboard and mouse messages reach neither the UI nor the
        // framework's own keys (Esc quits, Alt+Enter toggles full screen). Windows handles them as for any window.
        const bool userInput = (message >= WM_KEYFIRST && message <= WM_KEYLAST) || (message >= WM_MOUSEFIRST && message <= WM_MOUSELAST) ||
                               (message >= WM_NCMOUSEMOVE && message <= WM_NCXBUTTONDBLCLK) || message == WM_INPUT;
        if (userInput && GetConfig()->IgnoreUserInput)
            return DefWindowProc(wndHandle, message, wParam, lParam);

        // Give first crack at our UI backend as it needs to intercept messages
        MessagePacket msgPacket = { wndHandle, message, wParam, lParam };
        if (GetUIManager() && GetUIManager()->UIBackendMessageHandler(&msgPacket))
            return true;

        Framework* pFramework = GetFramework();

        // Sort through and find what code to run for the message given
        switch (message)
        {

        // Quit the app
        case WM_DESTROY:
        {
            PostQuitMessage(0);
            pFramework->m_pImpl->m_Quitting = true;
            return 0;
        }

        // When close button is clicked on window
        case WM_CLOSE:
        {
            DestroyWindow(wndHandle);
            return 0;
        }

        // Prevent resizing below 640x480 as it can cause issues with resource recreation
        case WM_GETMINMAXINFO:
        {
            LPMINMAXINFO lpmmi = (LPMINMAXINFO)lParam;
            if (pFramework->m_pImpl->m_ResizeSource == ResizeSource::WindowPosMessage)
                pFramework->m_pImpl->OnSizeCeiling(*lpmmi);
            lpmmi->ptMinTrackSize.x = 640;
            lpmmi->ptMinTrackSize.y = 480;
            return 0;
        }

        // Handle window resizing
        case WM_SIZE:
        {
            if (pFramework->m_pImpl->m_ResizeSource == ResizeSource::ClientRect)
            {
                pFramework->m_pImpl->m_sendResizeEvent = true;
            }
            else if (pFramework->m_pImpl->m_ResizeSource == ResizeSource::SizeMessage)
            {
                pFramework->m_pImpl->m_SizeMessageWidth  = LOWORD(lParam);
                pFramework->m_pImpl->m_SizeMessageHeight = HIWORD(lParam);
            }

            // Did we minimize/restore?
            if (wParam == SIZE_MINIMIZED)
            {
                pFramework->m_pImpl->m_Minimized = true;
            }
            else if (wParam == SIZE_RESTORED || wParam == SIZE_MAXIMIZED)
            {
                pFramework->m_pImpl->m_Minimized = false;
            }
            break;
        }

        case WM_EXITSIZEMOVE:
        {
            if (pFramework->m_pImpl->m_ResizeSource == ResizeSource::SizeMessage && pFramework->IsRunning())
            {
                pFramework->m_pImpl->CommitSizeMessage();
                return 0;
            }
            break;
        }

        case WM_WINDOWPOSCHANGED:
        {
            if (pFramework->m_pImpl->m_ResizeSource == ResizeSource::WindowPosMessage)
            {
                if (pFramework->IsRunning() && lParam != 0)
                    pFramework->m_pImpl->OnWindowPosChanged(*reinterpret_cast<const WINDOWPOS*>(lParam));
                return 0;
            }
            break;
        }

        case WM_MOVE:
        {
            pFramework->m_pImpl->OnWindowMove();
            break;
        }

        // Turn off MessageBeep sound on Alt+Enter
        case WM_MENUCHAR: 
        {
            return MNC_CLOSE << 16;
        }

        // Handle key presses from keyboard
        case WM_KEYDOWN:
        case WM_KEYUP:
        {
            if (message == WM_KEYDOWN && wParam == VK_ESCAPE)
            {
                DestroyWindow(wndHandle);
                return 0;
            }
            break;
        }

        case WM_SYSCOMMAND:
        {
            // Swallow the menu key so it doesn't pause the application
            if (wParam == SC_KEYMENU)
            {
                return 0;
            }
            break;
        }
            
        // Handle system key presses from keyboard
        case WM_SYSKEYDOWN:
        case WM_SYSKEYUP:
        {
            const bool altKeyDown = (lParam & (1 << 29));
            if (message == WM_SYSKEYDOWN && (wParam == VK_RETURN) && altKeyDown) // Alt+enter only toggles in/out windowed and border-less full screen
                pFramework->m_pImpl->ToggleFullscreen();
            break;
        }

        // Mouse wheel can't be polled, so push any state changes to input manager
        case WM_MOUSEWHEEL:
        {
            // Mouse wheel will be set to -1 -> 1 according to WHEEL_DELTA. i.e. full +WHEEL_DELTA == 1.f mouse wheel axis value
            int64_t wheelValue = GET_WHEEL_DELTA_WPARAM(wParam) / (WHEEL_DELTA);
            static_cast<InputManagerInternal*>(GetInputManager())->PushWheelChange(wheelValue);
            break;
        }

        case WM_DEVICECHANGE:
        {
            if (wParam == DBT_DEVNODES_CHANGED && GetInputManager())
                static_cast<InputManagerInternal*>(GetInputManager())->RequestXInputProbe();
            break;
        }

        // Double click caption bar
        case WM_NCLBUTTONDBLCLK:
        {
            if (wParam == HTCAPTION)
            {
                // Tell the InputManager to ignore input for this frame
                // as we don't want to track left clicks associated with NCL DBLCLK
                GetInputManager()->IgnoreInputForFrame();
            }
            break;
        }

        // Lost focus
        case WM_KILLFOCUS:
        {
            pFramework->m_pImpl->OnFocusLost();
            break;
        }

        // Gained focus
        case WM_SETFOCUS:
        {
            pFramework->m_pImpl->OnFocusGained();
            break;
        }

        }

        // Handle any messages the switch statement didn't
        return DefWindowProcW(wndHandle, message, wParam, lParam);
    }

    void FrameworkInternal::ToggleFullscreen()
    {
        m_PresentationMode = (m_PresentationMode == PRESENTATIONMODE_WINDOWED) ? PRESENTATIONMODE_BORDERLESS_FULLSCREEN : PRESENTATIONMODE_WINDOWED;
        CauldronAssert(ASSERT_CRITICAL, m_pFramework->m_pDevice != nullptr, L"Can't toggle presentation mode without a device");

        // Flush the GPU to make sure we don't change anything still active
        m_pFramework->m_pDevice->FlushAllCommandQueues();

        // Set the full screen mode
        if (m_PresentationMode == PRESENTATIONMODE_BORDERLESS_FULLSCREEN)
        {
            // Save the old window rect so we can restore it when exiting fullscreen mode.
            GetWindowRect(m_WindowHandle, &m_WindowRect);

            // Make the window border-less so that the client area can fill the screen.
            SetWindowLong(m_WindowHandle, GWL_STYLE, m_WindowStyle & ~(WS_CAPTION | WS_MAXIMIZEBOX | WS_MINIMIZEBOX | WS_SYSMENU | WS_THICKFRAME));

            MONITORINFO monitorInfo;
            monitorInfo.cbSize = sizeof(monitorInfo);
            GetMonitorInfo(MonitorFromWindow(m_WindowHandle, MONITOR_DEFAULTTONEAREST), &monitorInfo);

            SetWindowPos(m_WindowHandle, HWND_NOTOPMOST, monitorInfo.rcMonitor.left, monitorInfo.rcMonitor.top,
                monitorInfo.rcMonitor.right - monitorInfo.rcMonitor.left, monitorInfo.rcMonitor.bottom - monitorInfo.rcMonitor.top,
                SWP_FRAMECHANGED | SWP_NOACTIVATE);

            ShowWindow(m_WindowHandle, SW_MAXIMIZE);
        }
        else
        {
            // Restore the window's attributes and size.
            SetWindowLong(m_WindowHandle, GWL_STYLE, m_WindowStyle);

            SetWindowPos(m_WindowHandle, HWND_NOTOPMOST, m_WindowRect.left, m_WindowRect.top,
                m_WindowRect.right - m_WindowRect.left, m_WindowRect.bottom - m_WindowRect.top,
                SWP_FRAMECHANGED | SWP_NOACTIVATE);

            ShowWindow(m_WindowHandle, SW_NORMAL);
        }

        // Need to also update all of the resolution-size based resources
        RECT clientRect = {};
        GetClientRect(m_WindowHandle, &clientRect);
        OnResize(clientRect.right - clientRect.left, clientRect.bottom - clientRect.top);
    }

    void FrameworkInternal::OnWindowMove()
    {
        HMONITOR currentMonitor = MonitorFromWindow(m_WindowHandle, MONITOR_DEFAULTTONEAREST);
        if (m_Monitor != currentMonitor && GetFramework()->GetSwapChain()->GetSwapChainDisplayMode() != DisplayMode::DISPLAYMODE_LDR)
        {
            CauldronWarning(L"Cannot move window across monitors as we are rendering HDR output according to current display's HDR mode and colour volume.");

            SetWindowPos(m_WindowHandle,
                         HWND_NOTOPMOST,
                         m_WindowRect.left,
                         m_WindowRect.top,
                         m_WindowRect.right - m_WindowRect.left,
                         m_WindowRect.bottom - m_WindowRect.top,
                         SWP_FRAMECHANGED | SWP_NOACTIVATE);

            ShowWindow(m_WindowHandle, SW_NORMAL);
        }
    }

    void FrameworkInternal::OnResize(uint32_t width, uint32_t height)
    {
        // Might not be created yet
        if (!m_pFramework->m_pSwapChain)
            return;

        // Detect minimize
        if (m_pFramework->m_pImpl->m_Minimized)
            return;

        // Reject unsafe enlarging resizes before flushing or recreating GPU resources.
        if (!m_pFramework->ValidateVideoMemoryForResize(width, height))
            return;

        // Store the new width/height (as both render and display resolution)
        // Pick the right method for doing the update
        if (m_pFramework->m_UpscalerEnabled && m_pFramework->m_ResolutionUpdaterFn)
            m_pFramework->m_ResolutionInfo = m_pFramework->m_ResolutionUpdaterFn(width, height);
        else
            m_pFramework->m_ResolutionInfo = {width, height, width, height, width, height};

        // Flush everything before resizing resources (can't have anything in the pipes)
        CauldronAssert(ASSERT_ERROR,
                       std::this_thread::get_id() == GetFramework()->MainThreadID(),
                       L"Cauldron: OnResize: Expecting OnResize to be called on MainThread. Not thread safe!");
        GetDevice()->FlushAllCommandQueues();

        // Resize swapchain (only takes display resolution)
        GetSwapChain()->OnResize(m_pFramework->m_ResolutionInfo.DisplayWidth, m_pFramework->m_ResolutionInfo.DisplayHeight);

        // Trigger a resize event for the framework
        m_pFramework->ResizeEvent();
    }

    void FrameworkInternal::OnFocusLost()
    {
        m_pFramework->FocusLostEvent();
    }

    void FrameworkInternal::OnFocusGained()
    {
        m_pFramework->FocusGainedEvent();
    }

    void FrameworkInternal::RunBegin()
    {
        // Show the window if needed
        // (foveaed lab, "RunInBackground": minimized and never active, so the user's keyboard and mouse never reach it)
        ShowWindow(m_WindowHandle, m_pFramework->m_Config.RunInBackground ? SW_SHOWMINNOACTIVE : m_CmdShow);

        // Init presentation mode
        m_PresentationMode = m_pFramework->m_Config.Fullscreen ? PRESENTATIONMODE_BORDERLESS_FULLSCREEN : PRESENTATIONMODE_WINDOWED;
        if (m_PresentationMode == PRESENTATIONMODE_BORDERLESS_FULLSCREEN)
        {
            // Save the old window rect so we can restore it when exiting full screen mode.
            GetWindowRect(m_WindowHandle, &m_WindowRect);

            // Make the window border-less so that the client area can fill the screen.
            SetWindowLong(m_WindowHandle, GWL_STYLE, m_WindowStyle & ~(WS_CAPTION | WS_MAXIMIZEBOX | WS_MINIMIZEBOX | WS_SYSMENU | WS_THICKFRAME));

            MONITORINFO monitorInfo;
            monitorInfo.cbSize = sizeof(monitorInfo);
            GetMonitorInfo(MonitorFromWindow(m_WindowHandle, MONITOR_DEFAULTTONEAREST), &monitorInfo);

            SetWindowPos(m_WindowHandle,
                         HWND_NOTOPMOST,
                         monitorInfo.rcMonitor.left,
                         monitorInfo.rcMonitor.top,
                         monitorInfo.rcMonitor.right - monitorInfo.rcMonitor.left,
                         monitorInfo.rcMonitor.bottom - monitorInfo.rcMonitor.top,
                         SWP_FRAMECHANGED | SWP_NOACTIVATE);

            ShowWindow(m_WindowHandle, SW_MAXIMIZE);
        }

        // foveaed lab, "RunInBackground": Windows must not slow the process down when its window is not in front
        // (EcoQoS execution speed) and must keep honoring its timer resolution when the window is minimized or occluded.
        if (m_pFramework->m_Config.RunInBackground)
        {
            PROCESS_POWER_THROTTLING_STATE throttling = {};
            throttling.Version     = PROCESS_POWER_THROTTLING_CURRENT_VERSION;
            throttling.ControlMask = PROCESS_POWER_THROTTLING_EXECUTION_SPEED | 0x4; // 0x4: PROCESS_POWER_THROTTLING_IGNORE_TIMER_RESOLUTION
            throttling.StateMask   = 0;                                             // both off: no throttling
            if (!SetProcessInformation(GetCurrentProcess(), ProcessPowerThrottling, &throttling, sizeof(throttling)))
                CauldronWarning(L"RunInBackground: SetProcessInformation(ProcessPowerThrottling) failed (%u).", GetLastError());
        }

        if (m_ResizeSource == ResizeSource::WindowPosMessage)
        {
            RECT clientRect = {};
            GetClientRect(m_WindowHandle, &clientRect);
            m_CommittedClient = { clientRect.right - clientRect.left, clientRect.bottom - clientRect.top };
        }

        // Everything is now initialized and we are entering the "running" state
        m_pFramework->m_Running.store(true);
    }

    int32_t FrameworkInternal::Run()
    {
        RunBegin();

        // Main loop
        bool running = true;
        while (running)
        {
            GetDevice()->UpdateAntiLag2();

            running = PumpMessages();

            if (UpdateAllowed())
                m_pFramework->MainLoop();
        }

        return m_ExitCode;
    }

    bool FrameworkInternal::PumpMessages()
    {
        // Check to see if any messages are waiting in the queue
        bool quit = false;
        MSG msg = { 0 };
        while (PeekMessage(&msg, 0, 0, 0, PM_REMOVE))
        {
            TranslateMessage(&msg); // Translate keystroke messages into the right format
            if (msg.message == WM_QUIT) // DispatchMessage resets the msg so the outer loop never sees the QUIT event
            {
                m_ExitCode = static_cast<char>(msg.wParam);
                quit = true;
                break;
            }
            DispatchMessage(&msg);  // Send the message to the WindowProc function
        }

        if (UpdateAllowed() && m_sendResizeEvent)
        {
            RECT clientRect = {};
            GetClientRect(m_WindowHandle, &clientRect);
            CommitDisplaySize(clientRect.right - clientRect.left, clientRect.bottom - clientRect.top);

            m_sendResizeEvent = false;
        }

        return !quit;
    }

    void FrameworkInternal::CommitDisplaySize(uint32_t width, uint32_t height)
    {
        const ResolutionInfo& resInfo = m_pFramework->GetResolutionInfo();
        if (width != 0 && height != 0 && (width != resInfo.DisplayWidth || height != resInfo.DisplayHeight))
            m_pFramework->ResizeDisplay(width, height);
    }

    void FrameworkInternal::CommitSizeMessage()
    {
        if (m_SizeMessageWidth == 0 || m_SizeMessageHeight == 0)
            return;

        RECT windowRect = {};
        RECT clientRect = {};
        GetWindowRect(m_WindowHandle, &windowRect);
        GetClientRect(m_WindowHandle, &clientRect);
        const LONG borderWidth  = (windowRect.right - windowRect.left) - (clientRect.right - clientRect.left);
        const LONG borderHeight = (windowRect.bottom - windowRect.top) - (clientRect.bottom - clientRect.top);
        const SIZE border       = { borderWidth > 0 ? borderWidth : 0, borderHeight > 0 ? borderHeight : 0 };

        MONITORINFO monitorInfo = {};
        monitorInfo.cbSize      = sizeof(monitorInfo);
        GetMonitorInfoA(MonitorFromWindow(m_WindowHandle, MONITOR_DEFAULTTONEAREST), &monitorInfo);

        const uint32_t windowWidth  = m_SizeMessageWidth + static_cast<uint32_t>(border.cx);
        const uint32_t windowHeight = m_SizeMessageHeight + static_cast<uint32_t>(border.cy);
        const bool     fits         = windowWidth <= static_cast<uint32_t>(monitorInfo.rcWork.right - monitorInfo.rcWork.left) &&
                                      windowHeight <= static_cast<uint32_t>(monitorInfo.rcWork.bottom - monitorInfo.rcWork.top);
        if (s_pWindowSizeListener)
            s_pWindowSizeListener->OnFitTested(monitorInfo, windowWidth, windowHeight);

        const SIZE client = { static_cast<LONG>(fits ? m_SizeMessageWidth : m_SizeMessageWidth / 2), static_cast<LONG>(fits ? m_SizeMessageHeight : m_SizeMessageHeight / 2) };
        CommitDisplaySize(static_cast<uint32_t>(client.cx), static_cast<uint32_t>(client.cy));
        ResizeWindowToDisplay(client, border, SWP_NOMOVE | SWP_SHOWWINDOW);
    }

    void FrameworkInternal::OnSizeCeiling(const MINMAXINFO& minMaxInfo)
    {
        if (minMaxInfo.ptMaxTrackSize.x == m_SizeCeiling.x && minMaxInfo.ptMaxTrackSize.y == m_SizeCeiling.y)
            return;

        m_SizeCeiling = minMaxInfo.ptMaxTrackSize;
        if (s_pWindowSizeListener)
            s_pWindowSizeListener->OnSizeCeilingChanged(m_SizeCeiling);
    }

    void FrameworkInternal::OnWindowPosChanged(const WINDOWPOS& windowPos)
    {
        const bool committedBefore = m_HasCommittedWindowPos && windowPos.x == m_CommittedWindowPos.x && windowPos.y == m_CommittedWindowPos.y &&
                                     windowPos.cx == m_CommittedWindowPos.cx && windowPos.cy == m_CommittedWindowPos.cy;
        if (committedBefore)
        {
            if (s_pWindowSizeListener)
                s_pWindowSizeListener->OnWindowPosDiscarded(windowPos);
        }
        else if ((windowPos.flags & SWP_NOSIZE) != 0)
        {
            RevertWindowPosCommit();
        }
        else
        {
            CommitWindowPos(windowPos);
        }
    }

    void FrameworkInternal::CommitWindowPos(const WINDOWPOS& windowPos)
    {
        const SIZE frame  = WindowFrame();
        const SIZE screen = { GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN) };

        SIZE client = { windowPos.cx - frame.cx, windowPos.cy - frame.cy };
        if (m_SizeCeiling.x > 0 && client.cx + frame.cx > m_SizeCeiling.x)
            client.cx = m_SizeCeiling.x - frame.cx;
        if (m_SizeCeiling.y > 0 && client.cy + frame.cy > m_SizeCeiling.y)
            client.cy = m_SizeCeiling.y - frame.cy;
        if (screen.cx > 0 && client.cx > screen.cx)
            client.cx = screen.cx;
        if (screen.cy > 0 && client.cy > screen.cy)
            client.cy = screen.cy;

        if (client.cx <= 0 || client.cy <= 0 || (client.cx == m_CommittedClient.cx && client.cy == m_CommittedClient.cy))
            return;

        m_PreviousClient        = m_CommittedClient;
        m_CommittedClient       = client;
        m_CommittedWindowPos    = windowPos;
        m_HasCommittedWindowPos = true;

        CommitDisplaySize(static_cast<uint32_t>(client.cx), static_cast<uint32_t>(client.cy));
        if (s_pWindowSizeListener)
            s_pWindowSizeListener->OnWindowPosCommitted(screen, client, windowPos);

        ResizeWindowToDisplay(client, frame, SWP_NOMOVE | SWP_FRAMECHANGED | SWP_NOACTIVATE);
    }

    void FrameworkInternal::RevertWindowPosCommit()
    {
        if (m_PreviousClient.cx <= 0 || m_PreviousClient.cy <= 0)
            return;

        m_CommittedClient = m_PreviousClient;
        CommitDisplaySize(static_cast<uint32_t>(m_CommittedClient.cx), static_cast<uint32_t>(m_CommittedClient.cy));
        if (s_pWindowSizeListener)
            s_pWindowSizeListener->OnCommitReverted(m_CommittedClient);
    }

    void FrameworkInternal::ResizeWindowToDisplay(const SIZE& client, const SIZE& frame, UINT flags)
    {
        const uint32_t windowWidth  = static_cast<uint32_t>(client.cx + frame.cx);
        const uint32_t windowHeight = static_cast<uint32_t>(client.cy + frame.cy);
        const bool     accepted     = SetWindowPos(m_WindowHandle, nullptr, 0, 0, static_cast<int>(windowWidth), static_cast<int>(windowHeight), flags) != FALSE;
        if (s_pWindowSizeListener)
            s_pWindowSizeListener->OnWindowResizeRequested(windowWidth, windowHeight, flags, accepted);
    }

    SIZE FrameworkInternal::WindowFrame() const
    {
        RECT frame = {};
        AdjustWindowRectEx(&frame, static_cast<DWORD>(GetWindowLongPtrW(m_WindowHandle, GWL_STYLE)), GetMenu(m_WindowHandle) != nullptr,
                           static_cast<DWORD>(GetWindowLongPtrW(m_WindowHandle, GWL_EXSTYLE)));
        const LONG width  = frame.right - frame.left;
        const LONG height = frame.bottom - frame.top;
        return { width > 0 ? width : 0, height > 0 ? height : 0 };
    }

    void FrameworkInternal::RunEnd()
    {
        DestroyWindow(m_WindowHandle);

        // Remove the quit message the window's destruction posted
        MSG quitMessage = {};
        PeekMessageW(&quitMessage, nullptr, WM_QUIT, WM_QUIT, PM_REMOVE);

        UnregisterClassW(s_WINDOW_CLASS_NAME, m_InstanceHandle);
    }

    // Only update if we aren't minimized and we aren't quitting
    // (foveaed lab, "RunInBackground": minimized too; OnResize still ignores the minimized size)
    bool FrameworkInternal::UpdateAllowed() const
    {
        return (!m_Minimized || m_pFramework->m_Config.RunInBackground) && !m_Quitting;
    }

} // namespace cauldron

#endif // #if defined(_WINDOWS)
