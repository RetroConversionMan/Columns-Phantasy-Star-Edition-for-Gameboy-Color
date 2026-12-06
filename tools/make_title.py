#!/usr/bin/env python3
"""Draw and pack the original 160×144 Columns title artwork."""

from itertools import groupby
import json
from pathlib import Path
from random import Random
from struct import pack
from uuid import NAMESPACE_URL, uuid5

from PIL import Image, ImageChops, ImageDraw

from import_media import tile_bytes

PROJECT = Path(__file__).resolve().parents[1] / "Columns"
ENGINE = PROJECT / "plugins/columns/engine"
MEDIA = ENGINE / "src/media"
WIDTH, HEIGHT = 160, 144
MENU_X, MENU_WIDTH = 6, 8
MENU_ROWS = (10, 11, 13, 14)
MENU = ("START", "CONTINUE", "RECORDS", "CONTROLS")
TITLE_BANK = 12
EDITOR_SHADES = ((7, 24, 33), (48, 104, 80), (134, 192, 108), (224, 248, 207))
PALETTE_NAMES = ("Gold", "Space", "Crest", "Menu", "Ruby", "Cliff", "Jade", "Ranger")

INK = (1, 2, 7)
NAVY, BLUE, ICE = (4, 8, 19), (8, 15, 28), (21, 28, 31)
TEAL = (3, 17, 24)
BRONZE, GOLD, CREAM = (15, 7, 2), (31, 21, 5), (31, 29, 20)
PLUM, RUBY, BLUSH = (12, 3, 11), (27, 7, 12), (31, 19, 22)
WINE, OCHER, SAND = (11, 5, 9), (24, 13, 6), (31, 22, 13)
PINE, MOSS, MINT = (3, 10, 12), (8, 21, 18), (17, 30, 25)
INDIGO, VIOLET, LILAC = (7, 6, 18), (15, 13, 27), (26, 24, 31)

PALETTES = (
    (INK, BRONZE, GOLD, CREAM),
    (INK, NAVY, BLUE, ICE),
    (INK, TEAL, GOLD, CREAM),
    (INK, BLUE, GOLD, ICE),
    (INK, PLUM, RUBY, BLUSH),
    (INK, WINE, OCHER, SAND),
    (INK, PINE, MOSS, MINT),
    (INK, INDIGO, VIOLET, LILAC),
)


# Keep the figure's color ramps where it crosses tile seams and preserve the
# border and mountain colors in the tiles they share with the figure.
ALIS_PALETTES = {
    (19, 8): 3,
    (15, 9): 5, (16, 9): 5,
    (15, 10): 5, (16, 10): 5,
    (14, 11): 7, (15, 11): 7, (16, 11): 3, (17, 11): 3, (18, 11): 7,
    (16, 12): 5, (17, 12): 7, (18, 12): 5,
    (18, 13): 4, (19, 13): 5,
    (18, 14): 4, (19, 14): 4,
    (14, 15): 7, (15, 15): 7, (16, 15): 7, (17, 15): 7,
    (17, 16): 7,
}

FONT = {
    "A": "0110/1001/1111/1001/1001", "B": "1110/1001/1110/1001/1110",
    "C": "0111/1000/1000/1000/0111", "D": "1110/1001/1001/1001/1110",
    "E": "1111/1000/1110/1000/1111", "F": "1111/1000/1110/1000/1000",
    "G": "0111/1000/1011/1001/0111", "H": "1001/1001/1111/1001/1001",
    "I": "111/010/010/010/111", "J": "001/001/001/101/111",
    "L": "1000/1000/1000/1000/1111", "N": "1001/1101/1011/1001/1001",
    "O": "0110/1001/1001/1001/0110", "P": "1110/1001/1110/1000/1000",
    "R": "1110/1001/1110/1010/1001",
    "S": "0111/1000/0110/0001/1110", "T": "11111/00100/00100/00100/00100",
    "U": "1001/1001/1001/1001/0110", "Y": "1001/1001/0110/0100/0100",
    ".": "0/0/0/0/1",
    " ": "00/00/00/00/00",
}

# Individual letter silhouettes and an open counter for the O.
LETTERS = (
    (23, 15, ((14, 0), (6, 0), (0, 12), (0, 16), (6, 29), (15, 29), (15, 23), (9, 23), (5, 14), (10, 5), (14, 5)), ()),
    (41, 17, ((7, 0), (14, 8), (14, 20), (7, 28), (0, 20), (0, 8)), ((7, 7), (4, 11), (4, 17), (7, 21), (10, 17), (10, 11))),
    (58, 18, ((0, 0), (4, 0), (4, 21), (12, 21), (13, 19), (13, 26), (0, 26)), ()),
    (73, 18, ((0, 0), (4, 0), (4, 19), (6, 22), (9, 22), (11, 19), (11, 0), (15, 0), (15, 21), (11, 26), (4, 26), (0, 21)), ()),
    (90, 18, ((0, 0), (4, 0), (8, 10), (12, 0), (16, 0), (16, 26), (12, 26), (12, 9), (8, 19), (4, 10), (4, 26), (0, 26)), ()),
    (108, 16, ((0, 0), (4, 0), (11, 16), (11, 0), (15, 0), (15, 28), (11, 28), (4, 12), (4, 28), (0, 28)), ()),
    (125, 13, ((15, 0), (6, 0), (0, 9), (0, 13), (9, 20), (9, 23), (6, 26), (0, 26), (0, 31), (9, 31), (15, 24), (15, 18), (5, 11), (5, 9), (9, 5), (15, 5)), ()),
)


def rgb(color):
    return tuple((v << 3) | (v >> 2) for v in color)


def native_image(size, fill=INK):
    return Image.new("RGB", size, rgb(fill))


def polygon(draw, vertices, fill):
    draw.polygon(vertices, fill=rgb(fill))


def line(draw, vertices, fill):
    draw.line(vertices, fill=rgb(fill))


def block(draw, rect, fill):
    draw.rectangle(rect, fill=rgb(fill))


def pixel(draw, x, y, fill):
    draw.point((x, y), fill=rgb(fill))


def text(draw, center, y, word, color, gap=1):
    shapes = [FONT[c].split("/") for c in word]
    width = sum(len(glyph[0]) + gap for glyph in shapes) - gap
    x = center - width // 2
    for glyph in shapes:
        for dy, row in enumerate(glyph):
            for dx, bit in enumerate(row):
                if bit == "1":
                    pixel(draw, x + dx, y + dy, color)
        x += len(glyph[0]) + gap


def jewel(draw, x, y, tones):
    dark, mid, light = tones
    polygon(draw, [(x+2,y), (x+7,y), (x+9,y+3), (x+8,y+8),
                   (x+4,y+11), (x+1,y+8), (x,y+3)], dark)
    polygon(draw, [(x+2,y+1), (x+7,y+1), (x+8,y+3), (x+7,y+7),
                   (x+4,y+10), (x+2,y+7), (x+1,y+3)], mid)
    line(draw, [(x+1,y+3), (x+3,y+1), (x+6,y+1)], light)
    line(draw, [(x+3,y+2), (x+2,y+4), (x+3,y+6)], light)
    line(draw, [(x+6,y+3), (x+7,y+5), (x+5,y+8)], dark)
    pixel(draw, x+4, y+2, light)


def space(draw):
    rng = Random(1989)
    for _ in range(173):
        x, y = rng.randrange(5, 155), rng.randrange(6, 134)
        if 43 <= x <= 117 and 77 <= y <= 124:
            continue
        pixel(draw, x, y, rng.choice((NAVY, BLUE, BLUE, ICE)))
    for x, y in ((11, 25), (18, 42), (114, 51), (151, 17), (100, 78), (104, 120), (12, 100)):
        line(draw, [(x-2,y), (x+2,y)], BLUE)
        line(draw, [(x,y-2), (x,y+2)], BLUE)
        pixel(draw, x, y, ICE)

    draw.ellipse((137, 48, 154, 65), fill=rgb(NAVY))
    draw.pieslice((137, 48, 154, 65), 94, 275, fill=rgb(BLUE))
    line(draw, [(149,50), (145,50), (140,53), (138,57), (139,61)], ICE)
    for x,y in ((141,53), (143,56), (142,58), (145,51), (139,57), (147,53), (145,59)):
        pixel(draw, x, y, NAVY)


def terrain(draw):
    polygon(draw, [(2,133), (22,130), (38,126), (48,128), (61,121), (69,125), (78,123),
                   (90,128), (106,124), (114,118), (122,125), (133,119), (149,124), (157,122),
                   (157,141), (2,141)], INDIGO)
    for ridge in (
        [(45,130),(61,122),(67,126),(77,124),(89,129)],
        [(90,131),(106,125),(114,119),(123,126)],
        [(123,129),(133,120),(141,123),(148,125),(155,123)],
    ):
        line(draw, ridge, VIOLET)
    polygon(draw, [(3,134), (24,131), (42,136), (60,134), (82,138), (102,135),
                   (121,137), (142,132), (157,135), (157,141), (3,141)], WINE)
    line(draw, [(4,134),(24,132),(42,137),(60,135),(79,138),(100,136),
                (122,138),(141,133),(154,135)], OCHER)
    line(draw, [(76,140),(97,138),(119,140),(142,135),(150,137)], SAND)


def city(draw):
    # A domed orbital outpost on a terraced cliff.
    draw.ellipse((4, 62, 34, 90), fill=rgb(NAVY))
    draw.arc((4, 62, 34, 90), 179, 359, fill=rgb(BLUE), width=2)
    draw.arc((10, 63, 28, 90), 188, 347, fill=rgb(ICE))
    line(draw, [(5,77), (32,77)], BLUE)
    block(draw, (4, 78, 36, 89), NAVY)
    for x, y, width in ((7,76,4), (13,71,5), (20,65,4), (26,76,5), (33,79,5)):
        block(draw, (x, y, x+width-1, 88), BLUE)
        line(draw, [(x,y+1), (x,87)], ICE)
        for wy in range(y+3, 87, 3):
            pixel(draw, x+2, wy, INK)
    line(draw, [(22,65), (22,56)], ICE)
    pixel(draw, 22, 55, MINT)
    line(draw, [(15,71), (15,65)], BLUE)
    line(draw, [(4,88), (39,88)], ICE)
    polygon(draw, [(3,89), (38,89), (45,93), (41,99), (33,104), (27,117), (3,108)], WINE)
    polygon(draw, [(3,90), (38,90), (42,92), (24,95), (14,94), (3,97)], MOSS)
    line(draw, [(3,91), (14,91), (21,92), (37,91), (42,93)], MINT)
    for rock in (
        [(4,98),(8,96),(10,98),(8,108),(4,106)],
        [(12,99),(17,95),(20,96),(18,106),(14,111)],
        [(23,99),(28,95),(31,95),(28,105),(26,115),(22,113)],
        [(32,99),(39,94),(42,94),(38,100),(33,103)],
    ):
        polygon(draw, rock, OCHER)
        line(draw, (rock[0], rock[1]), SAND)
    for y in (103,108,112):
        line(draw, [(5,y), (9,y+1), (11,y+1)], BRONZE)


def draw_alis(draw):
    # Copper hair swept back from the face and lifted clear of the sword arm.
    polygon(draw, [(119,81),(120,76),(124,72),(130,70),(136,72),(141,73),
                   (147,71),(153,67),(152,73),(155,71),(155,76),(151,81),
                   (153,80),(150,86),(143,91),(137,91),(130,88),(123,88)], INK)
    polygon(draw, [(120,81),(121,76),(125,73),(130,71),(136,73),(141,74),
                   (147,72),(152,68),(151,74),(154,73),(154,76),(150,82),
                   (151,82),(148,86),(143,90),(137,90),(130,87),(123,87)], WINE)
    polygon(draw, [(121,80),(122,76),(126,73),(130,72),(137,74),(142,75),
                   (149,73),(152,70),(150,75),(153,74),(151,79),(147,83),
                   (150,83),(145,88),(140,89),(134,86),(127,87),(123,85)], OCHER)
    for crest in (
        [(122,77),(126,73),(130,72),(136,74),(142,75),(147,73),(151,70)],
        [(129,74),(134,76),(141,77),(147,76),(152,73)],
        [(134,78),(139,80),(145,80),(150,77)],
        [(135,81),(140,83),(145,83),(148,81)],
        [(137,84),(141,86),(145,85),(148,83)],
        [(139,87),(143,88),(146,86)],
    ):
        line(draw, crest, SAND)
    for shadow in (
        [(133,74),(139,76),(145,76),(149,74)],
        [(135,77),(141,79),(148,78)],
        [(136,80),(141,82),(147,81)],
        [(137,83),(142,85),(147,84)],
        [(137,86),(141,89),(145,88)],
    ):
        line(draw, shadow, WINE)

    # The far side of the skirt wraps behind the tucked legs.
    polygon(draw, [(133,101),(141,103),(145,108),(149,111),(152,117),
                   (151,121),(147,125),(142,123),(136,120),(129,117),
                   (122,117),(116,115),(115,111),(120,106)], INK)
    polygon(draw, [(132,102),(140,104),(145,109),(148,112),(151,117),
                   (150,121),(147,124),(142,122),(137,119),(130,116),
                   (122,116),(116,114),(116,111),(120,107)], INDIGO)
    polygon(draw, [(135,104),(141,106),(146,111),(149,114),(150,118),
                   (149,121),(146,123),(142,120),(138,116)], VIOLET)
    line(draw, [(146,112),(148,115),(149,118),(148,121)], LILAC)

    # Ivory leggings, with cold blue steel reserved for the two boots.
    polygon(draw, [(135,106),(142,110),(141,115),(136,120),(135,123),
                   (131,124),(126,120),(128,116),(130,110)], INK)
    polygon(draw, [(135,108),(140,110),(139,115),(135,118),(134,121),
                   (131,122),(127,120),(129,116),(131,111)], CREAM)
    line(draw, [(139,111),(139,114),(135,118),(133,122)], SAND)
    polygon(draw, [(126,119),(130,120),(134,122),(136,121),(137,124),
                   (141,126),(143,129),(143,131),(141,132),(138,130),
                   (136,128),(133,127),(130,125)], INK)
    polygon(draw, [(127,120),(131,121),(134,123),(136,122),(137,125),
                   (140,126),(142,129),(142,131),(140,130),(137,128),
                   (132,125),(130,124)], BLUE)
    line(draw, [(129,121),(133,124),(135,124),(138,127),(141,130)], ICE)
    line(draw, [(137,125),(140,127),(142,130)], ICE)

    polygon(draw, [(127,105),(136,107),(133,111),(129,113),(125,118),
                   (120,119),(116,117),(116,113),(121,108)], INK)
    polygon(draw, [(128,106),(134,107),(132,110),(128,113),(124,117),
                   (120,118),(117,116),(118,113),(123,109)], CREAM)
    line(draw, [(131,109),(127,112),(124,116),(122,117),(120,117)], SAND)
    polygon(draw, [(116,116),(119,117),(122,118),(124,117),(125,119),
                   (125,121),(127,123),(130,124),(132,127),(129,128),
                   (126,127),(124,125),(121,123),(118,122)], INK)
    polygon(draw, [(117,117),(120,118),(122,119),(124,118),(124,121),
                   (128,124),(130,125),(131,127),(128,127),
                   (125,125),(121,122),(118,121)], BLUE)
    line(draw, [(118,118),(121,120),(123,120),(124,122),(127,124),(129,125)], ICE)

    # Pink wrap over the bent knee, with clustered highlights on the folds.
    polygon(draw, [(127,98),(135,99),(141,102),(145,108),(149,113),(151,117),
                   (148,119),(144,116),(139,112),(134,110),(129,107),
                   (124,108),(120,110),(116,115),(115,112),(117,108),(121,104)], PLUM)
    polygon(draw, [(128,100),(136,101),(141,104),(144,109),(149,115),(150,117),
                   (148,117),(144,115),(139,111),(133,109),(129,106),
                   (124,107),(120,109),(116,113),(118,109),(122,105)], RUBY)
    polygon(draw, [(126,103),(131,103),(137,105),(141,108),(136,107),
                   (132,106),(127,105),(122,107)], BLUSH)
    line(draw, [(136,103),(140,105),(143,110),(148,115)], BLUSH)
    line(draw, [(121,109),(126,106),(129,106),(134,109),(140,112),(146,116),(149,118)], BLUSH)
    line(draw, [(123,104),(127,102),(132,102),(135,104)], PLUM)

    # Neck, gold-edged pauldrons, cuirass, and belt.
    polygon(draw, [(127,86),(134,85),(136,91),(131,94),(126,90)], WINE)
    polygon(draw, [(128,86),(133,86),(134,89),(132,91),(127,89)], SAND)
    polygon(draw, [(125,88),(129,90),(134,88),(139,89),(142,92),(140,95),
                   (137,96),(138,100),(136,103),(130,104),(125,102),
                   (125,97),(122,96),(117,95),(118,92),(121,90)], INK)
    polygon(draw, [(125,90),(129,91),(134,89),(137,90),(139,92),(136,95),
                   (135,98),(137,101),(134,103),(128,102),(126,100),
                   (127,96),(124,94)], INDIGO)
    polygon(draw, [(125,91),(128,92),(132,94),(136,91),(136,94),
                   (134,97),(134,100),(128,100),(128,96)], VIOLET)
    polygon(draw, [(118,94),(119,92),(122,90),(125,91),(126,94),(123,95),
                   (120,96)], VIOLET)
    line(draw, [(119,93),(122,91),(124,91)], LILAC)
    line(draw, [(118,94),(120,95),(123,94),(125,94)], GOLD)
    polygon(draw, [(137,90),(140,89),(143,90),(145,92),(143,94),(139,95),
                   (137,94)], VIOLET)
    line(draw, [(138,91),(141,90),(144,92)], LILAC)
    line(draw, [(139,94),(142,94),(144,93)], GOLD)
    line(draw, [(126,92),(129,94),(131,92),(134,92)], GOLD)
    line(draw, [(130,93),(130,96),(128,97)], CREAM)
    line(draw, [(126,100),(130,102),(136,100)], GOLD)

    # The off-hand reaches away from the blade. The nearer fist closes around the hilt.
    polygon(draw, [(139,94),(142,93),(144,97),(146,99),(148,100),(150,100),
                   (153,102),(152,104),(150,103),(148,104),(145,102),
                   (142,101),(139,100),(138,97)], INK)
    polygon(draw, [(140,94),(142,94),(144,97),(143,100),(140,100),(139,98)], PLUM)
    line(draw, [(141,95),(143,97),(142,98),(142,99)], BLUSH)
    polygon(draw, [(142,99),(144,98),(146,100),(148,101),(150,101),
                   (152,102),(151,103),(150,102),(148,103),(145,102)], OCHER)
    line(draw, [(143,99),(145,101),(148,102),(150,101),(152,102)], SAND)
    line(draw, [(146,101),(147,100),(148,101),(147,102)], GOLD)
    polygon(draw, [(120,95),(124,95),(124,98),(122,100),(125,100),(129,98),
                   (132,95),(135,95),(136,97),(134,100),(129,102),
                   (123,104),(119,103),(117,101),(118,98)], INK)
    polygon(draw, [(120,95),(123,95),(123,98),(121,99),(119,100),(118,99)], RUBY)
    line(draw, [(120,96),(121,97),(120,98)], BLUSH)
    polygon(draw, [(119,99),(121,99),(121,101),(124,101),(129,99),(132,96),
                   (134,95),(135,96),(134,99),(129,101),(123,103),(119,102)], OCHER)
    line(draw, [(119,100),(120,102),(124,102),(128,100),(130,99),(132,97),(134,96)], SAND)
    line(draw, [(126,100),(127,102),(128,101)], GOLD)

    # A high fringe leaves a readable three-quarter face and a shadow under the chin.
    polygon(draw, [(123,77),(126,75),(130,75),(134,78),(135,82),(134,86),
                   (131,89),(128,89),(125,88),(123,86),(122,82)], WINE)
    polygon(draw, [(124,78),(127,76),(130,76),(133,78),(134,81),(133,86),
                   (131,88),(128,88),(125,87),(124,85),(123,82)], SAND)
    line(draw, [(132,80),(134,81),(132,85),(131,87),(128,88)], OCHER)
    line(draw, [(122,81),(123,78),(126,76),(129,76),(132,78),(133,81)], OCHER)
    line(draw, [(123,79),(125,76),(128,76),(129,77),(131,78)], SAND)
    line(draw, [(124,80),(126,80)], OCHER)
    line(draw, [(129,79),(131,79)], OCHER)
    pixel(draw, 124, 81, WINE)
    line(draw, [(125,81),(125,82)], INK)
    pixel(draw, 126, 82, WINE)
    pixel(draw, 129, 80, WINE)
    line(draw, [(130,80),(130,81)], INK)
    pixel(draw, 131, 81, WINE)
    pixel(draw, 129, 82, SAND)
    pixel(draw, 126, 84, OCHER)
    line(draw, [(127,86),(128,86)], WINE)
    pixel(draw, 129, 86, OCHER)
    pixel(draw, 128, 87, SAND)

    # A narrow, light blade with a dark edge crosses the hair and armor.
    polygon(draw, [(132,94),(135,90),(144,78),(152,68),(153,69),(153,72),
                   (149,79),(140,91),(137,95),(135,96)], INK)
    polygon(draw, [(133,94),(136,90),(145,78),(152,69),(152,72),
                   (148,79),(139,92),(136,95)], BLUE)
    line(draw, [(135,93),(138,88),(146,77),(152,69)], ICE)
    line(draw, [(136,94),(139,90),(147,79),(151,73)], TEAL)
    line(draw, [(132,92),(132,94),(134,96),(137,97),(139,95)], BRONZE)
    line(draw, [(132,92),(133,94),(135,96),(137,96),(138,95)], GOLD)
    pixel(draw, 133, 94, CREAM)
    line(draw, [(134,97),(132,99),(131,100)], GOLD)


def logo(image):
    draw = ImageDraw.Draw(image)
    crest = [(17,29),(25,12),(30,8),(52,10),(80,14),(112,10),(136,8),
             (145,16),(151,30),(140,49),(133,52),(108,49),(81,47),
             (54,49),(30,52),(22,45)]
    polygon(draw, [(x,y+2) for x,y in crest], NAVY)
    polygon(draw, crest, BLUE)
    line(draw, crest + [crest[0]], TEAL)
    line(draw, crest[:9], ICE)
    inner = [(20,29),(28,15),(31,12),(54,14),(80,18),(110,14),(135,12),
             (148,30),(137,47),(116,46),(81,43),(52,46),(31,48)]
    polygon(draw, inner, NAVY)
    polygon(draw, [(23,25),(144,25),(148,30),(143,37),(24,37),(20,29)], TEAL)
    line(draw, [(23,26),(143,26)], ICE)
    line(draw, [(23,35),(144,35)], BLUE)

    for x, y, outline, hole in LETTERS:
        shape = Image.new("L", image.size)
        marker = ImageDraw.Draw(shape)
        marker.polygon([(x+a,y+b) for a,b in outline], fill=255)
        if hole:
            marker.polygon([(x+a,y+b) for a,b in hole], fill=0)
        shift = Image.new("L", image.size)
        shift.paste(shape, (2, 2))
        image.paste(rgb(INK), (0, 0, WIDTH, HEIGHT), shift)
        shift.paste(shape, (1, 1))
        image.paste(rgb(BRONZE), (0, 0, WIDTH, HEIGHT), shift)
        image.paste(rgb(GOLD), (0, 0, WIDTH, HEIGHT), shape)
        shift.paste(shape, (1, 1))
        highlight = ImageChops.subtract(shape, shift)
        image.paste(rgb(CREAM), (0, 0, WIDTH, HEIGHT), highlight)

    line(draw, [(42,57),(60,57)], GOLD)
    line(draw, [(101,57),(118,57)], GOLD)
    line(draw, [(48,60),(60,60)], BRONZE)
    line(draw, [(101,60),(112,60)], BRONZE)
    for x, tones in ((63,(PLUM,RUBY,BLUSH)), (75,(NAVY,BLUE,ICE)), (87,(PINE,MOSS,MINT))):
        jewel(draw, x, 52, tones)
    banner = [(35,68),(39,64),(120,64),(124,68),(121,71),(38,71)]
    polygon(draw, banner, NAVY)
    line(draw, banner + [banner[0]], GOLD)
    text(draw, 80, 66, "PHANTASY STAR", CREAM, gap=2)


def border(draw):
    line(draw, [(1,1),(158,1),(158,142),(1,142),(1,1)], GOLD)
    line(draw, [(3,3),(156,3),(156,140),(3,140),(3,3)], BRONZE)
    corner = [(0,12),(1,10),(3,10),(3,2),(12,2),(12,4),(7,4),(5,6),
              (5,8),(8,8),(8,6),(7,6)]
    for sx, sy in ((1, 1), (1, -1), (-1, 1), (-1, -1)):
        x, y = (1 if sx == 1 else 158), (1 if sy == 1 else 142)
        points = [(x+sx*dx,y+sy*dy) for dx,dy in corner]
        line(draw, points, GOLD)
        line(draw, points[3:6], CREAM)
    for x, y, tones in (
        (5,129,(PLUM,RUBY,BLUSH)), (15,133,(NAVY,BLUE,ICE)), (24,130,(PINE,MOSS,MINT)),
        (126,131,(PINE,MOSS,MINT)), (135,133,(NAVY,BLUE,ICE)), (145,128,(PLUM,RUBY,BLUSH)),
    ):
        jewel(draw, x, y, tones)


def title_art():
    image = native_image((WIDTH, HEIGHT))
    draw = ImageDraw.Draw(image)
    space(draw)
    terrain(draw)
    city(draw)
    draw_alis(draw)
    logo(image)
    border(draw)
    return image


def button(label, selected, available):
    image = native_image((MENU_WIDTH * 8, 8))
    draw = ImageDraw.Draw(image)
    if selected:
        rim = GOLD if available else BLUE
        vertices = [(3,0),(59,0),(62,2),(62,5),(59,7),(3,7),(0,5),(0,2)]
        polygon(draw, vertices, BLUE if available else INK)
        line(draw, vertices + [vertices[0]], rim)
        polygon(draw, [(4,2),(4,5),(7,3)], ICE if available else BLUE)
    text(draw, 34, 2 if not selected else 1, label, ICE if available else BLUE)
    return image


class TileSet:
    def __init__(self):
        self.tiles = []
        self.patterns = {}
        self.matches = {}

    def encode(self, image, palette_hint=None):
        pixels = image.get_flattened_data()
        colors = (palette_hint,) if palette_hint is not None else range(len(PALETTES))
        costs = []
        for slot in colors:
            closest = [self.closest(slot, color) for color in pixels]
            costs.append((sum(error for _, error in closest), slot,
                          bytes(index for index, _ in closest)))
        _, slot, pattern = min(costs)
        if pattern not in self.patterns:
            index = len(self.tiles)
            if index == 384:
                raise ValueError("Title exceeds 256 bank-1 tiles and 128 spare bank-0 tiles")
            self.tiles.append(tile_bytes(pattern))
            tile = Image.frombytes("L", (8, 8), pattern)
            self.patterns[pattern] = (index, 0)
            for transform, flag in ((Image.Transpose.FLIP_LEFT_RIGHT, 0x20),
                                    (Image.Transpose.FLIP_TOP_BOTTOM, 0x40),
                                    (Image.Transpose.ROTATE_180, 0x60)):
                self.patterns.setdefault(tile.transpose(transform).tobytes(), (index, flag))
        index, flip = self.patterns[pattern]
        mapped = Image.new("RGB", (8, 8))
        mapped.putdata([EDITOR_SHADES[p] for p in pattern])
        if index < 256:
            return index, slot | 0x08 | flip, mapped
        return index - 128, slot | flip, mapped

    def closest(self, slot, color):
        key = (slot, color)
        if key not in self.matches:
            errors = [sum(w * (a-b)**2 for a,b,w in zip(color, rgb(value), (2,3,1)))
                      for value in PALETTES[slot]]
            index = errors.index(min(errors))
            self.matches[key] = (index, errors[index])
        return self.matches[key]


def update_editor(screen, tile_colors):
    # GB Studio indexes these four source shades from light to dark.
    # Assign the authored palettes directly instead of extracting them anew.
    palette_ids = []
    for name, colors in zip(PALETTE_NAMES, PALETTES):
        palette_id = str(uuid5(NAMESPACE_URL, f"columns/title/palette/{name.lower()}"))
        palette_ids.append(palette_id)
        hex_colors = ["".join(f"{v:02X}" for v in rgb(color)) for color in reversed(colors)]
        resource = {
            "_resourceType": "palette", "id": palette_id, "name": f"Title {name}",
            "colors": hex_colors,
        }
        path = PROJECT / "project/palettes" / f"title_{name.lower()}.gbsres"
        path.write_text(json.dumps(resource, indent=2) + "\n")

    def run(value, count):
        return f"{value:02x}!" if count == 1 else f"{value:02x}{count:x}+"

    path = PROJECT / "assets/backgrounds/columns-title.png"
    sidecar = path.with_suffix(".png.gbsres")
    resource = json.loads(sidecar.read_text())
    resource["autoColor"] = False
    resource["tileColors"] = "".join(run(color, len(list(group))) for color, group in groupby(tile_colors))
    sidecar.write_text(json.dumps(resource, indent=2) + "\n")
    screen.save(path)

    scene_path = PROJECT / "project/scenes/start/scene.gbsres"
    scene = json.loads(scene_path.read_text())
    scene["paletteIds"] = palette_ids
    scene_path.write_text(json.dumps(scene, indent=2) + "\n")


def build():
    art = title_art()
    tiles = TileSet()
    screen = native_image(art.size)
    art_map, attrs, menus = bytearray(), bytearray(), bytearray()
    for y in range(18):
        for x in range(20):
            rect = (x*8, y*8, x*8+8, y*8+8)
            # Keep the subtitle lettering on its gold and teal palette.
            if y == 8 and 4 <= x <= 15:
                palette = 2
            else:
                palette = ALIS_PALETTES.get((x, y))
            index, attr, mapped = tiles.encode(art.crop(rect), palette)
            art_map.append(index)
            attrs.append(attr)
            screen.paste(mapped, rect)

    editor_colors = bytearray(attr & 7 for attr in attrs)
    # Each row has normal and selected strips. Continue also has two dim strips.
    for row, label in enumerate(MENU):
        states = ((False, True), (True, True))
        if row == 1:
            states += ((False, False), (True, False))
        for selected, available in states:
            strip = button(label, selected, available)
            tile_row, attr_row = bytearray(), bytearray()
            for x in range(MENU_WIDTH):
                index, attr, mapped = tiles.encode(strip.crop((x*8, 0, x*8+8, 8)), 3)
                tile_row.append(index)
                attr_row.append(attr)
                if selected == (row == 0) and available == (row != 1):
                    screen.paste(mapped, ((MENU_X + x) * 8, MENU_ROWS[row] * 8))
                    editor_colors[MENU_ROWS[row] * 20 + MENU_X + x] = attr & 7
            menus.extend(tile_row + attr_row)

    colors = b"".join(pack("<H", r | (g << 5) | (b << 10))
                      for palette in PALETTES for r, g, b in palette)
    MEDIA.joinpath("columns_title.bin").write_bytes(colors + art_map + attrs + menus + b"".join(tiles.tiles))
    MEDIA.joinpath("title_bitmap.s").write_text(
        f'; Generated by tools/make_title.py\n.module title_bitmap\n.area _CODE_{TITLE_BANK}\n'
        '_columns_title_data::\n    .incbin "src/media/columns_title.bin"\n'
    )
    ENGINE.joinpath("include/columns_title.inc").write_text(
        f"/* Generated by tools/make_title.py. */\n#define TITLE_BANK {TITLE_BANK}u\n"
        f"#define TITLE_TILE_COUNT {len(tiles.tiles)}u\n#define TITLE_MENU_X {MENU_X}u\n"
        f"#define TITLE_MENU_WIDTH {MENU_WIDTH}u\n#define TITLE_MENU_STATES {len(menus)//(2*MENU_WIDTH)}u\n"
        "static const uint8_t title_menu_rows[] = { " + ", ".join(map(str, MENU_ROWS)) + " };\n"
    )
    update_editor(screen, editor_colors)
    print(f"Title screen: {len(tiles.tiles)} unique tiles, 8 palettes, {len(menus)//(2*MENU_WIDTH)} menu strips")


if __name__ == "__main__":
    build()
