"""Drive the ROM in PyBoy and read the game's variables by name."""
import io
import re
from pathlib import Path

from pyboy import PyBoy

ROOT = Path(__file__).resolve().parent.parent
SYMBOLS = {
    m[1]: int(m[2], 16)
    for m in re.finditer(r"DEF _(\w+) 0x([0-9A-Fa-f]+)",
                         (ROOT / "build/ravenkeep.noi").read_text())
}
OFF, PLUNGER, LIVE, TRANSIT, WELL, QUEUED = range(6)
BALL_SIZE = 13      # x, y, vx, vy (16-bit), then state, timer, path, ...


class Game:
    _batching = False

    def __init__(self):
        self.pyboy = PyBoy(str(ROOT / "ravenkeep.gbc"), window="null",
                           sound_emulated=False, cgb=True,
                           ram_file=io.BytesIO(bytes(0x8000)))
        self.pyboy.set_emulation_speed(0)
        self._pending = []
        address = SYMBOLS["wait_vblank"]
        self.pyboy.hook_register(0 if address < 0x4000 else 1, address,
                                 self._apply_writes, None)
        self.tick(360)                          # boot animation

    def tick(self, frames=1):
        for _ in range(frames):
            self.pyboy.tick()

    def _apply_writes(self, _context):
        for address, byte in self._pending:
            self.pyboy.memory[address] = byte
        self._pending.clear()

    def read(self, name, offset=0, size=1, signed=False):
        address = SYMBOLS[name] + offset
        data = bytes(self.pyboy.memory[address + i] for i in range(size))
        return int.from_bytes(data, "little", signed=signed)

    def write(self, name, value, offset=0, size=1):
        """Change a variable between two of the game's updates.

        The emulator's frame boundary can fall in the middle of an update, so
        a write made from outside could be overwritten by a calculation that
        was already under way. Writes are queued and applied when the game
        next goes idle.
        """
        data = (value & ((1 << 8 * size) - 1)).to_bytes(size, "little")
        for i, byte in enumerate(data):
            self._pending.append((SYMBOLS[name] + offset + i, byte))
        self._sync()

    def _sync(self):
        if self._batching:
            return
        for _ in range(4):
            if not self._pending:
                return
            self.tick()
        raise RuntimeError("the game never went idle")

    @property
    def score(self):
        return self.read("score", size=4)

    def press(self, button, frames=4, then=2):
        self.pyboy.button_press(button)
        self.tick(frames)
        self.pyboy.button_release(button)
        self.tick(then)

    def start(self):
        self.press("start", then=30)

    def ball(self, i=0):
        o = i * BALL_SIZE
        return {
            "x": self.read("balls", o, 2) / 256,
            "y": self.read("balls", o + 2, 2) / 256,
            "vx": self.read("balls", o + 4, 2, True) / 256,
            "vy": self.read("balls", o + 6, 2, True) / 256,
            "state": self.read("balls", o + 8),
        }

    def set_ball(self, x, y, vx=0, vy=0, i=0, state=LIVE):
        o = i * BALL_SIZE
        self._batching = True               # all five fields in one go
        for offset, value in ((0, x), (2, y), (4, vx), (6, vy)):
            self.write("balls", int(value * 256), o + offset, 2)
        self.write("balls", state, o + 8)
        self._batching = False
        self._sync()

    def states(self):
        return [self.ball(i)["state"] for i in range(3)]

    def park(self, i=0):
        """Hold a ball in the air, so nothing drains while we wait."""
        self.set_ball(76, 90, i=i)

    def screenshot(self, path, scale=3):
        image = self.pyboy.screen.image.convert("RGB")
        image.resize((160 * scale, 144 * scale), 0).save(path)
