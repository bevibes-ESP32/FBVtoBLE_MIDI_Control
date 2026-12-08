Import("env")

from pathlib import Path


def patch_ble_midi_sysex(source, target, env):
    transport = (
        Path(env.subst("$PROJECT_LIBDEPS_DIR"))
        / env.subst("$PIOENV")
        / "BLE-MIDI"
        / "src"
        / "BLEMIDI_Transport.h"
    )
    if not transport.is_file():
        raise RuntimeError("BLE-MIDI transport header not found: {}".format(transport))

    content = transport.read_text()
    trace_block = """        static bool traceSysEx = false;
        bool tracePacket = traceSysEx;
        for (size_t i = 0; i < length; ++i)
        {
            if (buffer[i] == SystemExclusiveStart)
                tracePacket = true;
        }
        if (tracePacket)
        {
            Serial.print("[BLE RX]");
            for (size_t i = 0; i < length; ++i)
                Serial.printf(" %02X", buffer[i]);
            Serial.println();
        }
        for (size_t i = 0; i < length; ++i)
        {
            if (buffer[i] == SystemExclusiveStart)
                traceSysEx = true;
            else if (buffer[i] == SystemExclusiveEnd)
                traceSysEx = false;
        }

"""

    def finalize(source_text):
        source_text = source_text.replace(trace_block, "")
        previous_timestamp_patch = """        if (timestampByte == SystemExclusiveEnd)
        {
            mBleClass.add(SystemExclusiveEnd);
            if (lPtr >= length)
                return;
            timestampByte = buffer[lPtr++];
        }
"""
        timestamp_patch = """        if (timestampByte == SystemExclusiveEnd)
        {
            Serial.println("[BLE RX] Forwarding F7 terminator");
            mBleClass.add(SystemExclusiveEnd);
            if (lPtr >= length)
                return;
            timestampByte = buffer[lPtr++];
        }
"""
        source_text = source_text.replace(timestamp_patch, "")
        source_text = source_text.replace(previous_timestamp_patch, "")
        reset_block = """            if (sysExEnd)
                sysExContinuation = false;

"""
        source_text = source_text.replace(reset_block + reset_block, reset_block)

        state_marker = "    T mBleClass;\n"
        state_declaration = "    bool mSysExInProgress = false;\n"
        if state_declaration not in source_text:
            if state_marker not in source_text:
                raise RuntimeError("Unexpected BLE-MIDI transport state; SysEx tracking not added")
            source_text = source_text.replace(
                state_marker, state_marker + state_declaration, 1)

        timestamp_marker = "        bool sysExContinuation = false;\n"
        timestamp_guard = """        bool sysExContinuation = false;
        if (timestampByte == SystemExclusiveEnd && length == 2 && mSysExInProgress)
        {
            mBleClass.add(SystemExclusiveEnd);
            mSysExInProgress = false;
            return;
        }
"""
        if timestamp_guard not in source_text:
            if timestamp_marker not in source_text:
                raise RuntimeError("Unexpected BLE-MIDI timestamp parser; SysEx terminator not handled")
            source_text = source_text.replace(timestamp_marker, timestamp_guard, 1)

        sysex_case = """                case SystemExclusive:
                    mBleClass.add(lastStatus);
                    for (auto i = lPtr; i < rPtr; i++)
                        mBleClass.add(buffer[i + 1]);

                    break;
"""
        patched_sysex_case = """                case SystemExclusive:
                    mBleClass.add(lastStatus);
                    if (lastStatus == SystemExclusiveStart)
                        mSysExInProgress = true;
                    for (auto i = lPtr; i < rPtr; i++)
                        mBleClass.add(buffer[i + 1]);
                    if (sysExEnd)
                        mSysExInProgress = false;

                    break;
"""
        if patched_sysex_case not in source_text:
            if sysex_case not in source_text:
                raise RuntimeError("Unexpected BLE-MIDI SysEx handler; state tracking not applied")
            source_text = source_text.replace(sysex_case, patched_sysex_case, 1)
        return source_text

    original = """            rPtr = lPtr;
            while ((buffer[rPtr + 1] < MIDI_TYPE) && (rPtr < (length - 1)))
                rPtr++;
"""
    unpatched_original = """            while ((buffer[rPtr + 1] < MIDI_TYPE) && (rPtr < (length - 1)))
                rPtr++;
"""
    previous_patch = """            rPtr = lPtr;
            while ((rPtr < (length - 1)) && (buffer[rPtr + 1] < MIDI_TYPE))
                rPtr++;
            if (sysExContinuation && rPtr < (length - 1) &&
                buffer[rPtr + 1] == SystemExclusiveEnd)
                rPtr++;
"""
    current_patch = """            rPtr = lPtr;
            bool sysExEnd = false;
            while ((rPtr < (length - 1)) && (buffer[rPtr + 1] < MIDI_TYPE))
                rPtr++;
            if (sysExContinuation && rPtr < (length - 1) &&
                buffer[rPtr + 1] == SystemExclusiveEnd)
            {
                rPtr++;
                sysExEnd = true;
            }
"""
    patched = """            rPtr = lPtr;
            bool sysExEnd = false;
            while ((rPtr < (length - 1)) && (buffer[rPtr + 1] < MIDI_TYPE))
                rPtr++;
            if ((sysExContinuation || lastStatus == SystemExclusiveStart) &&
                rPtr < (length - 1) &&
                buffer[rPtr + 1] == SystemExclusiveEnd)
            {
                rPtr++;
                sysExEnd = true;
            }
"""
    if patched in content:
        if "if (sysExEnd)\n                sysExContinuation = false;" in content:
            content = finalize(content)
            transport.write_text(content)
            return
        marker = """            if (++rPtr >= length)
                return; // end of packet
"""
        if marker not in content:
            raise RuntimeError("Unexpected BLE-MIDI receive parser; SysEx continuation reset not applied")
        content = content.replace(
            marker,
            """            if (sysExEnd)
                sysExContinuation = false;

""" + marker,
            1)
        content = finalize(content)
        transport.write_text(content)
        return
    if original in content:
        content = content.replace(original, patched, 1)
    elif unpatched_original in content:
        content = content.replace(unpatched_original, patched, 1)
    elif current_patch in content:
        content = content.replace(current_patch, patched, 1)
    elif previous_patch in content:
        content = content.replace(previous_patch, patched, 1)
    else:
        raise RuntimeError("Unexpected BLE-MIDI receive parser; SysEx patch not applied")

    marker = """            if (++rPtr >= length)
                return; // end of packet
"""
    if marker not in content:
        raise RuntimeError("Unexpected BLE-MIDI receive parser; SysEx continuation reset not applied")

    content = content.replace(
        marker,
        """            if (sysExEnd)
                sysExContinuation = false;

""" + marker,
        1)
    content = finalize(content)
    transport.write_text(content)


env.AddPreAction("buildprog", patch_ble_midi_sysex)
