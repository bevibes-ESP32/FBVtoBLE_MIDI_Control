# FBVtoBLE_MIDI_Control

Freenove ESP32-S3 BLE MIDI console for testing ToneXController commands. The board advertises the standard BLE MIDI service under the name `FBVtoMIDI`, so it can be paired with ToneXController or a BLE MIDI host on Windows/macOS.

The BLE MIDI peripheral is configured for up to four simultaneous connections and resumes advertising after each connection while capacity remains. Connected clients share the MIDI stream: incoming messages from any client are received by FBVtoBLE, and outgoing messages are notified to subscribed clients.

## Serial console

Open the PlatformIO monitor on the CH343 COM port at 115200 baud. Commands are processed only when Enter is pressed.

```text
CC 12 15
PC 17
gain 10
treble 8.5
delay off
comp toggle
mod pre
BPM 90
preset 12
preset slot 2
bank +
bank -
help params
```

`PC` values are zero-based; `preset` values are one-based and send Program Change. `preset slot 2` selects slot 2 in the currently selected bank through CC 105. `bank +`/`bank -` change banks. Short effect aliases accept `on`/`off`/`toggle` (for example `delay off` or `comp toggle`); `mod pre` and `mod post` select modulation position. Other parameter aliases use ToneXController units and are range-checked. `[Tx]` and `[Rx]` are colored by direction; effect messages also use distinct ANSI colors (delay orange, gate yellow, compressor violet, EQ green, modulation cyan, reverb blue). ANSI colors are intended for the PlatformIO serial monitor.

## WS2812 status LED

The on-board WS2812 LED is connected to GPIO 48. It is driven through the
Adafruit NeoPixel library and uses a nominal brightness of `76/255`, which
corresponds to approximately 30%.

The LED indicates the BLE MIDI state as follows:

- Blue blinking every 500 ms while disconnected or reconnecting.
- Solid blue at 30% brightness after a BLE MIDI central connects.
- The preset RGB color received through ToneXController SysEx replaces the
  solid blue while connected.
- No valid preset RGB received: blue remains the fallback color.

The ToneX preset SysEx is identified by `F0 7D 54 4F 4E 45 58 50 01`
(`TONEXP`, format 1). The implementation validates the name length and the
six 7-bit RGB bytes, reconstructs each 8-bit RGB component, and stores the
color for the LED.

For every MIDI transmission or reception (Control Change, Program Change,
or SysEx), the LED briefly switches to 100% brightness for 60 ms. The flash
uses the current preset RGB color; when no preset color is available, it uses
blue. It then returns to the nominal 30% state.

# Todo List — FBV to BLE MIDI Control

## 1. Already implemented (BLE & MIDI console)
- [x] **Active BLE MIDI connection to TonexOneController**
  - Working
- [x] **Send and receive MIDI messages through the console**
  - Working
- [x] **Drive the WS2812 LED on GPIO 48 with a default brightness limit of 30%**
  - Initialize the RMT/WS2812 driver and limit nominal brightness to 30%
- [x] **Show BLE status on the WS2812 (GPIO 48): blinking blue while scanning/connecting, solid blue at 30% when connected**
  - Automatically transition according to the BLE link state
- [x] **Decode the TONEX One preset RGB SysEx and use it to set the WS2812 color (GPIO 48) at 30%**
  - Implemented: validates `TONEXP` preset SysEx and replaces solid blue with the active preset RGB
- [x] **Flash the WS2812 at 100% on every MIDI transmission or reception**
  - Implemented: 60 ms flash using the preset RGB at 100%, or blue by default, then return to 30%

## 2. FBV MkI physical layer and RS-485 protocol
- [ ] **Initialize the UART and RS-485 driver (TX/RX direction and DE/RE)**
  - Configure the baud rate, parity, stop bits, and ESP32-S3 pins
- [ ] **Implement the FBV Shortboard MkI polling loop and frame reader**
  - Decode the footswitches (including FX Loop, A/B/C/D, etc.), expression pedal, and Wah pedal
- [ ] **Filter analog sensor bounce and noise (Expression and Wah)**
  - Use hysteresis/deadband to prevent BLE CC jitter
- [ ] **Send display and LED commands to the FBV MkI**
  - Control the FX Loop LED (off, solid, blinking) and the LEDs/display for other controls
- [ ] **Display BLE connection status on the FBV LCD**
  - Show the current connection state and update it when the BLE link connects or disconnects
- [ ] **Show the bank and preset number on the leading display digits**
  - Display the bank number and the preset number within that bank
- [ ] **Display the active preset name on the 16-character LCD**
  - Scroll names longer than 16 characters; center names shorter than 16 characters
- [ ] **Show the active performance mode on the FBV display**
  - Display `Looper` in Looper mode and `Drummer` in Drummer mode

## 3. MIDI handling and multi-target routing
- [ ] **Implement the three-mode state machine on the FX Loop switch (short press = toggle Mode 1 ↔ Mode 2, long press = Mode 3)**
  - Start in Mode 1 (FX Loop LED off); implement debounce and a time threshold for long presses
- [ ] **Handle single press, long press, and press + expression pedal for every switch in every mode**
  - Detect combined switch and expression-pedal value/movement without conflicting with long-press detection
- [ ] **Mode 1 (startup, FX Loop LED off, MIDI channel 1): control TonexOneController**
  - Route switch gestures (single, long, + expression) and pedals to MIDI channel 1
- [ ] **Mode 2 (FX Loop LED solid, MIDI channel 2): control the looper (SooperLooper)**
  - Route switch gestures (single, long, + expression) and pedals to MIDI channel 2
- [ ] **Mode 3 (FX Loop LED blinking, MIDI channel 10): control the drummer**
  - Route switch gestures (single, long, + expression) and pedals to MIDI channel 10
- [ ] **Add response curves and min/max ranges for the pedals**
  - Example: master volume on Expression, filter/mix/parameter on Wah depending on the active mode

## 4. BLE MIDI connectivity (Raspberry Pi 4 and multiple links)
- [ ] **Establish and manage the BLE MIDI connection to the Raspberry Pi 4**
  - Coexist with or manage multiple targets alongside the TonexOneController link
- [ ] **Handle automatic reconnection and BLE link status**
  - Resume scanning/reconnect transparently if the RPi4 or JC3248W535 restarts
- [ ] **Throttle continuous BLE CC messages**
  - Avoid overflowing the BLE queue during rapid pedal movement

## 5. Performance modes, synchronization, and feedback
- [ ] **Synchronize FBV LED states with the targets**
  - Reflect the active TONEX preset or the SooperLooper Record/Overdub/Play state
- [ ] **Broadcast Tap Tempo/MIDI Clock to all devices (channels 1, 2, and 10)**
  - Globally synchronize tempo for TONEX, the looper, and the drummer

## 6. Reliability, configuration, and maintenance
- [ ] **Save configuration to non-volatile storage (NVS/LittleFS)**
  - Preserve mappings, curves, MIDI channels, and mode settings across power cycles
- [ ] **Add serial logging, a watchdog, and RS-485/BLE error handling**
  - Detect lost FBV frames or a dropped link without blocking the main loop

