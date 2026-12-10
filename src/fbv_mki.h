#pragma once

#include <Arduino.h>
#include <string.h>

class FbvMki
{
    enum Mode : uint8_t
    {
        MODE_TONEX,
        MODE_LOOPER,
        MODE_DRUMMER
    };

    enum LedId : uint8_t
    {
        LED_CHANNEL_A = 0x20,
        LED_CHANNEL_B = 0x30,
        LED_CHANNEL_C = 0x40,
        LED_CHANNEL_D = 0x50,
        LED_REVERB = 0x21,
        LED_TREMOLO = 0x31,
        LED_MODULATION = 0x41,
        LED_DELAY = 0x51,
        LED_TAP_TEMPO = 0x61,
        LED_FX_LOOP = 0x02,
        LED_STOMP_1 = 0x12,
        LED_STOMP_2 = 0x22,
        LED_STOMP_3 = 0x32,
        LED_PEDAL_1_GREEN = 0x03,
        LED_PEDAL_1_RED = 0x13
    };

    static const uint32_t FX_LOOP_LONG_PRESS_MS = 3000;
    static const uint32_t SWITCH_DEBOUNCE_MS = 30;

public:
    FbvMki()
        : frameLength_(0),
          frameExpected_(0),
          bleConnected_(false),
        bleConnectionKnown_(false),
          bleStateChangePending_(false),
          pendingBleConnected_(false),
          welcomePhase_(0),
          connectedAtMs_(0),
          welcomeAtMs_(0),
          presetNameValid_(false),
          presetNameScrollIndex_(0),
          presetNameScrollMs_(0),
          presetLocationKnown_(false),
          presetSeparatorProbePhase_(0),
          presetSeparatorProbeAtMs_(0),
          expressionPositionReported_(false),
          wahPositionReported_(false),
          lastExpressionPosition_(0),
          lastWahPosition_(0),
          receivedRxByte_(false),
          displayTxSent_(false),
          presetLocationTxPending_(false),
          lcdTextTxPending_(false),
          refreshTxPending_(false),
          refreshMonitorActive_(false),
          refreshRetryUsed_(false),
          fbvAliveSeen_(false),
          lastRxByteAtMs_(0),
          lastDisplayTxAtMs_(0),
          refreshReason_("startup"),
          refreshStartedAtMs_(0),
          refreshRxBytes_(0),
          mode_(MODE_TONEX),
          fxLoopRawPressed_(false),
          fxLoopDebouncePending_(false),
          fxLoopRawChangedAtMs_(0),
          fxLoopPressed_(false),
          fxLoopPressedAtMs_(0),
          pedal1RawPressed_(false),
          pedal1DebouncePending_(false),
          pedal1RawChangedAtMs_(0),
          pedal1Pressed_(false),
          wahSelected_(false),
          fxLoopLedOn_(false),
          fxLoopLedUpdatedAtMs_(0),
          compressorEnabled_(false),
          gateEnabled_(false),
          delayEnabled_(false),
          modulationEnabled_(false),
          reverbEnabled_(false),
          modTypeKnown_(false),
          modType_(0),
          tempoKnown_(false),
          tempoBpm_(120.0f),
          tapTempoLedOn_(false),
          tapTempoLedUpdatedAtMs_(0)
    {
        memset(frame_, 0, sizeof(frame_));
        presetName_[0] = '\0';
        presetLocation_[0] = '?';
        presetLocation_[1] = '-';
        presetLocation_[2] = '?';
        presetSeparatorProbeLocation_[0] = '1';
        presetSeparatorProbeLocation_[1] = '-';
        presetSeparatorProbeLocation_[2] = '1';
        memset(pendingPresetLocation_, 0, sizeof(pendingPresetLocation_));
        memset(pendingLcdText_, ' ', sizeof(pendingLcdText_));
        memset(pendingLedStates_, 0xFF, sizeof(pendingLedStates_));
    }

    void begin()
    {
        Serial1.begin(31250, SERIAL_8N1, 18, 17);
        Serial1.setRxBufferSize(128);
        refreshTxPending_ = true;
        sendLcdText("BLE SEARCHING");
        queueModeLeds();
    }

    void poll()
    {
        while (Serial1.available() > 0)
        {
            const uint8_t value =
                static_cast<uint8_t>(Serial1.read());
            lastRxByteAtMs_ = millis();
            receivedRxByte_ = true;
            if (refreshMonitorActive_)
            {
                ++refreshRxBytes_;
            }
            readByte(value);
        }

        const uint32_t now = millis();
        if (refreshMonitorActive_ &&
            (uint32_t)(now - refreshStartedAtMs_) >= 2000)
        {
            refreshMonitorActive_ = false;
            if (refreshRxBytes_ == 0)
            {
                Serial.println("[FBV] Refresh check: no RX activity in 2 s; this is not a failure because no handshake is guaranteed.");
                if (!refreshRetryUsed_ && !refreshTxPending_)
                {
                    refreshRetryUsed_ = true;
                    queueRefreshAttempt("no-RX retry");
                }
            }
            else
            {
                Serial.printf("[FBV] Refresh check: observed %lu RX byte(s) in 2 s; the protocol does not define an acknowledgement.\n",
                              static_cast<unsigned long>(refreshRxBytes_));
            }
        }
        applyPendingBleState(now);
        if (presetSeparatorProbePhase_ != 0 &&
            (uint32_t)(now - presetSeparatorProbeAtMs_) >= 2000)
        {
            if (presetSeparatorProbePhase_ < 5)
            {
                ++presetSeparatorProbePhase_;
                sendPresetSeparatorCandidate(presetSeparatorProbePhase_);
                presetSeparatorProbeAtMs_ = now;
            }
            else
            {
                presetSeparatorProbePhase_ = 0;
                queuePresetLocation(presetLocation_);
                Serial.println("[FBV] Display test complete; restored the current preset location.");
            }
        }
        updateLcd(now);
        updateModeLeds(now);
        updateDebouncedSwitches(now);
        serviceDisplayTx();
    }

    void setBleConnected(bool connected)
    {
        portENTER_CRITICAL(&displayTxMux_);
        pendingBleConnected_ = connected;
        bleStateChangePending_ = true;
        portEXIT_CRITICAL(&displayTxMux_);
    }

    void requestRefresh()
    {
        scheduleRefresh("console command");
    }

    void onToneXControlChange(uint8_t cc, uint8_t value)
    {
        if (mode_ != MODE_TONEX)
        {
            return;
        }

        switch (cc)
        {
        case 2:
            delayEnabled_ = value >= 64;
            queueLedState(LED_DELAY, delayEnabled_);
            break;
        case 14:
            gateEnabled_ = value >= 64;
            queueLedState(LED_STOMP_2, gateEnabled_);
            break;
        case 18:
            compressorEnabled_ = value >= 64;
            queueLedState(LED_STOMP_1, compressorEnabled_);
            break;
        case 32:
            modulationEnabled_ = value >= 64;
            queueLedState(LED_MODULATION, modulationEnabled_);
            queueLedState(LED_TREMOLO,
                          modulationEnabled_ && modTypeKnown_ && modType_ == 1);
            break;
        case 33:
            modType_ = value;
            modTypeKnown_ = true;
            queueLedState(LED_TREMOLO,
                          modulationEnabled_ && modType_ == 1);
            break;
        case 75:
            reverbEnabled_ = value >= 64;
            queueLedState(LED_REVERB, reverbEnabled_);
            break;
        case 88:
            setTempoBpm(40.0f + (static_cast<float>(value) / 127.0f) * 200.0f);
            break;
        case 99:
            setTempoBpm(value < 40 ? 40.0f : static_cast<float>(value));
            break;
        case 100:
            setTempoBpm(static_cast<float>(value) + 100.0f);
            break;
        default:
            break;
        }
    }

    void setPresetName(const char* name)
    {
        if (name == nullptr)
        {
            return;
        }
        if (presetNameValid_ && strcmp(presetName_, name) == 0)
        {
            if (mode_ == MODE_TONEX && bleConnected_ && welcomePhase_ == 0)
            {
                renderPresetName();
            }
            return;
        }
        strncpy(presetName_, name, sizeof(presetName_) - 1);
        presetName_[sizeof(presetName_) - 1] = '\0';
        presetNameValid_ = true;
        presetNameScrollIndex_ = 0;
        presetNameScrollMs_ = millis();

        if (mode_ == MODE_TONEX && bleConnected_ && welcomePhase_ == 0)
        {
            renderPresetName();
        }
    }

    void setPresetLocation(uint16_t bank, uint16_t patch)
    {
        const char bankChar = bank >= 1 && bank <= 5
            ? static_cast<char>('0' + bank)
            : '?';
        const char patchChar = patch >= 1 && patch <= 4
            ? static_cast<char>('0' + patch)
            : '?';

        presetLocation_[0] = bankChar;
        presetLocation_[1] = '-';
        presetLocation_[2] = patchChar;
        presetLocationKnown_ = bank >= 1 && bank <= 5 &&
                               patch >= 1 && patch <= 4;
        updatePresetSlotLeds();
        if (presetSeparatorProbePhase_ == 0)
        {
            queuePresetLocation(presetLocation_);
        }
    }

    void startPresetSeparatorProbe()
    {
        if (presetSeparatorProbePhase_ != 0)
        {
            Serial.println("[FBV] Display test is already running.");
            return;
        }

        presetSeparatorProbeLocation_[0] =
            presetLocationKnown_ ? presetLocation_[0] : '1';
        presetSeparatorProbeLocation_[1] = '-';
        presetSeparatorProbeLocation_[2] =
            presetLocationKnown_ ? presetLocation_[2] : '1';

        presetSeparatorProbePhase_ = 1;
        sendPresetSeparatorCandidate(presetSeparatorProbePhase_);
        presetSeparatorProbeAtMs_ = millis();
    }

private:
    void applyPendingBleState(uint32_t now)
    {
        bool stateChanged = false;
        bool connected = false;
        portENTER_CRITICAL(&displayTxMux_);
        if (bleStateChangePending_)
        {
            connected = pendingBleConnected_;
            bleStateChangePending_ = false;
            stateChanged = true;
        }
        portEXIT_CRITICAL(&displayTxMux_);

        if (!stateChanged)
        {
            return;
        }

        if (connected == bleConnected_)
        {
            return;
        }

        bleConnected_ = connected;
        bleConnectionKnown_ = true;
        if (connected)
        {
            connectedAtMs_ = now;
            welcomePhase_ = 1;
            sendLcdText("BLE CONNECTED");
            scheduleRefresh("BLE connection");
        }
        else
        {
            welcomePhase_ = 0;
            if (mode_ == MODE_LOOPER)
            {
                sendLcdText("Looper");
            }
            else if (mode_ == MODE_DRUMMER)
            {
                sendLcdText("Drummer");
            }
            else
            {
                sendLcdText("BLE DISCONNECTED");
            }
        }
    }

    void sendPresetSeparatorCandidate(uint8_t phase)
    {
        static const char separators[] = {'.', '/', '_', ':', '='};
        const char separator = separators[phase - 1];
        char location[] = {
            presetSeparatorProbeLocation_[0],
            separator,
            presetSeparatorProbeLocation_[2]
        };
        queuePresetLocation(location);
        Serial.printf("[FBV] Display test %u/5: separator '%c' (ASCII 0x%02X).\n",
                      phase, separator, static_cast<uint8_t>(separator));
    }

    void queuePresetLocation(const char location[3])
    {
        portENTER_CRITICAL(&displayTxMux_);
        memcpy(pendingPresetLocation_, location, sizeof(pendingPresetLocation_));
        presetLocationTxPending_ = true;
        portEXIT_CRITICAL(&displayTxMux_);
    }

    void queueLcdText(const uint8_t text[16])
    {
        portENTER_CRITICAL(&displayTxMux_);
        memcpy(pendingLcdText_, text, sizeof(pendingLcdText_));
        lcdTextTxPending_ = true;
        portEXIT_CRITICAL(&displayTxMux_);
    }

    void queueLedState(uint8_t ledId, bool enabled)
    {
        portENTER_CRITICAL(&displayTxMux_);
        pendingLedStates_[ledId] = enabled ? 1 : 0;
        portEXIT_CRITICAL(&displayTxMux_);
    }

    void serviceDisplayTx()
    {
        static const uint32_t RS485_IDLE_GUARD_MS = 10;
        const uint32_t now = millis();
        if (Serial1.available() > 0 ||
            (receivedRxByte_ &&
             (uint32_t)(now - lastRxByteAtMs_) < RS485_IDLE_GUARD_MS) ||
            (displayTxSent_ &&
             (uint32_t)(now - lastDisplayTxAtMs_) < 2))
        {
            return;
        }

        if (refreshTxPending_)
        {
            refreshTxPending_ = false;
            sendInitSequence();
            Serial1.flush();
            lastDisplayTxAtMs_ = millis();
            displayTxSent_ = true;
            refreshStartedAtMs_ = lastDisplayTxAtMs_;
            refreshRxBytes_ = 0;
            refreshMonitorActive_ = true;
            queueCurrentDisplay();
            Serial.printf("[FBV] Refresh (%s): initialization sent; cached display values queued.\n",
                          refreshReason_);
            return;
        }

        char location[3];
        uint8_t text[16];
        uint8_t ledId = 0;
        bool ledEnabled = false;
        bool sendLocation = false;
        bool sendText = false;
        bool sendLed = false;
        portENTER_CRITICAL(&displayTxMux_);
        if (presetLocationTxPending_)
        {
            memcpy(location, pendingPresetLocation_, sizeof(location));
            presetLocationTxPending_ = false;
            sendLocation = true;
        }
        else if (lcdTextTxPending_)
        {
            memcpy(text, pendingLcdText_, sizeof(text));
            lcdTextTxPending_ = false;
            sendText = true;
        }
        else
        {
            for (uint8_t candidate = 0; candidate < sizeof(pendingLedStates_); ++candidate)
            {
                if (pendingLedStates_[candidate] != 0xFF)
                {
                    ledId = candidate;
                    ledEnabled = pendingLedStates_[candidate] != 0;
                    pendingLedStates_[candidate] = 0xFF;
                    sendLed = true;
                    break;
                }
            }
        }
        portEXIT_CRITICAL(&displayTxMux_);

        if (sendLocation)
        {
            writePresetLocation(location);
        }
        else if (sendText)
        {
            writeLcdText(text);
        }
        else if (sendLed)
        {
            writeLedState(ledId, ledEnabled);
        }
        else
        {
            return;
        }

        Serial1.flush();
        lastDisplayTxAtMs_ = millis();
        displayTxSent_ = true;
    }

    void scheduleRefresh(const char* reason)
    {
        refreshRetryUsed_ = false;
        queueRefreshAttempt(reason);
    }

    void queueRefreshAttempt(const char* reason)
    {
        refreshTxPending_ = true;
        refreshReason_ = reason;
        Serial.printf("[FBV] Refresh requested (%s); waiting for RS-485 idle.\n",
                      refreshReason_);
    }

    void queueCurrentDisplay()
    {
        queueModeLeds();
        queuePresetLocation(presetLocation_);
        if (bleConnected_ && welcomePhase_ == 1)
        {
            sendLcdText("BLE CONNECTED");
        }
        else if (bleConnected_ && welcomePhase_ == 2)
        {
            sendLcdText("FBV Rocks!");
        }
        else if (mode_ == MODE_LOOPER)
        {
            sendLcdText("Looper");
        }
        else if (mode_ == MODE_DRUMMER)
        {
            sendLcdText("Drummer");
        }
        else if (!bleConnectionKnown_)
        {
            sendLcdText("BLE SEARCHING");
        }
        else if (!bleConnected_)
        {
            sendLcdText("BLE DISCONNECTED");
        }
        else if (presetNameValid_)
        {
            renderPresetName();
        }
        else
        {
            sendLcdText("BLE CONNECTED");
        }
    }

    static void writePresetLocation(const char location[3])
    {
        const uint8_t frame[] = {
            0xF0, 0x05, 0x08, 0x20,
            static_cast<uint8_t>(location[0]),
            static_cast<uint8_t>(location[1]),
            static_cast<uint8_t>(location[2])
        };
        Serial1.write(frame, sizeof(frame));
    }

    static void writeLcdText(const uint8_t text[16])
    {
        uint8_t frame[21] = {0xF0, 0x13, 0x10, 0x00, 0x10};
        memcpy(&frame[5], text, 16);
        Serial1.write(frame, sizeof(frame));
    }

    static void writeLedState(uint8_t ledId, bool enabled)
    {
        const uint8_t frame[] = {
            0xF0, 0x03, 0x04, ledId,
            static_cast<uint8_t>(enabled ? 1 : 0)
        };
        Serial1.write(frame, sizeof(frame));
    }

    void sendLcdText(const char* text)
    {
        uint8_t content[16];
        memset(content, ' ', sizeof(content));

        const size_t length = strlen(text);
        if (length <= 16)
        {
            const size_t offset = (16 - length) / 2;
            memcpy(&content[offset], text, length);
        }
        else
        {
            memcpy(content, text, sizeof(content));
        }
        queueLcdText(content);
    }

    void renderPresetName()
    {
        const size_t length = strlen(presetName_);
        if (length <= 16)
        {
            sendLcdText(presetName_);
            return;
        }

        const size_t cycleLength = length + 3;
        char window[17];
        for (size_t i = 0; i < 16; i++)
        {
            const size_t index = (presetNameScrollIndex_ + i) % cycleLength;
            if (index < length)
            {
                window[i] = presetName_[index];
            }
            else if (index == length + 1)
            {
                window[i] = '*';
            }
            else
            {
                window[i] = ' ';
            }
        }
        window[16] = '\0';
        sendLcdText(window);
    }

    void updateLcd(uint32_t now)
    {
        if (!bleConnected_)
        {
            return;
        }

        if (welcomePhase_ == 1 &&
            (uint32_t)(now - connectedAtMs_) >= 2000)
        {
            welcomePhase_ = 2;
            welcomeAtMs_ = now;
            sendLcdText("FBV Rocks!");
            return;
        }
        if (welcomePhase_ == 2 &&
            (uint32_t)(now - welcomeAtMs_) >= 3000)
        {
            welcomePhase_ = 0;
            if (mode_ == MODE_LOOPER)
            {
                sendLcdText("Looper");
            }
            else if (mode_ == MODE_DRUMMER)
            {
                sendLcdText("Drummer");
            }
            else if (presetNameValid_)
            {
                renderPresetName();
            }
            else
            {
                sendLcdText("BLE CONNECTED");
            }
            presetNameScrollMs_ = now;
            return;
        }

        if (mode_ == MODE_TONEX && welcomePhase_ == 0 && presetNameValid_ &&
            strlen(presetName_) > 16 &&
            (uint32_t)(now - presetNameScrollMs_) >= 600)
        {
            presetNameScrollMs_ = now;
            presetNameScrollIndex_ =
                (presetNameScrollIndex_ + 1) % (strlen(presetName_) + 3);
            renderPresetName();
        }
    }

    void setMode(Mode mode)
    {
        if (mode_ == mode)
        {
            return;
        }

        mode_ = mode;
        welcomePhase_ = 0;
        queueCurrentDisplay();

        const char* name = mode_ == MODE_TONEX
            ? "TONEX"
            : mode_ == MODE_LOOPER ? "LOOPER" : "DRUMMER";
        Serial.printf("[FBV] Mode: %s\n", name);
    }

    void queueModeLeds()
    {
        queueLedState(LED_CHANNEL_A, false);
        queueLedState(LED_CHANNEL_B, false);
        queueLedState(LED_CHANNEL_C, false);
        queueLedState(LED_CHANNEL_D, false);
        queueLedState(LED_REVERB, false);
        queueLedState(LED_TREMOLO, false);
        queueLedState(LED_MODULATION, false);
        queueLedState(LED_DELAY, false);
        queueLedState(LED_TAP_TEMPO, false);
        queueLedState(LED_STOMP_1, false);
        queueLedState(LED_STOMP_2, false);
        queueLedState(LED_STOMP_3, false);
        queueLedState(LED_PEDAL_1_GREEN, false);
        queueLedState(LED_PEDAL_1_RED, false);

        if (mode_ == MODE_TONEX)
        {
            fxLoopLedOn_ = false;
            queueLedState(LED_FX_LOOP, false);
            updatePresetSlotLeds();
            queueLedState(LED_REVERB, reverbEnabled_);
            queueLedState(LED_TREMOLO,
                          modulationEnabled_ && modTypeKnown_ && modType_ == 1);
            queueLedState(LED_MODULATION, modulationEnabled_);
            queueLedState(LED_DELAY, delayEnabled_);
            queueLedState(LED_STOMP_1, compressorEnabled_);
            queueLedState(LED_STOMP_2, gateEnabled_);
            queueVolumeWahLeds();
            tapTempoLedOn_ = tempoKnown_;
            tapTempoLedUpdatedAtMs_ = millis();
            queueLedState(LED_TAP_TEMPO, tapTempoLedOn_);
        }
        else
        {
            queueLedState(LED_PEDAL_1_GREEN, false);
            queueLedState(LED_PEDAL_1_RED, false);
            tapTempoLedOn_ = false;
            if (mode_ == MODE_LOOPER)
            {
                fxLoopLedOn_ = true;
                queueLedState(LED_FX_LOOP, true);
            }
            else
            {
                fxLoopLedOn_ = true;
                fxLoopLedUpdatedAtMs_ = millis();
                queueLedState(LED_FX_LOOP, true);
            }
        }
    }

    void updatePresetSlotLeds()
    {
        const bool validSlot = mode_ == MODE_TONEX &&
                               presetLocationKnown_ &&
                               presetLocation_[2] >= '1' &&
                               presetLocation_[2] <= '4';
        queueLedState(LED_CHANNEL_A, validSlot && presetLocation_[2] == '1');
        queueLedState(LED_CHANNEL_B, validSlot && presetLocation_[2] == '2');
        queueLedState(LED_CHANNEL_C, validSlot && presetLocation_[2] == '3');
        queueLedState(LED_CHANNEL_D, validSlot && presetLocation_[2] == '4');
    }

    void queueVolumeWahLeds()
    {
        queueLedState(LED_PEDAL_1_GREEN, !wahSelected_);
        queueLedState(LED_PEDAL_1_RED, wahSelected_);
    }

    void setTempoBpm(float bpm)
    {
        if (bpm < 40.0f || bpm > 240.0f)
        {
            return;
        }

        tempoBpm_ = bpm;
        tempoKnown_ = true;
        if (mode_ == MODE_TONEX)
        {
            tapTempoLedOn_ = true;
            tapTempoLedUpdatedAtMs_ = millis();
            queueLedState(LED_TAP_TEMPO, true);
        }
    }

    void updateModeLeds(uint32_t now)
    {
        if (mode_ == MODE_DRUMMER &&
            (uint32_t)(now - fxLoopLedUpdatedAtMs_) >= 500)
        {
            fxLoopLedOn_ = !fxLoopLedOn_;
            fxLoopLedUpdatedAtMs_ = now;
            queueLedState(LED_FX_LOOP, fxLoopLedOn_);
        }

        if (mode_ == MODE_TONEX && tempoKnown_)
        {
            const uint32_t halfBeatMs =
                static_cast<uint32_t>(30000.0f / tempoBpm_);
            if ((uint32_t)(now - tapTempoLedUpdatedAtMs_) >= halfBeatMs)
            {
                tapTempoLedOn_ = !tapTempoLedOn_;
                tapTempoLedUpdatedAtMs_ = now;
                queueLedState(LED_TAP_TEMPO, tapTempoLedOn_);
            }
        }
    }

    void updateDebouncedSwitches(uint32_t now)
    {
        if (fxLoopDebouncePending_ &&
            (uint32_t)(now - fxLoopRawChangedAtMs_) >= SWITCH_DEBOUNCE_MS)
        {
            fxLoopDebouncePending_ = false;
            processFxLoopSwitch(fxLoopRawPressed_, now);
        }

        if (pedal1DebouncePending_ &&
            (uint32_t)(now - pedal1RawChangedAtMs_) >= SWITCH_DEBOUNCE_MS)
        {
            pedal1DebouncePending_ = false;
            processPedal1Switch(pedal1RawPressed_);
        }

        if (fxLoopPressed_ && mode_ != MODE_DRUMMER &&
            (uint32_t)(now - fxLoopPressedAtMs_) >= FX_LOOP_LONG_PRESS_MS)
        {
            setMode(MODE_DRUMMER);
        }
    }

    void processFxLoopSwitch(bool pressed, uint32_t now)
    {
        if (pressed == fxLoopPressed_)
        {
            return;
        }

        fxLoopPressed_ = pressed;
        if (pressed)
        {
            fxLoopPressedAtMs_ = now;
            return;
        }

        const uint32_t pressDuration = now - fxLoopPressedAtMs_;
        if (mode_ == MODE_DRUMMER)
        {
            if (pressDuration < FX_LOOP_LONG_PRESS_MS)
            {
                setMode(MODE_TONEX);
            }
            return;
        }

        if (pressDuration >= FX_LOOP_LONG_PRESS_MS)
        {
            setMode(MODE_DRUMMER);
        }
        else
        {
            setMode(mode_ == MODE_TONEX ? MODE_LOOPER : MODE_TONEX);
        }
    }

    void processPedal1Switch(bool pressed)
    {
        if (pressed == pedal1Pressed_)
        {
            return;
        }

        pedal1Pressed_ = pressed;
        if (pressed && mode_ == MODE_TONEX)
        {
            wahSelected_ = !wahSelected_;
            queueVolumeWahLeds();
        }
    }

    void queueSwitchState(uint8_t switchId, bool pressed, uint32_t now)
    {
        if (switchId == LED_FX_LOOP)
        {
            if (pressed != fxLoopRawPressed_)
            {
                fxLoopRawPressed_ = pressed;
                fxLoopRawChangedAtMs_ = now;
                fxLoopDebouncePending_ = true;
            }
        }
        else if (switchId == 0x43)
        {
            if (pressed != pedal1RawPressed_)
            {
                pedal1RawPressed_ = pressed;
                pedal1RawChangedAtMs_ = now;
                pedal1DebouncePending_ = true;
            }
        }
    }

    static const char* switchName(uint8_t switchId)
    {
        switch (switchId)
        {
        case 0x00: return "Bank Down";
        case 0x10: return "Bank Up";
        case 0x20: return "Channel A";
        case 0x30: return "Channel B";
        case 0x40: return "Channel C";
        case 0x50: return "Channel D";
        case 0x60: return "Favorite";
        case 0x01: return "Amp 1";
        case 0x11: return "Amp 2";
        case 0x21: return "Reverb";
        case 0x31: return "Tremolo";
        case 0x41: return "Modulation";
        case 0x51: return "Delay";
        case 0x61: return "Tap Tempo";
        case 0x02: return "FX Loop";
        case 0x12: return "Stomp Box 1";
        case 0x22: return "Stomp Box 2";
        case 0x32: return "Stomp Box 3";
        case 0x43: return "Expression Pedal Switch";
        case 0x53: return "Pedal 2 Switch";
        default: return nullptr;
        }
    }

    static void printHeader()
    {
        Serial.print("\033[38;5;201m");
        Serial.print("[FBV]");
        Serial.print("\033[0m ");
    }

    void readByte(uint8_t value)
    {
        if (value == 0xF0)
        {
            frameLength_ = 0;
            frameExpected_ = 0;
        }

        if (frameLength_ >= sizeof(frame_))
        {
            frameLength_ = 0;
            frameExpected_ = 0;
            return;
        }

        frame_[frameLength_++] = value;

        if (frameLength_ == 2)
        {
            frameExpected_ = static_cast<uint8_t>(value) + 2;
            if (frameExpected_ > sizeof(frame_) ||
                frameExpected_ < 3)
            {
                frameLength_ = 0;
                frameExpected_ = 0;
            }
            return;
        }

        if (frameExpected_ != 0 &&
            frameLength_ >= frameExpected_)
        {
            if (frameLength_ == frameExpected_)
            {
                processFrame();
            }
            frameLength_ = 0;
            frameExpected_ = 0;
        }
    }

    void processFrame()
    {
        if (frameLength_ < 3 || frame_[0] != 0xF0)
        {
            return;
        }

        const uint8_t command = frame_[2];
        if (command == 0x30)
        {
            return;
        }
        if ((command == 0x81 || command == 0x01) &&
            frameLength_ >= 5)
        {
            const uint8_t switchId = frame_[3];
            const uint8_t value = frame_[4];
            const char* name = switchName(switchId);
            queueSwitchState(switchId, value != 0, millis());

            printHeader();
            if (name != nullptr)
            {
                Serial.print(name);
            }
            else
            {
                Serial.printf("Switch 0x%02X", switchId);
            }
            Serial.printf(" %s\n", value != 0 ? "pressed" : "released");
            return;
        }
        if ((command == 0x82 || command == 0x02) &&
            frameLength_ >= 5)
        {
            const uint8_t pedalId = frame_[3];
            const uint8_t value = frame_[4] & 0x7F;
            bool* reported = nullptr;
            uint8_t* lastPosition = nullptr;
            if (pedalId == 0)
            {
                reported = &expressionPositionReported_;
                lastPosition = &lastExpressionPosition_;
            }
            else if (pedalId == 1)
            {
                reported = &wahPositionReported_;
                lastPosition = &lastWahPosition_;
            }

            if (reported != nullptr)
            {
                const uint8_t difference = value > *lastPosition
                    ? value - *lastPosition
                    : *lastPosition - value;
                if (*reported && difference < 2)
                {
                    return;
                }
                *reported = true;
                *lastPosition = value;
            }

            printHeader();
            if (pedalId == 0)
            {
                Serial.printf("Expression pedal position %u\n", value);
            }
            else if (pedalId == 1)
            {
                Serial.printf("Wah pedal position %u\n", value);
            }
            else
            {
                Serial.printf("Pedal 0x%02X position %u\n", pedalId, value);
            }
            return;
        }
        if (command == 0x90)
        {
            fbvAliveSeen_ = false;
            Serial.println("[FBV] Received reconfiguration request (0x90).");
            scheduleRefresh("FBV request");
            return;
        }
        if (command == 0x80)
        {
            if (!fbvAliveSeen_)
            {
                fbvAliveSeen_ = true;
                if (refreshMonitorActive_)
                {
                    queueCurrentDisplay();
                    Serial.println("[FBV] Alive signal received; cached display queued.");
                }
            }
            return;
        }

        printHeader();
        Serial.print("Frame");
        for (uint8_t i = 0; i < frameLength_; i++)
        {
            Serial.printf(" %02X", frame_[i]);
        }
        Serial.println();
    }

    void sendInitSequence()
    {
        const uint8_t start[] = {0xF0, 0x01, 0x40};
        const uint8_t communicate[] = {0xF0, 0x03, 0x31, 0x02, 0x40};
        const uint8_t end[] = {0xF0, 0x01, 0x41};
        const uint8_t keepAliveOff[] = {0xF0, 0x02, 0x01, 0x00};
        const uint8_t keepAliveOn[] = {0xF0, 0x02, 0x01, 0x01};
        Serial1.write(start, sizeof(start));
        Serial1.write(communicate, sizeof(communicate));
        Serial1.write(end, sizeof(end));
        Serial1.write(keepAliveOff, sizeof(keepAliveOff));
        Serial1.write(keepAliveOn, sizeof(keepAliveOn));
    }

    uint8_t frame_[64];
    uint8_t frameLength_;
    uint8_t frameExpected_;
    bool bleConnected_;
    bool bleConnectionKnown_;
    bool bleStateChangePending_;
    bool pendingBleConnected_;
    uint8_t welcomePhase_;
    uint32_t connectedAtMs_;
    uint32_t welcomeAtMs_;
    bool presetNameValid_;
    char presetName_[33];
    size_t presetNameScrollIndex_;
    uint32_t presetNameScrollMs_;
    char presetLocation_[3];
    bool presetLocationKnown_;
    char presetSeparatorProbeLocation_[3];
    uint8_t presetSeparatorProbePhase_;
    uint32_t presetSeparatorProbeAtMs_;
    bool expressionPositionReported_;
    bool wahPositionReported_;
    uint8_t lastExpressionPosition_;
    uint8_t lastWahPosition_;
    bool receivedRxByte_;
    bool displayTxSent_;
    bool presetLocationTxPending_;
    bool lcdTextTxPending_;
    bool refreshTxPending_;
    bool refreshMonitorActive_;
    bool refreshRetryUsed_;
    bool fbvAliveSeen_;
    uint32_t lastRxByteAtMs_;
    uint32_t lastDisplayTxAtMs_;
    const char* refreshReason_;
    uint32_t refreshStartedAtMs_;
    uint32_t refreshRxBytes_;
    char pendingPresetLocation_[3];
    uint8_t pendingLcdText_[16];
    Mode mode_;
    bool fxLoopRawPressed_;
    bool fxLoopDebouncePending_;
    uint32_t fxLoopRawChangedAtMs_;
    bool fxLoopPressed_;
    uint32_t fxLoopPressedAtMs_;
    bool pedal1RawPressed_;
    bool pedal1DebouncePending_;
    uint32_t pedal1RawChangedAtMs_;
    bool pedal1Pressed_;
    bool wahSelected_;
    bool fxLoopLedOn_;
    uint32_t fxLoopLedUpdatedAtMs_;
    bool compressorEnabled_;
    bool gateEnabled_;
    bool delayEnabled_;
    bool modulationEnabled_;
    bool reverbEnabled_;
    bool modTypeKnown_;
    uint8_t modType_;
    bool tempoKnown_;
    float tempoBpm_;
    bool tapTempoLedOn_;
    uint32_t tapTempoLedUpdatedAtMs_;
    uint8_t pendingLedStates_[128];
    portMUX_TYPE displayTxMux_ = portMUX_INITIALIZER_UNLOCKED;
};
