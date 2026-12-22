"""Builds the V1 level, /Game/Maps/ThreeHolds, from Art/Map/layout.py. Runs inside the editor:
    scripts/cloud/build-map.sh
The level is overwritten, so change the layout or this script rather than the .umap."""
import os
import sys

import unreal

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, '..', 'Map'))
import layout  # noqa: E402

LEVEL = '/Game/Maps/ThreeHolds'
MESHES = '/Game/Art/Environment/'

problems = layout.check()
if problems:
    raise RuntimeError('Layout is not sound: ' + '; '.join(problems))


def log(msg):
    unreal.log_warning('HEROMAP| ' + msg)


levels = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
if unreal.EditorAssetLibrary.does_asset_exist(LEVEL):
    unreal.EditorAssetLibrary.delete_asset(LEVEL)
if not levels.new_level(LEVEL, False):
    raise RuntimeError('Could not create ' + LEVEL)


def spawn(cls, at=(0.0, 0.0), z=0.0, yaw=0.0, label=None, folder=None, tags=(), pitch=0.0):
    """at in layout metres; z in metres."""
    a = actors.spawn_actor_from_class(cls, unreal.Vector(at[0] * 100, at[1] * 100, z * 100),
                                      unreal.Rotator(roll=0.0, pitch=pitch, yaw=yaw))
    if not a:
        raise RuntimeError('Could not spawn %s' % cls)
    if label:
        a.set_actor_label(label)
    if folder:
        a.set_folder_path(folder)
    if tags:
        a.set_editor_property('tags', [unreal.Name(t) for t in tags])
    return a


def scenery(mesh, at=(0.0, 0.0), z=0.0, yaw=0.0, label=None, collide=True):
    a = spawn(unreal.StaticMeshActor, at, z, yaw, label or mesh, 'Scenery')
    c = a.static_mesh_component
    asset = unreal.load_asset(MESHES + mesh)
    if not asset:
        raise RuntimeError('Missing mesh ' + mesh)
    c.set_static_mesh(asset)
    c.set_collision_profile_name('BlockAll' if collide else 'NoCollision')
    c.set_editor_property('can_ever_affect_navigation', collide)
    # Rocks are hollow shells to the navmesh; fill them so nobody plans a path inside one.
    c.set_editor_property('fill_collision_underneath_for_navmesh', collide and mesh != 'SM_Ground')
    return a


m = layout.build()

# --- Ground and scenery ---
scenery('SM_Ground')
scenery('SM_Backdrop', collide=False)
scenery('SM_OldRing', z=layout.CENTRE_MOUND_HEIGHT)
for i, o in enumerate(m['outcrops']):
    mesh = 'SM_Outcrop_Long' if o['length'] == layout.OUTCROPS[0][3] else 'SM_Outcrop_Short'
    scenery(mesh, o['at'], layout.height(*o['at']) - 0.3, o['yaw'], 'Outcrop_%02d' % i)

# --- Guarded spots: a marker on open ground, with its landmark behind it ---
for i, s in enumerate(m['spots']):
    x, y = s['at']
    spawn(unreal.TargetPoint, s['at'], layout.height(x, y), s['yaw'], 'GearSpot_%d_%s' % (i, s['name']), 'Spots',
          ['GearSpot'] + ([s['tag']] if s['tag'] else []))
    # The marker faces the way in, so "behind" is the other way.
    back = layout.polar(5.5 if s['name'] == 'Shrine' else 2.4, s['yaw'] + 180.0)
    behind = (x + back[0], y + back[1])
    if s['name'] in ('Shrine', 'Ruin'):
        scenery('SM_' + s['name'], behind, layout.height(*behind), s['yaw'], '%s_%d' % (s['name'], i))

# --- Holds, dummies and resources ---
for name, h in m['holds'].items():
    if name == 'Enemy':
        spawn(unreal.TargetPoint, h['at'], 0.0, h['yaw'], 'EnemyBase', 'Holds', ['EnemyBase'])
    else:
        start = spawn(unreal.PlayerStart, h['at'], 1.0, h['yaw'], 'Start_' + name, 'Holds')
        start.set_editor_property('player_start_tag', name)
for i, d in enumerate(m['dummies']):
    spawn(unreal.TargetPoint, d['at'], 0.0, d['yaw'], 'TrainingDummy_%d' % i, 'Holds', ['TrainingDummy'])
for kind, points, res, amount in (('Tree', m['trees'], unreal.HeroResource.WOOD, layout.WOOD_PER_TREE),
                                  ('Stone', m['stones'], unreal.HeroResource.STONE, layout.STONE_PER_ROCK)):
    for i, p in enumerate(points):
        n = spawn(unreal.ResourceNode, p, layout.height(*p), 0.0, '%s_%03d' % (kind, i), 'Resources')
        n.set_editor_property('resource_type', res)
        n.set_editor_property('starting_amount', amount)

# --- Map facts, and an unseen wall round the hills so nobody jumps out ---
info = spawn(unreal.HeroMapInfo, label='MapInfo')
info.set_editor_property('play_radius', layout.PLAY_RADIUS * 100)
info.set_editor_property('display_name', unreal.Text('Three Holds'))
cube = unreal.load_asset('/Engine/BasicShapes/Cube')
SIDES = 36
for i in range(SIDES):
    ang = 360.0 * i / SIDES
    r = layout.PLAY_RADIUS + 5.0
    w = spawn(unreal.StaticMeshActor, layout.polar(r, ang), 15.0, ang, 'Wall_%02d' % i, 'Bounds')
    w.set_actor_scale3d(unreal.Vector(1.0, 2 * r * 3.14159 / SIDES + 1.0, 40.0))
    c = w.static_mesh_component
    c.set_static_mesh(cube)
    c.set_collision_profile_name('InvisibleWall')
    c.set_editor_property('can_ever_affect_navigation', False)
    c.set_editor_property('cast_shadow', False)
    w.set_actor_hidden_in_game(True)

# --- Light: a low, warm sun with a cool sky, all dynamic ---
sun = spawn(unreal.DirectionalLight, z=30.0, yaw=-38.0, pitch=-47.0, label='Sun', folder='Light')
s = sun.get_component_by_class(unreal.DirectionalLightComponent)
s.set_mobility(unreal.ComponentMobility.MOVABLE)
s.set_editor_property('intensity', 7.0)
s.set_editor_property('light_color', unreal.Color(r=255, g=238, b=214, a=255))
s.set_editor_property('atmosphere_sun_light', True)
s.set_editor_property('dynamic_shadow_distance_movable_light', 12000.0)
spawn(unreal.SkyAtmosphere, label='Sky', folder='Light')
sky = spawn(unreal.SkyLight, z=20.0, label='SkyLight', folder='Light')
k = sky.get_component_by_class(unreal.SkyLightComponent)
k.set_mobility(unreal.ComponentMobility.MOVABLE)
k.set_editor_property('real_time_capture', True)
k.set_editor_property('intensity', 1.2)
fog = spawn(unreal.ExponentialHeightFog, label='Haze', folder='Light')
f = fog.get_component_by_class(unreal.ExponentialHeightFogComponent)
f.set_editor_property('fog_density', 0.006)
f.set_editor_property('fog_height_falloff', 0.12)
f.set_editor_property('start_distance', 7000.0)      # past the command camera's furthest zoom

# --- Navigation: the game builds the navmesh inside this box (Config/DefaultEngine.ini) ---
nav = spawn(unreal.NavMeshBoundsVolume, z=2.0, label='NavBounds', folder='Bounds')
_, extent = nav.get_actor_bounds(False)
half = unreal.Vector((layout.PLAY_RADIUS + 2) * 100, (layout.PLAY_RADIUS + 2) * 100, 700.0)
nav.set_actor_scale3d(unreal.Vector(half.x / extent.x, half.y / extent.y, half.z / extent.z))
_, extent = nav.get_actor_bounds(False)
log('nav bounds half size %s' % extent)

if not levels.save_current_level():
    raise RuntimeError('Could not save ' + LEVEL)
log(layout.summary())
log('MAP OK')
