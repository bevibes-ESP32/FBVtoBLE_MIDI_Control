#include <Arduino.h>
#include <BLEMIDI_Transport.h>
#include <hardware/BLEMIDI_ESP32_NimBLE.h>

#include "midi_console.h"
#include "ble_status_led.h"

BLEMIDI_CREATE_INSTANCE("FBVtoMIDI", MIDI);
BleStatusLed bleStatusLed;

void sendControlChange(uint8_t channel, uint8_t cc, uint8_t value)
{
    MIDI.sendControlChange(cc, value, channel);
    bleStatusLed.flash();
}

void sendProgramChange(uint8_t channel, uint8_t program)
{
    MIDI.sendProgramChange(program, channel);
    bleStatusLed.flash();
}

midi_console::Console midiConsole(sendControlChange, sendProgramChange);

void onControlChange(byte channel, byte cc, byte value)
{
    bleStatusLed.flash();
    midiConsole.onControlChange(channel, cc, value);
}

void onProgramChange(byte channel, byte program)
{
    bleStatusLed.flash();
    midiConsole.onProgramChange(channel, program);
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
            break;
        }
    }
    midiConsole.onSystemExclusive(data, size);
}

void onBleConnected()
{
    Serial.println("[BLE] MIDI central connected.");
    bleStatusLed.setConnected(true);
    if (NimBLEDevice::getServer()->getConnectedCount() < CONFIG_BT_NIMBLE_MAX_CONNECTIONS &&
        !NimBLEDevice::startAdvertising())
    {
        Serial.println("[BLE] Failed to restart advertising.");
    }
}

void onBleDisconnected()
{
    Serial.println("[BLE] MIDI central disconnected.");
    bleStatusLed.setConnected(false);
}

void setup()
{
    Serial.begin(115200);
    bleStatusLed.begin();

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
}