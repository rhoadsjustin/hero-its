"""Buildings: town hall, barracks and tower. Origin at the centre of the footprint on the ground;
the front (door) faces +X, which is the actor's forward vector in Unreal. Sizes match the
FootprintExtent values in Config/DefaultGame.ini (full sizes 10x10, 8x6 and 3x3 m)."""
import math

from artlib import *  # noqa: F401,F403


def timber_wall(x0, x1, y, z0, z1, axis='X', posts=4, face=1):
    """Plaster wall panel with dark beams, from x0 to x1 at a fixed y (axis X) or the reverse."""
    length = abs(x1 - x0)
    mid = (x0 + x1) / 2
    zc = (z0 + z1) / 2
    h = z1 - z0
    off = face * 0.06

    def at(a, b):  # along-wall coordinate a, outward offset b
        return (a, y + b) if axis == 'X' else (y + b, a)
    for i in range(posts + 1):
        a = x0 + (x1 - x0) * i / posts
        px, py = at(a, off)
        part(box((0.22, 0.22, h) if True else None, loc=(px, py, zc)), WOOD_DARK)
    for z in (z0 + 0.1, (z0 + z1) / 2, z1 - 0.1):
        px, py = at(mid, off)
        size = (length + 0.2, 0.18, 0.18) if axis == 'X' else (0.18, length + 0.2, 0.18)
        part(box(size, loc=(px, py, z)), WOOD_DARK)


def gable_roof(length, width, z0, rise, overhang=0.4, color=SHINGLE, thick=0.18, ridge_team=False):
    """Ridge along X. Two sloped slabs plus triangular gable ends. ridge_team adds a team strip."""
    half = width / 2 + overhang
    ang = math.degrees(math.atan2(rise, half))
    slope = math.hypot(half, rise)
    for s in (1, -1):
        part(box((length + overhang * 2, slope, thick), loc=(0, s * half / 2, z0 + rise / 2 + thick / 2), rot=(-s * ang, 0, 0)), color)
    part(box((length + overhang * 2 + 0.1, 0.25, 0.25), loc=(0, 0, z0 + rise + 0.12)), WOOD_DARK)
    if ridge_team:
        part(box((length + overhang * 2 + 0.14, 0.28, 0.08), loc=(0, 0, z0 + rise + 0.27), bevel=0.02), TEAM, team=True)


def gable_ends(length, width, z0, rise, color=PLASTER):
    tri = [(-width / 2, 0), (width / 2, 0), (0, rise)]
    for s in (1, -1):
        part(prism(tri, 0.1, axis='Y', loc=(s * (length / 2 - 0.05), 0, z0), rot=(0, 0, 90)), color)


def window(x, y, z, axis='X', w=0.7, h=0.9):
    size_f = (w + 0.2, 0.12, h + 0.2) if axis == 'X' else (0.12, w + 0.2, h + 0.2)
    size_g = (w, 0.14, h) if axis == 'X' else (0.14, w, h)
    part(box(size_f, loc=(x, y, z)), WOOD_DARK)
    part(box(size_g, loc=(x, y, z)), GLASS, jitter=0)


def banner(x, y, z, facing=1, w=0.8, h=1.6, axis='X'):
    """A hanging team banner against a wall. axis: the wall normal axis."""
    if axis == 'X':
        part(box((0.05, w, h), loc=(x, y, z)), TEAM, team=True)
        part(box((0.08, w + 0.2, 0.08), loc=(x, y, z + h / 2 + 0.04)), WOOD_DARK)
        part(prism([(-w / 2, 0), (w / 2, 0), (0, -0.3)], 0.05, axis='X', loc=(x, y, z - h / 2)), TEAM, team=True)
        part(box((0.06, 0.25, 0.25), loc=(x + facing * 0.03, y, z + 0.2), rot=(45, 0, 0)), GOLD, metal=True)
    else:
        part(box((w, 0.05, h), loc=(x, y, z)), TEAM, team=True)
        part(box((w + 0.2, 0.08, 0.08), loc=(x, y, z + h / 2 + 0.04)), WOOD_DARK)


def flag(x, y, z, pole=2.0):
    part(cyl(0.05, pole, loc=(x, y, z + pole / 2), segs=6), WOOD_DARK)
    part(box((0.04, 0.9, 0.55), loc=(x, y - 0.47, z + pole - 0.35)), TEAM, team=True)
    part(ball(0.08, loc=(x, y, z + pole + 0.04)), GOLD, metal=True)


def town_hall():
    # Stone plinth and steps.
    part(box((9.6, 9.6, 0.6), loc=(0, 0, 0.3), bevel=0.06), STONE_DARK)
    for i, (d, h) in enumerate(((1.0, 0.4), (0.5, 0.2))):
        part(box((d, 2.6 - i * 0.3, h), loc=(4.8 + d / 2 - 0.02, 0, h / 2)), STONE)
    # Main hall walls.
    part(box((8.0, 7.6, 3.2), loc=(0, 0, 0.6 + 1.6)), PLASTER)
    timber_wall(-4.0, 4.0, -3.8, 0.6, 3.8, axis='X', posts=4, face=-1)
    timber_wall(-4.0, 4.0, 3.8, 0.6, 3.8, axis='X', posts=4, face=1)
    timber_wall(-3.8, 3.8, 4.0, 0.6, 3.8, axis='Y', posts=4, face=1)
    timber_wall(-3.8, 3.8, -4.0, 0.6, 3.8, axis='Y', posts=4, face=-1)
    # Front door (2.7 m: 1.5x a soldier), banners, windows.
    part(box((0.3, 2.4, 3.0), loc=(4.12, 0, 0.6 + 1.5)), WOOD_DARK)
    part(box((0.3, 1.9, 2.7), loc=(4.18, 0, 0.6 + 1.35)), WOOD)
    part(box((0.32, 0.08, 2.7), loc=(4.2, 0, 0.6 + 1.35)), WOOD_DARK)
    for s in (1, -1):
        banner(4.2, s * 2.0, 2.4, facing=1)
        window(-1.8, s * 3.9, 2.4, axis='X')
        window(1.8, s * 3.9, 2.4, axis='X')
        window(-4.1, s * 1.8, 2.4, axis='Y')
    # Roof and gables.
    gable_ends(8.0, 7.6, 3.8, 2.4)
    gable_roof(8.0, 7.6, 3.8, 2.4, overhang=0.5, ridge_team=True)
    # Bell tower on the ridge.
    part(box((1.8, 1.8, 2.0), loc=(0, 0, 6.0 + 1.0)), WOOD)
    for sx in (1, -1):
        for sy in (1, -1):
            part(box((0.2, 0.2, 2.0), loc=(sx * 0.85, sy * 0.85, 7.0)), WOOD_DARK)
    part(box((0.15, 1.2, 1.0), loc=(0.85, 0, 7.2)), DARK)
    part(cyl(1.55, 1.3, loc=(0, 0, 8.65), r2=0.0, segs=4, rot=(0, 0, 45)), SHINGLE)
    flag(0, 0, 9.2, pole=1.4)
    # Chimney.
    part(box((0.8, 0.8, 2.6), loc=(-2.6, 2.4, 5.5)), STONE)
    part(box((1.0, 1.0, 0.2), loc=(-2.6, 2.4, 6.85)), STONE_DARK)


def barracks():
    # 8 x 6 m footprint; the body is narrower so the rack and dummy at the side stay inside it.
    part(box((7.8, 5.0, 1.2), loc=(0, 0, 0.6), bevel=0.05), STONE)
    part(box((7.6, 4.8, 0.25), loc=(0, 0, 1.3)), STONE_DARK)
    part(box((7.4, 4.6, 1.8), loc=(0, 0, 1.2 + 0.9)), WOOD)
    # Vertical plank lines.
    for i in range(-6, 7):
        for s in (1, -1):
            part(box((0.06, 0.06, 1.8), loc=(i * 0.55, s * 2.31, 2.1)), WOOD_DARK)
    for sx in (1, -1):
        for sy in (1, -1):
            part(box((0.3, 0.3, 3.1), loc=(sx * 3.7, sy * 2.3, 1.55)), WOOD_DARK)
    part(box((7.6, 4.8, 0.2), loc=(0, 0, 3.0)), WOOD_DARK)
    gable_ends(7.4, 4.6, 3.0, 1.7, color=WOOD)
    gable_roof(7.4, 4.6, 3.0, 1.7, overhang=0.4, color=THATCH, thick=0.3)
    # Front: big doorway, shields with the team colour, a team band under the gable.
    part(box((0.3, 2.2, 2.9), loc=(3.75, 0, 1.45)), WOOD_DARK)
    part(box((0.2, 1.8, 2.7), loc=(3.82, 0, 1.35)), DARK)
    for s in (1, -1):
        part(cyl(0.36, 0.08, loc=(3.85, s * 1.65, 2.3), rot=(0, 90, 0), segs=12), TEAM, team=True)
        part(cyl(0.1, 0.1, loc=(3.88, s * 1.65, 2.3), rot=(0, 90, 0), segs=8), IRON, metal=True)
    part(box((0.1, 3.4, 0.6), loc=(3.82, 0, 3.5)), TEAM, team=True)
    # Side: weapon rack with spears, and a training dummy.
    part(box((0.12, 2.0, 0.12), loc=(1.0, -2.6, 1.2)), WOOD_DARK)
    for i in range(5):
        y = -0.8 + i * 0.4
        part(cyl(0.03, 2.2, loc=(1.0 + y, -2.72, 1.1), rot=(8, 0, 0), segs=5), WOOD)
        part(cyl(0.06, 0.25, loc=(1.0 + y, -2.87, 2.15), rot=(8, 0, 0), r2=0.0, segs=4), STEEL, metal=True)
    for s in (0.0, 1.8):
        part(box((0.12, 0.12, 1.4), loc=(0.1 + s, -2.6, 0.7)), WOOD_DARK)
    part(cyl(0.06, 1.8, loc=(-2.0, -2.72, 0.9), segs=6), WOOD_DARK)
    part(cyl(0.22, 0.7, loc=(-2.0, -2.72, 1.45), segs=8), STRAW)
    part(ball(0.15, loc=(-2.0, -2.72, 1.95)), STRAW)
    part(cyl(0.05, 0.9, loc=(-2.0, -2.72, 1.55), rot=(0, 90, 0), segs=6), WOOD_DARK)
    flag(-3.4, 2.0, 4.0, pole=1.6)


def tower():
    part(box((3.0, 3.0, 0.4), loc=(0, 0, 0.2), bevel=0.05), STONE_DARK)
    part(cyl(1.32, 5.6, loc=(0, 0, 0.4 + 2.8), r2=1.12, segs=10), STONE)
    for z in (2.9, 4.8):
        part(cyl(1.32 - (z - 0.4) / 5.6 * 0.2 + 0.04, 0.15, loc=(0, 0, z), segs=10), STONE_DARK)
    # Door and arrow slits.
    part(box((0.3, 1.0, 2.2), loc=(1.25, 0, 0.4 + 1.1)), WOOD_DARK)
    part(cyl(1.17, 0.3, loc=(0, 0, 5.55), segs=10), TEAM, team=True)
    for ang in (0, 90, 180, 270):
        a = math.radians(ang + 45)
        part(box((0.2, 0.12, 0.6), loc=(math.cos(a) * 1.18, math.sin(a) * 1.18, 4.2), rot=(0, 0, ang + 45)), DARK, jitter=0)
    # Platform with merlons.
    part(cyl(1.5, 0.35, loc=(0, 0, 6.15), segs=10), WOOD_DARK)
    part(cyl(1.45, 0.25, loc=(0, 0, 6.4), segs=10), STONE_DARK)
    for i in range(10):
        a = 2 * math.pi * (i + 0.5) / 10
        part(box((0.36, 0.45, 0.55), loc=(math.cos(a) * 1.28, math.sin(a) * 1.28, 6.8), rot=(0, 0, math.degrees(a))), STONE)
    # Roof on four posts.
    for i in range(4):
        a = math.radians(45 + 90 * i)
        part(cyl(0.08, 1.0, loc=(math.cos(a) * 0.9, math.sin(a) * 0.9, 7.0), segs=6), WOOD_DARK)
    part(cyl(1.45, 1.5, loc=(0, 0, 8.25), r2=0.0, segs=10), SHINGLE)
    flag(0, 0, 8.9, pole=1.3)
