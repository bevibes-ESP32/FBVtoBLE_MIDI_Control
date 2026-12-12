#include <Arduino.h>
#include <BLEMIDI_Transport.h>
#include <hardware/BLEMIDI_ESP32_NimBLE.h>

#include "midi_console.h"
#include "ble_status_led.h"
#include "fbv_mki.h"

BLEMIDI_CREATE_INSTANCE("FBVtoMIDI", MIDI);
BleStatusLed bleStatusLed;
FbvMki fbvMki;
static const uint16_t PRESETS_PER_BANK = 4;
static const uint16_t TOTAL_PRESETS = 20;
uint16_t activePresetIndex = 0;
bool activePresetKnown = false;

void updatePresetDisplay(uint16_t presetIndex)
{
    if (presetIndex >= TOTAL_PRESETS)
    {
        activePresetKnown = false;
        fbvMki.setPresetLocation(0, 0);
        return;
    }

    activePresetIndex = presetIndex;
    activePresetKnown = true;
    fbvMki.setPresetLocation(
        static_cast<uint16_t>((presetIndex / PRESETS_PER_BANK) + 1),
        static_cast<uint16_t>((presetIndex % PRESETS_PER_BANK) + 1));
}

void updatePresetFromControlChange(uint8_t cc, uint8_t value)
{
    if (!activePresetKnown)
    {
        return;
    }

    if (cc == 86 || (cc == 105 && value == 14))
    {
        if (activePresetIndex > 0)
        {
            updatePresetDisplay(activePresetIndex - 1);
        }
    }
    else if (cc == 87 || (cc == 105 && value == 15))
    {
        if (activePresetIndex + 1 < TOTAL_PRESETS)
        {
            updatePresetDisplay(activePresetIndex + 1);
        }
    }
    else if (cc == 105 && value == 0)
    {
        if (activePresetIndex >= PRESETS_PER_BANK)
        {
            updatePresetDisplay(activePresetIndex - PRESETS_PER_BANK);
        }
    }
    else if (cc == 105 && value == 1)
    {
        if (activePresetIndex + PRESETS_PER_BANK < TOTAL_PRESETS)
        {
            updatePresetDisplay(activePresetIndex + PRESETS_PER_BANK);
        }
    }
    else if (cc == 105 && value >= 2 && value <= 5)
    {
        const uint16_t bankStart =
            static_cast<uint16_t>((activePresetIndex / PRESETS_PER_BANK) *
                                  PRESETS_PER_BANK);
        updatePresetDisplay(static_cast<uint16_t>(bankStart + value - 2));
    }
    else if ((cc == 89 || cc == 90) && (value > 0))
    {
        if (cc == 89 && activePresetIndex >= PRESETS_PER_BANK)
        {
            updatePresetDisplay(activePresetIndex - PRESETS_PER_BANK);
        }
        else if (cc == 90 &&
                 activePresetIndex + PRESETS_PER_BANK < TOTAL_PRESETS)
        {
            updatePresetDisplay(activePresetIndex + PRESETS_PER_BANK);
        }
    }
}

void sendControlChange(uint8_t channel, uint8_t cc, uint8_t value)
{
    MIDI.sendControlChange(cc, value, channel);
    bleStatusLed.flash();
    if (channel == 1)
    {
        updatePresetFromControlChange(cc, value);
        fbvMki.onToneXControlChange(cc, value, true);
    }
}

void sendProgramChange(uint8_t channel, uint8_t program)
{
    MIDI.sendProgramChange(program, channel);
    bleStatusLed.flash();
    if (channel == 1)
    {
        updatePresetDisplay(program);
    }
}

void logFbvControlChange(uint8_t channel, uint8_t cc, uint8_t value);
void logFbvProgramChange(uint8_t channel, uint8_t program);

void sendFbvControlChange(uint8_t channel, uint8_t cc, uint8_t value)
{
    MIDI.sendControlChange(cc, value, channel);
    bleStatusLed.flash();
    logFbvControlChange(channel, cc, value);
    if (channel == 1)
    {
        updatePresetFromControlChange(cc, value);
        fbvMki.onToneXControlChange(cc, value, false);
    }
}

void sendFbvProgramChange(uint8_t channel, uint8_t program)
{
    MIDI.sendProgramChange(program, channel);
    bleStatusLed.flash();
    logFbvProgramChange(channel, program);
}

void startFbvDisplayTest()
{
    fbvMki.startPresetSeparatorProbe();
}

void startFbvRefresh()
{
    fbvMki.requestRefresh();
}

midi_console::Console midiConsole(
    sendControlChange, sendProgramChange, startFbvDisplayTest, startFbvRefresh);

void logFbvControlChange(uint8_t channel, uint8_t cc, uint8_t value)
{
    midiConsole.onFbvControlChange(channel, cc, value);
}

void logFbvProgramChange(uint8_t channel, uint8_t program)
{
    midiConsole.onFbvProgramChange(channel, program);
}

void onControlChange(byte channel, byte cc, byte value)
{
    bleStatusLed.flash();
    if (channel == 1)
    {
        updatePresetFromControlChange(cc, value);
        fbvMki.onToneXControlChange(cc, value, true);
    }
    midiConsole.onControlChange(channel, cc, value);
}

void onProgramChange(byte channel, byte program)
{
    bleStatusLed.flash();
    midiConsole.onProgramChange(channel, program);
    if (channel == 1)
    {
        updatePresetDisplay(program);
    }
}

void onSystemExclusive(byte* data, unsigned size)
{
    bleStatusLed.flash();
    for (unsigned i = 0; i + 16 < size; i++)
    {
        if (data[i] == 0x7D &&
            memcmp(&data[i + 1], "TONEXP", 6) == 0 &&
            data[i + 7] == 0x01)
        {
            const unsigned nameLengthOffset = i + 10;
            if (nameLengthOffset >= size)
            {
                break;
            }

            const uint8_t nameLength = data[nameLengthOffset];
            if (nameLength > 32)
            {
                break;
            }

            const unsigned nameOffset = nameLengthOffset + 1;
            const unsigned rgbOffset = nameLengthOffset + 1 + nameLength;
            if (rgbOffset + 6 > size)
            {
                break;
            }

            const bool rgbValid =
                data[rgbOffset] <= 0x7F &&
                data[rgbOffset + 1] <= 0x7F &&
                data[rgbOffset + 2] <= 0x7F &&
                data[rgbOffset + 3] <= 0x7F &&
                data[rgbOffset + 4] <= 0x7F &&
                data[rgbOffset + 5] <= 0x7F;
            if (rgbValid)
            {
                const uint8_t red =
                    static_cast<uint8_t>((data[rgbOffset] << 7) | data[rgbOffset + 1]);
                const uint8_t green =
                    static_cast<uint8_t>((data[rgbOffset + 2] << 7) | data[rgbOffset + 3]);
                const uint8_t blue =
                    static_cast<uint8_t>((data[rgbOffset + 4] << 7) | data[rgbOffset + 5]);
                bleStatusLed.setPresetRgb(red, green, blue);
            }
            char presetName[33];
            memcpy(presetName, &data[nameOffset], nameLength);
            presetName[nameLength] = '\0';
            fbvMki.setPresetName(presetName);

            const uint16_t presetIndex =
                static_cast<uint16_t>(data[i + 8] | (data[i + 9] << 7));
            if (!activePresetKnown)
            {
                updatePresetDisplay(presetIndex);
            }
            break;
        }
    }
    midiConsole.onSystemExclusive(data, size);
}

void onBleConnected()
{
    Serial.println("[BLE] MIDI central connected.");
    bleStatusLed.setConnected(true);
    fbvMki.setBleConnected(true);
    if (NimBLEDevice::getServer()->getConnectedCount() < CONFIG_BT_NIMBLE_MAX_CONNECTIONS &&
        !NimBLEDevice::startAdvertising())
    {
        Serial.println("[BLE] Failed to restart advertising.");
    }
}

void onBleDisconnected()
{
    Serial.println("[BLE] MIDI central disconnected.");
    const bool stillConnected =
        NimBLEDevice::getServer()->getConnectedCount() > 0;
    bleStatusLed.setConnected(stillConnected);
    fbvMki.setBleConnected(stillConnected);
}

void setup()
{
    Serial.begin(115200);
    bleStatusLed.begin();
    fbvMki.setMidiSenders(sendFbvControlChange, sendFbvProgramChange);
    fbvMki.begin();

    BLEMIDI.setHandleConnected(onBleConnected);
    BLEMIDI.setHandleDisconnected(onBleDisconnected);

    MIDI.setHandleControlChange(onControlChange);
    MIDI.setHandleProgramChange(onProgramChange);
    MIDI.setHandleSystemExclusive(onSystemExclusive);
    MIDI.begin(MIDI_CHANNEL_OMNI);
    MIDI.turnThruOff();

    midiConsole.begin("BLE MIDI console ready. Advertised name: FBVtoMIDI.");
}

void loop()
{
    MIDI.read();
    midiConsole.poll();
    bleStatusLed.update();
    fbvMki.poll();
}