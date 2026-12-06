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
    original = """            while ((buffer[rPtr + 1] < MIDI_TYPE) && (rPtr < (length - 1)))
                rPtr++;
"""
    patched = """            while ((rPtr < (length - 1)) && (buffer[rPtr + 1] < MIDI_TYPE))
                rPtr++;
            if (sysExContinuation && rPtr < (length - 1) &&
                buffer[rPtr + 1] == SystemExclusiveEnd)
                rPtr++;
"""
    if patched in content:
        return
    if original not in content:
        raise RuntimeError("Unexpected BLE-MIDI receive parser; SysEx patch not applied")

    transport.write_text(content.replace(original, patched, 1))


env.AddPreAction("buildprog", patch_ble_midi_sysex)
