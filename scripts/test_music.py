"""Check music timing, effect priority, mute and pause in the built DMG ROM."""
from pathlib import Path
from pyboy import PyBoy

rom = Path(__file__).resolve().parents[1] / "build" / "hopracer.gb"
gb = PyBoy(str(rom), window="null", sound_emulated=True, sound_volume=0)
gb.set_emulation_speed(0)


def sample(frames):
    onsets, pulse, levels = [], set(), []
    previous = False
    for i in range(frames):
        gb.tick(1, False, True)
        wave = gb.memory[0xff1c] & 0x60
        if wave and not previous:
            onsets.append(i)
        previous = wave
        pulse.add(gb.memory[0xff12])
        levels.append(gb.sound.ndarray.std())
    return len(onsets), pulse, max(levels)


try:
    gb.tick(220, False)
    notes, pulse, audio = sample(400)
    assert 66 <= notes <= 68 and 0x23 in pulse and audio > 0
    gb.button("start", 8)
    gb.tick(89, False)
    gb.button_press("up")
    notes, pulse, audio = sample(144)
    assert 11 <= notes <= 13 and 0x23 in pulse and audio > 0
    gb.button("a", 8)
    sample(4)
    assert gb.memory[0xff26] & 8 and gb.memory[0xff22] == 0x32
    notes, pulse, audio = sample(56)
    assert not (gb.memory[0xff26] & 8)
    assert 0xa2 in pulse and 0x23 in pulse and notes >= 4
    gb.button("select", 14)
    gb.tick(16, False)
    notes, pulse, audio = sample(44)
    assert notes == 0 and pulse == {0} and audio > 0  # engine only
    gb.button("select", 6)
    assert sample(60)[0] >= 4
    gb.button("start", 5)
    gb.tick(20, False)
    assert sample(35)[2] == 0
    gb.button("start", 6)
    gb.tick(18, False)
    assert sample(60)[0] >= 4
    print("Title loop, race tempo, jump, mute, pause and resume passed")
finally:
    gb.stop(False)
