"""Layout of the V1 play-test map "Three Holds", in metres. Plain Python, no engine or Blender.

The terrain model (Art/Blender/environment.py) and the level (Art/Unreal/build_map.py) both read
this file, so the painted roads and the placed actors always agree.

Fairness comes from symmetry. One 120 degree sector is laid out, itself mirrored about the line from
the centre through the base, and copied three times. So every base sees the same map, and is as far
from the AI as from the other player: single-player uses two holds and leaves the third empty, two
players use all three.

Axes are Unreal's (X forward, Y right). Angles are degrees from +X. Run this file to check the
layout; it exits 1 when a rule below is broken.
"""
import math
import sys

BASE_RADIUS = 80.0        # centre of the map to each hold
RUIN_RADIUS = 82.0        # centre to the three ruins between the holds
PLAY_RADIUS = 118.0       # the hills start here
EDGE_RADIUS = 200.0       # the terrain mesh ends here, out of every camera's view

# Hold name -> angle. The player starts are tagged for AHeroRTSGameMode::FindPlayerBase.
HOLDS = {'Player1': 180.0, 'Enemy': 60.0, 'Player2': 300.0}

# The raised ring in the middle, the hardest of the guarded spots where gear drops.
CENTRE_MOUND_HEIGHT = 2.0
CENTRE_MOUND_FLAT = 11.0
CENTRE_MOUND_FOOT = 20.0
SHRINE_RADIUS = 36.0      # one light spot in front of each hold

WOOD_PER_TREE = 400
STONE_PER_ROCK = 400

ROAD_HALF_WIDTH = 2.6
FLAT_BASE_RADIUS = 34.0   # dead level ground around each hold


def polar(r, deg):
    a = math.radians(deg)
    return (r * math.cos(a), r * math.sin(a))


def dist(a, b):
    return math.hypot(a[0] - b[0], a[1] - b[1])


def segment_distance(p, a, b):
    dx, dy = b[0] - a[0], b[1] - a[1]
    t = max(0.0, min(1.0, ((p[0] - a[0]) * dx + (p[1] - a[1]) * dy) / (dx * dx + dy * dy)))
    return math.hypot(p[0] - a[0] - t * dx, p[1] - a[1] - t * dy)


def at_hold(angle, out, side):
    """A point relative to the hold at `angle`: `out` metres further from the centre, `side`
    metres sideways."""
    a = math.radians(angle)
    r = BASE_RADIUS + out
    return (r * math.cos(a) - side * math.sin(a), r * math.sin(a) + side * math.cos(a))


def mirrored(points):
    """Adds the mirror image of every (out, side) point that is not on the axis."""
    result = []
    for out, side in points:
        result.append((out, side))
        if abs(side) > 1e-6:
            result.append((out, -side))
    return result


# One hold's own resources: a wood behind it (away from the centre), stone to both sides.
HOLD_TREES = mirrored([(23, 2.2), (23, 6.6), (23, 11.0), (27, 4.4), (27, 8.8), (27, 0),
                       (31, 2.2), (31, 6.6), (19.5, 13.6)])
HOLD_STONES = mirrored([(10, 17), (14, 18.5), (5.5, 18.5), (10, 21.5)])
# A reserve on each side of the hold, by the hills, for matches that run long: (radius, angle).
RESERVE_TREES = [(108, 28), (112, 30), (108, 32), (104, 29.0), (104, 31.0)]
RESERVE_STONES = [(98, 28.6), (98, 31.4)]

# Rock outcrops: they block the way and the view between the roads. (radius, angle, yaw, length).
OUTCROPS = [(59, 38, 80, 12.0), (24, 60, 90, 8.0)]


def build():
    """Everything in the level, as a dict of lists."""
    m = {'holds': {}, 'trees': [], 'stones': [], 'spots': [], 'outcrops': [], 'dummies': [], 'roads': []}
    for name, angle in HOLDS.items():
        m['holds'][name] = {'at': polar(BASE_RADIUS, angle), 'yaw': angle + 180.0, 'angle': angle}
        for out, side in HOLD_TREES:
            m['trees'].append(at_hold(angle, out, side))
        for out, side in HOLD_STONES:
            m['stones'].append(at_hold(angle, out, side))
        for s in (1, -1):
            for r, a in RESERVE_TREES:
                m['trees'].append(polar(r, angle + s * a))
            for r, a in RESERVE_STONES:
                m['stones'].append(polar(r, angle + s * a))
            r, a, yaw, length = OUTCROPS[0]
            m['outcrops'].append({'at': polar(r, angle + s * a), 'yaw': angle + s * yaw, 'length': length})
        # On the line halfway between two holds, so one per hold covers all three gaps.
        r, a, yaw, length = OUTCROPS[1]
        m['outcrops'].append({'at': polar(r, angle + a), 'yaw': angle + a + yaw, 'length': length})
        # A light spot in front of the hold, and a ruin in the gap opposite.
        m['spots'].append({'name': 'Shrine', 'at': polar(SHRINE_RADIUS, angle), 'yaw': angle, 'tag': 'GearSpotHome'})
        gap = angle + 60.0
        m['spots'].append({'name': 'Ruin', 'at': polar(RUIN_RADIUS, gap), 'yaw': gap + 180.0, 'tag': None})
        if name != 'Enemy':
            for side in (-3.0, 0.0, 3.0):
                m['dummies'].append({'at': at_hold(angle, -21.0, side), 'yaw': angle})
    m['spots'].append({'name': 'OldRing', 'at': (0.0, 0.0), 'yaw': HOLDS['Player1'], 'tag': 'GearSpotHard'})

    holds = [h['at'] for h in m['holds'].values()]
    for i, a in enumerate(holds):
        for b in holds[i + 1:]:
            m['roads'].append((a, b))           # the straight war roads that attack waves take
    for angle in HOLDS.values():
        m['roads'].append((polar(BASE_RADIUS, angle), polar(CENTRE_MOUND_FLAT * 0.6, angle)))
        gap = angle + 60.0
        m['roads'].append((polar(BASE_RADIUS * 0.5, gap), polar(RUIN_RADIUS, gap)))
    return m


def height(x, y):
    """Ground height. Level at the holds, spots and stone; a mound in the middle; soft rolls
    elsewhere. Folded into one mirrored sector first, so every side gets the same hills."""
    r = math.hypot(x, y)
    a = math.degrees(math.atan2(y, x)) - HOLDS['Player1']
    a = abs((a + 60.0) % 120.0 - 60.0)          # 0 at a hold, 60 in the gap
    fx, fy = polar(r, a)
    z = 0.0
    if r < CENTRE_MOUND_FOOT:
        t = min(1.0, (CENTRE_MOUND_FOOT - r) / (CENTRE_MOUND_FOOT - CENTRE_MOUND_FLAT))
        z += CENTRE_MOUND_HEIGHT * t * t * (3 - 2 * t)
    roll = 0.45 * math.sin(fx * 0.13 + 0.7) * math.sin(fy * 0.11 + 0.4)
    keep = 1.0
    for px, py, flat in ((BASE_RADIUS, 0.0, FLAT_BASE_RADIUS), (SHRINE_RADIUS, 0.0, 8.0),
                         (*polar(RUIN_RADIUS, 60.0), 9.0), (0.0, 0.0, CENTRE_MOUND_FOOT)):
        keep *= max(0.0, min(1.0, (dist((fx, fy), (px, py)) - flat) / 8.0))
    return z + roll * keep


def check():
    """Problems with the layout, as text; empty when it is sound."""
    m, bad = build(), []
    holds = [h['at'] for h in m['holds'].values()]
    gaps = [dist(a, b) for i, a in enumerate(holds) for b in holds[i + 1:]]
    if max(gaps) - min(gaps) > 0.01:
        bad.append('holds are not equally far apart: %s' % gaps)
    nodes = m['trees'] + m['stones']
    for kind in ('trees', 'stones'):
        for reach in (40.0, 65.0, 90.0):
            counts = {n: sum(dist(p, h['at']) < reach for p in m[kind]) for n, h in m['holds'].items()}
            if len(set(counts.values())) != 1:
                bad.append('%s within %.0f m differ: %s' % (kind, reach, counts))
    war_roads = m['roads'][:3]
    for s in m['spots']:
        near = min(dist(s['at'], h) for h in holds)
        node = min(dist(s['at'], n) for n in nodes)
        road = min(segment_distance(s['at'], *w) for w in war_roads)
        rock = min(dist(s['at'], o['at']) - o['length'] / 2 for o in m['outcrops'])
        if near < 25 or node < 25 or road < 20 or rock < 6:
            bad.append('spot %s: hold %.1f node %.1f war road %.1f outcrop %.1f' % (s['name'], near, node, road, rock))
    for o in m['outcrops']:
        for w in m['roads']:
            clear = segment_distance(o['at'], *w) - o['length'] / 2
            if clear < 4:
                bad.append('outcrop at %.0f,%.0f is %.1f m from a road' % (*o['at'], clear))
    for i, a in enumerate(nodes):
        if math.hypot(*a) > PLAY_RADIUS - 2:
            bad.append('node outside the play area: %.1f,%.1f' % a)
        for b in nodes[i + 1:]:
            if dist(a, b) < 3.6:
                bad.append('nodes %.1f m apart at %.1f,%.1f' % (dist(a, b), *a))
        # Room for a town hall, barracks and tower at the hold.
        if min(dist(a, h) for h in holds) < 17:
            bad.append('node inside a hold: %.1f,%.1f' % a)
    return bad


def summary():
    m = build()
    hold = m['holds']['Player1']['at']
    near = lambda pts: sum(dist(p, hold) < 40 for p in pts)
    return '%d trees, %d stones, %d spots, %d outcrops; each hold starts with %d wood and %d stone; holds %.1f m apart' % (
        len(m['trees']), len(m['stones']), len(m['spots']), len(m['outcrops']),
        near(m['trees']) * WOOD_PER_TREE, near(m['stones']) * STONE_PER_ROCK, dist(hold, m['holds']['Player2']['at']))


if __name__ == '__main__':
    problems = check()
    print(summary())
    for s in build()['spots']:
        print('%-8s x=%6.0f y=%6.0f yaw=%4.0f %s' % (s['name'], s['at'][0] * 100, s['at'][1] * 100, s['yaw'] % 360, s['tag'] or ''))
    for p in problems:
        print('PROBLEM', p)
    sys.exit(1 if problems else 0)
