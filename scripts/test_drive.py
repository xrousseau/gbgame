"""Run the actual DMG drive code against PAL VICE reference traces (needs PyBoy)."""
from pathlib import Path
import subprocess
from hashlib import sha256
from pyboy import PyBoy

root = Path(__file__).resolve().parents[1]
build = root/'build'
build.mkdir(exist_ok=True)
# Each entry is a sequence of (PAL frames, gas sign, fire held).
# Capture begins after the first countdown from 10 to 9 in Round 1.
cases = {
    # In VICE the opening road's grade bits were set to climb after
    # frame 49 to isolate coasting, rollback and gravity on the return.
    'hill': [(50,1,0),(21,1,0,1),(93,0,0,1)],
    'shift': [(54,1,0),(77,-1,0),(74,1,0)],
    'jump': [(56,1,0),(76,1,1)],
    # Up + fire at low speed covers 42 C64 pixels as the car accelerates.
    'takeoff': [(76,1,1)],
    'slow': [(14,0,0),(91,0,1),(10,0,0)],
    'rev': [(86,-1,0),(34,-1,1)],
}
# Traces from the supplied PAL tape under VICE. Each frame stores signed
# displacement, $39, $3a, $36, $38, $37, reverse flag, $74 and $75.
expected = {
    'hill': '27b9e93695943c27730eb6625e55190007366c74d2cde3040b2eb058ba9de4d2',
    'shift': '89abecdb2bfaf864af5817e01b5f5234420fafbbad0733f6100ba3f785ab9c5b',
    'jump': 'c627b6b1fec572761460d707fa5462802a4445d8f3c9c86da18eb72eff7f159b',
    'takeoff': '0226e111390659010ab71df4f2153c2d2589800bb9ab8b3d01c598fa33569467',
    'slow': 'a5a7f8acf14f03861bb75a5ae7b14f7bad04af3627cbe9f2aa7b4d4092fffd29',
    'rev': 'bdee0673e2ef43879c9b42629c0bd59404ea079d66795717ea0c85f71e1ee006',
}
assert sum(args[0]*9 for seq in cases.values() for args in seq) < 0x1d00
source = """
#include <gb/gb.h>
#include "drive.h"
static volatile uint8_t *out;
static Drive car;
static void run(uint8_t frames, int8_t gas, uint8_t fire, int8_t slope) {
    while (frames--) {
        *out++ = drive_tick(&car,gas,slope,fire);
        *out++ = car.forward;
        *out++ = car.backward;
        *out++ = car.delay;
        *out++ = car.countdown;
        *out++ = car.increment;
        *out++ = car.reverse;
        *out++ = car.air;
        *out++ = car.air ? jump_height[car.air-1] : 0;
    }
}
void main(void) {
    out = (volatile uint8_t *)0xc200;
"""
for sequence in cases.values():
    source += 'reset_drive(&car); drive_tick(&car,1,0,0);\n'
    for args in sequence:
        source += 'run(%d,%d,%d,%d);\n' % (args if len(args)==4 else args+(0,))
source += """
    // The final reference case leaves the car in reverse. Recreate the
    // hill test, allowing various amounts of rollback before using Up.
    for (uint8_t wait = 0; wait < 4; wait++) {
        reset_drive(&car);
        if (wait) {
            for (uint8_t i = 0; i < 51; i++) drive_tick(&car,1,0,0);
            for (uint8_t i = 0; i < 21; i++) drive_tick(&car,1,1,0);
            for (uint8_t i = 0; i < wait * 32; i++) drive_tick(&car,0,1,0);
            if (!car.reverse) while(1) vsync();
        }
        int8_t distance = 0;
        for (uint8_t i = 0; i < 100; i++) {
            int8_t step = drive_tick(&car,1,1,0);
            if (i >= 40 && step < 0) while(1) vsync();
            distance += step;
        }
        *(volatile int8_t *)(0xc1f0 + wait) = distance;
    }
    *(volatile uint8_t *)0xc1ff = 42;
    while(1) vsync();
}
"""
(build/'drive_test.c').write_text(source)
subprocess.run([root/'tools/gbdk/bin/lcc.exe','-Isrc','-o','build/drive_test.gb',
                'build/drive_test.c'],cwd=root,check=True)
gb = PyBoy(str(build/'drive_test.gb'),window='null',sound_emulated=False)
gb.set_emulation_speed(0)
gb.tick(300,False)
assert gb.memory[0xc1ff] == 42
pos = 0xc200
for name,sequence in cases.items():
    frames = sum(args[0] for args in sequence)
    end = pos+frames*9
    actual = bytes(gb.memory[pos:end])
    assert sha256(actual).hexdigest() == expected[name], name
    print(name,frames,'matching frames')
    pos = end
for wait in range(4):
    distance = gb.memory[0xc1f0 + wait]
    assert 10 <= distance <= 100, (wait, distance)
    print('Uphill restart', wait, 'net forward steps after two seconds:', distance)
gb.stop(False)

