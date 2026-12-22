"""Builds every model and animation and exports FBX files for Unreal.

Usage (no Blender UI needed; `pip install bpy` gives Blender as a Python module):
    python Art/Blender/build_art.py [out_dir] [--preview]
out_dir defaults to Art/Export. --preview also renders PNG previews with Cycles on the CPU.
Then run scripts/cloud/import-art.sh to bring the FBX files into Content/Art.
"""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

import bpy  # noqa: E402
from mathutils import Vector  # noqa: E402

import artlib as A  # noqa: E402
import buildings as B  # noqa: E402
import characters as C  # noqa: E402
import environment as E  # noqa: E402
import gear as G  # noqa: E402
import style  # noqa: E402

args = [a for a in sys.argv[1:] if not a.startswith('--')]
OUT = os.path.abspath(args[0] if args else os.path.join(HERE, '..', 'Export'))
PREVIEW = '--preview' in sys.argv
os.makedirs(OUT, exist_ok=True)

CHARACTERS = {
    # name: (base pose, {animation: keys}). Meshes come from C.VARIANTS[name].
    'Warlord': (C.guard, lambda b: {
        'Idle': C.idle(b), 'Walk': C.walk(b), 'Attack': C.attack(b), 'Bash': C.bash(b),
        'WarCry': C.war_cry(b), 'Death': C.death(b)}),
    'Soldier': (C.guard, lambda b: {
        'Idle': C.idle(b), 'Walk': C.walk(b), 'Attack': C.attack(b), 'Death': C.death(b)}),
    'Worker': (C.relaxed, lambda b: {
        'Idle': C.idle(b), 'Walk': C.walk(b, swing_arms=True), 'Work': C.chop(b), 'Death': C.death(b)}),
}

BUILDINGS = ('SM_TownHall', 'SM_Barracks', 'SM_Tower')
STATIC = {
    'SM_IronSword': C.sword_parts,
    'SM_RoundShield': C.round_shield_parts,
    'SM_SteelAxe': C.axe_parts,
    'SM_KiteShield': C.kite_shield_parts,
    'SM_Warhammer': C.warhammer_parts,
    'SM_TownHall': B.town_hall,
    'SM_Barracks': B.barracks,
    'SM_Tower': B.tower,
    **E.ENVIRONMENT,
    **G.STATIC,
}


# ---------------------------------------------------------------------------------------------
# Preview rendering (optional)
# ---------------------------------------------------------------------------------------------
def preview(path, target_height, frame_pose=None, dist=2.6, yaw_deg=35, team=None):
    import math
    scene = bpy.context.scene
    scene.render.engine = 'CYCLES'
    scene.cycles.device = 'CPU'
    scene.cycles.samples = 24
    scene.render.resolution_x = 640
    scene.render.resolution_y = 640
    scene.render.filepath = path
    team = team or [c ** 2.2 for c in style.TEAM_COLOURS[0]]  # linear, as Unreal tints
    for mat, tint in ((A.MAT_ART, None), (A.MAT_TEAM, team)):
        mat.use_nodes = True
        nt = mat.node_tree
        bsdf = nt.nodes.get('Principled BSDF')
        attr = nt.nodes.new('ShaderNodeVertexColor')
        attr.layer_name = 'Col'
        if tint:
            mix = nt.nodes.new('ShaderNodeMix')
            mix.data_type = 'RGBA'
            mix.blend_type = 'MULTIPLY'
            mix.inputs['Factor'].default_value = 1.0
            nt.links.new(attr.outputs['Color'], mix.inputs[6])
            mix.inputs[7].default_value = (*team, 1)
            nt.links.new(mix.outputs[2], bsdf.inputs['Base Color'])
        else:
            nt.links.new(attr.outputs['Color'], bsdf.inputs['Base Color'])
            inv = nt.nodes.new('ShaderNodeMath')
            inv.operation = 'SUBTRACT'
            inv.inputs[0].default_value = 1.0
            nt.links.new(attr.outputs['Alpha'], inv.inputs[1])
            nt.links.new(inv.outputs[0], bsdf.inputs['Metallic'])
        bsdf.inputs['Roughness'].default_value = 0.6
    world = bpy.data.worlds.new('W') if not scene.world else scene.world
    scene.world = world
    world.use_nodes = True
    world.node_tree.nodes['Background'].inputs[0].default_value = (0.55, 0.65, 0.8, 1)
    world.node_tree.nodes['Background'].inputs[1].default_value = 0.8
    sun_data = bpy.data.lights.new('Sun', 'SUN')
    sun_data.energy = 3.5
    sun = bpy.data.objects.new('Sun', sun_data)
    sun.rotation_euler = (math.radians(50), 0, math.radians(-30))
    scene.collection.objects.link(sun)
    ground = A.part(A.box((40, 40, 0.02), loc=(0, 0, -0.01)), (0.35, 0.42, 0.25))
    ground.name = 'PreviewGround'
    cam_data = bpy.data.cameras.new('Cam')
    cam = bpy.data.objects.new('Cam', cam_data)
    scene.collection.objects.link(cam)
    yaw = math.radians(yaw_deg)
    target = Vector((0, 0, target_height * 0.5))
    cam.location = target + Vector((math.sin(yaw) * dist, -math.cos(yaw) * dist, target_height * 0.35))
    cam.rotation_euler = (target - cam.location).to_track_quat('-Z', 'Y').to_euler()
    scene.camera = cam
    bpy.ops.render.render(write_still=True)
    for ob in (sun, ground, cam):
        bpy.data.objects.remove(ob)


OVER_BUDGET = []


def check_budget(name, ob):
    """Counts the triangles of an exported mesh and records it when over style.BUDGETS."""
    tris = sum(len(p.vertices) - 2 for p in ob.data.polygons)
    limit = style.budget_for(name)
    over = limit is not None and tris > limit
    print('tris %s %d / %s%s' % (name, tris, limit, '  OVER BUDGET' if over else ''))
    if over:
        OVER_BUDGET.append(name)


def build_character(name, base, anims):
    for index, (suffix, builder) in enumerate(C.VARIANTS[name]):
        A.reset()
        j = builder()
        mesh_name = 'SK_' + name + suffix
        mesh = A.join(mesh_name)
        check_budget(mesh_name, mesh)
        arm = A.make_armature(C.skeleton(j))
        A.skin(mesh, arm)
        A.export_fbx(os.path.join(OUT, mesh_name + '.fbx'), [arm, mesh])
        if index == 0:
            # Every variant has the same joints, so the animations are made once, on the first.
            for anim, keys in anims(base()).items():
                A.key_action(arm, 'A_%s_%s' % (name, anim), keys)
                A.export_fbx(os.path.join(OUT, 'A_%s_%s.fbx' % (name, anim)), [arm], anim=True, mesh=False)
                if PREVIEW and anim in ('Idle', 'Attack', 'Work', 'WarCry'):
                    frame = {'Idle': 0, 'Attack': 12, 'Work': 0, 'WarCry': 8}[anim]
                    bpy.context.scene.frame_set(frame)
                    preview(os.path.join(OUT, 'preview_%s_%s.png' % (name, anim)), j['H'], dist=j['H'] * 1.6)
        elif PREVIEW:
            preview(os.path.join(OUT, 'preview_%s.png' % mesh_name), j['H'], dist=j['H'] * 1.6)
        print('built', mesh_name)


def build_static(name, fn):
    A.reset(style.BUILDING_BEVEL if name in BUILDINGS else None)
    fn()
    ob = A.join(name)
    check_budget(name, ob)
    A.export_fbx(os.path.join(OUT, name + '.fbx'), [ob])
    if PREVIEW:
        dims = ob.dimensions
        h = max(dims.z, 0.5)
        d = max(dims.x, dims.y, dims.z) * 1.7 + 0.5
        preview(os.path.join(OUT, 'preview_%s.png' % name), h, dist=d, yaw_deg=125 if name in BUILDINGS else 60)
    print('built', name)


# ART_ONLY: comma-separated parts of asset names; only matching assets are built. The name
# Environment stands for the whole world set.
only = [n for n in os.environ.get('ART_ONLY', '').split(',') if n]
for n, (base, anims) in CHARACTERS.items():
    if not only or any(o in n for o in only):
        build_character(n, base, anims)
for n, fn in STATIC.items():
    if not only or any(o in n for o in only) or ('Environment' in only and n in E.ENVIRONMENT):
        build_static(n, fn)
if OVER_BUDGET:
    print('ART BUILD FAILED: over the triangle budget in style.py:', ', '.join(OVER_BUDGET))
    sys.exit(1)
print('ART BUILD OK ->', OUT)
