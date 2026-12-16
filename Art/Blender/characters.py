"""Characters: the Warlord hero, the soldier and the worker, with their skeletons and animations,
plus the Warlord's weapons and shields as separate static meshes."""
from mathutils import Vector

from artlib import *  # noqa: F401,F403 (modeling kit and palette)
import artlib as A


# ---------------------------------------------------------------------------------------------
# Skeleton
# ---------------------------------------------------------------------------------------------
def joints(H, sw, hw):
    """Key points of a humanoid of height H, shoulder half-width sw and hip half-width hw."""
    return {
        'pelvis': H * 0.52, 'spine': H * 0.60, 'chest': H * 0.70, 'neck': H * 0.79,
        'head': H * 0.84, 'top': H, 'shoulder': H * 0.785, 'elbow': H * 0.62,
        'wrist': H * 0.475, 'hand_end': H * 0.425, 'grip': H * 0.45, 'knee': H * 0.285,
        'ankle': H * 0.05, 'sw': sw, 'hw': hw, 'H': H,
    }


def skeleton(j):
    H, sw, hw = j['H'], j['sw'], j['hw']
    bones = [
        ('root', (0, 0, 0), (0, 0, H * 0.08), None, False),
        ('pelvis', (0, 0, j['pelvis']), (0, 0, j['spine']), 'root', False),
        ('spine', (0, 0, j['spine']), (0, 0, j['chest']), 'pelvis', True),
        ('chest', (0, 0, j['chest']), (0, 0, j['neck']), 'spine', True),
        ('neck', (0, 0, j['neck']), (0, 0, j['head']), 'chest', True),
        ('head', (0, 0, j['head']), (0, 0, j['top']), 'neck', True),
    ]
    for s, sfx in ((1, '_l'), (-1, '_r')):
        x0, x1 = s * sw, s * (sw + 0.012)
        bones += [
            ('upperarm' + sfx, (x0, 0, j['shoulder']), (x1, 0, j['elbow']), 'chest', False),
            ('lowerarm' + sfx, (x1, 0, j['elbow']), (x1, 0, j['wrist']), 'upperarm' + sfx, True),
            ('hand' + sfx, (x1, 0, j['wrist']), (x1, 0, j['hand_end']), 'lowerarm' + sfx, True),
            ('thigh' + sfx, (s * hw, 0, j['pelvis']), (s * hw, 0, j['knee']), 'pelvis', False),
            ('calf' + sfx, (s * hw, 0, j['knee']), (s * hw, 0, j['ankle']), 'thigh' + sfx, True),
            ('foot' + sfx, (s * hw, 0, j['ankle']), (s * hw, -H * 0.075, H * 0.012), 'calf' + sfx, True),
        ]
    xr = -(sw + 0.012)
    bones += [
        # Attachment points for the hero's separate weapon and shield meshes.
        ('weapon_r', (xr, 0, j['grip']), (xr, -0.1, j['grip']), 'hand_r', False),
        # The shield's straps sit on the outside of the forearm, clear of the arm itself.
        ('shield_l', (sw + 0.10, 0, (j['elbow'] + j['wrist']) / 2), (sw + 0.20, 0, (j['elbow'] + j['wrist']) / 2), 'lowerarm_l', False),
    ]
    return bones


def arm_points(j, s):
    x0, x1 = s * j['sw'], s * (j['sw'] + 0.012)
    return Vector((x0, 0, j['shoulder'])), Vector((x1, 0, j['elbow'])), Vector((x1, 0, j['wrist'])), Vector((x1, 0, j['grip']))


def base_body(j, legs, boots, hands, arm_upper, arm_lower, leg_r=0.085, arm_r=0.07, boot_top=0.55):
    """Legs, feet, arms and hands. Torso and head are per character."""
    H = j['H']
    for s, sfx in ((1, '_l'), (-1, '_r')):
        hip = Vector((s * j['hw'], 0, j['pelvis']))
        knee = Vector((s * j['hw'], 0, j['knee']))
        ankle = Vector((s * j['hw'], 0, j['ankle']))
        part(limb(hip + Vector((0, 0, 0.04)), knee, leg_r, leg_r * 0.85, segs=7), legs, 'thigh' + sfx)
        mid = knee.lerp(ankle, 1 - boot_top)
        part(limb(knee, mid, leg_r * 0.85, leg_r * 0.78, segs=7), legs, 'calf' + sfx)
        part(limb(mid + Vector((0, 0, 0.02)), ankle, leg_r * 0.95, leg_r * 0.85, segs=7), boots, 'calf' + sfx)
        part(box((leg_r * 1.7, H * 0.14, H * 0.055), loc=(s * j['hw'], -H * 0.03, H * 0.028), bevel=0.01), boots, 'foot' + sfx)

        sh, el, wr, gr = arm_points(j, s)
        part(limb(sh + Vector((0, 0, 0.02)), el, arm_r, arm_r * 0.9, segs=6), arm_upper, 'upperarm' + sfx)
        part(limb(el, wr, arm_r * 0.9, arm_r * 0.8, segs=6), arm_lower, 'lowerarm' + sfx)
        part(box((arm_r * 1.25, arm_r * 1.45, H * 0.06), loc=gr, bevel=0.01), hands, 'hand' + sfx)


def face(j, w, d, h, zc, skin=SKIN, nose=True):
    part(box((w, d, h), loc=(0, 0, zc), bevel=0.02), skin, 'head')
    for s in (1, -1):
        part(box((w * 0.15, 0.012, h * 0.1), loc=(s * w * 0.23, -d / 2 - 0.002, zc + h * 0.1)), DARK, 'head', jitter=0)
    if nose:
        part(box((w * 0.17, 0.05, h * 0.22), loc=(0, -d / 2 - 0.012, zc - h * 0.02), taper=(0.7, 0.6)), skin, 'head')


# ---------------------------------------------------------------------------------------------
# Characters
# ---------------------------------------------------------------------------------------------
def warlord():
    j = joints(1.95, 0.27, 0.12)
    H = j['H']
    base_body(j, legs=CLOTH_DARK, boots=LEATHER_DARK, hands=LEATHER_DARK, arm_upper=IRON, arm_lower=LEATHER,
              leg_r=0.105, arm_r=0.085, boot_top=0.85)
    p = j['pelvis']
    # Hips, belt, tabard.
    part(box((0.40, 0.26, 0.22), loc=(0, 0, p + 0.02), bevel=0.02), CLOTH_DARK, 'pelvis')
    part(box((0.45, 0.31, 0.075), loc=(0, 0, p + 0.11), bevel=0.01), LEATHER, 'pelvis')
    part(box((0.09, 0.02, 0.07), loc=(0, -0.16, p + 0.11)), GOLD, 'pelvis', metal=True)
    part(box((0.26, 0.03, 0.40), loc=(0, -0.15, p - 0.13), taper=(1.1, 1)), TEAM, 'pelvis', team=True)
    part(box((0.30, 0.03, 0.36), loc=(0, 0.15, p - 0.11), taper=(1.1, 1)), TEAM_DIM, 'pelvis', team=True)
    # Mail, breastplate with the team mark, fur mantle, cape.
    part(box((0.40, 0.26, 0.2), loc=(0, 0, (j['spine'] + j['chest']) / 2), bevel=0.02), IRON, 'spine', metal=True)
    part(box((0.46, 0.31, 0.30), loc=(0, 0, j['chest'] + 0.11), taper=(1.12, 1.05), bevel=0.025), STEEL, 'chest', metal=True)
    part(box((0.12, 0.02, 0.12), loc=(0, -0.168, j['chest'] + 0.12), rot=(0, 45, 0)), TEAM, 'chest', team=True)
    part(box((0.18, 0.02, 0.025), loc=(0, -0.16, j['chest'] + 0.02)), GOLD, 'chest', metal=True)
    part(cyl(0.30, 0.10, loc=(0, 0.02, j['neck'] - 0.01), r2=0.23, segs=9), FUR, 'chest')
    part(box((0.52, 0.04, 0.98), loc=(0, 0.205, j['neck'] - 0.50), rot=(-7, 0, 0), taper=(0.85, 1)), TEAM_DIM, 'chest', team=True)
    # Neck, face, beard, helmet with horns.
    part(limb((0, 0, j['neck'] - 0.02), (0, 0, j['head'] + 0.04), 0.075), SKIN, 'neck')
    zc = j['head'] + 0.125
    face(j, 0.23, 0.25, 0.26, zc)
    part(box((0.245, 0.11, 0.12), loc=(0, -0.085, zc - 0.085)), BEARD, 'head')
    part(box((0.13, 0.08, 0.11), loc=(0, -0.10, zc - 0.17), taper=(1.4, 1.2)), BEARD, 'head')
    part(box((0.15, 0.03, 0.03), loc=(0, -0.137, zc - 0.035)), BEARD, 'head')
    part(box((0.265, 0.285, 0.12), loc=(0, 0.005, zc + 0.10), bevel=0.02), STEEL, 'head', metal=True)
    part(hemi(0.142, loc=(0, 0.005, zc + 0.15), scale=(1, 1.05, 0.75), segs=10, rings=3), STEEL, 'head', metal=True)
    part(box((0.275, 0.295, 0.03), loc=(0, 0.005, zc + 0.045)), GOLD, 'head', metal=True)
    part(box((0.03, 0.02, 0.11), loc=(0, -0.152, zc + 0.02)), STEEL, 'head', metal=True)
    for s in (1, -1):
        a = Vector((s * 0.12, 0.0, zc + 0.13))
        b = Vector((s * 0.24, -0.02, zc + 0.19))
        c = Vector((s * 0.28, -0.07, zc + 0.31))
        part(limb(a, b, 0.045, 0.032), BONE, 'head')
        part(limb(b, c, 0.032, 0.006), BONE, 'head')
    # Pauldrons and elbow cops.
    for s, sfx in ((1, '_l'), (-1, '_r')):
        sh, el, wr, gr = arm_points(j, s)
        part(hemi(0.15, loc=sh + Vector((s * 0.02, 0, -0.03)), scale=(1.05, 1.0, 0.75), rot=(0, s * 25, 0), segs=8, rings=3), STEEL, 'upperarm' + sfx, metal=True)
        part(box((0.20, 0.22, 0.02), loc=sh + Vector((s * 0.04, 0, -0.06)), rot=(0, s * 25, 0)), GOLD, 'upperarm' + sfx, metal=True)
        part(ball(0.06, loc=el + Vector((0, 0.03, 0))), STEEL, 'upperarm' + sfx, metal=True)
    return j


def soldier():
    j = joints(1.80, 0.22, 0.10)
    base_body(j, legs=CLOTH, boots=LEATHER_DARK, hands=SKIN, arm_upper=CLOTH, arm_lower=SKIN,
              leg_r=0.08, arm_r=0.065, boot_top=0.55)
    p = j['pelvis']
    part(box((0.40, 0.27, 0.34), loc=(0, 0, p - 0.06), taper=(0.85, 0.85)), TEAM, 'pelvis', team=True)
    part(box((0.36, 0.24, 0.22), loc=(0, 0, (j['spine'] + j['chest']) / 2)), TEAM, 'spine', team=True)
    part(box((0.42, 0.27, 0.24), loc=(0, 0, j['chest'] + 0.09), taper=(1.06, 1.0), bevel=0.02), TEAM, 'chest', team=True)
    part(box((0.40, 0.29, 0.06), loc=(0, 0, p + 0.1)), LEATHER, 'pelvis')
    part(box((0.05, 0.02, 0.05), loc=(0, -0.15, p + 0.1)), IRON, 'pelvis', metal=True)
    # Strap across the chest.
    part(box((0.06, 0.29, 0.45), loc=(0, 0, j['chest'] + 0.04), rot=(0, 38, 0)), LEATHER, 'chest')
    part(limb((0, 0, j['neck'] - 0.02), (0, 0, j['head'] + 0.04), 0.065), SKIN, 'neck')
    zc = j['head'] + 0.12
    face(j, 0.21, 0.23, 0.24, zc)
    part(box((0.22, 0.05, 0.05), loc=(0, -0.105, zc - 0.1)), HAIR, 'head')
    # Kettle helmet.
    part(cyl(0.19, 0.025, loc=(0, 0, zc + 0.08), segs=12), IRON, 'head', metal=True)
    part(hemi(0.13, loc=(0, 0, zc + 0.085), scale=(1, 1.05, 0.95), segs=10, rings=3), IRON, 'head', metal=True)
    for s, sfx in ((1, '_l'), (-1, '_r')):
        sh, el, wr, gr = arm_points(j, s)
        part(hemi(0.1, loc=sh + Vector((s * 0.01, 0, -0.02)), scale=(1.1, 1.1, 0.7), rot=(0, s * 20, 0), segs=8, rings=2), LEATHER, 'upperarm' + sfx)
        part(limb(el.lerp(wr, 0.15), el.lerp(wr, 0.85), 0.065, 0.06), LEATHER, 'lowerarm' + sfx)
    # Short sword in the right hand and a round shield on the left forearm.
    gr = arm_points(j, -1)[3]
    sword_parts(gr, scale=0.82, bone='hand_r')
    sh, el, wr, _ = arm_points(j, 1)
    round_shield_parts(el.lerp(wr, 0.5) + Vector((0.075, 0, 0)), r=0.30, bone='lowerarm_l')
    return j


def worker():
    j = joints(1.45, 0.18, 0.085)
    base_body(j, legs=CLOTH, boots=LEATHER, hands=SKIN, arm_upper=TEAM, arm_lower=SKIN,
              leg_r=0.075, arm_r=0.062, boot_top=0.4)
    # Team colour on the sleeves too: re-tag the upper arm parts.
    for ob in A.PARTS:
        if 'upperarm_l' in ob.vertex_groups or 'upperarm_r' in ob.vertex_groups:
            for poly in ob.data.polygons:
                poly.material_index = 1
    p = j['pelvis']
    part(box((0.36, 0.25, 0.24), loc=(0, 0, p - 0.02), taper=(0.9, 0.9)), TEAM, 'pelvis', team=True)
    part(box((0.33, 0.23, 0.18), loc=(0, 0, (j['spine'] + j['chest']) / 2)), TEAM, 'spine', team=True)
    part(box((0.37, 0.25, 0.20), loc=(0, 0, j['chest'] + 0.07), bevel=0.02), TEAM, 'chest', team=True)
    part(box((0.36, 0.27, 0.05), loc=(0, 0, p + 0.08)), LEATHER_DARK, 'pelvis')
    part(box((0.24, 0.025, 0.34), loc=(0, -0.13, p - 0.04), taper=(1.15, 1)), LEATHER, 'pelvis')
    part(box((0.09, 0.14, 0.12), loc=(0.2, 0.03, p - 0.02), bevel=0.01), LEATHER, 'pelvis')
    part(limb((0, 0, j['neck'] - 0.02), (0, 0, j['head'] + 0.04), 0.06), SKIN, 'neck')
    zc = j['head'] + 0.115
    face(j, 0.22, 0.23, 0.23, zc)
    part(box((0.23, 0.12, 0.17), loc=(0, 0.07, zc + 0.01)), HAIR, 'head')
    # Straw hat.
    part(cyl(0.27, 0.02, loc=(0, 0, zc + 0.09), segs=12), STRAW, 'head')
    part(cyl(0.14, 0.13, loc=(0, 0, zc + 0.16), r2=0.06, segs=10), STRAW, 'head')
    part(cyl(0.142, 0.03, loc=(0, 0, zc + 0.11), segs=10), TEAM, 'head', team=True)
    # Hatchet in the right hand: handle forward, edge down.
    gr = arm_points(j, -1)[3]
    part(limb(gr + Vector((0, 0.08, 0)), gr + Vector((0, -0.40, 0)), 0.018), WOOD, 'hand_r')
    part(prism([(-0.30, 0.02), (-0.36, 0.02), (-0.40, -0.12), (-0.27, -0.12)], 0.022, axis='X', loc=gr), IRON, 'hand_r', metal=True)
    return j


# ---------------------------------------------------------------------------------------------
# Weapons and shields. Origin = the grip (weapon_r bone) or the forearm mount (shield_l bone).
# Rest pose: the hand hangs down; the weapon points forward (-Y) with its edge down (-Z).
# ---------------------------------------------------------------------------------------------
def sword_parts(o=Vector((0, 0, 0)), scale=1.0, bone=None):
    o = Vector(o)
    s = scale
    part(limb(o + Vector((0, 0.09 * s, 0)), o + Vector((0, -0.06 * s, 0)), 0.021 * s), LEATHER_DARK, bone)
    part(ball(0.036 * s, loc=o + Vector((0, 0.11 * s, 0))), GOLD, bone, metal=True)
    part(box((0.045 * s, 0.045 * s, 0.25 * s), loc=o + Vector((0, -0.075 * s, 0)), bevel=0.006), GOLD, bone, metal=True)
    blade = [(-0.10 * s, -0.036 * s), (-0.86 * s, -0.036 * s), (-0.97 * s, 0), (-0.86 * s, 0.036 * s), (-0.10 * s, 0.036 * s)]
    part(prism(blade, 0.018 * s, axis='X', loc=o), STEEL, bone, metal=True, jitter=0.02)


def round_shield_parts(o=Vector((0, 0, 0)), r=0.36, bone=None):
    o = Vector(o)
    part(cyl(r, 0.045, loc=o, rot=(0, 90, 0), segs=14), IRON, bone, metal=True)
    part(cyl(r * 0.92, 0.012, loc=o + Vector((0.026, 0, 0)), rot=(0, 90, 0), segs=14), TEAM, bone, team=True)
    part(hemi(r * 0.25, loc=o + Vector((0.03, 0, 0)), rot=(0, 90, 0), segs=10, rings=2), STEEL, bone, metal=True)
    part(cyl(r * 0.88, 0.02, loc=o + Vector((-0.025, 0, 0)), rot=(0, 90, 0), segs=14), WOOD, bone)


def kite_shield_parts(o=Vector((0, 0, 0)), bone=None):
    o = Vector(o)
    # Long axis along the forearm (Z at rest); the wide end is at the hand (-Z).
    outline = [(-0.27, -0.34), (0.27, -0.34), (0.24, 0.06), (0.0, 0.58), (-0.24, 0.06)]
    inner = [(u * 0.88, v * 0.88 + 0.01) for u, v in outline]
    part(prism(outline, 0.045, axis='X', loc=o + Vector((0.01, 0, 0.04))), IRON, bone, metal=True)
    part(prism(inner, 0.012, axis='X', loc=o + Vector((0.036, 0, 0.04))), TEAM, bone, team=True)
    part(box((0.012, 0.09, 0.09), loc=o + Vector((0.045, 0, -0.04)), rot=(45, 0, 0)), GOLD, bone, metal=True)
    part(box((0.012, 0.04, 0.5), loc=o + Vector((0.043, 0, 0.06))), GOLD, bone, metal=True)


def axe_parts():
    part(limb((0, 0.15, 0), (0, -0.64, 0), 0.023), WOOD)
    part(limb((0, 0.13, 0), (0, -0.03, 0), 0.027), LEATHER_DARK)
    part(prism([(-0.52, 0.045), (-0.46, -0.24), (-0.70, -0.24), (-0.62, 0.045)], 0.03, axis='X'), STEEL, metal=True)
    part(prism([(-0.55, 0.04), (-0.59, 0.04), (-0.57, 0.17)], 0.026, axis='X'), STEEL, metal=True)
    part(cyl(0.032, 0.03, loc=(0, -0.50, 0), rot=(90, 0, 0)), IRON, metal=True)
    part(cyl(0.032, 0.03, loc=(0, -0.635, 0), rot=(90, 0, 0)), IRON, metal=True)


def warhammer_parts():
    part(limb((0, 0.34, 0), (0, -0.98, 0), 0.028), WOOD)
    part(limb((0, 0.30, 0), (0, 0.08, 0), 0.032), LEATHER_DARK)
    part(limb((0, 0.03, 0), (0, -0.12, 0), 0.032), LEATHER_DARK)
    part(box((0.17, 0.17, 0.32), loc=(0, -0.93, -0.06), bevel=0.02), IRON, metal=True)
    part(box((0.19, 0.19, 0.035), loc=(0, -0.93, -0.18)), GOLD, metal=True)
    part(box((0.19, 0.19, 0.035), loc=(0, -0.93, 0.06)), GOLD, metal=True)
    part(cyl(0.06, 0.16, loc=(0, -0.93, 0.18), r2=0.0, segs=6), STEEL, metal=True)
    part(ball(0.04, loc=(0, 0.36, 0)), IRON, metal=True)


# ---------------------------------------------------------------------------------------------
# Animations (character space: -Y forward, +X the character's left, Z up)
# ---------------------------------------------------------------------------------------------
X = (1, 0, 0)
FWD = (0, -1, 0)


def guard():
    return {
        'upperarm_r': ('aim', (-0.25, -0.35, -0.90)),
        'lowerarm_r': ('aim', (-0.05, -0.80, -0.35)),
        'upperarm_l': ('aim', (0.30, -0.62, -0.72)),
        'lowerarm_l': ('aim', (-0.45, -0.30, 0.84), X, FWD),
        'thigh_l': ('aim', (0.07, -0.04, -1)), 'thigh_r': ('aim', (-0.07, 0.03, -1)),
        'calf_l': ('aim', (0.02, 0.03, -1)), 'calf_r': ('aim', (-0.02, 0.05, -1)),
        'foot_l': euler(), 'foot_r': euler(),
    }


def relaxed():
    return {
        'upperarm_r': ('aim', (-0.14, 0.0, -1)), 'lowerarm_r': ('aim', (-0.05, -0.35, -0.94)),
        'upperarm_l': ('aim', (0.14, 0.0, -1)), 'lowerarm_l': ('aim', (0.05, -0.3, -0.95)),
        'foot_l': euler(), 'foot_r': euler(),
    }


def merged(base, **over):
    p = dict(base)
    p.update(over)
    return p


def idle(base):
    return [(0, base), (30, merged(base, pelvis_offset=(0, 0, -0.012), chest=euler(x=-3))), (60, base)]


def walk(base, swing_arms=False):
    def step(lead, trail):
        p = dict(base)
        p['thigh' + lead] = ('aim', (0, -0.45, -0.89))
        p['calf' + lead] = ('aim', (0, -0.2, -0.98))
        p['thigh' + trail] = ('aim', (0, 0.40, -0.92))
        p['calf' + trail] = ('aim', (0, 0.62, -0.78))
        p['foot' + trail] = euler(x=25)
        p['pelvis_offset'] = (0, 0, -0.025)
        p['spine'] = euler(z=6 if lead == '_l' else -6)
        if swing_arms:
            s = 1 if lead == '_l' else -1
            p['upperarm_l'] = ('aim', (0.1, 0.35 * s, -0.93))
            p['upperarm_r'] = ('aim', (-0.1, -0.35 * s, -0.93))
            p['lowerarm_l'] = ('aim', (0.05, 0.1 * s - 0.3, -0.95))
            p['lowerarm_r'] = ('aim', (-0.05, -0.1 * s - 0.3, -0.95))
        return p

    def passing(swing):
        p = dict(base)
        p['thigh' + swing] = ('aim', (0, -0.1, -1))
        p['calf' + swing] = ('aim', (0, 0.55, -0.84))
        p['foot' + swing] = euler(x=15)
        p['pelvis_offset'] = (0, 0, 0.02)
        return p
    return [(0, step('_l', '_r')), (8, passing('_r')), (16, step('_r', '_l')), (24, passing('_l')), (32, step('_l', '_r'))]


def attack(base):
    windup = merged(base, upperarm_r=('aim', (-0.35, 0.15, 0.92)), lowerarm_r=('aim', (-0.1, 0.75, 0.65)), chest=euler(z=-20))
    strike = merged(base, upperarm_r=('aim', (-0.15, -0.85, -0.5)), lowerarm_r=('aim', (0.25, -0.9, -0.35)),
                    chest=euler(z=20), pelvis_offset=(0, -0.06, -0.04))
    return [(0, base), (7, windup), (12, strike), (16, strike), (24, base)]


def bash(base):
    pull = merged(base, upperarm_l=('aim', (0.45, 0.1, -0.88)), lowerarm_l=('aim', (-0.3, -0.4, 0.86), X, FWD), chest=euler(z=10))
    hit = merged(base, upperarm_l=('aim', (0.15, -0.97, -0.15)), lowerarm_l=('aim', (-0.25, -0.35, 0.9), X, FWD),
                 chest=euler(z=-15), pelvis_offset=(0, -0.12, -0.03))
    return [(0, base), (5, pull), (9, hit), (12, hit), (18, base)]


def war_cry(base):
    up = merged(base, upperarm_r=('aim', (-0.45, -0.1, 0.89)), lowerarm_r=('aim', (-0.15, -0.15, 0.98)),
                upperarm_l=('aim', (0.5, -0.1, 0.86)), lowerarm_l=('aim', (0.2, -0.15, 0.97), X, FWD),
                chest=euler(x=-8), head=euler(x=-18), pelvis_offset=(0, 0, -0.04))
    return [(0, base), (8, up), (26, up), (36, base)]


def chop(base):
    raise_ = merged(base, upperarm_r=('aim', (-0.1, 0.1, 0.99)), lowerarm_r=('aim', (-0.05, 0.55, 0.83)),
                    upperarm_l=('aim', (0.1, -0.3, -0.95)), chest=euler(x=-5))
    hit = merged(base, upperarm_r=('aim', (-0.05, -0.8, -0.6)), lowerarm_r=('aim', (0, -0.6, -0.8)),
                 upperarm_l=('aim', (0.1, -0.3, -0.95)), chest=euler(x=20), pelvis_offset=(0, 0, -0.04))
    return [(0, raise_), (9, hit), (15, hit), (30, raise_)]


def death(base):
    stagger = merged(base, chest=euler(x=-15), pelvis_offset=(0, 0.05, -0.05),
                     upperarm_r=('aim', (-0.6, 0.2, -0.6)), upperarm_l=('aim', (0.6, 0.2, -0.6)))
    down = merged(base, root_rot=euler(x=-88), root_offset=(0, 0, 0.14), chest=euler(), head=euler(x=10),
                  upperarm_r=('aim', (-0.9, 0, -0.3)), lowerarm_r=('aim', (-0.8, -0.3, -0.5)),
                  upperarm_l=('aim', (0.9, 0, -0.3)), lowerarm_l=('aim', (0.8, -0.3, -0.5)),
                  thigh_l=('aim', (0.15, -0.2, -0.97)), calf_l=('aim', (0.1, 0.3, -0.95)))
    return [(0, base), (8, stagger), (22, down), (30, down)]
