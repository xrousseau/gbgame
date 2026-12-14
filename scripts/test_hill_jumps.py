"""Exercise both approaches to Round 1's first hill on the built ROM."""
from io import BytesIO
from pathlib import Path
from pyboy import PyBoy

# Addresses in the GBDK build of main.c. Check the initial camera and
# counters before touching RAM. Keep collisions on, suppress traffic.
CAM, CRASH, INVULNERABLE, AIR = 0xc28d, 0xc29b, 0xc29c, 0xc2a5
PLAYER_X = 0xc299
ENEMY_TIMER, FLAG_TIMER = 0xc2c3, 0xc2c4
rom = Path(__file__).resolve().parents[1] / 'build' / 'hopracer.gb'


def check(direction):
    gb = PyBoy(str(rom), window='null', sound_emulated=False)
    gb.set_emulation_speed(0)
    mem = gb.memory

    def position():
        return mem[CAM] + 256 * mem[CAM+1] - 32768 + 39

    def tick():
        mem[ENEMY_TIMER] = mem[FLAG_TIMER] = 200
        gb.tick(1, False)
        assert not mem[INVULNERABLE] and not mem[CRASH], (direction, position())

    try:
        gb.tick(350, False)
        gb.button('start', 10)
        gb.tick(96, False)
        assert (position(), mem[ENEMY_TIMER], mem[FLAG_TIMER]) == (57, 90, 60)
        gb.button_press('up')
        gb.button_press(direction)
        count = cuts = 0
        for frame in range(2000):
            tick()
            y = position()
            if y > 665:
                break
            if y < 618 or (y < 649 and not 632 <= y <= 637 and frame % 6):
                continue
            # Branch off the same uninterrupted drive for each launch.
            saved = BytesIO()
            gb.save_state(saved)
            gb.button('a', 4)
            for i in range(100):
                tick()
                if i == 5:
                    assert mem[AIR], (direction, y, 'missing takeoff')
                if i > 5 and not mem[AIR]:
                    break
            assert 80 < i < 99, (direction, y, 'unexpected flight duration')
            # The left approach points across the corner to the road at
            # x=104. Following the bend instead would leave us near x=48.
            if direction == 'left' and 632 <= y <= 637:
                assert 96 <= mem[PLAYER_X] <= 114, (y, mem[PLAYER_X])
                cuts += 1
            if direction == 'left' and 650 <= y <= 654:
                assert 40 <= mem[PLAYER_X] <= 52, (y, mem[PLAYER_X])
            for _ in range(3):
                tick()
            count += 1
            saved.seek(0)
            gb.load_state(saved)
        assert count >= 45 and position() > 665
        if direction == 'left':
            assert cuts >= 10
        print(direction, count, 'safe landings,', cuts, 'verified corner cuts')
    finally:
        gb.stop(False)


if __name__ == '__main__':
    for direction in ('left', 'right'):
        check(direction)
