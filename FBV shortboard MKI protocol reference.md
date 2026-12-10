# FBV Shortboard MkI — RS-485 Protocol Documentation

> Community technical documentation based on reverse-engineering work performed in the `open_fbv`, `FBV3Bridge`, and `fbv2kpa` projects. This document describes communication with a **Line 6 FBV Shortboard MkI** from a microcontroller such as an ESP32, Arduino, or STM32.

> [!WARNING]
> Line 6 has never published an official specification for the FBV protocol. Some command bytes (`CMD`) or identifiers (`ID`) may vary depending on the pedalboard’s hardware or software revision. Validation with the actual equipment is therefore required.

---

## Table of Contents

1. [Physical layer and serial link](#1-physical-layer-and-serial-link)
2. [General frame format](#2-general-frame-format)
3. [Addresses and identifiers](#3-addresses-and-identifiers)
4. [Hexadecimal frames](#4-hexadecimal-frames)
5. [C++ LCD transmission example](#5-c-lcd-transmission-example)
6. [Open-source reference projects](#6-open-source-reference-projects)

---

## 1. Physical layer and serial link

| Item | Configuration |
|---|---|
| Serial protocol | Asynchronous |
| Baud rate | **31,250 baud** |
| Format | `8N1` |
| Data bits | 8 |
| Parity | None |
| Stop bits | 1 |
| Bus | RS-485 half-duplex |
| Connector | RJ45 |
| Direction control | Enable the transceiver for transmission only |

### RJ45 wiring — MkI reference

| Pin | Color | Function |
|---:|---|---|
| 3 / 7 | Green-White / Brown/ White | Line A — `D+` |
| 6 / 8 | Green / Brown | Line B — `D-` |
| 1 / 4 | Orange-White / Blue | Common ground |
| 2 / 5 | Orange / Blue-White | Power 9V |

### Power

- Supply voltage: **7.5 to 9 V DC**
- Use the **Blue / Blue-White** and **Orange / Orange-White** pairs according to the power wiring of your equipment.

> [!NOTE]
> On certain MkI units that are sensitive to differential-bus voltage levels, pin 3 may need to remain disconnected.

### Ground

Connect the pedalboard ground to the common ground of the RS-485 transceiver and the microcontroller.

### Transmission/reception mode control

```text
Transmission: DE = HIGH
Reception:    DE = LOW
```

Example compatible transceivers:

- `MAX3485`
- `MAX485`
- Equivalent RS-485 half-duplex transceivers

---

## 2. General frame format

Every frame follows this structure:

```text
[F0] [LEN] [CMD] [DATA...]
```

| Byte | Description |
|---|---|
| `0xF0` | Frame start byte |
| `LEN` | Number of bytes following the `LEN` byte |
| `CMD` | Command code |
| `DATA...` | Optional data bytes |

### Calculating `LEN`

`LEN` contains only the number of following bytes:

```text
LEN = 1 CMD byte + number of DATA bytes
```

### Example

```text
F0 05 08 20 31 32 33
```

| Byte | Value | Meaning |
|---|---:|---|
| 0 | `F0` | Header |
| 1 | `05` | 5 bytes follow |
| 2 | `08` | Command |
| 3 | `20` | Offset |
| 4 | `31` | ASCII `1` |
| 5 | `32` | ASCII `2` |
| 6 | `33` | ASCII `3` |

---

## 3. Addresses and identifiers

| Element | Direction | Identifier / Address | Notes |
|---|---|---|---|
| Three digits — bank/preset | MCU → FBV | `CMD = 0x08`<br>`Offset = 0x20` | 3 ASCII bytes |
| LCD line | MCU → FBV | `CMD = 0x10`<br>`Offset = 0x00`<br>`Text length = 0x10` | 16 ASCII characters |
| LED on/off | MCU → FBV | `CMD = 0x04` | LED ID and state (`0x00` off, `0x01` on) |
| LED color | MCU → FBV | `CMD = 0x05` | LED ID and color code |
| Reconfiguration request | FBV → MCU | `CMD = 0x90` | Observed by the community `open_fbv` implementation; reply with the initialization sequence |
| Alive indication | FBV → MCU | `CMD = 0x80` | Observed by the community `open_fbv` implementation |
| Switch | FBV → MCU | Example: `0x01` | Press or release |
| Expression pedal | FBV → MCU | `0x02` | Position between `0x00` and `0x7F` |

---

## 4. Hexadecimal frames

### Displaying three digits: `123`

```text
F0 05 08 20 31 32 33
```

| Bytes | Description |
|---|---|
| `F0` | Frame start |
| `05` | Number of following bytes |
| `08` | Digit-display command |
| `20` | Display-zone offset |
| `31 32 33` | ASCII values for `1`, `2`, `3` |

---

### Displaying LCD text: `HELLO WORLD`

```text
F0 13 10 00 10 20 20 48 45 4C 4C 4F 20 57 4F 52 4C 44 20 20 20
```

| Bytes | Description |
|---|---|
| `F0` | Frame start |
| `13` | 19 bytes follow |
| `10` | LCD text command |
| `00` | Start-of-line offset |
| `10` | Number of text bytes that follow (16) |
| `20 20 ...` | Exactly 16 ASCII characters; this example centers `HELLO WORLD` |

---

### Clearing the LCD line

Sixteen spaces clear a complete line:

```text
F0 13 10 00 10 20 20 20 20 20 20 20 20 20 20 20 20 20 20 20 20
```

- `F0`: Header
- `13`: 19 bytes follow
- `10`: LCD text command
- `00`: Start-of-line offset
- `10`: Sixteen text bytes follow
- `20 × 16`: Sixteen ASCII spaces

---

### Controlling an LED

#### On/off format

```text
Turn on:  F0 03 04 [LED_ID] 01
Turn off: F0 03 04 [LED_ID] 00
```

| Field | Description |
|---|---|
| `04` | LED on/off command observed in the community `open_fbv` implementation |
| `LED_ID` | Identifier of the LED |
| `01` | LED on |
| `00` | LED off |

> [!IMPORTANT]
> This command and the IDs below are reverse-engineered, not an official Line 6
> specification. Validate them with the hardware revision in use.

#### IDs observed for the Shortboard MkI

| LED | ID |
|---|---:|
| FX Loop | `0x02` |
| Stomp 1 / 2 / 3 | `0x12` / `0x22` / `0x32` |
| Channel A / B / C / D | `0x20` / `0x30` / `0x40` / `0x50` |
| Reverb / Tremolo / Modulation / Delay | `0x21` / `0x31` / `0x41` / `0x51` |
| Tap Tempo | `0x61` |
| Pedal 1 Volume (green) / Wah (red) | `0x03` / `0x13` |
| Pedal 2 green / red | `0x23` / `0x33` |

Examples:

```text
F0 03 04 02 01    FX Loop LED on
F0 03 04 02 00    FX Loop LED off
F0 03 04 12 01    Stomp 1 LED on
```

The firmware serializes LED and display frames on the half-duplex RS-485 bus
and sends queued updates after the receive-idle guard.

---

### FBVtoBLE_MIDI_Control initialization and refresh

The firmware uses this reverse-engineered initialization sequence at startup,
after BLE connection/reconnection, or when it receives a reconfiguration
request (`F0 01 90`):

```text
F0 01 40
F0 03 31 02 40
F0 01 41
F0 02 01 00
F0 02 01 01
```

The meanings of the start/end identifiers and keepalive commands are not
officially specified. After initialization, the firmware retransmits the
cached three-digit preset location and the current 16-character LCD contents.
The `FBVREFRESH` serial-console command requests the same operation manually.

To reduce half-duplex collisions, queued display writes wait for 10 ms without
received bus traffic. The firmware observes RX activity for two seconds after
a refresh and retries that refresh once if no bytes were received. This is an
activity-based retry, not a confirmed acknowledgement that the LCD accepted
the text. A first `0x80` Alive indication during a refresh can also queue the
cached display; repeated Alive frames do not cause repeated refreshes. The
protocol does not guarantee an Alive frame or a periodic heartbeat.

---

### Events received from the pedalboard

#### Reconfiguration request

The community `open_fbv` implementation treats this frame as a request for the
host to repeat its initialization sequence:

```text
F0 01 90
```

This behavior is based on reverse engineering and is not an official Line 6
protocol specification.

#### Alive indication

The community `open_fbv` implementation recognizes this command as an FBV
alive indication:

```text
F0 01 80
```

Its timing and periodicity are not guaranteed by an official specification.

#### Switch pressed

```text
F0 03 01 01 01
```

#### Switch released

```text
F0 03 01 01 00
```

| Field | Meaning |
|---|---|
| `01 01 01` | Switch `0x01` pressed |
| `01 01 00` | Switch `0x01` released |

---

### Expression pedal position

#### Minimum position — `0`

```text
F0 03 02 01 00
```

#### Intermediate position — `64 / 0x40`

```text
F0 03 02 01 40
```

#### Maximum position — `127 / 0x7F`

```text
F0 03 02 01 7F
```

Complete range:

```text
0x00 — 0x7F
  0 — 127
```

---

## 5. C++ LCD transmission example

```cpp
#include <Arduino.h>
#include <string.h>

void fbvSendDigits(Stream& serial, const char digits[3])
{
    uint8_t frame[7] = {
        0xF0,
        0x05,
        0x08,
        0x20,
        static_cast<uint8_t>(digits[0]),
        static_cast<uint8_t>(digits[1]),
        static_cast<uint8_t>(digits[2])
    };

    serial.write(frame, sizeof(frame));
}

void fbvSendLcdText(Stream& serial, const char* text)
{
    uint8_t frame[21] = {0xF0, 0x13, 0x10, 0x00, 0x10};
    memset(&frame[5], ' ', 16);

    const size_t length = strlen(text);
    if (length <= 16)
    {
        const size_t offset = (16 - length) / 2;
        memcpy(&frame[5 + offset], text, length);
    }
    else
    {
        memcpy(&frame[5], text, 16);
    }
    serial.write(frame, sizeof(frame));
}
```

### Usage

```cpp
fbvSendDigits(Serial, "123");
fbvSendLcdText(Serial, "HELLO WORLD");
```

This function sends the frame:

```text
F0 05 08 20 31 32 33
```

`fbvSendLcdText` sends a 21-byte LCD frame: `F0 13 10 00 10` followed by
exactly 16 text bytes. The `0x10` byte after the offset is the LCD text length.

### Constraints

- The array must contain exactly three characters.
- The characters must be within the ASCII range supported by the pedalboard.
- Before transmission, enable the RS-485 transceiver output.
- Immediately after transmission, return the transceiver to reception mode.

---

## 6. Open-source reference projects

| Project | Description |
|---|---|
| [kempline/open_fbv](https://github.com/kempline/open_fbv) | Python scripts, including `fbv_tester.py`, tested on a Shortboard MkI |
| [JanosGit/FBV3Bridge](https://github.com/JanosGit/FBV3Bridge) | C++ implementation of `0xF0` frames, LCD display, and LEDs |
| [rasmartins/fbv2kpa](https://github.com/rasmartins/fbv2kpa) | RJ45/RS-485 wiring and protocol handling |

---

## Safety notes

- Verify the supply voltage before making any connection.
- Use a suitable RS-485 transceiver.
- Avoid short circuits between the pins of the RJ45 connector.
- Start testing at a low baud rate during software development.
- Check whether lines A/B are reversed if no response is received.
- Do not assume that commands are identical across different hardware revisions.
