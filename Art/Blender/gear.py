"""The gear chest and the six pieces of hero gear (Source/HeroRTS/Gear).

The chest stands on the ground and opens toward +X. Each piece is centred on the origin, about
0.8 m across so it reads from the command camera, and floats and turns over the open chest.
"""
import math

from artlib import *  # noqa: F401,F403

RUNE = style._hex('#6FD3E8')   # glowing-blue rune cuts
FUR_LIGHT = style._hex('#8A6E50')


# ---------------------------------------------------------------------------------------------
# Chest: 0.7 m deep (X), 1.1 m wide (Y)
# ---------------------------------------------------------------------------------------------
def _chest_body():
    part(box((0.70, 1.10, 0.42), loc=(0, 0, 0.27), bevel=0.03), WOOD)
    part(box((0.78, 1.18, 0.09), loc=(0, 0, 0.05), bevel=0.02), WOOD_DARK)
    for y in (-0.40, 0.40):
        part(box((0.76, 0.10, 0.44), loc=(0, y, 0.28), bevel=0.012), IRON, metal=True)
    part(box((0.76, 1.16, 0.06), loc=(0, 0, 0.48), bevel=0.012), IRON, metal=True)


def _lid():
    """The lid's parts, closed, hinged along the back edge (X = -0.35, Z = 0.51)."""
    arch = [(0.35 * math.cos(math.radians(a)), 0.30 * math.sin(math.radians(a))) for a in range(0, 181, 30)]
    band = [(u * 1.08, v * 1.10) for u, v in arch]
    parts = [part(prism(arch, 1.10, loc=(0, 0, 0.51)), WOOD)]
    for y in (-0.40, 0.40):
        parts.append(part(prism(band, 0.10, loc=(0, y, 0.51)), IRON, metal=True))
    parts.append(part(box((0.05, 0.20, 0.22), loc=(0.385, 0, 0.50), bevel=0.012), GOLD, metal=True))
    return parts


def chest_closed():
    _chest_body()
    _lid()


def chest_open():
    _chest_body()
    part(box((0.56, 0.96, 0.02), loc=(0, 0, 0.515), bevel=0), DARK)
    for x, y, r in ((0.05, -0.2, 0.11), (-0.08, 0.1, 0.13), (0.10, 0.28, 0.10)):
        part(ball(r, loc=(x, y, 0.52), scale=(1, 1, 0.5)), GOLD, metal=True)
    hinge = Vector((-0.35, 0, 0.51))
    swing = Matrix.Translation(hinge) @ Matrix.Rotation(math.radians(-105), 4, 'Y') @ Matrix.Translation(-hinge)
    for ob in _lid():
        ob.data.transform(swing)


# ---------------------------------------------------------------------------------------------
# Battle gear
# ---------------------------------------------------------------------------------------------
def rune_whetstone():
    part(box((0.20, 0.80, 0.30), bevel=0.05, taper=(0.85, 0.92)), STONE_DARK)
    for side in (-1, 1):
        x = side * 0.098
        # Three rune staves on each face.
        for y, lean in ((-0.22, 0), (0.0, 0), (0.22, 0)):
            part(box((0.02, 0.035, 0.20), loc=(x, y, 0), rot=(lean, 0, 0), bevel=0), RUNE)
            part(box((0.02, 0.035, 0.12), loc=(x, y + 0.045, 0.04), rot=(45, 0, 0), bevel=0), RUNE)
    part(box((0.23, 0.10, 0.33), loc=(0, -0.36, 0), bevel=0.012), LEATHER)
    part(box((0.23, 0.10, 0.33), loc=(0, 0.36, 0), bevel=0.012), LEATHER)


def bearhide_cloak():
    # A hanging cloak: three overlapping panels widening downward, fur collar, gold clasp.
    for y, turn in ((-0.20, 8), (0.20, -8), (0.0, 0)):
        x = 0.03 if y else -0.03
        part(box((0.09, 0.36, 0.78), loc=(x, y, -0.08), rot=(turn, 0, 0), taper=(0.8, 0.62), bevel=0.03), FUR)
    for i, y in enumerate((-0.32, -0.11, 0.10, 0.31)):
        part(cyl(0.10, 0.16, loc=(0, y, -0.50), rot=(180, 0, 0), r2=0.0, segs=5), FUR if i % 2 else LEATHER_DARK)
    for y in (-0.26, -0.13, 0.0, 0.13, 0.26):
        part(ball(0.12, loc=(0.02, y, 0.34 - abs(y) * 0.25), scale=(1.0, 0.95, 0.85)), FUR_LIGHT)
    part(cyl(0.07, 0.05, loc=(0.13, 0, 0.30), rot=(0, 90, 0), segs=10), GOLD, metal=True)
    for y in (-0.05, 0.05):  # bear claws under the clasp
        part(cyl(0.028, 0.13, loc=(0.13, y, 0.19), rot=(180, 0, 0), r2=0.0, segs=5), BONE)


def storm_gauntlet():
    part(cyl(0.19, 0.34, loc=(0, 0, -0.24), r2=0.13, segs=10), STEEL, metal=True)
    part(cyl(0.21, 0.05, loc=(0, 0, -0.40), segs=10), GOLD, metal=True)
    part(cyl(0.15, 0.05, loc=(0, 0, -0.06), segs=10), LEATHER_DARK)
    part(box((0.20, 0.32, 0.26), loc=(0, 0, 0.09), bevel=0.04), STEEL, metal=True)
    for y in (-0.12, -0.04, 0.04, 0.12):  # a closed fist
        part(box((0.22, 0.072, 0.16), loc=(0.05, y, 0.28), bevel=0.02), IRON, metal=True)
        part(cyl(0.03, 0.06, loc=(0.0, y, 0.38), r2=0.0, segs=5), GOLD, metal=True)
    part(box((0.10, 0.09, 0.20), loc=(0.13, -0.17, 0.14), rot=(-20, 0, 0), bevel=0.02), IRON, metal=True)
    # Lightning bolt on the back of the hand.
    part(box((0.03, 0.05, 0.16), loc=(-0.105, 0.03, 0.14), rot=(25, 0, 0), bevel=0), RUNE)
    part(box((0.03, 0.05, 0.16), loc=(-0.105, -0.03, 0.03), rot=(25, 0, 0), bevel=0), RUNE)


# ---------------------------------------------------------------------------------------------
# Command gear
# ---------------------------------------------------------------------------------------------
def jarls_banner():
    part(limb((0, 0, -0.60), (0, 0, 0.62), 0.028), WOOD_DARK)
    part(limb((0, -0.34, 0.44), (0, 0.34, 0.44), 0.022), WOOD)
    part(cyl(0.07, 0.18, loc=(0, 0, 0.70), r2=0.0, segs=6), GOLD, metal=True)
    part(ball(0.05, loc=(0, 0, 0.60)), GOLD, metal=True)
    cloth = [(-0.29, 0.42), (-0.29, -0.28), (0.0, -0.12), (0.29, -0.28), (0.29, 0.42)]
    # Two convex halves make the swallowtail.
    part(prism([cloth[0], cloth[1], cloth[2], (0.0, 0.42)], 0.03, axis='X', loc=(0.03, 0, 0)), GOLD)
    part(prism([(0.0, 0.42), cloth[2], cloth[3], cloth[4]], 0.03, axis='X', loc=(0.03, 0, 0)), GOLD)
    for x in (0.052, 0.008):
        part(box((0.012, 0.20, 0.20), loc=(x, 0, 0.18), rot=(45, 0, 0), bevel=0), LEATHER_DARK)
        part(box((0.018, 0.10, 0.10), loc=(x, 0, 0.18), rot=(45, 0, 0), bevel=0), BONE)


def stewards_ring():
    segs = 16
    r = 0.27
    for i in range(segs):
        a, b = (2 * math.pi * k / segs for k in (i, i + 1))
        part(limb((0, r * math.cos(a), r * math.sin(a) - 0.08), (0, r * math.cos(b), r * math.sin(b) - 0.08),
                  0.065, segs=6), GOLD, metal=True, jitter=0.02)
    part(box((0.20, 0.26, 0.10), loc=(0, 0, 0.23), bevel=0.02), GOLD, metal=True)
    # The stone: a cut green gem, the colour of the woods the workers fell.
    part(cyl(0.13, 0.08, loc=(0, 0, 0.31), r2=0.10, segs=8), style._hex('#3E8F55'))
    part(cyl(0.10, 0.05, loc=(0, 0, 0.375), r2=0.05, segs=8), style._hex('#5DB377'))


def muster_horn():
    # A curved horn along Y, mouth at +Y, with gold bands and a carrying strap.
    pts = []
    for i in range(8):
        t = i / 7
        ang = math.radians(200 + 130 * t)
        pts.append((Vector((0, 0.42 * math.cos(ang), 0.42 * math.sin(ang) + 0.22)), 0.035 + 0.125 * t ** 1.3))
    for (a, ra), (b, rb) in zip(pts, pts[1:]):
        part(limb(a, b, ra, rb, segs=9), BONE, jitter=0.03)
    for i in (2, 5):
        d = (pts[i + 1][0] - pts[i][0]).normalized() * 0.03
        part(limb(pts[i][0] - d, pts[i][0] + d, pts[i][1] * 1.18, segs=9), GOLD, metal=True)
    end, r_end = pts[-1]
    d = (end - pts[-2][0]).normalized()
    part(limb(end - d * 0.03, end + d * 0.03, r_end * 1.1, r_end * 1.2, segs=9), GOLD, metal=True)
    part(limb(end + d * 0.03, end + d * 0.034, r_end * 0.95, segs=9), DARK)
    tip = pts[0][0]
    part(limb(tip - (pts[1][0] - tip).normalized() * 0.07, tip, 0.045, 0.035, segs=8), GOLD, metal=True)
    top = Vector((0, 0.05, 0.42))
    part(limb(pts[2][0], top, 0.014), LEATHER)
    part(limb(top, pts[5][0], 0.014), LEATHER)


STATIC = {
    'SM_GearChest': chest_closed,
    'SM_GearChestOpen': chest_open,
    'SM_RuneWhetstone': rune_whetstone,
    'SM_BearhideCloak': bearhide_cloak,
    'SM_StormGauntlet': storm_gauntlet,
    'SM_JarlsBanner': jarls_banner,
    'SM_StewardsRing': stewards_ring,
    'SM_MusterHorn': muster_horn,
}
