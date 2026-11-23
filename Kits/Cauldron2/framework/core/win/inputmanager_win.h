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

#include "../inputmanager.h"

#include <memory>

namespace cauldron
{
    struct WindowsGamingInputReading
    {
        uint64_t Timestamp        = 0;
        uint32_t Buttons          = 0;
        int32_t  Result           = 0;
        double   LeftTrigger      = 0.0;
        double   RightTrigger     = 0.0;
        double   LeftThumbstickX  = 0.0;
        double   LeftThumbstickY  = 0.0;
        double   RightThumbstickX = 0.0;
        double   RightThumbstickY = 0.0;
    };

    class WindowsGamingInputPads;

    class InputManagerInternal : public InputManager
    {
    public:
        InputManagerInternal();
        virtual ~InputManagerInternal();
        
        void PushWheelChange(int64_t wheelChange);
        void RequestXInputProbe() { m_XInputProbeRequested = true; }

        uint32_t GetListedGamePadCount() const;
        int32_t  GetBoundGamePadSlot() const;
        bool     GetBoundGamePadReading(WindowsGamingInputReading& reading) const;
        uint32_t GetXInputProbeCount() const { return m_XInputProbes; }

    protected:

        // This function, called from Update(), needs to be implemented for each platform
        virtual void PollInputStates() override;

    private:
        uint32_t CauldronToWinKeyMapping(KeyboardInputMappings inputID);

        float GetStickValue(int32_t axisValue, int32_t inputDeadZone);
        float GetTriggerValue(int32_t axisValue);

        void PollGamePad(uint32_t prevFrameID);
        void PollXInputGamePad(uint32_t prevFrameID);
        void PollWindowsGamingInputGamePad(uint32_t prevFrameID);
        void SetGamePadButtonUpStates(uint32_t prevFrameID);

    protected:
        
        uint32_t    m_ChangeNumber = 0; // Used to track changes in input state
        int64_t     m_WheelDelta = 0;
        std::mutex  m_WheelMutex;
        bool        m_CapturingState = false;

        bool        m_XInputOnDeviceChange = false;
        bool        m_XInputConnected      = false;
        bool        m_XInputProbeRequested = true;
        uint32_t    m_XInputProbes         = 0;

        std::unique_ptr<WindowsGamingInputPads> m_pWindowsGamingInput;
    };

} // namespace cauldron
