"""Writes the capture scripts that record the README media.

Run by `make media`; the scripts drive build/*-capture/sokobani. Board cell
positions follow layout_board() in src/frontend/play.c.
"""

import math
import sys

HUD_TOP, HUD_BOTTOM, MARGIN, MAX_TILE = 96, 84, 24, 80


def board(width, height, sw, sh):
    avail_w = sw - 2 * MARGIN
    avail_h = sh - HUD_TOP - HUD_BOTTOM - 2 * MARGIN
    tile = math.floor(min(avail_w / width, avail_h / height, MAX_TILE))
    x = math.floor((sw - tile * width) / 2)
    y = math.floor(HUD_TOP + MARGIN + (avail_h - tile * height) / 2)
    return tile, x, y


class Script:
    def __init__(self, sw, sh):
        self.lines = [f"size {sw} {sh}", "wait 20"]
        self.mouse = (sw // 2, sh - 40)
        self.sw, self.sh = sw, sh

    def add(self, *lines):
        self.lines.extend(lines)

    def wait(self, frames):
        self.add(f"wait {frames}")

    def move(self, x, y, frames=14):
        """Glide the pointer to (x, y) with an ease-in-out curve."""
        x0, y0 = self.mouse
        for i in range(1, frames + 1):
            t = i / frames
            t = t * t * (3 - 2 * t)
            self.add(f"mouse {round(x0 + (x - x0) * t)} {round(y0 + (y - y0) * t)}",
                     "wait 1")
        self.mouse = (x, y)

    def click(self, x, y, after=12):
        self.move(x, y)
        self.wait(4)
        self.add(f"click {x} {y}")
        self.wait(after)

    def key(self, name, after=1):
        self.add(f"key {name}")
        self.wait(after)

    def write(self, path):
        with open(path, "w") as f:
            f.write("\n".join(self.lines) + "\n")


def cell(level_size, sw, sh, cx, cy):
    tile, x, y = board(*level_size, sw, sh)
    return round(x + (cx + 0.5) * tile), round(y + (cy + 0.5) * tile)


# Known solutions of levels 1-3 in LURD notation, as in tests/test_game.c.
SOLUTIONS = ["RurD", "uruurrDLulD", "uUrrDuluLdddrR"]
MOVE_KEYS = {"u": "up", "d": "down", "l": "left", "r": "right"}


def main(out_dir, docs):
    # Screenshots at the default window size.
    s = Script(1024, 768)
    s.wait(30)
    s.add(f"shot {docs}/menu.png")
    s.wait(1)
    # Play level 4 a little so the HUD shows some progress.
    s.key("down")
    s.key("enter", 10)
    for name in ["right", "right", "right", "enter"]:
        s.key(name)
    s.wait(10)
    for name in ["up", "left", "down", "down"]:
        s.key(name, 6)
    s.wait(20)
    s.add(f"shot {docs}/screenshot.png")
    s.wait(1)
    # Solve levels 1-3 by hand so the level select shows progress and stars
    # (solutions played by the solver are not recorded), then open it.
    s.key("escape", 3)
    s.key("down")
    s.key("down")
    s.key("enter", 10)
    for _ in range(3):  # from level 4 back to level 1
        s.key("left")
    s.key("enter", 10)
    for level, moves in enumerate(SOLUTIONS):
        for move in moves:
            s.key(MOVE_KEYS[move.lower()], 4)
        s.wait(40)
        if level + 1 < len(SOLUTIONS):
            s.key("enter", 10)  # "Next level"
    # "Levels" in the level-complete dialog, then focus level 4.
    s.key("right")
    s.key("right")
    s.key("enter", 10)
    s.key("right")
    s.wait(10)
    s.add(f"shot {docs}/level_select.png")
    s.wait(1)
    s.write(f"{out_dir}/screenshots.txt")

    # Mouse control on level 4 (8x7) at 800x600.
    sw, sh = 800, 600
    size = (8, 7)
    s = Script(sw, sh)
    s.add("cursor on")
    s.key("down")
    s.key("enter", 10)
    for name in ["right", "right", "right", "enter"]:
        s.key(name)
    s.wait(20)
    s.add(f"gif {docs}/auto_move.gif")
    s.wait(15)
    s.click(*cell(size, sw, sh, 2, 3), after=20)  # select a box
    s.click(*cell(size, sw, sh, 5, 3), after=70)  # walk around, push it home
    s.click(*cell(size, sw, sh, 3, 2), after=20)
    s.click(*cell(size, sw, sh, 3, 1), after=30)
    s.click(*cell(size, sw, sh, 4, 4), after=20)
    s.click(*cell(size, sw, sh, 4, 5), after=75)
    s.add("end")
    s.write(f"{out_dir}/auto_move.txt")

    # The solver on level 13 at 800x600.
    s = Script(sw, sh)
    s.key("down")
    s.key("enter", 10)
    for name in ["down", "down", "enter"]:
        s.key(name)
    s.wait(20)
    s.add(f"gif {docs}/solver.gif")
    s.wait(20)
    s.key("tab", 190)
    s.add("end")
    s.write(f"{out_dir}/solver.txt")

    # The Gadgets pack: its last level, Workshop, part way through (a box
    # on the plate holds the door open) and then solved by the solver.
    def open_workshop(script):
        script.key("down")
        script.key("enter", 10)
        script.key("tab", 5)  # the Gadgets tab
        for name in ["down", "down", "right", "right", "enter"]:
            script.key(name)
        script.wait(30)

    s = Script(1024, 768)
    open_workshop(s)
    s.wait(150)  # let the level's title message fade
    for move in "rrdrdllruulldd" "urr":
        s.key(MOVE_KEYS[move], 6)
    s.wait(30)
    s.add(f"shot {docs}/gadgets.png")
    s.wait(1)
    s.write(f"{out_dir}/gadgets_shot.txt")

    s = Script(sw, sh)
    open_workshop(s)
    s.add(f"gif {docs}/gadgets.gif")
    s.wait(20)
    s.key("tab", 300)
    s.add("end")
    s.write(f"{out_dir}/gadgets.txt")


if __name__ == "__main__":
    main(sys.argv[1], sys.argv[2])
