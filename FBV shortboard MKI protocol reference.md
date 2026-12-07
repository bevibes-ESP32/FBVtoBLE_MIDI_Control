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
| 3 | Green / White | Line A — `D+` |
| 6 | Green | Line B — `D-` |
| — | Ground | Common ground |
| — | Blue / Blue-White | Power |
| — | Orange / Orange-White | Power |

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

When the microcontroller transmits a frame:

1. Set `DE / RE` to `HIGH`.
2. Send the complete frame.
3. Immediately set `DE / RE` back to `LOW`.
4. Wait for frames received from the pedalboard.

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
| LCD line | MCU → FBV | `CMD = 0x10` | 16 ASCII characters |
| LED | MCU → FBV | `CMD_LED` depends on the revision | LED ID required |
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
F0 0D 10 00 48 45 4C 4C 4F 20 57 4F 52 4C 44
```

| Bytes | Description |
|---|---|
| `F0` | Frame start |
| `0D` | 13 bytes follow |
| `10` | LCD text command |
| `00` | Start-of-line offset |
| `48 45 4C 4C 4F 20 57 4F 52 4C 44` | `HELLO WORLD` in ASCII |

---

### Clearing the LCD line

Sixteen spaces clear a complete line:

```text
F0 12 10 00 20 20 20 20 20 20 20 20 20 20 20 20 20
```

- `F0`: Header
- `12`: 18 bytes follow
- `10`: LCD text command
- `00`: Start-of-line offset
- `20 × 16`: Sixteen ASCII spaces

---

### Controlling an LED

#### Generic format

```text
Turn on:  F0 03 [CMD_LED] 01 01
Turn off: F0 03 [CMD_LED] 01 00
```

| Field | Description |
|---|---|
| `CMD_LED` | Command code specific to your pedalboard revision |
| `01` | Example LED ID |
| `01` | LED on |
| `00` | LED off |

> [!IMPORTANT]
> The `CMD_LED` value and LED ID must be determined for the hardware revision of the Shortboard being used.

---

### Events received from the pedalboard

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
```

### Usage

```cpp
fbvSendDigits(Serial, "123");
```

This function sends the frame:

```text
F0 05 08 20 31 32 33
```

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
