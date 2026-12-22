"""The world around the buildings: ground, trees, stone, rock outcrops and ruins.

Colours and budgets come from style.py, positions from Art/Map/layout.py. Props have their origin
on the ground. The ground and backdrop are modelled in place, with the map's centre at the origin.
Blender's Y is flipped when Unreal imports an FBX, so anything placed from layout.py goes through
ue(x, y).
"""
import math
import os
import random
import sys

from artlib import *  # noqa: F401,F403
from mathutils import noise

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'Map'))
import layout  # noqa: E402

STANDING_STONE_RING = 8.6


def ue(x, y, z=0.0):
    """Unreal metres to Blender metres."""
    return (x, -y, z)


def rough(bm, amount, rng, flat_bottom=True):
    """Pushes vertices about so a primitive reads as natural rock."""
    for v in bm.verts:
        if flat_bottom and v.co.z < 0.02:
            continue
        v.co += Vector([rng.uniform(-amount, amount) for _ in range(3)])
    return bm


def boulder(size, loc, rng, color=STONE, turn=None):
    bm = ball(0.5, scale=size, subdiv=1)
    rough(bm, 0.09 * min(size), rng, flat_bottom=False)
    turn = rng.uniform(0, 360) if turn is None else turn
    part(_place(bm, loc, (0, 0, turn)), color, jitter=0.08)


def _place(bm, loc, rot):
    m = Matrix.Translation(Vector(loc)) @ Euler([math.radians(a) for a in rot]).to_matrix().to_4x4()
    bmesh.ops.transform(bm, matrix=m, verts=bm.verts)
    return bm


# ---------------------------------------------------------------------------------------------
# Resource nodes
# ---------------------------------------------------------------------------------------------
def pine(variant):
    """A chunky Norse pine: stacked, skewed cones over a thick trunk."""
    def build():
        rng = random.Random(100 + variant)
        tall = (6.2, 5.4, 6.9)[variant]
        wide = (1.75, 1.9, 1.6)[variant]
        part(cyl(0.34, tall * 0.4, loc=(0, 0, tall * 0.2), r2=0.24, segs=7), WOOD_DARK)
        for i in range(4):
            a = math.radians(90 * i + 30 * variant)
            part(limb((0.1 * math.cos(a), 0.1 * math.sin(a), 0.35), (0.62 * math.cos(a), 0.62 * math.sin(a), 0.0), 0.16, 0.07, segs=5), WOOD_DARK)
        tiers = 4
        for i in range(tiers):
            t = i / (tiers - 1)
            r = wide * (1 - 0.62 * t)
            h = tall * (0.36 - 0.05 * t)
            z = tall * (0.24 + 0.52 * t)
            bm = cyl(r, h, loc=(0, 0, h / 2), r2=r * 0.12, segs=9)
            for v in bm.verts:
                if v.co.z < 0.01:      # ragged skirt
                    v.co *= rng.uniform(0.86, 1.1)
                    v.co.z = rng.uniform(-0.22, 0.05)
            part(_place(bm, (rng.uniform(-.08, .08), rng.uniform(-.08, .08), z), (rng.uniform(-3, 3), rng.uniform(-3, 3), rng.uniform(0, 40))),
                 PINE if i % 2 else PINE_DARK, jitter=0.09)
    return build


def stone_deposit(variant):
    """Pale cut rock with darker rubble, so it never reads as scenery."""
    def build():
        rng = random.Random(200 + variant)
        for i, (s, x, y) in enumerate((((1.5, 1.3, 2.0), 0, 0), ((1.1, 1.0, 1.3), 0.85, 0.35), ((1.0, 1.2, 1.1), -0.7, 0.6), ((0.9, 0.8, 0.8), 0.1, -0.9))):
            bm = box(s, bevel=0.14, taper=(0.62, 0.7))
            rough(bm, 0.05, rng, flat_bottom=False)
            part(_place(bm, (x, y, s[2] * 0.42), (rng.uniform(-9, 9), rng.uniform(-9, 9), rng.uniform(0, 90) + 40 * variant)),
                 ORE_STONE if i != 2 else STONE, jitter=0.08)
        for i in range(5):
            a = math.radians(72 * i + 25 * variant)
            boulder((0.45, 0.4, 0.35), (1.35 * math.cos(a), 1.35 * math.sin(a), 0.1), rng, STONE_DARK)
    return build


# ---------------------------------------------------------------------------------------------
# Scenery
# ---------------------------------------------------------------------------------------------
def outcrop(length, seed):
    """A ridge of broken slabs along X, tall enough to hide an army from the hero's view."""
    def build():
        rng = random.Random(seed)
        n = max(4, int(length / 1.7))
        for i in range(n):
            t = (i + 0.5) / n
            x = (t - 0.5) * (length - 2.6)
            h = (2.3 + 2.8 * math.sin(math.pi * t)) * rng.uniform(0.85, 1.15)
            s = (rng.uniform(2.3, 3.0), rng.uniform(2.4, 3.3), h)
            bm = box(s, bevel=0.3, taper=(0.55, 0.5))
            rough(bm, 0.13, rng, flat_bottom=False)
            part(_place(bm, (x, rng.uniform(-0.5, 0.5), h * 0.44), (rng.uniform(-8, 8), rng.uniform(-10, 10), rng.uniform(-30, 30))),
                 CLIFF if i % 3 else CLIFF_DARK, jitter=0.07)
        for i in range(n):
            x = rng.uniform(-0.5, 0.5) * length * 0.86
            boulder((1.1, 0.9, 0.8), (x, rng.choice((1, -1)) * rng.uniform(1.5, 2.0), 0.2), rng, CLIFF_DARK)
    return build


def standing_stone(loc, h, yaw, rng, lean=4):
    bm = box((0.95, 0.6, h), bevel=0.1, taper=(0.7, 0.75))
    rough(bm, 0.05, rng, flat_bottom=False)
    part(_place(bm, (loc[0], loc[1], loc[2] + h / 2 - 0.25), (rng.uniform(-lean, lean), rng.uniform(-lean, lean), yaw)), STONE, jitter=0.07)


def old_ring():
    """The centre: a ring of standing stones, open towards each hold and each gap."""
    rng = random.Random(41)
    for i in range(12):
        ang = 30 * i + 15
        if i % 4 == 3:
            # Three have fallen and lie outside the ring.
            x, y = layout.polar(STANDING_STONE_RING + 1.2, ang)
            bm = box((2.6, 0.9, 0.6), bevel=0.1)
            part(_place(rough(bm, 0.05, rng, False), (x, y, 0.1), (4, 5, ang + 60)), STONE_DARK, jitter=0.07)
            continue
        x, y = layout.polar(STANDING_STONE_RING, ang)
        h = rng.uniform(3.0, 3.9)
        standing_stone((x, y, 0), h, ang + 90, rng)
        part(_place(ball(0.5, scale=(0.7, 0.5, 0.2)), (x, y, h - 0.28), (0, 0, ang)), MOSS)
    # Worn paving, sunk almost flush so nothing trips over it.
    for i in range(14):
        x, y = layout.polar(rng.uniform(1.0, 6.4), 26 * i)
        part(_place(cyl(rng.uniform(0.5, 0.85), 0.1, segs=6), (x, y, 0.0), (0, 0, rng.uniform(0, 60))), STONE_DARK, jitter=0.09)


def shrine():
    """A runestone with two low cairns. Stands behind the spot (X is the way in)."""
    rng = random.Random(51)
    bm = box((0.55, 1.7, 3.3), bevel=0.14, taper=(0.8, 0.62))
    rough(bm, 0.05, rng, flat_bottom=False)
    part(_place(bm, (0, 0, 1.45), (0, -4, 0)), STONE, jitter=0.06)
    for i, (y, z, r) in enumerate(((0, 2.4, 0), (-0.28, 1.95, 35), (0.28, 1.95, -35), (0, 1.5, 90), (-0.25, 1.05, -35), (0.25, 1.05, 35))):
        part(box((0.08, 0.1, 0.52), loc=(0.27, y, z), rot=(r, -4, 0), bevel=0.02), DARK, jitter=0)
    for s in (1, -1):
        for k, (r, z) in enumerate(((0.62, 0.2), (0.48, 0.55), (0.34, 0.85), (0.2, 1.08))):
            boulder((r * 2, r * 1.9, 0.5), (0.2, s * 2.3, z), rng, STONE_DARK if k % 2 else STONE)
    part(cyl(0.95, 0.22, loc=(0.2, 0, 0.08), segs=9), STONE_DARK)


def ruin():
    """What is left of a watchtower: a broken round wall, open at the front (+X), and fallen beams."""
    rng = random.Random(61)
    n, r = 14, 4.2
    for i in range(n):
        ang = 360.0 * i / n
        if min(ang, 360 - ang) < 64:     # the open side
            continue
        back = 1 - abs(ang - 180) / 120
        rows = max(1, int(round(1 + 5 * back + rng.uniform(-0.8, 0.8))))
        for k in range(rows):
            x, y = layout.polar(r + rng.uniform(-0.05, 0.05), ang + (6 if k % 2 else 0))
            part(box((0.85, 1.95 * rng.uniform(0.92, 1.0), 0.62), loc=(x, y, 0.3 + 0.62 * k), rot=(0, 0, ang + (6 if k % 2 else 0)), bevel=0.06),
                 STONE if (i + k) % 3 else STONE_DARK, jitter=0.08)
    for a, b in (((-3.4, -1.6, 2.9), (0.2, -3.4, 0.1)), ((-3.6, 1.2, 3.0), (-0.6, 3.1, 0.1))):
        part(limb(a, b, 0.17, 0.15, segs=6), WOOD_DARK)
    for i in range(9):
        a = rng.uniform(70, 290)
        x, y = layout.polar(rng.uniform(5.2, 6.4), a)
        boulder((0.8, 0.7, 0.55), (x, y, 0.15), rng, STONE_DARK)


# ---------------------------------------------------------------------------------------------
# Ground and backdrop
# ---------------------------------------------------------------------------------------------
def rim_height(x, y):
    """The hills that close the map in: steep enough to stop everyone, higher towards the back."""
    r = math.hypot(x, y)
    if r <= layout.PLAY_RADIUS:
        return 0.0
    t = min(1.0, (r - layout.PLAY_RADIUS) / 9.0)
    n = noise.noise(Vector((x * 0.035, y * 0.035, 3.1)))
    far = min(1.0, max(0.0, (r - layout.PLAY_RADIUS - 9) / 50.0))
    return t * (11.0 + 4.0 * n) + far * (12.0 + 12.0 * n)


def road_amount(x, y, m):
    d = min(layout.segment_distance((x, y), a, b) for a, b in m['roads'])
    d += 1.1 * noise.noise(Vector((x * 0.22, y * 0.22, 9.0)))
    return d - layout.ROAD_HALF_WIDTH


def ground():
    """One faceted sheet. Colour is per triangle: grass, worn roads, trampled yards, forest floor."""
    m = layout.build()
    rng = random.Random(5)
    step = 2.6
    n = int(layout.EDGE_RADIUS / step)
    bm = bmesh.new()
    grid = {}
    for i in range(-n, n + 1):
        for j in range(-n, n + 1):
            x, y = i * step + (step / 2 if j % 2 else 0), j * step
            if math.hypot(x, y) > layout.EDGE_RADIUS:
                continue
            x += rng.uniform(-0.6, 0.6)
            y += rng.uniform(-0.6, 0.6)
            grid[i, j] = bm.verts.new(ue(x, y, layout.height(x, y) + rim_height(x, y)))
    for (i, j) in list(grid):
        k = 1 if j % 2 else 0
        for tri in (((i, j), (i + 1, j), (i + k, j + 1)), ((i, j), (i + k, j + 1), (i + k - 1, j + 1))):
            if all(t in grid for t in tri):
                f = bm.faces.new([grid[t] for t in tri])
                f.normal_update()
                if f.normal.z < 0:
                    f.normal_flip()
    ob = part(bm, GRASS, jitter=0)
    col = ob.data.color_attributes['Col']
    holds = [h['at'] for h in m['holds'].values()]
    spots = [s['at'] for s in m['spots']]
    for p in ob.data.polygons:
        x, y, z = p.center
        y = -y
        r = math.hypot(x, y)
        wob = noise.noise(Vector((x * 0.06, y * 0.06, 0)))
        c = GRASS if wob > 0.08 else GRASS_DRY if wob < -0.2 else GRASS_MID
        yard = min(layout.dist((x, y), h) for h in holds) + 3.5 * noise.noise(Vector((x * 0.15, y * 0.15, 4)))
        patch = min(layout.dist((x, y), s) for s in spots) + 2.0 * noise.noise(Vector((x * 0.2, y * 0.2, 6)))
        tree = min(layout.dist((x, y), t) for t in m['trees'])
        if r > layout.PLAY_RADIUS + 0.5:
            c = CLIFF if p.normal.z < 0.72 else HILL
        elif road_amount(x, y, m) < 0 or patch < 5.5 or yard < 7.5:
            c = DIRT
        elif road_amount(x, y, m) < 0.9 or patch < 7 or yard < 10:
            c = DIRT_EDGE
        elif tree < 3.2:
            c = FOREST_FLOOR
        j = 1 + rng.uniform(-0.035, 0.035)
        for li in p.loop_indices:
            col.data[li].color_srgb = (c[0] * j, c[1] * j, c[2] * j, 1.0)


def backdrop():
    """Dark firs on the hills, plus grass tufts and pebbles in play. Nothing here collides."""
    rng = random.Random(77)
    m = layout.build()
    placed = []
    tries = 0
    while len(placed) < 330 and tries < 9000:
        tries += 1
        r = layout.PLAY_RADIUS + 9 + 58 * rng.random() ** 1.6
        x, y = layout.polar(r, rng.uniform(0, 360))
        if any(layout.dist((x, y), q) < 4.2 for q in placed):
            continue
        placed.append((x, y))
        s = rng.uniform(0.9, 1.6)
        z = rim_height(x, y) - 0.6
        shade = FIR if rng.random() < 0.65 else PINE_DARK
        for k, (rad, h, up) in enumerate(((1.9, 3.6, 0.8), (1.35, 3.2, 2.9), (0.8, 2.6, 5.0))):
            part(cyl(rad * s, h * s, loc=ue(x, y, z + (up + h / 2) * s), r2=0.0, segs=6, rot=(0, 0, rng.uniform(0, 60))), shade, jitter=0.1)
    tufts = 0
    while tufts < 700:
        x, y = layout.polar(layout.PLAY_RADIUS * math.sqrt(rng.random()), rng.uniform(0, 360))
        if road_amount(x, y, m) < 1.2 or min(layout.dist((x, y), h['at']) for h in m['holds'].values()) < 18:
            continue
        tufts += 1
        z = layout.height(x, y)
        if tufts % 6 == 0:
            part(_place(ball(0.5, scale=(0.5, 0.4, 0.3), subdiv=1), ue(x, y, z + 0.03), (0, 0, rng.uniform(0, 90))), STONE_DARK)
            continue
        for k in range(3):
            a = rng.uniform(0, 6.28)
            part(cyl(0.09, 0.5, loc=ue(x + 0.13 * math.cos(a), y + 0.13 * math.sin(a), z + 0.2), r2=0.0, segs=3,
                     rot=(rng.uniform(-22, 22), rng.uniform(-22, 22), 0)), GRASS_TUFT, jitter=0.1)


ENVIRONMENT = {
    'SM_Pine': pine(0), 'SM_Pine_V2': pine(1), 'SM_Pine_V3': pine(2),
    'SM_StoneDeposit': stone_deposit(0), 'SM_StoneDeposit_V2': stone_deposit(1),
    'SM_Outcrop_Long': outcrop(layout.OUTCROPS[0][3], 31), 'SM_Outcrop_Short': outcrop(layout.OUTCROPS[1][3], 32),
    'SM_OldRing': old_ring, 'SM_Shrine': shrine, 'SM_Ruin': ruin,
    'SM_Ground': ground, 'SM_Backdrop': backdrop,
}
