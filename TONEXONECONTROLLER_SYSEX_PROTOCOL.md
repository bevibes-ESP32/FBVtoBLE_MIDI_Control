# TONEX OneController Preset SysEx Protocol

## Scope

This document describes the preset-metadata SysEx message emitted by
TonexOneController. The format is based on the implementation in
`source/main/midi_feedback.c` (`midi_feedback_send_preset_sysex`).

This is a project-specific format carried inside a standard MIDI System
Exclusive message. It is not a published IK Multimedia or Line 6 SysEx
specification. The `0x7D` manufacturer ID is the MIDI non-commercial ID.
No checksum or acknowledgement is defined by this message.

## Message layout

The complete raw MIDI message is:

```text
F0 7D 54 4F 4E 45 58 50 01 ii0 ii1 nn [name bytes...] rr0 rr1 gg0 gg1 bb0 bb1 F7
```

| Field | Size | Description |
|---|---:|---|
| `F0` | 1 | SysEx start |
| `7D` | 1 | Non-commercial manufacturer ID |
| `54 4F 4E 45 58 50` | 6 | ASCII identifier `TONEXP` |
| `01` | 1 | Format version 1 |
| `ii0`, `ii1` | 2 | Zero-based preset index, low 7 bits first |
| `nn` | 1 | Preset-name length, 0..32 bytes |
| `name bytes` | `nn` | Preset name, each source character masked to 7 bits |
| `rr0`, `rr1` | 2 | Red component encoded as two 7-bit bytes |
| `gg0`, `gg1` | 2 | Green component encoded as two 7-bit bytes |
| `bb0`, `bb1` | 2 | Blue component encoded as two 7-bit bytes |
| `F7` | 1 | SysEx end |

All bytes between `F0` and `F7` are 7-bit data bytes. The message length is
`19 + nn` bytes including the start and end markers; it ranges from 19 to
51 bytes.

## Field encoding

### Preset index

The controller obtains its current zero-based preset index and sends the
lowest 14 bits as a little-endian pair of 7-bit values:

```text
ii0 = index & 0x7F
ii1 = (index >> 7) & 0x7F
index = ii0 | (ii1 << 7)
```

This is a global preset index, not a bank-relative preset number. Both bytes
must be treated as unsigned 7-bit values.

### Preset name

The firmware sends at most 32 bytes. It determines the name length up to the
configured name buffer limit, caps it at 32, and masks each character with
`0x7F` before transmission. The length byte is the number of bytes actually
sent, not a null-terminated string length on the wire. A receiver must use
`nn` as the exact field length and must not expect a trailing NUL.

Because each character is masked to 7 bits, this field is not a general
UTF-8 encoding. Receivers should treat it as 7-bit text unless they have a
specific character-set convention agreed with the sender.

### RGB color

Each 8-bit color component is split into two MIDI-safe 7-bit values:

```text
component_hi = component >> 7       // 0 or 1
component_lo = component & 0x7F
component = (component_hi << 7) | component_lo
```

The byte order is Red, Green, Blue. The result is a conventional 24-bit RGB
color (`0xRRGGBB`). For TONEX-family modellers, the controller looks up the
configured color for the current preset. If lookup fails, it sends green
(`0x00FF00`). The implementation initializes this same green fallback for
other supported modeller types.

## Worked example

Preset index 42, name `Clean`, color `#12AB34`:

```text
F0 7D 54 4F 4E 45 58 50 01 2A 00 05 43 6C 65 61 6E 00 12 01 2B 00 34 F7
```

Decoded:

- `F0` begins SysEx; `F7` ends it.
- `7D 54 4F 4E 45 58 50 01` identifies the `TONEXP` version-1 message.
- `2A 00` is index `0x2A` = 42.
- `05` means five name bytes: `43 6C 65 61 6E` = `Clean`.
- Red `00 12` = `0x12`; green `01 2B` = `0xAB`; blue `00 34` = `0x34`.

## When it is sent

The SysEx is part of the preset feedback snapshot. In the snapshot routine it
is sent before the mapped parameter Control Changes. Snapshot requests are
gated by MIDI feedback being enabled and synchronization with a connected
modeller being complete. The firmware requests snapshots when synchronization
completes and when the relevant BLE MIDI notification/subscription setup
becomes ready.

The same raw SysEx message is offered to the wired MIDI, USB MIDI, and BLE MIDI
send paths. A transport may be unavailable; a failure on one path does not
change the payload format on the others.

## BLE-MIDI transport

On BLE, the raw SysEx bytes are wrapped in BLE-MIDI timestamp headers and
split across GATT packets. The current controller implementation places up
to 18 SysEx bytes after the two timestamp bytes in the first packet. Each
continuation packet has a timestamp-high byte followed by up to 19 SysEx
bytes. These packet boundaries are transport framing, not SysEx field
boundaries.

BLE receivers must reassemble the SysEx stream in order, preserving all data
bytes through the terminating `F7`, before parsing the fields above. Do not
assume one GATT notification contains the complete SysEx message.

## Receiver checklist

1. Detect `F0`, then validate `7D`, the six-byte `TONEXP` identifier, and
   version `01`.
2. Read the two 7-bit index bytes and the name-length byte with bounds checks.
3. Read exactly the indicated name bytes, followed by six color bytes.
4. Decode each color pair as `(high << 7) | low`.
5. Require the terminating `F7`; discard truncated or malformed messages.
6. On BLE, reassemble transport fragments before applying these checks.

## Source references

- TonexOneController `source/main/midi_feedback.c`:
  payload construction, preset-name limit, RGB lookup/fallback, and send
  paths.
- TonexOneController `source/main/midi_feedback.c`:
  snapshot gating and ordering relative to parameter CCs.
- TonexOneController `source/main/midi_control.c`:
  BLE-MIDI timestamp framing and SysEx packet chunking.
- TonexOneController `source/main/control.c`:
  zero-based current preset index and preset-name storage.
