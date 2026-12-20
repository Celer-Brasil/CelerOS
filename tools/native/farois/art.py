"""Gera o atlas original de Farois em RGB565 e as mascaras das fontes."""

from PIL import Image, ImageDraw, ImageFont
from pathlib import Path
import random

here = Path(__file__).resolve().parent
out = here.parents[2] / "build-aoe"
out.mkdir(exist_ok=True)
rng = random.Random(9173)
rand = rng.randint
atlas = {}


def start(w, h):
    global im, d
    im = Image.new("RGBA", (w, h))
    d = ImageDraw.Draw(im)


def poly(pts, c):
    d.polygon(pts, fill="#" + c)


def box(x, y, w, h, c):
    d.rectangle((x, y, x + w - 1, y + h - 1), fill="#" + c)


def oval(x, y, w, h, c):
    d.ellipse((x - w, y - h, x + w, y + h), fill="#" + c)


def line(pts, c, w=1):
    d.line(pts, fill="#" + c, width=w)


def save(name):
    atlas[name] = im


ink = "202637"
cream = "fff1be"
gold = "ffbf42"
team = ["1196a3", "c54136"]
bright = ["48ebdf", "ff8650"]
dark = ["17506c", "792e3a"]


def flag(x, y, t):
    box(x, y, 2, 19, ink)
    box(x, y, 1, 18, "ad6e39")
    poly(
        [
            x + 1,
            y + 1,
            x + 9,
            y,
            x + 16,
            y + 3,
            x + 12,
            y + 6,
            x + 15,
            y + 10,
            x + 7,
            y + 8,
            x + 1,
            y + 9,
        ],
        dark[t],
    )
    poly(
        [
            x + 1,
            y,
            x + 8,
            y - 1,
            x + 15,
            y + 2,
            x + 11,
            y + 5,
            x + 13,
            y + 8,
            x + 7,
            y + 6,
            x + 1,
            y + 7,
        ],
        team[t],
    )
    line([x + 1, y, x + 8, y - 1, x + 15, y + 2], bright[t])
    box(x + 5, y + 2, 3, 3, cream)
    oval(x, y - 1, 1, 1, gold)


def hut(x, y, r, h, t):
    # Casa em tres faces, alvenaria caiada e telhas artesanais.
    k = r // 2
    poly(
        [
            x - r,
            y - h - k,
            x,
            y - h - 2 * k,
            x + r,
            y - h - k,
            x + r,
            y - k,
            x,
            y,
            x - r,
            y - k,
        ],
        ink,
    )
    poly([x - r + 1, y - h - k, x, y - h, x, y - 2, x - r + 1, y - k - 1], "f5da98")
    poly(
        [x + 1, y - h, x + r - 1, y - h - k, x + r - 1, y - k - 1, x + 1, y - 2],
        "bd895f",
    )
    for a in [-r + 2, -r // 2, 0, r // 2, r - 2]:
        box(x + a, y - h - abs(a) // 2, 2, h - 2, "794238")
    line([x - r, y - k - 4, x, y - 4, x + r, y - k - 4], "93513a", 2)
    for a in (-r // 2, r // 2):
        box(x + a - 2, y - k // 2 - h + 4, 5, 6, ink)
        box(x + a - 1, y - k // 2 - h + 4, 1, 5, gold)
    box(x - 6, y - 12, 7, 9, "643636")
    box(x - 5, y - 11, 5, 8, ink)
    box(x - 4, y - 10, 1, 6, "91513b")
    y -= h
    poly([x - r - 3, y - k, x, y - k - 16, x + r + 3, y - k, x, y + 4], ink)
    poly([x - r - 3, y - k - 2, x, y - k - 16, x, y + 1], "d96135")
    poly([x, y + 1, x, y - k - 16, x + r + 3, y - k - 2], "9f3631")
    for i in range(1, r + 2, 3):
        a = y - k - 15 + i * 14 // (r + 2)
        b = y + 1 - i // 2
        line([x - i, a, x - i, b], "f28a45")
        line([x + i, a, x + i, b], "c14a2d")
    line([x - r - 3, y - k - 2, x, y - k - 16, x + r + 3, y - k - 2], "ffb45f", 2)
    line([x, y + 1, x, y - k - 15], "ff9450")
    line([x - r - 2, y - k, x, y + 3, x + r + 2, y - k], dark[t], 2)


def beacon(x, y, t):
    for i in range(41):
        r = 12 - i // 9
        col = dark[t] if 13 <= i <= 20 else "b88862"
        box(x - r, y - i, 2 * r + 1, 1, ink)
        box(x - r + 1, y - i, 2 * r - 1, 1, col)
        box(x - r + 2, y - i, r + 2, 1, team[t] if 13 <= i <= 20 else "fff2bd")
        box(x - r + 4, y - i, 2, 1, bright[t] if 13 <= i <= 20 else "fffadd")
    box(x - 3, y - 9, 6, 10, ink)
    box(x + 3, y - 31, 3, 7, ink)
    y -= 40
    oval(x, y, 13, 5, ink)
    oval(x, y - 2, 13, 4, "b37541")
    box(x - 8, y - 13, 17, 12, ink)
    box(x - 6, y - 12, 13, 10, "ff9828")
    box(x - 4, y - 12, 6, 10, "fff79d")
    box(x + 2, y - 12, 2, 10, "a9552a")
    poly([x - 12, y - 13, x, y - 24, x + 12, y - 13, x, y - 10], ink)
    poly([x - 11, y - 14, x, y - 24, x + 10, y - 14, x, y - 12], dark[t])
    poly([x - 10, y - 14, x, y - 24, x, y - 12], team[t])
    line([x - 9, y - 15, x, y - 24], bright[t], 2)
    flag(x, y - 38, t)


for t in (0, 1):
    start(112, 114)
    poly([2, 84, 54, 59, 109, 85, 57, 112], "866745")
    poly([2, 81, 54, 56, 109, 82, 57, 109], "e1bd82")
    for i in range(40):
        x = rand(-48, 48)
        r = (50 - abs(x)) // 2
        box(54 + x, 82 + rand(-r, r), 3, 1, rng.choice(["b49161", "ffe1a0"]))
    hut(31, 88, 19, 19, t)
    hut(77, 91, 22, 22, t)
    beacon(51, 88, t)
    for x, y in [(20, 93), (26, 96), (32, 99), (75, 98), (81, 95), (87, 92)]:
        box(x, y - 6, 5, 9, "774135")
        box(x, y - 6, 3, 7, "c38048")
        box(x, y - 7, 4, 2, "ffbf60")
    save(["PORT", "CITADEL"][t])
    start(40, 87)
    beacon(17, 82, t)
    save(["TOWER", "WATCH"][t])
start(54, 51)
hut(26, 49, 20, 19, 0)
save("HOUSE")
for t in range(4):
    start(26, 31)
    a = t == 3
    c = 1 if a else 0
    box(9, 23, 3, 7, ink)
    box(15, 23, 3, 7, ink)
    box(8, 28, 4, 2, "7f452d")
    box(15, 28, 4, 2, "7f452d")
    poly([8, 12, 17, 12, 20, 24, 6, 24], ink)
    box(9, 13, 8, 10, dark[c])
    box(9, 13, 5, 9, team[c])
    box(9, 14, 2, 6, bright[c])
    box(8, 19, 10, 2, "713a24")
    box(12, 19, 2, 2, gold)
    box(6, 14, 3, 6, "e79659")
    box(17, 14, 3, 6, "ffc486")
    oval(13, 9, 6, 6, ink)
    oval(13, 9, 5, 5, "c07144")
    box(10, 8, 7, 4, "ffcc89")
    box(11, 9, 1, 2, ink)
    box(16, 9, 1, 2, ink)
    if t == 0:
        oval(13, 7, 9, 3, "894830")
        oval(13, 6, 9, 2, "fbbe50")
        box(9, 2, 8, 4, "e68735")
        box(10, 1, 6, 3, "ffda71")
        line([20, 24, 21, 10], ink, 2)
        box(19, 11, 6, 3, "c5dad2")
    elif t == 2:
        poly([6, 8, 10, 1, 17, 2, 19, 9, 14, 6], dark[c])
        line([6, 7, 11, 1, 17, 3], bright[c], 2)
        line([20, 7, 24, 14, 24, 20, 20, 26], "7a3b28", 2)
        box(20, 8, 1, 18, cream)
    else:
        oval(13, 6, 6, 4, ink)
        oval(13, 5, 5, 3, "95a9b4")
        box(10, 3, 4, 2, "f1fbff")
        box(7, 7, 12, 2, "435877")
        box(21, 7, 2, 23, "573829")
        poly([19, 9, 22, 1, 24, 9], "e5eeea")
        oval(7, 19, 6, 7, ink)
        oval(7, 19, 5, 6, gold)
        oval(7, 19, 4, 5, team[c])
        box(6, 16, 2, 6, cream)
    save(["WORKER", "GUARD", "ARCHER", "RAIDER"][t])
for t in range(3):
    start(44, 57)
    box(19, 34, 6, 20, "673e30")
    box(20, 32, 2, 19, "c48948")
    line([11, 36, 21, 46, 32, 33], "613e2b", 3)
    colors = [
        ["143f37", "165742", "258052", "62aa48", "a9ce57"],
        ["113e3a", "145745", "197359", "359659", "76b64a"],
        ["513632", "8c4330", "c96122", "ed8d21", "ffd25b"],
    ][t]
    for x, y, r in [
        (13, 32, 11),
        (29, 31, 12),
        (20, 34, 10),
        (13, 20, 9),
        (28, 18, 10),
        (20, 22, 11),
        (20, 12, 10),
    ]:
        for j in range(4):
            oval(x - j // 2, y - j * 2, r - j, r - j, colors[j])
        for j in range(12):
            a, b = rand(-r + 3, r - 3), rand(-r + 3, r - 3)
            if a * a + b * b < r * r - 6:
                oval(
                    x + a, y + b - 4, rand(1, 3), rand(1, 2), colors[4 if b < 0 else 2]
                )
    save("TREE" + str(t))
for t in range(2):
    start(40, 27)
    c = (
        ["4b4650", "88706a", "beb0a0", "fff2c9"]
        if not t
        else ["794636", "d58122", "ffb82f", "fff589"]
    )
    for x, y, r in [(21, 19, 15), (11, 24, 10), (29, 25, 9)]:
        poly(
            [
                x - r,
                y,
                x - r + 2,
                y - r // 2,
                x - 2,
                y - r,
                x + r - 3,
                y - r + 3,
                x + r,
                y,
                x,
                y + 1,
            ],
            c[0],
        )
        poly(
            [x - r + 1, y - 1, x - r + 3, y - r // 2, x - 2, y - r, x + 2, y - 1], c[1]
        )
        poly(
            [
                x - r + 3,
                y - r // 2,
                x - 2,
                y - r,
                x + r - 3,
                y - r + 3,
                x,
                y - r // 2 + 1,
            ],
            c[2],
        )
        line([x - r + 3, y - r // 2, x - 2, y - r, x + r - 4, y - r + 3], c[3], 2)
    save(["STONE", "GOLD"][t])
start(34, 24)
for x, y in [(11, 14), (23, 14), (15, 10), (17, 16)]:
    oval(x, y, 9, 7, "215337")
    oval(x, y - 2, 8, 5, "548d30")
    for i in range(4):
        a = x + rand(-6, 6)
        b = y + rand(-5, 0)
        oval(a, b, 2, 2, "b92c38")
        box(a - 1, b - 1, 2, 1, "ff9359")
save("FOOD")
start(36, 28)
for x, y in [(20, 21), (12, 15), (25, 13)]:
    poly([x - 10, y - 7, x + 3, y - 12, x + 8, y - 4, x - 6, y + 1], "84462a")
    line([x - 8, y - 6, x + 4, y - 11], "c68443", 3)
    oval(x - 8, y - 3, 5, 5, "653322")
    oval(x - 8, y - 3, 4, 4, "fcb86a")
    oval(x - 8, y - 3, 2, 2, "cd7433")
save("WOOD")
# Moinho e horta. As pas giram em tempo de jogo.
start(68, 70)
for i in range(6):
    x = 1 + i * 5
    line([x, 49 + i * 3, x + 34, 32 + i * 3], "794321", 5)
    line([x, 47 + i * 3, x + 34, 30 + i * 3], "ffb538", 3)
    for j in range(6):
        box(x + j * 6, 44 + i * 3 - j * 3, 2, 4, "ffe477")
poly([26, 60, 33, 22, 53, 22, 60, 56, 44, 64], ink)
poly([28, 59, 34, 24, 45, 24, 45, 62], "ffeba2")
poly([45, 62, 45, 23, 52, 23, 58, 55], "b16d46")
poly([25, 29, 42, 9, 60, 27, 47, 32], ink)
poly([27, 28, 42, 10, 46, 30], "f88237")
poly([46, 30, 42, 10, 58, 26], "bc4431")
box(36, 48, 7, 12, ink)
box(48, 38, 4, 7, ink)
line([30, 42, 45, 46, 54, 42], team[0], 3)
save("MILL")
start(60, 60)
hut(30, 57, 24, 24, 0)
flag(30, 2, 0)
for x in [10, 50]:
    oval(x, 48, 8, 5, "196039")
    oval(x, 46, 7, 4, "73ba45")
    for i in range(4):
        box(x + rand(-5, 5), rand(44, 48), 2, 2, cream)
oval(30, 33, 10, 10, ink)
oval(30, 33, 9, 9, team[0])
box(28, 27, 5, 13, cream)
box(24, 31, 13, 5, cream)
save("CLINIC")
start(41, 36)
for a, b in [(6, 21), (16, 26)]:
    line([a, b, a + 15, b - 10, a + 21, b - 2, a + 1, b + 6], ink, 5)
    line([a, b, a + 15, b - 10, a + 21, b - 2, a + 1, b + 6], "af693c", 3)
for x, y in [(10, 26), (27, 28)]:
    oval(x, y, 7, 7, ink)
    oval(x, y, 6, 6, "d99240")
    oval(x, y, 4, 4, "603632")
    box(x - 1, y - 2, 3, 4, gold)
line([5, 21, 34, 5], ink, 6)
line([5, 21, 34, 5], team[0], 4)
line([12, 4, 5, 21, 36, 18], cream)
line([12, 4, 25, 9, 36, 18], ink, 4)
line([12, 4, 25, 9, 36, 18], "eb9e45", 2)
line([10, 17, 35, 4], cream, 2)
poly([31, 3, 40, 1, 35, 8], "b5efff")
save("BALLISTA")
start(49, 42)
box(6, 27, 38, 6, ink)
for x in (12, 36):
    oval(x, 34, 7, 7, ink)
    oval(x, 34, 5, 5, "b96637")
    oval(x, 34, 2, 2, gold)
box(4, 19, 39, 11, "753923")
for y in [20, 25]:
    box(5, y, 37, 3, "f79836")
for x in [8, 36]:
    box(x, 18, 3, 12, ink)
for i in range(5):
    x = 3 + i * 8
    box(x, 8, 8, 8, cream if i % 2 else team[0])
    oval(x + 4, 15, 4, 4, cream if i % 2 else team[0])
    box(x, 7, 8, 3, "ffda88" if i % 2 else bright[0])
save("CART")
start(44, 44)
for i in (0, 1):
    x = 8 + i * 28
    line([x, 38, 44 - x, 8], ink, 7)
    line([x, 38, 44 - x, 8], "c36c39", 4)
    line([x, 38, 44 - x, 8], "ffb94b", 1)
poly([2, 15, 7, 4, 21, 2, 16, 9, 10, 11, 5, 21], "b3dbec")
poly([24, 4, 30, 0, 43, 13, 36, 19], "a5c9dc")
line([26, 4, 37, 15], cream, 2)
save("TOOLS")
start(48, 42)
poly(
    [
        3,
        10,
        46,
        10,
        37,
        21,
        29,
        21,
        29,
        30,
        39,
        34,
        39,
        39,
        10,
        39,
        10,
        35,
        18,
        29,
        18,
        22,
        9,
        20,
    ],
    ink,
)
poly([6, 12, 43, 12, 36, 18, 26, 18, 26, 30, 20, 30, 20, 19, 10, 18], "658a9d")
box(5, 8, 40, 6, "a6d7e3")
box(6, 8, 38, 2, cream)
box(12, 34, 25, 3, "8bb6bb")
for x, y in [(10, 2), (35, 3), (30, 0), (16, 0)]:
    box(x, y, 2, 5, gold)
save("FORGE")
# Uma caravela de dois mastros e tres ilhotas para o mapa e a carta.
start(74, 66)
for x, y in [(33, 3), (55, 17)]:
    box(x, y, 3, 52 - y, ink)
    box(x + 1, y, 1, 50 - y, "ad6734")
    line([x, y + 6, 5 if x == 33 else 69, 49], "ffdea0")
    poly([x + 3, y, x + 16, y + 3, x + 3, y + 7], team[0])
    line([x + 3, y, x + 14, y + 3], bright[0])
for x, y, r, h in [(33, 14, 16, 29), (55, 25, 10, 19)]:
    box(x - r - 2, y, 2 * r + 4, 2, ink)
    poly(
        [
            x - r,
            y + 2,
            x + r,
            y + 2,
            x + r - 4,
            y + h - 1,
            x,
            y + h - 3,
            x - r - 5,
            y + h,
        ],
        ink,
    )
    poly(
        [
            x - r + 1,
            y + 2,
            x + r - 1,
            y + 2,
            x + r - 5,
            y + h - 2,
            x,
            y + h - 5,
            x - r - 4,
            y + h - 2,
        ],
        "f0b665",
    )
    poly(
        [
            x - r + 1,
            y + 2,
            x + r - 5,
            y + 2,
            x + r - 8,
            y + h - 4,
            x,
            y + h - 5,
            x - r - 4,
            y + h - 2,
        ],
        cream,
    )
    line([x - r + 1, y + 3, x - r - 3, y + h - 3], "ffffff", 2)
poly([32, 19, 38, 27, 31, 36, 23, 27], team[0])
poly([31, 22, 34, 27, 31, 32, 28, 27], bright[0])
poly([1, 41, 22, 47, 57, 47, 72, 42, 61, 60, 47, 64, 17, 63], ink)
poly([5, 44, 22, 48, 57, 48, 69, 45, 59, 59, 19, 61], "a5492e")
poly([10, 48, 27, 50, 64, 49, 57, 56, 16, 57], "dc8041")
line([4, 44, 25, 48, 58, 48, 70, 44], gold, 2)
line([17, 60, 57, 60], team[0], 3)
for x in range(20, 57, 8):
    oval(x, 53, 2, 2, ink)
    box(x - 1, 52, 2, 1, gold)
save("SAIL")


def palm(x, y):
    line([x, y, x - 4, y - 13, x - 3, y - 26], ink, 5)
    line([x, y, x - 4, y - 13, x - 3, y - 26], "bd7132", 3)
    for j in range(3):
        box(x - 5, y - 7 * j - 6, 4, 2, "ffbc5b")
    x -= 3
    y -= 25
    for u, v in [(-17, 6), (17, 6), (-14, -6), (15, -7), (4, -13)]:
        poly(
            [
                x,
                y,
                x + u // 2,
                y + v // 2 - 6,
                x + u,
                y + v + 3,
                x + u // 2,
                y + v // 2 + 2,
            ],
            "0b493d",
        )
        line([x, y - 1, x + u // 2, y + v // 2 - 5, x + u, y + v + 1], "54b545", 3)
        line([x, y - 2, x + u // 2, y + v // 2 - 6], "b7dd4e", 2)
    oval(x, y, 3, 2, "713519")


for k in range(3):
    start(108, 86)
    for x, y, r in [(51, 67, 46), (29, 61, 25), (80, 62, 25), (58, 73, 31)]:
        for a, c in [
            (0, "157780"),
            (2, "48dcca"),
            (4, "fff4bf"),
            (5, "cc8c42"),
            (6, "ffda77"),
        ]:
            oval(x, y - a // 2, r - a, r // 3 - a // 2, c)
    for j in range(42):
        x, y = rand(15, 91), rand(60, 74)
        box(x, y, rand(1, 3), 1, rng.choice(["f3a653", "fff2be"]))
    for x, y in [(16, 61), (29, 57), (84, 61), (78, 54)]:
        oval(x, y, 10, 5, "245640")
        oval(x, y - 2, 9, 4, "65ab3e")
        oval(x - 2, y - 4, 5, 2, "b1d643")
    if k == 0:
        palm(33, 61)
        palm(83, 54)
        poly([33, 49, 41, 40, 68, 40, 74, 48, 72, 66, 34, 66], ink)
        box(35, 49, 36, 15, "a14821")
        box(35, 51, 36, 3, gold)
        box(39, 44, 30, 4, "bc622e")
        for x in (40, 63):
            box(x, 42, 4, 22, "fbb743")
        box(49, 50, 8, 8, "fff296")
        box(52, 53, 2, 4, ink)
        for x, y in [(33, 67), (71, 68), (76, 65), (41, 70)]:
            oval(x, y, 4, 2, "ba6620")
            oval(x, y - 2, 4, 2, gold)
            box(x - 2, y - 3, 4, 1, cream)
    elif k == 1:
        for x, y, r in [(37, 60, 14), (56, 57, 23), (73, 63, 13)]:
            poly(
                [
                    x - r,
                    y - 3,
                    x - r // 2,
                    y - r * 2,
                    x + r // 2,
                    y - r - 6,
                    x + r,
                    y - 3,
                    x,
                    y + 4,
                ],
                "38295c",
            )
            poly([x - r + 2, y - 4, x - r // 2, y - r * 2 + 3, x, y + 1], "a783ea")
            poly(
                [x - r // 2, y - r * 2 + 2, x + r // 2 - 2, y - r - 6, x, y + 1],
                "7455b8",
            )
            line(
                [
                    x - r + 2,
                    y - 4,
                    x - r // 2,
                    y - r * 2 + 2,
                    x + r // 2 - 1,
                    y - r - 6,
                ],
                "f5d8ff",
                2,
            )
        palm(22, 62)
        for x, y in [(72, 32), (38, 24), (61, 10), (74, 12)]:
            box(x - 3, y, 7, 1, cream)
            box(x, y - 4, 1, 9, cream)
    else:
        for x, y in [(55, 49), (35, 65), (73, 65)]:
            box(x - 13, y - 31, 27, 31, ink)
            box(x - 11, y - 28, 23, 26, "977057")
            box(x - 11, y - 28, 13, 26, "e5c78c")
            for a in range(4):
                box(x - 11, y - 5 - 6 * a, 22, 1, "ba8d62")
            for a in (-10, 0, 10):
                box(x + a - 4, y - 36, 8, 10, ink)
                box(x + a - 3, y - 35, 6, 8, "f2d397")
            box(x - 4, y - 22, 5, 10, ink)
            box(x - 13, y - 27, 26, 3, team[0])
        box(46, 45, 17, 21, ink)
        box(48, 50, 13, 16, "874624")
        flag(56, 3, 0)
    save(["COVE", "REEF", "BATTERY"][k])
start(52, 42)
poly([8, 20, 40, 2, 50, 17, 18, 31], ink)
line([12, 21, 39, 7], "7093a4", 5)
line([19, 27, 45, 12], "445569", 4)
oval(44, 10, 7, 10, "9fbcc7")
oval(45, 10, 5, 7, ink)
box(4, 26, 37, 7, "b15e30")
box(5, 26, 36, 2, gold)
for x in (12, 33):
    oval(x, 32, 9, 9, ink)
    oval(x, 32, 7, 7, "dc8543")
    oval(x, 32, 5, 5, "804027")
    oval(x, 32, 2, 2, gold)
save("CANNON")


start(64, 64)
d.rounded_rectangle([0, 0, 63, 63], radius=14, fill="#12354a")
oval(31, 29, 26, 26, "f9ac45")
oval(31, 29, 22, 22, "ffcc65")
for y in [42, 49, 56]:
    for x in [0, 21, 42]:
        oval(x + 10, y, 11, 4, "0c8294")
# Emblema do launcher
poly([18, 56, 24, 24, 38, 24, 45, 56], "fbf1c7")
poly([37, 24, 45, 56, 34, 56, 32, 24], "ad7752")
box(20, 40, 22, 7, "157480")
box(21, 14, 20, 15, ink)
box(25, 17, 12, 9, "fff7b4")
poly([16, 15, 31, 3, 46, 15], ink)
box(15, 28, 32, 4, "af4524")
im.convert("RGB").save(here / "app/icon.png")


def write():
    with (out / "art.inc").open("w") as f:

        def emit(*a):
            print(*a, file=f)

        emit("enum Art {" + ",".join(atlas) + "};")
        emit("struct Sprite {int w,h; const unsigned short *p;};")
        for name, img in atlas.items():
            emit("static const unsigned short data" + name + "[]={")
            for y in range(img.height):
                values = []
                for x in range(img.width):
                    r, g, b, a = img.getpixel((x, y))
                    values.append(
                        str((r >> 3) * 2048 + (g >> 2) * 32 + (b >> 3) if a else 0)
                    )
                emit(",".join(values) + ",")
            emit("};")
        emit("static const Sprite art[]={")
        for name, img in atlas.items():
            emit("{%d,%d,data%s}," % (img.width, img.height, name))
        emit("};")
        # Mascaras de texto geradas uma unica vez no host.
        for h in [16, 20, 26]:
            font = ImageFont.truetype(
                "/usr/share/fonts/truetype/lato/Lato-Heavy.ttf", h
            )
            emit("static const unsigned int glyph%d[192][33]={" % h)
            for k in range(32, 224):
                ch = chr(k if k < 128 else k + 32)
                tile = Image.new("1", (32, 32))
                ImageDraw.Draw(tile).text((0, 0), ch, font=font, fill=1)
                rows = [
                    sum(tile.getpixel((i, j)) << i for i in range(32))
                    for j in range(32)
                ]
                emit(
                    "{" + ",".join(map(str, [round(font.getlength(ch))] + rows)) + "},"
                )
            emit("};")


write()
