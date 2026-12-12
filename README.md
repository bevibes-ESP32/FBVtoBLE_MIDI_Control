# FBVtoBLE_MIDI_Control

Freenove ESP32-S3 BLE MIDI console for testing ToneXController commands. The board advertises the standard BLE MIDI service under the name `FBVtoMIDI`, so it can be paired with ToneXController or a BLE MIDI host on Windows/macOS.

The BLE MIDI peripheral is configured for up to four simultaneous connections and resumes advertising after each connection while capacity remains. Connected clients share the MIDI stream: incoming messages from any client are received by FBVtoBLE, and outgoing messages are notified to subscribed clients.

## Serial console

Open the PlatformIO monitor on the CH343 COM port at 115200 baud. Commands are processed only when Enter is pressed.
Run `DISPLAYTEST` to test `.`, `/`, `_`, `:`, and `=` as separators on the
three-digit display. Each pattern is shown for two seconds, then the current
preset location is restored.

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
FBVREFRESH
help params
```

`PC` values are zero-based; `preset` values are one-based and send Program Change. `preset slot 2` selects slot 2 in the currently selected bank through CC 105. `bank +`/`bank -` change banks. Short effect aliases accept `on`/`off`/`toggle` (for example `delay off` or `comp toggle`); `mod pre` and `mod post` select modulation position. Other parameter aliases use ToneXController units and are range-checked. `[Tx]` and `[Rx]` are colored by direction; effect messages also use distinct ANSI colors (delay orange, gate yellow, compressor violet, EQ green, modulation cyan, reverb blue). Messages sent by FBV actions and MIDI messages received by the controller are shown using the same format; non-default channels are identified with `CH <n>`. ANSI colors are intended for the PlatformIO serial monitor.

Use `FBVREFRESH` to manually repeat the FBV initialization and restore the
cached display. Automatic refresh and retry behavior is described in the FBV
section below.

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

## FBV MkI RS-485 console

UART1 communicates with the FBV Shortboard MkI at `31250 baud`, `8N1`:

- TX: GPIO 17
- RX: GPIO 18

On startup and after each BLE connection/reconnection, the firmware sends the
known MkI initialization frames and restores the cached preset digits and LCD
text. Enter `FBVREFRESH` in the serial console to request this refresh manually
(for example, after power-cycling the FBV while the controller remains on).
The console reports when the frames are sent and counts RX bytes during the
following two seconds. This is only an activity check: the protocol does not
define a guaranteed acknowledgement. When the FBV requests reconfiguration
with command `0x90`, the firmware sends the initialization frames and restores
the cached display. A first FBV Alive frame (`0x80`) during a refresh can also
queue the cached display; repeated Alive frames do not cause repeated refreshes.
If no RX bytes arrive in the two-second observation window, the firmware retries
that refresh once, which helps when both devices power on together. No extra
periodic host keepalive is sent. Protocol status frames such as `F0 02 30 08`
are consumed without console noise. The protocol does not guarantee a periodic
FBV heartbeat, so an idle bus is not reported as a lost connection.

The LCD shows `BLE SEARCHING` at startup, then `BLE CONNECTED` or
`BLE DISCONNECTED` as the link changes. Two seconds after connecting it shows
the centered `FBV Rocks!` greeting for three seconds. Afterward, a received
preset SysEx displays its name centered when it fits, or scrolling across the
16-character LCD (one character every 600 ms, with a ` * ` loop separator).
In Looper and Drummer modes, the LCD shows `Looper` or `Drummer` after the
connection greeting; ToneX mode retains the preset-name display.
LCD writes use the fixed 16-character payload framing used by the tested
`open_fbv` implementation. Repeated reception of the same preset name
retransmits the current LCD window without restarting the scroll. The
RS-485 display updates are coalesced and sent from the main loop after 10 ms
without received bus traffic, to reduce collisions on the half-duplex link.
The preset display uses the FBV Test sequence: four segment writes (`0x09`–
`0x0C`) followed by the four-character `0x08` frame, with a leading blank.
The three visible characters show `bank-patch` for five banks of four presets.
Zero-based Program Change values 0..19 map from `1-1` through `5-4`;
out-of-range values show `?-?`. Program Change is authoritative for the slot,
because the preset metadata SysEx index can identify a preset independently
from its selected slot.

The FX Loop switch changes the display/LED mode: a debounced short press
alternates ToneX and Looper, while a press held for at least three seconds
enters Drummer. A short press in Drummer returns to ToneX; a long press there
does nothing. The FX Loop LED is off in ToneX, solid in Looper, and blinks
every 500 ms in Drummer.

### ToneX MIDI CC feedback

In ToneX mode, both transmitted and received CCs update the matching FBV LED.
Transmitted CCs update the local LED immediately; the firmware does not wait
for a BLE echo. Values `0..63` are treated as off and `64..127` as on.

| MIDI CC | FBV LED | Behavior |
|---:|---|---|
| 2 | Delay | On/off |
| 14 | Stomp 2 | Noise gate on/off |
| 18 | Stomp 1 | Compressor on/off |
| 32 | Modulation | Modulation on/off |
| 33 | Tremolo | On when modulation is active and type value is `1` |
| 75 | Reverb | On/off |
| 88, 99, 100 | Tap Tempo | Blinks at the reported tempo |
| Program Change | A, B, C, D | Indicates the active slot in the bank |

For example, enter these commands in the serial console to test Reverb:

```text
CC 75 127
CC 75 0
```

The pedal 1 switch (event ID `0x43`) toggles Volume/Wah: green for Volume
(default), red for Wah. A preset change returns the pedal to Volume. The
phase 3 switch and expression mappings are described below.

The `F0 [LEN] [CMD] [DATA...]` frame reader accumulates complete frames and
restarts automatically after an invalid length or buffer overflow. Switch
events use the MkI `0x81` command (with compatibility for legacy `0x01`)
and expression/wah pedal events use `0x82` (with compatibility for legacy
`0x02`).

Decoded FBV events are printed with the magenta `[FBV]` console header. A
pedal position is printed initially and when it changes by at least two
counts, avoiding repeated identical readings. RS-485 link-loss detection
requires a confirmed periodic heartbeat and is not currently enabled.

### Phase 3 switch and expression routing

The FX Loop switch selects ToneX (MIDI channel 1), SooperLooper (channel 2),
or Drummer (channel 10). The BLE MIDI peripheral sends channelized messages
to every connected central; each target must listen on its assigned channel.

Expression positions are clamped to 102 and linearly mapped to MIDI `0..127`.
Continuous CC output is limited to one message per 10 ms, keeping the latest
pedal position if updates arrive faster.

In ToneX mode:

- A–D select slots in the current bank with CC 105 values `2..5`; Bank Down/Up
  send CC 105 values `0/1`.
- Stomp 1, Stomp 2, Reverb, Modulation, and Delay toggle Compressor, Noise
  Gate, Reverb, Modulation, and Delay with CC 18, 14, 75, 32, and 2. Tap sends
  CC 10.
- Moving Expression while holding A–D before the 2-second long-press threshold
  edits the Noise Gate threshold (CC 15). At the heel, the gate is switched off;
  any non-zero position turns it on and adjusts the threshold. A hold longer
  than 2 seconds arms preset Gain (CC 102); release the switch, then move
  Expression within the following 2 seconds to start editing.
- For Stomp 1, Reverb, Modulation, and Delay, moving Expression before the
  long-press threshold edits Compressor gain (CC 20) or the selected effect's
  time/rate. A hold longer than 2 seconds arms Compressor
  threshold (CC 19) or the selected effect's Mix (Delay CC 8/95, Modulation
  CC 37/42/46/51/56, Reverb CC 62/66/70/74/79/83); release the switch, then
  move Expression within 2 seconds to start editing.
- Effect type selector CCs are normalized across MIDI values `0..127`; the
  selected option is the nearest index in its range. Delay CC 3 index `0/1`
  selects Digital/Tape (time CC 5/92, mix CC 8/95); Modulation CC 33 indices
  `0..4` select Chorus/Tremolo/Phaser/Flanger/Rotary (time CCs
  `35/39/44/48/53`, mix CCs `37/42/46/51/56`); Reverb CC 85 indices `0..5`
  select Spring 1/Spring 2/Spring 3/Spring 4/Room/Plate (time CCs
  `59/63/67/80/71/76`, mix CCs `62/66/70/83/74/79`).
- While a long-press edit is active for Delay, Modulation, or Reverb, Bank
  Down/Up steps to the previous/next effect type and wraps at either end. The
  selected type is sent through its selector CC and shown on the LCD; A–D and
  the other switches keep their normal functions.
- Toggling Gate, Compressor, Delay, Modulation, or Reverb with its FBV switch
  shows its type (where applicable) and ON/OFF state on the LCD for 2 seconds,
  then restores the preset name.
- During long-press mode, the switch LED repeats a two-flash sequence. If
  Expression does not move within 2 seconds of activation, editing is cancelled.
  Any active edit ends after 2 seconds without pedal movement.
- The LCD shows the edited parameter name and value; 2 seconds after the last
  pedal movement, it returns to the preset name. The selected switch LED returns
  to its normal state when editing ends.
- Expression controls Volume (CC 103) from zero at the heel to the active
  preset's volume at the toe. In Wah mode, it ranges from the preset volume at
  the heel to preset volume +2 ToneX units at the toe (capped at MIDI 127).
  After a preset change, Volume is selected and its green LED is restored.

In SooperLooper mode, A–D control tracks 1–4 with Program Changes `0..3`
(Record/Overdub); holding A–D while moving Expression adjusts the corresponding
track's wet level with CC 1–4. Stomp 1, Modulation, Delay, and Reverb pause
tracks 1–4; a 3-second hold clears the corresponding track with Undo All.
Bank Down/Up undo/redo across all tracks. Tap sends alternating CC 10 values
to trigger SooperLooper tap tempo; a 3-second hold toggles the sync source
with CC 15. Load [`fbv_to_sooperlooper.slb`](./fbv_to_sooperlooper.slb) in
SooperLooper's MIDI Bindings window or pass it to the engine with `-m`.
SooperLooper binding-file channel numbers are zero-based, so `1` means MIDI
channel 2.

In Drummer mode, Bank Down/Up, A–D, Stomp 1–3, Reverb, Tremolo, Modulation,
Delay, and Tap send CC 1–14 respectively on press (`127`) and release (`0`).
Expression and Wah send CC 15 and 16 on channel 10.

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
- [x] **Initialize the UART and RS-485 driver (TX/RX direction and DE/RE)**
  - UART1 configured at 31250 baud, 8N1, GPIO 17 TX / GPIO 18 RX
- [x] **Implement the FBV Shortboard MkI polling loop and frame reader**
  - Decodes switch (`0x81`/`0x01`) and pedal (`0x82`/`0x02`) frames in the pink `[FBV]` console format
- [x] **Send display and LED commands to the FBV MkI**
  - Coalesce RS-485 LED writes; show the FX Loop mode, ToneX effect states, preset slot, tempo, and Volume/Wah selection
- [x] **Display BLE connection status on the FBV LCD**
  - Show BLE searching/connected/disconnected; after connecting, show `FBV Rocks!` after 2 seconds for 3 seconds
- [x] **Show the bank and preset number on the leading display digits**
  - Display as `bank-patch` across five banks of four presets (for example, PC 0 is `1-1` and PC 19 is `5-4`)
- [x] **Display the active preset name on the 16-character LCD**
  - After the connection greeting, center names up to 16 characters and scroll longer names
- [x] **Restore the FBV display after startup or reconfiguration**
  - Respond to FBV command `0x90`, restore cached digits and LCD text, and retry once if no RX activity follows the refresh
- [x] **Show the active performance mode on the FBV display**
  - Display `Looper` or `Drummer` after the BLE startup greeting; ToneX retains preset-name display

## 3. MIDI handling and multi-target routing
- [x] **Implement the three-mode state machine on the FX Loop switch**
  - Start in ToneX; short press toggles ToneX/Looper, a 3-second hold enters Drummer, and a short press in Drummer returns to ToneX. The FX Loop LED indicates each mode.
- [x] **Handle single press, long press, and press + expression for the mapped switches**
  - Debounce switches; ToneX parameter edits arm after 2 seconds, while FX Loop and Looper long actions retain their 3-second threshold; require pedal movement within 2 seconds after arming
- [x] **Mode 1 (startup, FX Loop LED off, MIDI channel 1): control TonexOneController**
  - Route ToneX preset/effect switches, parameter gestures, and volume expression
- [x] **Mode 2 (FX Loop LED solid, MIDI channel 2): control the looper (SooperLooper)**
  - Route four tracks, pause/clear, undo/redo, tempo, sync, and track-volume expression; provide SooperLooper bindings
- [x] **Mode 3 (FX Loop LED blinking, MIDI channel 10): control the drummer**
  - Map the 14 switches to CC 1–14, with Expression/Wah on CC 15/16
- [x] **Add response curves and min/max ranges for the pedals**
  - Linear `0..102` to MIDI `0..127`, with preset-relative ToneX volume and type-specific effect parameters

## 4. BLE MIDI connectivity (Raspberry Pi 4 and multiple links)
- [ ] **Establish and manage the BLE MIDI connection to the Raspberry Pi 4**
  - Coexist with or manage multiple targets alongside the TonexOneController link
- [ ] **Handle automatic reconnection and BLE link status**
  - Resume scanning/reconnect transparently if the RPi4 or JC3248W535 restarts
- [ ] **Throttle continuous BLE CC messages**
  - Avoid overflowing the BLE queue during rapid pedal movement

## 5. Performance modes, synchronization, and feedback
- [ ] **Synchronize FBV LED states with the targets**
  - ToneX effect/preset feedback is implemented in phase 2; SooperLooper Record/Overdub/Play feedback remains
- [ ] **Broadcast Tap Tempo/MIDI Clock to all devices (channels 1, 2, and 10)**
  - Globally synchronize tempo for TONEX, the looper, and the drummer

## 6. Reliability, configuration, and maintenance
- [ ] **Save configuration to non-volatile storage (NVS/LittleFS)**
  - Preserve mappings, curves, MIDI channels, and mode settings across power cycles
- [ ] **Add serial logging, a watchdog, and RS-485/BLE error handling**
  - Detect lost FBV frames or a dropped link without blocking the main loop

