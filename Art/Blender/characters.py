"""Characters: the Warlord hero (one body per faction age), the soldier (per age, three head
variants) and the worker (three head variants), with their skeletons and animations, plus the
Warlord's weapons and shields as separate static meshes.

Proportions, colours and age growth come from style.py (the art style guide in numbers).
Every variant of a character uses the same joints, so they share one skeleton and one set of
animations in Unreal."""
from mathutils import Vector

from artlib import *  # noqa: F401,F403 (modeling kit and palette)
import artlib as A


# ---------------------------------------------------------------------------------------------
# Skeleton
# ---------------------------------------------------------------------------------------------
def joints(role):
    """Key heights and widths of a humanoid in one of style.ROLES ('hero', 'troop', 'worker').
    B is the height up to the chin; the body landmarks are fractions of it (style.BODY)."""
    r = ROLES[role]
    H = r['H']
    hh = H / r['heads']
    B = H - hh
    j = {k: B * v for k, v in BODY.items()}
    j.update(r)
    j.update(head=B, top=H, H=H, hh=hh, B=B, s=B / 1.47, role=role)
    return j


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
            ('foot' + sfx, (s * hw, 0, j['ankle']), (s * hw, -j['B'] * 0.075 * j['feet'], H * 0.012), 'calf' + sfx, True),
        ]
    xr = -(sw + 0.012)
    bones += [
        # Attachment points for the hero's separate weapon and shield meshes.
        ('weapon_r', (xr, 0, j['grip']), (xr, -0.1, j['grip']), 'hand_r', False),
        # The shield's straps sit on the outside of the forearm, clear of the arm itself.
        ('shield_l', (sw + j['arm_r'] + 0.015, 0, (j['elbow'] + j['wrist']) / 2),
         (sw + j['arm_r'] + 0.115, 0, (j['elbow'] + j['wrist']) / 2), 'lowerarm_l', False),
    ]
    return bones


def arm_points(j, s):
    x0, x1 = s * j['sw'], s * (j['sw'] + 0.012)
    return Vector((x0, 0, j['shoulder'])), Vector((x1, 0, j['elbow'])), Vector((x1, 0, j['wrist'])), Vector((x1, 0, j['grip']))


def base_body(j, legs, boots, hands, arm_upper, arm_lower, boot_top=0.55,
              upper_team=False, upper_metal=False, lower_metal=False, boots_metal=False):
    """Legs, oversized boots, arms and oversized hands. Torso and head are per character."""
    H, B = j['H'], j['B']
    leg_r, arm_r = j['leg_r'], j['arm_r']
    foot_len = B * 0.13 * j['feet']
    hand = j['hands'] / 1.2
    for s, sfx in ((1, '_l'), (-1, '_r')):
        hip = Vector((s * j['hw'], 0, j['pelvis']))
        knee = Vector((s * j['hw'], 0, j['knee']))
        ankle = Vector((s * j['hw'], 0, j['ankle']))
        part(limb(hip + Vector((0, 0, 0.04)), knee, leg_r, leg_r * 0.85, segs=7), legs, 'thigh' + sfx)
        mid = knee.lerp(ankle, 1 - boot_top)
        part(limb(knee, mid, leg_r * 0.85, leg_r * 0.78, segs=7), legs, 'calf' + sfx)
        part(limb(mid + Vector((0, 0, 0.02)), ankle, leg_r * 1.0, leg_r * 0.9, segs=7), boots, 'calf' + sfx, metal=boots_metal)
        # Boxy boot, toe forward.
        part(box((leg_r * 2.0, foot_len, H * 0.05), loc=(s * j['hw'], -foot_len * 0.22, H * 0.025)), boots, 'foot' + sfx,
             metal=boots_metal)

        sh, el, wr, gr = arm_points(j, s)
        part(limb(sh + Vector((0, 0, 0.02)), el, arm_r, arm_r * 0.9, segs=6), arm_upper, 'upperarm' + sfx,
             team=upper_team, metal=upper_metal)
        part(limb(el, wr, arm_r * 0.9, arm_r * 0.8, segs=6), arm_lower, 'lowerarm' + sfx, metal=lower_metal)
        part(box((arm_r * 1.25 * hand, arm_r * 1.45 * hand, B * 0.07 * hand), loc=gr), hands, 'hand' + sfx)


def hip_width(j):
    return 2 * (j['hw'] + j['leg_r'] * 0.9)


def torso(j, depth, hips, belly, chest, wedge, team=(False, False, False), metal=(False, False, False),
          belly_wide=1.0):
    """Hips, belly and a wedge-shaped chest (top width = wedge x hip width). belly_wide > 1
    gives the worker's pear shape. Returns the hip width."""
    s, p = j['s'], j['pelvis']
    hw = hip_width(j)
    part(box((hw, depth, 0.22 * s), loc=(0, 0, p + 0.02 * s)), hips, 'pelvis', team=team[0], metal=metal[0])
    bh = j['chest'] - j['spine'] + 0.08 * s
    part(box((hw * belly_wide, depth * (0.95 + 0.1 * (belly_wide - 1)), bh), loc=(0, 0, (j['spine'] + j['chest']) / 2)),
         belly, 'spine', team=team[1], metal=metal[1])
    z0, z1 = j['chest'] - 0.05 * s, j['neck'] + 0.02 * s
    part(box((hw * 1.02, depth * 1.05, z1 - z0), loc=(0, 0, (z0 + z1) / 2), taper=(wedge / 1.02, 1.04)),
         chest, 'chest', team=team[2], metal=metal[2])
    return hw


def head(j, skin, hair, facial, facial_colour=None):
    """Chunky head: face block, brow, slit eyes, nose wedge, hair at the back, facial hair.
    Returns the face block's centre and size for hats and helmets."""
    hh = j['hh']
    fw, fd, fh = 0.82 * hh, 0.86 * hh, 0.80 * hh
    zc = j['head'] + fh / 2 + 0.02 * hh
    fc = facial_colour or hair
    part(limb((0, 0, j['neck'] - 0.02), (0, 0, j['head'] + 0.05), 0.24 * hh), skin, 'neck')
    part(box((fw, fd, fh), loc=(0, 0, zc)), skin, 'head')
    # A shallow brow: a deep one shades the whole eye line into a dark band from above.
    part(box((fw * 1.02, fd * 0.1, fh * 0.1), loc=(0, -fd / 2 + fd * 0.03, zc + fh * 0.19)), skin, 'head')
    for s in (1, -1):
        part(box((fw * 0.16, 0.012, fh * 0.05), loc=(s * fw * 0.22, -fd / 2 - 0.004, zc + fh * 0.08), bevel=0), LEATHER_DARK, 'head', jitter=0)
    part(box((fw * 0.2, fd * 0.2, fh * 0.26), loc=(0, -fd / 2 - fd * 0.07, zc - fh * 0.04), taper=(0.7, 0.6)), skin, 'head')
    part(box((fw * 1.04, fd * 0.3, fh * 0.55), loc=(0, fd * 0.37, zc + fh * 0.1)), hair, 'head')
    if facial == 'beard':
        part(box((fw * 1.05, fd * 0.45, fh * 0.42), loc=(0, -fd * 0.3, zc - fh * 0.33)), fc, 'head')
        part(box((fw * 0.56, fd * 0.32, fh * 0.32), loc=(0, -fd * 0.4, zc - fh * 0.62), taper=(1.4, 1.2)), fc, 'head')
        part(box((fw * 0.66, fd * 0.12, fh * 0.1), loc=(0, -fd / 2 - 0.012, zc - fh * 0.14)), fc, 'head')
    elif facial == 'moustache':
        part(box((fw * 0.66, fd * 0.12, fh * 0.1), loc=(0, -fd / 2 - 0.01, zc - fh * 0.2)), fc, 'head')
    elif facial == 'stubble':
        part(box((fw * 1.02, fd * 0.5, fh * 0.18), loc=(0, -fd * 0.22, zc - fh * 0.42)), fc, 'head')
    return {'zc': zc, 'fw': fw, 'fd': fd, 'fh': fh, 'top': zc + fh / 2}


def horns(h, k, bone='head'):
    """Bone horns curling up and forward, sized by k."""
    zc = h['zc']
    for s in (1, -1):
        a = Vector((s * 0.12 * k, 0.0, zc + 0.13 * k))
        b = Vector((s * 0.24 * k, -0.02 * k, zc + 0.19 * k))
        c = Vector((s * 0.28 * k, -0.07 * k, zc + 0.31 * k))
        part(limb(a, b, 0.045 * k, 0.032 * k), BONE, bone)
        part(limb(b, c, 0.032 * k, 0.006 * k), BONE, bone)


# ---------------------------------------------------------------------------------------------
# Characters
# ---------------------------------------------------------------------------------------------
def warlord(age=1):
    """Age 1 iron: leather jerkin, iron cap with horns, fur mantle, short cape.
    Age 2 steel: breastplate, horned helm with a crest, cape to the calves.
    Age 3 plate: full plate, closed helm with a tall crest, gold-edged cape to the ankles."""
    j = joints('hero')
    g = AGE_GROWTH[age]
    s, p, B = j['s'], j['pelvis'], j['B']
    base_body(j, legs=CLOTH_DARK, boots=STEEL if age == 3 else LEATHER_DARK, hands=LEATHER_DARK,
              arm_upper={1: LEATHER, 2: IRON, 3: STEEL}[age], arm_lower={1: LEATHER_DARK, 2: LEATHER, 3: STEEL}[age],
              boot_top=0.85, upper_metal=age >= 2, lower_metal=age == 3, boots_metal=age == 3)
    depth = 0.26 * s
    chest_c = {1: LEATHER, 2: STEEL, 3: STEEL}[age]
    belly_c = {1: LEATHER, 2: IRON, 3: STEEL}[age]
    hw = torso(j, depth, CLOTH_DARK, belly_c, chest_c, CHEST_WEDGE['hero'], metal=(False, age >= 2, age >= 2))
    trim = GOLD if age >= 2 else IRON
    # Belt, buckle, tabard front and back.
    part(box((hw * 1.08, depth * 1.12, 0.075 * s), loc=(0, 0, p + 0.12 * s)), LEATHER, 'pelvis')
    part(box((0.09 * s, 0.02, 0.07 * s), loc=(0, -depth * 0.58, p + 0.12 * s)), trim, 'pelvis', metal=True)
    part(box((hw * 0.62, 0.03, 0.42 * s), loc=(0, -depth / 2 - 0.02, p - 0.13 * s), taper=(1.1, 1)), TEAM, 'pelvis', team=True)
    part(box((hw * 0.7, 0.03, 0.38 * s), loc=(0, depth / 2 + 0.02, p - 0.11 * s), taper=(1.1, 1)), TEAM_DIM, 'pelvis', team=True)
    if age == 3:
        for side in (1, -1):  # plate tassets over the hips
            part(box((hw * 0.32, depth * 0.9, 0.2 * s), loc=(side * hw * 0.42, -0.02, p - 0.07 * s), rot=(0, side * 8, 0)),
                 STEEL, 'pelvis', metal=True)
    # Chest: the team mark, and trim for the metal ages.
    zt = j['chest'] + 0.12 * s
    part(box((0.13 * s, 0.02, 0.13 * s), loc=(0, -depth * 0.55 - 0.01, zt), rot=(0, 45, 0)), TEAM, 'chest', team=True)
    if age == 1:
        part(box((0.035, 0.02, 0.3 * s), loc=(0, -depth * 0.55, zt - 0.08 * s)), LEATHER_DARK, 'chest')
    else:
        part(box((0.2 * s, 0.02, 0.025 * s), loc=(0, -depth * 0.55, j['chest'] + 0.02 * s)), GOLD, 'chest', metal=True)
    if age == 3:
        part(box((hw * 1.05, depth * 1.08, 0.035 * s), loc=(0, 0, j['chest'] - 0.04 * s)), GOLD, 'chest', metal=True)
    # Shoulders: fur mantle (Age 1-2) or a plate gorget (Age 3).
    nz = j['neck'] - 0.01
    if age < 3:
        part(cyl(j['sw'] * (1.15 if age == 1 else 1.0), 0.11 * s, loc=(0, 0.02, nz), r2=j['sw'] * 0.72, segs=9), FUR, 'chest')
    else:
        part(cyl(j['sw'] * 0.8, 0.09 * s, loc=(0, 0.0, nz), r2=j['sw'] * 0.55, segs=9), STEEL, 'chest', metal=True)
        part(cyl(j['sw'] * 0.82, 0.03 * s, loc=(0, 0.0, nz - 0.045 * s), segs=9), GOLD, 'chest', metal=True)
    # Cape: short in Age 1, to the calves in Age 2, to the ankles in Age 3.
    cape_len = {1: nz - j['pelvis'] + 0.05, 2: nz - j['knee'] * 0.55, 3: nz - j['ankle'] * 1.6}[age]
    cape_w = j['sw'] * 1.6
    cz = nz - cape_len / 2
    part(box((cape_w, 0.04, cape_len), loc=(0, depth / 2 + 0.06, cz), rot=(-7, 0, 0), taper=(0.85, 1)), TEAM_DIM, 'chest', team=True)
    if age == 3:
        part(box((cape_w * 1.02, 0.05, 0.06), loc=(0, depth / 2 + 0.06 + cape_len * 0.06, nz - cape_len + 0.03), rot=(-7, 0, 0)),
             GOLD, 'chest', metal=True)
    # Head, beard and helm.
    h = head(j, SKIN, HAIR, 'beard', facial_colour=BEARD)
    zc, fw, fd, fh = h['zc'], h['fw'], h['fd'], h['fh']
    k = fw / 0.23 * g
    helm = IRON if age == 1 else STEEL
    if age == 3:
        # Closed helm: the face sits behind a visor with an eye slit; the beard spills below.
        part(box((fw * 1.1, fd * 1.1, fh * 0.78), loc=(0, 0.005, zc + fh * 0.14)), STEEL, 'head', metal=True)
        part(box((fw * 0.78, 0.012, fh * 0.06), loc=(0, -fd * 0.55 - 0.006, zc + fh * 0.12), bevel=0), DARK, 'head', jitter=0)
    part(box((fw * 1.12 * g, fd * 1.12 * g, fh * 0.32), loc=(0, 0.005, h['top'] - fh * 0.08)), helm, 'head', metal=True)
    part(hemi(fw * 0.6 * g, loc=(0, 0.005, h['top'] + fh * 0.05), scale=(1, 1.05, 0.75), segs=10, rings=3), helm, 'head', metal=True)
    if age >= 2:
        part(box((fw * 1.15 * g, fd * 1.15 * g, fh * 0.1), loc=(0, 0.005, h['top'] - fh * 0.2)), GOLD, 'head', metal=True)
    if age < 3:
        part(box((0.035 * s, 0.025, fh * 0.42), loc=(0, -fd * 0.58, zc + fh * 0.12)), helm, 'head', metal=True)
    horns(h, k)
    if age >= 2:
        crest_h = 0.16 * s if age == 2 else 0.30
        part(box((0.05 * s, fd * 1.0 * g, crest_h), loc=(0, 0.03, h['top'] + fh * 0.05 + fw * 0.6 * g * 0.6 + crest_h / 2 - 0.03)),
             TEAM, 'head', team=True)
    # Shoulder pads and elbow cops, growing with the age.
    pad = {1: (0.13, IRON), 2: (0.15, STEEL), 3: (0.15, STEEL)}[age]
    for side, sfx in ((1, '_l'), (-1, '_r')):
        sh, el, wr, gr = arm_points(j, side)
        r = pad[0] * s * g
        part(hemi(r, loc=sh + Vector((side * 0.02, 0, -0.02)), scale=(1.05, 1.0, 0.75), rot=(0, side * 25, 0), segs=8, rings=3),
             pad[1], 'upperarm' + sfx, metal=True)
        if age >= 2:
            part(box((r * 1.35, r * 1.45, 0.02), loc=sh + Vector((side * 0.04, 0, -0.05 * s)), rot=(0, side * 25, 0)),
                 GOLD, 'upperarm' + sfx, metal=True)
            part(ball(0.06 * s, loc=el + Vector((0, 0.03, 0))), STEEL, 'upperarm' + sfx, metal=True)
        if age == 3:
            kn = Vector((side * j['hw'], -j['leg_r'] * 0.8, j['knee']))
            part(ball(0.07 * s, loc=kn), STEEL, 'thigh' + sfx, metal=True)
    return j


def soldier(age=1, variant=0):
    """Age 1: padded team tunic, iron kettle helm, short sword, wooden round shield with an iron rim.
    Age 2: mail under the tunic, steel helm with a team plume, steel-rimmed shield with a team boss."""
    j = joints('troop')
    skin, hair, facial = HEAD_VARIANTS[variant]
    s, p = j['s'], j['pelvis']
    mail = age >= 2
    base_body(j, legs=CLOTH, boots=LEATHER_DARK, hands=skin, arm_upper=IRON if mail else CLOTH, arm_lower=skin,
              boot_top=0.55, upper_metal=mail)
    depth = 0.25
    if mail:
        hw = hip_width(j)
        part(box((hw * 1.1, depth * 1.06, 0.44), loc=(0, 0, p - 0.12), taper=(0.9, 0.9)), IRON, 'pelvis', metal=True)
    hw = torso(j, depth, TEAM, TEAM, TEAM, CHEST_WEDGE['troop'], team=(True, True, True))
    # Tunic skirt, belt, buckle, strap across the chest.
    part(box((hw * 1.08, depth * 1.04, 0.34), loc=(0, 0, p - 0.08), taper=(0.86, 0.9)), TEAM, 'pelvis', team=True)
    part(box((hw * 1.1, depth * 1.12, 0.06), loc=(0, 0, p + 0.1)), LEATHER, 'pelvis')
    part(box((0.05, 0.02, 0.05), loc=(0, -depth * 0.58, p + 0.1)), IRON, 'pelvis', metal=True)
    part(box((0.06, depth * 1.1, 0.48), loc=(0, 0, j['chest'] + 0.05), rot=(0, 38, 0)), LEATHER, 'chest')
    h = head(j, skin, hair, facial)
    fw, fd, fh = h['fw'], h['fd'], h['fh']
    # Kettle helm with a wide brim: the soldier's headline shape.
    helm = STEEL if mail else IRON
    part(cyl(fw * 0.95, 0.03, loc=(0, 0, h['top'] - fh * 0.08), segs=12), helm, 'head', metal=True)
    part(hemi(fw * 0.62, loc=(0, 0, h['top'] - fh * 0.08), scale=(1, 1.05, 0.95), segs=10, rings=3), helm, 'head', metal=True)
    if mail:
        top = h['top'] - fh * 0.08 + fw * 0.62 * 0.95
        part(cyl(0.05, 0.17, loc=(0, 0.03, top + 0.06), r2=0.015, rot=(-20, 0, 0), segs=6), TEAM, 'head', team=True)
    for side, sfx in ((1, '_l'), (-1, '_r')):
        sh, el, wr, gr = arm_points(j, side)
        part(hemi(0.11, loc=sh + Vector((side * 0.01, 0, -0.02)), scale=(1.1, 1.1, 0.7), rot=(0, side * 20, 0), segs=8, rings=2),
             IRON if mail else LEATHER, 'upperarm' + sfx, metal=mail)
        part(limb(el.lerp(wr, 0.15), el.lerp(wr, 0.85), j['arm_r'] * 1.0, j['arm_r'] * 0.92), LEATHER, 'lowerarm' + sfx)
    # Short sword in the right hand, round shield on the left forearm.
    gr = arm_points(j, -1)[3]
    sword_parts(gr, scale=0.9, bone='hand_r')
    sh, el, wr, _ = arm_points(j, 1)
    round_shield_parts(el.lerp(wr, 0.5) + Vector((j['arm_r'] + 0.012, 0, 0)), r=0.33, bone='lowerarm_l',
                       rim=STEEL if mail else IRON, boss_team=mail)
    return j


def worker(variant=0):
    """Pear-shaped, wide straw hat, team shirt and sleeves, pack on the back, hatchet in hand."""
    j = joints('worker')
    skin, hair, facial = HEAD_VARIANTS[variant]
    s, p = j['s'], j['pelvis']
    base_body(j, legs=CLOTH, boots=LEATHER, hands=skin, arm_upper=TEAM, arm_lower=skin, boot_top=0.4, upper_team=True)
    depth = 0.24
    hw = torso(j, depth, TEAM, TEAM, TEAM, 0.95, team=(True, True, True), belly_wide=1.18)
    part(box((hw * 1.2, depth * 1.2, 0.05), loc=(0, 0, p + 0.08)), LEATHER_DARK, 'pelvis')
    part(box((hw * 0.72, 0.025, 0.34), loc=(0, -depth * 0.62, p - 0.04), taper=(1.15, 1)), LEATHER, 'pelvis')
    part(box((0.09, 0.14, 0.12), loc=(hw * 0.62, 0.03, p - 0.02)), LEATHER, 'pelvis')
    # Pack and bedroll on the back.
    part(box((0.26, 0.16, 0.3), loc=(0, depth * 0.5 + 0.08, j['chest'])), LEATHER, 'chest')
    part(cyl(0.065, 0.34, loc=(0, depth * 0.5 + 0.08, j['chest'] + 0.2), rot=(0, 90, 0), segs=6), CLOTH_DARK, 'chest')
    h = head(j, skin, hair, facial)
    fw = h['fw']
    # Wide straw hat with a cone crown: the worker's headline shape.
    hz = h['top'] - h['fh'] * 0.05
    part(cyl(fw * 1.4, 0.025, loc=(0, 0, hz), segs=12), STRAW, 'head')
    part(cyl(fw * 0.62, 0.15, loc=(0, 0, hz + 0.085), r2=fw * 0.22, segs=10), STRAW, 'head')
    part(cyl(fw * 0.64, 0.035, loc=(0, 0, hz + 0.03), segs=10), TEAM, 'head', team=True)
    # Hatchet in the right hand: handle forward, edge down.
    gr = arm_points(j, -1)[3]
    k = j['weapon']
    part(limb(gr + Vector((0, 0.08, 0)), gr + Vector((0, -0.40 * k, 0)), 0.02), WOOD, 'hand_r')
    blade = [(-0.30 * k, 0.02), (-0.36 * k, 0.02), (-0.40 * k, -0.13 * k), (-0.27 * k, -0.13 * k)]
    part(prism(blade, 0.024, axis='X', loc=gr), IRON, 'hand_r', metal=True)
    return j


# Every mesh of a character, by name suffix. The first entry also gets the animations.
VARIANTS = {
    'Warlord': [('', lambda: warlord(1)), ('_A2', lambda: warlord(2)), ('_A3', lambda: warlord(3))],
    'Soldier': [(('_A2' if age == 2 else '') + ('_V%d' % (v + 1) if v else ''), (lambda a=age, vv=v: soldier(a, vv)))
                for age in (1, 2) for v in range(len(HEAD_VARIANTS))],
    'Worker': [(('_V%d' % (v + 1) if v else ''), (lambda vv=v: worker(vv))) for v in range(len(HEAD_VARIANTS))],
}


# ---------------------------------------------------------------------------------------------
# Weapons and shields. Origin = the grip (weapon_r bone) or the forearm mount (shield_l bone).
# Rest pose: the hand hangs down; the weapon points forward (-Y) with its edge down (-Z).
# Sizes follow the guide: sword 1.0 m, round shield 0.75 m, axe 0.9 m haft with a 0.35 m head,
# kite shield 0.95 m tall, warhammer 1.35 m with a 0.35 m head.
# ---------------------------------------------------------------------------------------------
def sword_parts(o=Vector((0, 0, 0)), scale=0.95, bone=None):
    o = Vector(o)
    s = scale
    part(limb(o + Vector((0, 0.09 * s, 0)), o + Vector((0, -0.06 * s, 0)), 0.021 * s), LEATHER_DARK, bone)
    part(ball(0.036 * s, loc=o + Vector((0, 0.11 * s, 0))), GOLD, bone, metal=True)
    part(box((0.045 * s, 0.045 * s, 0.25 * s), loc=o + Vector((0, -0.075 * s, 0))), GOLD, bone, metal=True)
    blade = [(-0.10 * s, -0.036 * s), (-0.86 * s, -0.036 * s), (-0.97 * s, 0), (-0.86 * s, 0.036 * s), (-0.10 * s, 0.036 * s)]
    part(prism(blade, 0.018 * s, axis='X', loc=o), STEEL, bone, metal=True, jitter=0.02)


def round_shield_parts(o=Vector((0, 0, 0)), r=0.375, bone=None, rim=IRON, boss_team=False):
    o = Vector(o)
    part(cyl(r, 0.045, loc=o, rot=(0, 90, 0), segs=14), rim, bone, metal=True)
    part(cyl(r * 0.9, 0.012, loc=o + Vector((0.026, 0, 0)), rot=(0, 90, 0), segs=14), TEAM, bone, team=True)
    if boss_team:
        part(cyl(r * 0.36, 0.014, loc=o + Vector((0.034, 0, 0)), rot=(0, 90, 0), segs=10), TEAM_DIM, bone, team=True)
    part(hemi(r * 0.25, loc=o + Vector((0.03, 0, 0)), rot=(0, 90, 0), segs=10, rings=2), STEEL, bone, metal=True)
    part(cyl(r * 0.88, 0.02, loc=o + Vector((-0.025, 0, 0)), rot=(0, 90, 0), segs=14), WOOD, bone)


def kite_shield_parts(o=Vector((0, 0, 0)), bone=None):
    o = Vector(o)
    # Long axis along the forearm (Z at rest); the wide end is at the hand (-Z).
    outline = [(-0.28, -0.35), (0.28, -0.35), (0.25, 0.06), (0.0, 0.60), (-0.25, 0.06)]
    inner = [(u * 0.88, v * 0.88 + 0.01) for u, v in outline]
    part(prism(outline, 0.045, axis='X', loc=o + Vector((0.01, 0, 0.04))), IRON, bone, metal=True)
    part(prism(inner, 0.012, axis='X', loc=o + Vector((0.036, 0, 0.04))), TEAM, bone, team=True)
    part(box((0.012, 0.09, 0.09), loc=o + Vector((0.045, 0, -0.04)), rot=(45, 0, 0), bevel=0), GOLD, bone, metal=True)
    part(box((0.012, 0.04, 0.5), loc=o + Vector((0.043, 0, 0.06)), bevel=0), GOLD, bone, metal=True)


def axe_parts():
    part(limb((0, 0.16, 0), (0, -0.74, 0), 0.025), WOOD)
    part(limb((0, 0.14, 0), (0, -0.03, 0), 0.029), LEATHER_DARK)
    # Bearded head, 0.35 m from heel to toe.
    part(prism([(-0.58, 0.05), (-0.50, -0.26), (-0.85, -0.30), (-0.70, 0.05)], 0.032, axis='X'), STEEL, metal=True)
    part(prism([(-0.62, 0.045), (-0.66, 0.045), (-0.64, 0.19)], 0.028, axis='X'), STEEL, metal=True)
    part(cyl(0.034, 0.03, loc=(0, -0.56, 0), rot=(90, 0, 0)), IRON, metal=True)
    part(cyl(0.034, 0.03, loc=(0, -0.73, 0), rot=(90, 0, 0)), IRON, metal=True)


def warhammer_parts():
    part(limb((0, 0.34, 0), (0, -1.0, 0), 0.03), WOOD)
    part(limb((0, 0.30, 0), (0, 0.08, 0), 0.034), LEATHER_DARK)
    part(limb((0, 0.03, 0), (0, -0.12, 0), 0.034), LEATHER_DARK)
    part(box((0.2, 0.2, 0.35), loc=(0, -0.95, -0.06)), IRON, metal=True)
    part(box((0.22, 0.22, 0.04), loc=(0, -0.95, -0.2)), GOLD, metal=True)
    part(box((0.22, 0.22, 0.04), loc=(0, -0.95, 0.08)), GOLD, metal=True)
    part(cyl(0.07, 0.18, loc=(0, -0.95, 0.21), r2=0.0, segs=6), STEEL, metal=True)
    part(ball(0.045, loc=(0, 0.36, 0)), IRON, metal=True)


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
