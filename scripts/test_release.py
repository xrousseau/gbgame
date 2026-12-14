"""Release checks for the 32 KiB DMG build. Run from project root with PyBoy."""
from io import BytesIO
from pathlib import Path
from pyboy import PyBoy

rom = Path('build/hopracer.gb')
data = rom.read_bytes()
assert len(data) == 32768 and data[0x147:0x14a] == bytes(3)
assert (sum(data[0x134:0x14e])+25) % 256 == 0
assert (sum(data[:0x14e])+sum(data[0x150:])) % 65536 == int.from_bytes(data[0x14e:0x150],'big')

gb = PyBoy(str(rom), window='null', sound_emulated=False)
gb.set_emulation_speed(0)
m = gb.memory
# Addresses of the GBDK 4.6 release build. Validate before injecting test conditions.
CAM, ROWS, ROUTE = 0xc28d, 0xc291, 0xc297
CRASH, SAFE, AIR = 0xc29b, 0xc29c, 0xc2a5
LIVES, STAGE, FLAGS, SCORE = 0xc2ae, 0xc2af, 0xc2b0, 0xc2b1
TRAFFIC, SIGN = 0xc2c3, 0xc2c4
PURSUER, CHASE, SHOTS, WARN, PULSE = 0xc2fb, 0xc2fc, 0xc2fe, 0xc2ff, 0xc300

def word(addr):
    return m[addr] + 256*m[addr+1]

def save():
    state = BytesIO()
    gb.save_state(state)
    return state

def restore(state):
    state.seek(0)
    gb.load_state(state)

def advance():
    m[FLAGS] = 10
    gb.tick(265, False)

def lap():
    start = word(CAM)
    length = word(ROWS)*8
    assert 1500 <= length <= 2700
    gb.button_press('up')
    for frame in range(14000):
        # Isolate scrolling and hill response, bypass water and traffic.
        m[TRAFFIC] = m[SIGN] = 200
        m[SAFE] = 90
        gb.tick(1, False)
        if word(CAM)-start >= length:
            break
    assert word(CAM)-start == length and not m[CRASH], (m[STAGE],word(CAM)-start)
    print('Lap',m[STAGE],length,'pixels',frame,'frames',flush=True)

def attack():
    gb.button_press('up')
    fired = []
    previous = 0
    for i in range(950):
        m[TRAFFIC] = m[SIGN] = 200
        if m[WARN] == 8 and m[SHOTS]:
            gb.button('a', 4)
        gb.tick(1, False)
        if m[PULSE] > previous:
            fired.append(i)
            assert m[AIR]
        previous = m[PULSE]
        if m[CRASH] or len(fired)==2 and i > fired[-1]+110:
            break
    print('Attack',m[STAGE],fired,'crash',m[CRASH],'timer',m[CHASE],flush=True)
    assert len(fired)==2 and not m[CRASH]
    assert fired[1]-fired[0] >= 110
    assert not m[PURSUER] and m[CHASE] <= (170 if m[STAGE] >= 10 else 210)

try:
    gb.tick(320,False)
    gb.button('start',10)
    gb.tick(96,False)
    assert (word(CAM),m[LIVES],m[STAGE],m[TRAFFIC]) == (32786,3,1,90)
    for stage in range(1,13):
        assert m[STAGE]==stage and m[ROUTE]==stage-1
        state = save()
        lap()
        restore(state)
        if stage in (7,10):
            attack()
            restore(state)
        advance()
        assert m[LIVES] == 3 + word(SCORE)//1000
    assert m[STAGE]==13 and m[ROUTE]==4
    print('All rounds, bonus lives and round 13 loop passed')
finally:
    gb.stop(False)
