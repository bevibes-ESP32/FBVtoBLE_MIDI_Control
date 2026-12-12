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

    struct ButtonState
    {
        uint8_t id;
        bool rawPressed;
        bool debouncePending;
        uint32_t rawChangedAtMs;
        bool pressed;
        uint32_t pressedAtMs;
        uint8_t expressionBaseline;
        bool expressionBaselineKnown;
        bool primaryEditing;
        bool longPressReached;
        uint32_t longPressAtMs;
        bool longEditArmed;
        bool awaitingExpression;
        bool longEditing;
        uint32_t lastExpressionAtMs;
        bool editTimedOut;
        bool longActionFired;
        bool acknowledgementActive;
        uint32_t acknowledgementAtMs;
        bool indicatorKnown;
        bool indicatorOn;
        uint32_t blinkAtMs;
        bool blinkOn;
        bool lastParameterKnown;
        uint8_t lastParameterValue;
    };

    static const uint32_t FX_LOOP_LONG_PRESS_MS = 3000;
    static const uint32_t PARAMETER_LONG_PRESS_MS = 2000;
    static const uint32_t SWITCH_DEBOUNCE_MS = 30;
    static const uint32_t LONG_EDIT_WINDOW_MS = 2000;
    static const uint32_t EDIT_LED_INTERVAL_MS = 100;
    static const uint32_t LONG_ACK_DURATION_MS = 500;
    static const uint32_t LONG_EDIT_FLASH_PERIOD_MS = 600;
    static const size_t BUTTON_COUNT = 14;

public:
    typedef void (*MidiCcSender)(uint8_t channel, uint8_t cc, uint8_t value);
    typedef void (*MidiPcSender)(uint8_t channel, uint8_t program);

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
          parameterLcdActive_(false),
          parameterLcdUpdatedAtMs_(0),
          presetLocationKnown_(false),
          presetSeparatorProbePhase_(0),
          presetSeparatorProbeAtMs_(0),
          expressionPositionReported_(false),
          wahPositionReported_(false),
          lastExpressionPosition_(0),
          lastWahPosition_(0),
          presetVolumeValue_(127),
          delayType_(0),
          reverbType_(0),
          modulationType_(0),
          looperSyncEnabled_(false),
          looperTapToggle_(false),
          midiCcSender_(nullptr),
          midiPcSender_(nullptr),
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
        initializeButtonStates();
    }

    void setMidiSenders(MidiCcSender ccSender, MidiPcSender pcSender)
    {
        midiCcSender_ = ccSender;
        midiPcSender_ = pcSender;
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
        updateButtonLeds(now);
        serviceExpressionTx(now);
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

    void onToneXControlChange(uint8_t cc, uint8_t value,
                              bool updatePresetVolume)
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
        case 3:
            delayType_ = decodeToneXChoice(value, 1);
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
                          modulationEnabled_ && modTypeKnown_ &&
                              modulationType_ == 1);
            break;
        case 33:
            modulationType_ = decodeToneXChoice(value, 4);
            modTypeKnown_ = true;
            queueLedState(LED_TREMOLO,
                          modulationEnabled_ && modulationType_ == 1);
            break;
        case 85:
            reverbType_ = decodeToneXChoice(value, 5);
            break;
        case 103:
            if (updatePresetVolume)
            {
                presetVolumeValue_ = value;
            }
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
            if (mode_ == MODE_TONEX && bleConnected_ && welcomePhase_ == 0 &&
                !parameterLcdActive_)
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

        if (mode_ == MODE_TONEX && bleConnected_ && welcomePhase_ == 0 &&
            !parameterLcdActive_)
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

        const bool changed = !presetLocationKnown_ ||
                             bankChar != presetLocation_[0] ||
                             patchChar != presetLocation_[2];
        if (changed)
        {
            presetVolumeValue_ = 127;
            pendingExpressionTx_ = false;
            lastExpressionTxKnown_ = false;
        }
        presetLocation_[0] = bankChar;
        presetLocation_[1] = '-';
        presetLocation_[2] = patchChar;
        presetLocationKnown_ = bank >= 1 && bank <= 5 &&
                               patch >= 1 && patch <= 4;
        if (changed && mode_ == MODE_TONEX && wahSelected_)
        {
            wahSelected_ = false;
            queueVolumeWahLeds();
        }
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
        parameterLcdActive_ = false;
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
        static const uint8_t segmentIds[] = {
            0x09, 0x0A, 0x0B, 0x0C
        };
        const uint8_t characters[] = {
            ' ', static_cast<uint8_t>(location[0]),
            static_cast<uint8_t>(location[1]),
            static_cast<uint8_t>(location[2])
        };

        for (size_t i = 0; i < sizeof(segmentIds); ++i)
        {
            const uint8_t segmentFrame[] = {
                0xF0, 0x02, segmentIds[i], characters[i]
            };
            Serial1.write(segmentFrame, sizeof(segmentFrame));
        }

        const uint8_t frame[] = {
            0xF0, 0x05, 0x08,
            characters[0], characters[1], characters[2], characters[3]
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

    void showToneXParameter(uint8_t cc, uint8_t value, uint8_t position,
                            uint32_t now)
    {
        if (mode_ != MODE_TONEX)
        {
            return;
        }

        char text[17];
        const char* label = nullptr;
        float minimum = 0.0f;
        float maximum = 0.0f;
        switch (cc)
        {
        case 5:
        case 92:
            label = "DELAY TIME";
            maximum = 1000.0f;
            break;
        case 8:
        case 95:
            label = "DELAY MIX";
            maximum = 100.0f;
            break;
        case 15:
            if (position == 0)
            {
                snprintf(text, sizeof(text), "GATE OFF");
                break;
            }
            label = "GATE THR";
            minimum = -100.0f;
            break;
        case 19:
            label = "COMP THR";
            minimum = -40.0f;
            break;
        case 20:
            label = "CMP GAIN";
            minimum = -30.0f;
            maximum = 10.0f;
            break;
        case 35:
        case 39:
        case 44:
        case 48:
            label = "MOD RATE";
            minimum = 0.1f;
            maximum = 10.0f;
            break;
        case 53:
            label = "MOD SPEED";
            maximum = 400.0f;
            break;
        case 37:
        case 42:
        case 46:
        case 51:
        case 56:
            label = "MOD MIX";
            maximum = 10.0f;
            break;
        case 59:
        case 63:
        case 67:
        case 71:
        case 76:
        case 80:
            label = "REVERB TIME";
            maximum = 10.0f;
            break;
        case 62:
        case 66:
        case 70:
        case 74:
        case 79:
        case 83:
            label = "REVERB MIX";
            maximum = 100.0f;
            break;
        case 102:
            label = "PRESET GAIN";
            maximum = 10.0f;
            break;
        default:
            return;
        }

        if (label != nullptr)
        {
            const float parameterValue =
                minimum + (static_cast<float>(value) *
                           (maximum - minimum) / 127.0f);
            if (cc == 5 || cc == 92)
            {
                snprintf(text, sizeof(text), "%s %.0f", label, parameterValue);
            }
            else
            {
                snprintf(text, sizeof(text), "%s %.1f", label, parameterValue);
            }
        }

        sendLcdText(text);
        parameterLcdActive_ = true;
        parameterLcdUpdatedAtMs_ = now;
    }

    void showToneXEffectType(uint8_t id, uint8_t type, uint32_t now)
    {
        static const char* const delayTypes[] = {"DIGITAL", "TAPE"};
        static const char* const modulationTypes[] = {
            "CHORUS", "TREMOLO", "PHASER", "FLANGER", "ROTARY"
        };
        static const char* const reverbTypes[] = {
            "SPRING 1", "SPRING 2", "SPRING 3", "SPRING 4", "ROOM", "PLATE"
        };

        const char* effectName = nullptr;
        const char* typeName = nullptr;
        if (id == 0x51 && type < sizeof(delayTypes) / sizeof(delayTypes[0]))
        {
            effectName = "DELAY";
            typeName = delayTypes[type];
        }
        else if (id == 0x41 &&
                 type < sizeof(modulationTypes) / sizeof(modulationTypes[0]))
        {
            effectName = "MOD";
            typeName = modulationTypes[type];
        }
        else if (id == 0x21 &&
                 type < sizeof(reverbTypes) / sizeof(reverbTypes[0]))
        {
            effectName = "REVERB";
            typeName = reverbTypes[type];
        }
        if (typeName == nullptr)
        {
            return;
        }

        char text[17];
        snprintf(text, sizeof(text), "%s: %s", effectName, typeName);
        sendLcdText(text);
        parameterLcdActive_ = true;
        parameterLcdUpdatedAtMs_ = now;
    }

    void showToneXEffectState(uint8_t cc, bool enabled, uint32_t now)
    {
        static const char* const delayTypes[] = {"DIGITAL", "TAPE"};
        static const char* const modulationTypes[] = {
            "CHORUS", "TREMOLO", "PHASER", "FLANGER", "ROTARY"
        };
        static const char* const reverbTypes[] = {
            "SPRING 1", "SPRING 2", "SPRING 3", "SPRING 4", "ROOM", "PLATE"
        };

        const char* typeName = nullptr;
        const char* prefix = nullptr;
        if (cc == 2 && delayType_ < sizeof(delayTypes) / sizeof(delayTypes[0]))
        {
            prefix = "DLY";
            typeName = delayTypes[delayType_];
        }
        else if (cc == 32 &&
                 modulationType_ <
                     sizeof(modulationTypes) / sizeof(modulationTypes[0]))
        {
            prefix = "MOD";
            typeName = modulationTypes[modulationType_];
        }
        else if (cc == 75 &&
                 reverbType_ < sizeof(reverbTypes) / sizeof(reverbTypes[0]))
        {
            prefix = "REV";
            typeName = reverbTypes[reverbType_];
        }
        else if (cc == 18)
        {
            prefix = "COMP";
            typeName = "";
        }
        else if (cc == 14)
        {
            prefix = "GATE";
            typeName = "";
        }
        if (prefix == nullptr)
        {
            return;
        }

        char text[17];
        snprintf(text, sizeof(text), "%s%s%s %s", prefix,
                 typeName[0] == '\0' ? "" : " ", typeName,
                 enabled ? "ON" : "OFF");
        sendLcdText(text);
        parameterLcdActive_ = true;
        parameterLcdUpdatedAtMs_ = now;
    }

    void updateLcd(uint32_t now)
    {
        if (parameterLcdActive_)
        {
            for (size_t i = 0; i < BUTTON_COUNT; ++i)
            {
                if (buttonStates_[i].pressed &&
                    buttonStates_[i].longEditArmed)
                {
                    return;
                }
            }
            if ((uint32_t)(now - parameterLcdUpdatedAtMs_) < 2000)
            {
                return;
            }
            parameterLcdActive_ = false;
            welcomePhase_ = 0;
            presetNameScrollMs_ = now;
            if (bleConnected_ && presetNameValid_)
            {
                renderPresetName();
            }
            else if (!bleConnected_)
            {
                sendLcdText("BLE DISCONNECTED");
            }
            else
            {
                sendLcdText("BLE CONNECTED");
            }
            return;
        }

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
        parameterLcdActive_ = false;
        resetButtonGestures();
        pendingExpressionTx_ = false;
        lastExpressionTxKnown_ = false;
        queueCurrentDisplay();

        const char* name = mode_ == MODE_TONEX
            ? "TONEX"
            : mode_ == MODE_LOOPER ? "LOOPER" : "DRUMMER";
        Serial.printf("[FBV] Mode: %s\n", name);
    }

    void resetButtonGestures()
    {
        for (size_t i = 0; i < BUTTON_COUNT; ++i)
        {
            ButtonState& state = buttonStates_[i];
            state.rawPressed = false;
            state.debouncePending = false;
            state.pressed = false;
            state.primaryEditing = false;
            state.longPressReached = false;
            state.longEditArmed = false;
            state.awaitingExpression = false;
            state.longEditing = false;
            state.lastExpressionAtMs = 0;
            state.editTimedOut = false;
            state.longActionFired = false;
            state.acknowledgementActive = false;
            state.indicatorKnown = false;
            state.lastParameterKnown = false;
        }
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
                          modulationEnabled_ && modTypeKnown_ &&
                              modulationType_ == 1);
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

    void initializeButtonStates()
    {
        static const uint8_t ids[BUTTON_COUNT] = {
            0x00, 0x10, 0x20, 0x30, 0x40, 0x50, 0x12,
            0x22, 0x32, 0x21, 0x31, 0x41, 0x51, 0x61
        };
        memset(buttonStates_, 0, sizeof(buttonStates_));
        for (size_t i = 0; i < BUTTON_COUNT; ++i)
        {
            buttonStates_[i].id = ids[i];
        }
    }

    ButtonState* findButtonState(uint8_t id)
    {
        for (size_t i = 0; i < BUTTON_COUNT; ++i)
        {
            if (buttonStates_[i].id == id)
            {
                return &buttonStates_[i];
            }
        }
        return nullptr;
    }

    void sendCc(uint8_t channel, uint8_t cc, uint8_t value)
    {
        if (midiCcSender_ != nullptr)
        {
            midiCcSender_(channel, cc, value);
        }
    }

    void sendPc(uint8_t channel, uint8_t program)
    {
        if (midiPcSender_ != nullptr)
        {
            midiPcSender_(channel, program);
        }
    }

    static uint8_t expressionToMidi(uint8_t position)
    {
        if (position >= 102)
        {
            return 127;
        }
        return static_cast<uint8_t>((static_cast<uint16_t>(position) * 127) /
                                    102);
    }

    static uint8_t scaleMidiValue(uint8_t position, uint8_t maximum)
    {
        return static_cast<uint8_t>(
            (static_cast<uint16_t>(expressionToMidi(position)) * maximum) /
            127);
    }

    static bool isPresetButton(uint8_t id)
    {
        return id == 0x20 || id == 0x30 || id == 0x40 || id == 0x50;
    }

    static uint8_t presetButtonValue(uint8_t id)
    {
        switch (id)
        {
        case 0x20: return 2;
        case 0x30: return 3;
        case 0x40: return 4;
        case 0x50: return 5;
        default: return 0;
        }
    }

    static bool isToneXEditableEffect(uint8_t id)
    {
        return id == 0x12 || id == 0x21 || id == 0x41 || id == 0x51;
    }

    static uint8_t decodeToneXChoice(uint8_t midiValue, uint8_t maxChoice)
    {
        const uint8_t boundedValue = midiValue > 127 ? 127 : midiValue;
        return static_cast<uint8_t>(
            (static_cast<uint16_t>(boundedValue) * maxChoice + 63) / 127);
    }

    static uint8_t encodeToneXChoice(uint8_t choice, uint8_t maxChoice)
    {
        if (maxChoice == 0)
        {
            return 0;
        }
        return static_cast<uint8_t>(
            (static_cast<uint16_t>(choice) * 127 + maxChoice / 2) /
            maxChoice);
    }

    bool changeActiveEffectType(uint8_t bankButtonId, uint32_t now)
    {
        ButtonState* editingState = nullptr;
        uint32_t editingAge = UINT32_MAX;
        for (size_t i = 0; i < BUTTON_COUNT; ++i)
        {
            ButtonState& candidate = buttonStates_[i];
            if ((candidate.id != 0x21 && candidate.id != 0x41 &&
                 candidate.id != 0x51) ||
                (!candidate.longEditArmed && !candidate.longEditing))
            {
                continue;
            }

            const uint32_t activeAt = candidate.longEditing
                ? candidate.lastExpressionAtMs
                : candidate.longPressAtMs;
            const uint32_t age = now - activeAt;
            if (editingState == nullptr || age < editingAge)
            {
                editingState = &candidate;
                editingAge = age;
            }
        }
        if (editingState == nullptr)
        {
            return false;
        }

        uint8_t selectorCc = 0;
        uint8_t maxChoice = 0;
        uint8_t currentType = 0;
        if (editingState->id == 0x51)
        {
            selectorCc = 3;
            maxChoice = 1;
            currentType = delayType_;
        }
        else if (editingState->id == 0x41)
        {
            selectorCc = 33;
            maxChoice = 4;
            currentType = modulationType_;
        }
        else
        {
            selectorCc = 85;
            maxChoice = 5;
            currentType = reverbType_;
        }

        const uint8_t nextType = bankButtonId == 0x00
            ? (currentType == 0 ? maxChoice : currentType - 1)
            : (currentType >= maxChoice ? 0 : currentType + 1);
        if (editingState->id == 0x51)
        {
            delayType_ = nextType;
        }
        else if (editingState->id == 0x41)
        {
            modulationType_ = nextType;
        }
        else
        {
            reverbType_ = nextType;
        }

        sendCc(1, selectorCc, encodeToneXChoice(nextType, maxChoice));
        if (editingState->longEditing)
        {
            editingState->lastExpressionAtMs = now;
        }
        else
        {
            editingState->longPressAtMs = now;
        }
        showToneXEffectType(editingState->id, nextType, now);
        return true;
    }

    uint8_t longPressParameterCc(uint8_t id) const
    {
        if (isPresetButton(id))
        {
            return 102;
        }
        if (id == 0x12)
        {
            return 19;
        }
        if (id == 0x51)
        {
            return delayType_ == 0 ? 8 : 95;
        }
        if (id == 0x41)
        {
            static const uint8_t mixCcs[] = {37, 42, 46, 51, 56};
            const uint8_t type = modulationType_ < 5
                ? modulationType_
                : 0;
            return mixCcs[type];
        }
        if (id == 0x21)
        {
            static const uint8_t mixCcs[] = {62, 66, 70, 83, 74, 79};
            const uint8_t type = reverbType_ < 6 ? reverbType_ : 0;
            return mixCcs[type];
        }
        return 0;
    }

    static uint8_t drummerCcForSwitch(uint8_t id)
    {
        switch (id)
        {
        case 0x00: return 1;
        case 0x10: return 2;
        case 0x20: return 3;
        case 0x30: return 4;
        case 0x40: return 5;
        case 0x50: return 6;
        case 0x12: return 7;
        case 0x22: return 8;
        case 0x32: return 9;
        case 0x21: return 10;
        case 0x31: return 11;
        case 0x41: return 12;
        case 0x51: return 13;
        case 0x61: return 14;
        default: return 0;
        }
    }

    static int8_t looperTrackForStopButton(uint8_t id)
    {
        switch (id)
        {
        case 0x12: return 0;
        case 0x41: return 1;
        case 0x51: return 2;
        case 0x21: return 3;
        default: return -1;
        }
    }

    void queueExpressionCc(uint8_t channel, uint8_t cc, uint8_t value,
                          uint32_t now)
    {
        if (lastExpressionTxKnown_ &&
            lastExpressionTxChannel_ == channel &&
            lastExpressionTxCc_ == cc &&
            lastExpressionTxValue_ == value)
        {
            if (pendingExpressionTx_ &&
                pendingExpressionChannel_ == channel &&
                pendingExpressionCc_ == cc)
            {
                pendingExpressionTx_ = false;
            }
            return;
        }
        if (pendingExpressionTx_ &&
            pendingExpressionChannel_ == channel &&
            pendingExpressionCc_ == cc &&
            pendingExpressionValue_ == value)
        {
            return;
        }
        pendingExpressionChannel_ = channel;
        pendingExpressionCc_ = cc;
        pendingExpressionValue_ = value;
        pendingExpressionTx_ = true;
        if (!lastExpressionTxKnown_ ||
            (uint32_t)(now - lastExpressionTxAtMs_) >= 10)
        {
            serviceExpressionTx(now);
        }
    }

    void serviceExpressionTx(uint32_t now)
    {
        if (!pendingExpressionTx_ ||
            (lastExpressionTxKnown_ &&
             (uint32_t)(now - lastExpressionTxAtMs_) < 10))
        {
            return;
        }
        sendCc(pendingExpressionChannel_, pendingExpressionCc_,
               pendingExpressionValue_);
        lastExpressionTxChannel_ = pendingExpressionChannel_;
        lastExpressionTxCc_ = pendingExpressionCc_;
        lastExpressionTxValue_ = pendingExpressionValue_;
        lastExpressionTxAtMs_ = now;
        lastExpressionTxKnown_ = true;
        pendingExpressionTx_ = false;
    }

    void startLongPress(ButtonState& state, uint32_t now)
    {
        const uint32_t threshold =
            mode_ == MODE_TONEX &&
                    (isPresetButton(state.id) || isToneXEditableEffect(state.id))
                ? PARAMETER_LONG_PRESS_MS
                : FX_LOOP_LONG_PRESS_MS;
        if (state.longPressReached || state.primaryEditing ||
            state.editTimedOut ||
            (uint32_t)(now - state.pressedAtMs) < threshold)
        {
            return;
        }

        state.longPressReached = true;
        state.longPressAtMs = now;
        const int8_t looperTrack = looperTrackForStopButton(state.id);
        if (mode_ == MODE_TONEX &&
            (isPresetButton(state.id) || isToneXEditableEffect(state.id)))
        {
            state.longEditArmed = true;
            state.acknowledgementActive = true;
            state.acknowledgementAtMs = now;
            const uint8_t cc = longPressParameterCc(state.id);
            showToneXParameter(cc, expressionToMidi(lastExpressionPosition_),
                               lastExpressionPosition_, now);
        }
        else if (mode_ == MODE_LOOPER && looperTrack >= 0)
        {
            state.longActionFired = true;
            state.acknowledgementActive = true;
            state.acknowledgementAtMs = now;
            sendPc(2, static_cast<uint8_t>(8 + looperTrack));
        }
        else if (mode_ == MODE_LOOPER && state.id == 0x61)
        {
            looperSyncEnabled_ = !looperSyncEnabled_;
            state.longActionFired = true;
            state.acknowledgementActive = true;
            state.acknowledgementAtMs = now;
            sendCc(2, 15, looperSyncEnabled_ ? 127 : 0);
        }
    }

    void finishExpressionEdit(ButtonState& state)
    {
        state.primaryEditing = false;
        state.longEditArmed = false;
        state.awaitingExpression = false;
        state.longEditing = false;
        state.acknowledgementActive = false;
        state.editTimedOut = true;
        state.indicatorKnown = false;
        setButtonLed(state, defaultButtonLed(state.id));
    }

    void processButtonState(ButtonState& state, bool pressed, uint32_t now)
    {
        if (pressed == state.pressed)
        {
            return;
        }

        state.pressed = pressed;
        if (!pressed && mode_ == MODE_TONEX &&
            (isPresetButton(state.id) || isToneXEditableEffect(state.id)))
        {
            startLongPress(state, now);
        }
        if (pressed)
        {
            state.pressedAtMs = now;
            state.expressionBaseline = lastExpressionPosition_;
            state.expressionBaselineKnown = true;
            state.primaryEditing = false;
            state.longPressReached = false;
            state.longEditArmed = false;
            state.awaitingExpression = false;
            state.longEditing = false;
            state.lastExpressionAtMs = 0;
            state.editTimedOut = false;
            state.longActionFired = false;
            state.acknowledgementActive = false;
            state.lastParameterKnown = false;
            state.indicatorKnown = false;
            state.blinkOn = false;

            if (mode_ == MODE_TONEX &&
                (state.id == 0x00 || state.id == 0x10) &&
                changeActiveEffectType(state.id, now))
            {
                state.longActionFired = true;
            }

            if (mode_ == MODE_DRUMMER)
            {
                const uint8_t cc = drummerCcForSwitch(state.id);
                sendCc(10, cc, 127);
            }
            return;
        }

        const bool armedLongEdit =
            mode_ == MODE_TONEX && state.longEditArmed;
        if (mode_ == MODE_DRUMMER)
        {
            const uint8_t cc = drummerCcForSwitch(state.id);
            sendCc(10, cc, 0);
        }
        else if (armedLongEdit)
        {
            state.awaitingExpression = true;
            state.longPressAtMs = now;
            state.expressionBaseline = lastExpressionPosition_;
            state.expressionBaselineKnown = true;
            showToneXParameter(longPressParameterCc(state.id),
                               expressionToMidi(lastExpressionPosition_),
                               lastExpressionPosition_, now);
        }
        else if (!state.primaryEditing && !state.longEditing &&
                 !state.longActionFired)
        {
            handleShortPress(state.id);
        }

        state.primaryEditing = false;
        if (!armedLongEdit)
        {
            state.longEditArmed = false;
            state.awaitingExpression = false;
            state.longEditing = false;
            if (mode_ == MODE_TONEX)
            {
                state.acknowledgementActive = false;
            }
        }
        if (!armedLongEdit && state.acknowledgementActive &&
            (uint32_t)(now - state.acknowledgementAtMs) >=
                LONG_ACK_DURATION_MS)
        {
            state.acknowledgementActive = false;
        }
        state.indicatorKnown = false;
        state.lastParameterKnown = false;
    }

    void handleShortPress(uint8_t id)
    {
        if (mode_ == MODE_TONEX)
        {
            if (isPresetButton(id))
            {
                sendCc(1, 105, presetButtonValue(id));
            }
            else if (id == 0x00 || id == 0x10)
            {
                sendCc(1, 105, id == 0x00 ? 0 : 1);
            }
            else if (id == 0x12 || id == 0x22 || id == 0x21 ||
                     id == 0x41 || id == 0x51)
            {
                uint8_t cc = 0;
                bool enabled = false;
                if (id == 0x12) { cc = 18; enabled = compressorEnabled_; }
                if (id == 0x22) { cc = 14; enabled = gateEnabled_; }
                if (id == 0x21) { cc = 75; enabled = reverbEnabled_; }
                if (id == 0x41) { cc = 32; enabled = modulationEnabled_; }
                if (id == 0x51) { cc = 2; enabled = delayEnabled_; }
                const uint8_t value = enabled ? 0 : 127;
                sendCc(1, cc, value);
                showToneXEffectState(cc, value >= 64, millis());
            }
            else if (id == 0x61)
            {
                sendCc(1, 10, 127);
            }
        }
        else if (mode_ == MODE_LOOPER)
        {
            if (isPresetButton(id))
            {
                sendPc(2, static_cast<uint8_t>(id == 0x20 ? 0 :
                    id == 0x30 ? 1 : id == 0x40 ? 2 : 3));
            }
            else
            {
                const int8_t stopTrack = looperTrackForStopButton(id);
                if (stopTrack >= 0)
                {
                    sendPc(2, static_cast<uint8_t>(4 + stopTrack));
                }
                else if (id == 0x00)
                {
                    sendPc(2, 12);
                }
                else if (id == 0x10)
                {
                    sendPc(2, 13);
                }
                else if (id == 0x61)
                {
                    looperTapToggle_ = !looperTapToggle_;
                    sendCc(2, 10, looperTapToggle_ ? 127 : 0);
                }
            }
        }
    }

    void applyToneXExpression(uint8_t id, bool longPress, uint8_t position,
                              ButtonState& state, uint32_t now)
    {
        uint8_t cc = 0;
        uint8_t value = expressionToMidi(position);
        if (isPresetButton(id))
        {
            if (longPress)
            {
                cc = 102;
            }
            else
            {
                const bool gateOn = position > 0;
                if (!state.lastParameterKnown ||
                    ((state.lastParameterValue != 0) != gateOn))
                {
                    sendCc(1, 14, gateOn ? 127 : 0);
                    state.lastParameterKnown = true;
                    state.lastParameterValue = gateOn ? 1 : 0;
                }
                if (gateOn)
                {
                    queueExpressionCc(1, 15, value, now);
                }
                showToneXParameter(15, value, position, now);
                return;
            }
        }
        else if (id == 0x12)
        {
            cc = longPress ? 19 : 20;
        }
        else if (id == 0x51)
        {
            if (longPress)
            {
                cc = delayType_ == 0 ? 8 : 95;
            }
            else
            {
                cc = delayType_ == 0 ? 5 : 92;
            }
        }
        else if (id == 0x41)
        {
            static const uint8_t mixCcs[] = {37, 42, 46, 51, 56};
            static const uint8_t timeCcs[] = {35, 39, 44, 48, 53};
            const uint8_t type = modulationType_ < 5
                ? modulationType_
                : 0;
            cc = longPress ? mixCcs[type] : timeCcs[type];
        }
        else if (id == 0x21)
        {
            static const uint8_t mixCcs[] = {62, 66, 70, 83, 74, 79};
            static const uint8_t timeCcs[] = {59, 63, 67, 80, 71, 76};
            const uint8_t type = reverbType_ < 6 ? reverbType_ : 0;
            cc = longPress ? mixCcs[type] : timeCcs[type];
        }

        if (cc != 0)
        {
            queueExpressionCc(1, cc, value, now);
            state.lastParameterKnown = true;
            state.lastParameterValue = value;
            showToneXParameter(cc, value, position, now);
        }
    }

    void handleExpressionPosition(uint8_t value, uint32_t now)
    {
        bool switchHeld = false;
        bool editing = false;
        for (size_t i = 0; i < BUTTON_COUNT; ++i)
        {
            ButtonState& state = buttonStates_[i];
            if (!state.pressed && !state.awaitingExpression &&
                !state.longEditing && !state.primaryEditing)
            {
                continue;
            }
            if (state.pressed)
            {
                switchHeld = true;
            }
            if (state.awaitingExpression || state.longEditing)
            {
                editing = true;
            }
            if ((state.awaitingExpression && state.longEditArmed &&
                 (uint32_t)(now - state.longPressAtMs) >= LONG_EDIT_WINDOW_MS) ||
                 (mode_ == MODE_TONEX &&
                  (state.primaryEditing || state.longEditing) &&
                  (uint32_t)(now - state.lastExpressionAtMs) >=
                      LONG_EDIT_WINDOW_MS))
            {
                finishExpressionEdit(state);
                continue;
            }
            if (state.editTimedOut)
            {
                continue;
            }

            if (state.longEditArmed && state.pressed)
            {
                state.expressionBaseline = value;
                state.expressionBaselineKnown = true;
                continue;
            }

            if (state.pressed)
            {
                startLongPress(state, now);
            }
            if (!state.expressionBaselineKnown)
            {
                state.expressionBaseline = value;
                state.expressionBaselineKnown = true;
                continue;
            }
            const uint8_t difference = value > state.expressionBaseline
                ? value - state.expressionBaseline
                : state.expressionBaseline - value;

            if (!state.primaryEditing && !state.longEditing &&
                difference > 0)
            {
                if (mode_ == MODE_TONEX)
                {
                    if (state.awaitingExpression && state.longEditArmed)
                    {
                        state.longEditing = true;
                        state.longEditArmed = false;
                        state.awaitingExpression = false;
                        state.blinkOn = true;
                        state.blinkAtMs = now;
                    }
                    else if (!state.longPressReached &&
                             isPresetButton(state.id))
                    {
                        state.primaryEditing = true;
                        state.blinkOn = true;
                        state.blinkAtMs = now;
                    }
                    else if (!state.longPressReached &&
                             isToneXEditableEffect(state.id))
                    {
                        state.primaryEditing = true;
                        state.blinkOn = true;
                        state.blinkAtMs = now;
                    }
                }
                else if (mode_ == MODE_LOOPER &&
                         isPresetButton(state.id))
                {
                    state.primaryEditing = true;
                    state.blinkOn = true;
                    state.blinkAtMs = now;
                }
            }

            if (state.primaryEditing || state.longEditing)
            {
                editing = true;
                if (difference > 0)
                {
                    state.lastExpressionAtMs = now;
                    if (mode_ == MODE_TONEX)
                    {
                        applyToneXExpression(state.id, state.longEditing, value,
                                             state, now);
                    }
                    else if (mode_ == MODE_LOOPER && isPresetButton(state.id))
                    {
                        const uint8_t track = static_cast<uint8_t>(
                            state.id == 0x20 ? 0 : state.id == 0x30 ? 1 :
                            state.id == 0x40 ? 2 : 3);
                        queueExpressionCc(2, static_cast<uint8_t>(track + 1),
                                          expressionToMidi(value), now);
                    }
                }
                state.expressionBaseline = value;
            }
        }

        if ((!switchHeld && !editing) ||
            (mode_ == MODE_DRUMMER && !editing))
        {
            if (mode_ == MODE_TONEX)
            {
                uint8_t volume;
                if (wahSelected_)
                {
                    const uint8_t wahRange = scaleMidiValue(value, 25);
                    const uint16_t wahVolume =
                        static_cast<uint16_t>(presetVolumeValue_) + wahRange;
                    volume = static_cast<uint8_t>(
                        wahVolume > 127 ? 127 : wahVolume);
                }
                else
                {
                    volume = scaleMidiValue(value, presetVolumeValue_);
                }
                queueExpressionCc(1, 103, volume, now);
            }
            else if (mode_ == MODE_DRUMMER)
            {
                queueExpressionCc(10, 15, expressionToMidi(value), now);
            }
        }
    }

    void handleWahPosition(uint8_t value, uint32_t now)
    {
        if (mode_ == MODE_DRUMMER)
        {
            queueExpressionCc(10, 16, expressionToMidi(value), now);
        }
    }

    bool defaultButtonLed(uint8_t id) const
    {
        if (mode_ != MODE_TONEX)
        {
            return false;
        }
        switch (id)
        {
        case 0x20: return presetLocationKnown_ && presetLocation_[2] == '1';
        case 0x30: return presetLocationKnown_ && presetLocation_[2] == '2';
        case 0x40: return presetLocationKnown_ && presetLocation_[2] == '3';
        case 0x50: return presetLocationKnown_ && presetLocation_[2] == '4';
        case 0x12: return compressorEnabled_;
        case 0x22: return gateEnabled_;
        case 0x21: return reverbEnabled_;
        case 0x31: return modulationEnabled_ && modTypeKnown_ &&
                          modulationType_ == 1;
        case 0x41: return modulationEnabled_;
        case 0x51: return delayEnabled_;
        case 0x61: return tapTempoLedOn_;
        default: return false;
        }
    }

    void setButtonLed(ButtonState& state, bool enabled)
    {
        if (!state.indicatorKnown || state.indicatorOn != enabled)
        {
            state.indicatorKnown = true;
            state.indicatorOn = enabled;
            queueLedState(state.id, enabled);
        }
    }

    void updateButtonLeds(uint32_t now)
    {
        for (size_t i = 0; i < BUTTON_COUNT; ++i)
        {
            ButtonState& state = buttonStates_[i];
            if (state.acknowledgementActive && mode_ == MODE_TONEX &&
                (state.longEditArmed || state.longEditing))
            {
                const uint32_t elapsed =
                    (now - state.longPressAtMs) % LONG_EDIT_FLASH_PERIOD_MS;
                const bool pulseOn = elapsed < 80 ||
                    (elapsed >= 160 && elapsed < 240);
                setButtonLed(state, pulseOn);
            }
            else if (state.acknowledgementActive)
            {
                const uint32_t elapsed = now - state.acknowledgementAtMs;
                if (elapsed >= LONG_ACK_DURATION_MS)
                {
                    state.acknowledgementActive = false;
                    state.indicatorKnown = false;
                    setButtonLed(state, defaultButtonLed(state.id));
                }
                else
                {
                    const bool pulseOn = elapsed < 80 ||
                        (elapsed >= 160 && elapsed < 240);
                    setButtonLed(state, pulseOn);
                }
            }
            else if (state.primaryEditing || state.longEditing)
            {
                if ((uint32_t)(now - state.blinkAtMs) >= EDIT_LED_INTERVAL_MS)
                {
                    state.blinkAtMs = now;
                    state.blinkOn = !state.blinkOn;
                }
                setButtonLed(state, state.blinkOn);
            }
            else if (!state.pressed)
            {
                setButtonLed(state, defaultButtonLed(state.id));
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

        for (size_t i = 0; i < BUTTON_COUNT; ++i)
        {
            ButtonState& state = buttonStates_[i];
            if (state.debouncePending &&
                (uint32_t)(now - state.rawChangedAtMs) >= SWITCH_DEBOUNCE_MS)
            {
                state.debouncePending = false;
                processButtonState(state, state.rawPressed, now);
            }
            if (state.pressed)
            {
                startLongPress(state, now);
            }
            if (state.awaitingExpression && state.longEditArmed &&
                (uint32_t)(now - state.longPressAtMs) >= LONG_EDIT_WINDOW_MS)
            {
                finishExpressionEdit(state);
            }
            else if (mode_ == MODE_TONEX &&
                     (state.primaryEditing || state.longEditing) &&
                     (uint32_t)(now - state.lastExpressionAtMs) >=
                         LONG_EDIT_WINDOW_MS)
            {
                finishExpressionEdit(state);
            }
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
        if (!pressed && mode_ == MODE_TONEX)
        {
            wahSelected_ = !wahSelected_;
            queueVolumeWahLeds();
            pendingExpressionTx_ = false;
            lastExpressionTxKnown_ = false;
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
        else
        {
            ButtonState* state = findButtonState(switchId);
            if (state != nullptr && pressed != state->rawPressed)
            {
                state->rawPressed = pressed;
                state->rawChangedAtMs = now;
                state->debouncePending = true;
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
                const bool shouldReport = !*reported || difference >= 2;
                *reported = true;
                if (shouldReport)
                {
                    *lastPosition = value;
                }
                const uint32_t now = millis();
                if (pedalId == 0)
                {
                    handleExpressionPosition(value, now);
                }
                else if (pedalId == 1)
                {
                    handleWahPosition(value, now);
                }
                if (!shouldReport)
                {
                    return;
                }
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
    bool parameterLcdActive_;
    uint32_t parameterLcdUpdatedAtMs_;
    char presetLocation_[3];
    bool presetLocationKnown_;
    char presetSeparatorProbeLocation_[3];
    uint8_t presetSeparatorProbePhase_;
    uint32_t presetSeparatorProbeAtMs_;
    bool expressionPositionReported_;
    bool wahPositionReported_;
    uint8_t lastExpressionPosition_;
    uint8_t lastWahPosition_;
    uint8_t presetVolumeValue_;
    uint8_t delayType_;
    uint8_t reverbType_;
    uint8_t modulationType_;
    bool looperSyncEnabled_;
    bool looperTapToggle_;
    MidiCcSender midiCcSender_;
    MidiPcSender midiPcSender_;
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
    bool tempoKnown_;
    float tempoBpm_;
    bool tapTempoLedOn_;
    uint32_t tapTempoLedUpdatedAtMs_;
    uint8_t pendingLedStates_[128];
    ButtonState buttonStates_[BUTTON_COUNT];
    bool pendingExpressionTx_ = false;
    uint8_t pendingExpressionChannel_ = 1;
    uint8_t pendingExpressionCc_ = 0;
    uint8_t pendingExpressionValue_ = 0;
    bool lastExpressionTxKnown_ = false;
    uint8_t lastExpressionTxChannel_ = 1;
    uint8_t lastExpressionTxCc_ = 0;
    uint8_t lastExpressionTxValue_ = 0;
    uint32_t lastExpressionTxAtMs_ = 0;
    portMUX_TYPE displayTxMux_ = portMUX_INITIALIZER_UNLOCKED;
};
