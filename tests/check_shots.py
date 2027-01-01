"""Check the game screenshots CI takes with `fps_game --smoke N --shot FILE`.

Standard library only. Samples a few pixels whose color is known from
game/PlayHUD.h and game/Overlay.h, to prove the HUD, the menu and the result
screens were really drawn over the ray-traced frame.
"""
import struct
import sys
from pathlib import Path

W, H = 1024, 576
PANEL = (20, 21, 26)      # ui::theme::panelDark
GREEN = (90, 200, 120)    # ui::theme::good
RED = (235, 80, 70)       # the "you died" title and the low health bar
ACCENT = (64, 156, 255)   # ui::theme::accent


def load(path):
    data = path.read_bytes()
    offset = struct.unpack_from("<I", data, 10)[0]
    width, height, _, bits = struct.unpack_from("<iiHH", data, 18)
    assert (width, abs(height)) == (W, H), f"{path}: {width}x{height}"
    size = bits // 8
    stride = (width * size + 3) // 4 * 4

    def pixel(x, y):
        row = y if height < 0 else H - 1 - y
        b, g, r = data[offset + row * stride + x * size:][:3]
        return r, g, b

    return pixel


def count(pixel, color, x0, y0, x1, y1):
    return sum(pixel(x, y) == color for y in range(y0, y1) for x in range(x0, x1))


def main(folder):
    menu, play, dead, won = (load(Path(folder) / f"game_{n}.bmp")
                             for n in ("menu", "play", "dead", "won"))
    title = (W // 2 - 170, 60, W // 2 + 170, 90)
    result = (W // 2 - 220, H // 2 - 120, W // 2 + 220, H // 2 - 80)
    health = (22, H - 26, 242, H - 18)
    checks = {
        "menu title": count(menu, ACCENT, *title) > 500,
        "menu has no health bar": count(menu, GREEN, *health) == 0,
        "menu highlights one level": sum(
            menu(W // 2 - 210, 165 + row * 50) == ACCENT for row in range(4)) == 1,
        "score panel": play(270, 20) == PANEL,
        "health bar": count(play, GREEN, *health) > 1000,
        "weapon panel": play(W - 20, H - 16) == PANEL,
        "the level is drawn": len({play(x, 300) for x in range(0, W, 8)}) > 20,
        "died title": count(dead, RED, *result) > 500,
        "empty health bar": count(dead, GREEN, *health) == 0,
        "cleared title": count(won, GREEN, *result) > 500,
    }
    for name, ok in checks.items():
        print("ok  " if ok else "FAIL", name)
    return 0 if all(checks.values()) else 1


if __name__ == "__main__":
    sys.exit(main(sys.argv[1]))
