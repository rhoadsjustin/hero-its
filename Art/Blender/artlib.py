"""Small modeling kit for building low-poly, flat-shaded game art with Blender's Python API.

Everything is built from primitives in code, so the art can be regenerated in the cloud with
`pip install bpy` and no Blender UI. Conventions:
  * Metres, Z up. Characters face -Y (Blender's front view); buildings face +X.
  * Colours are sRGB tuples, painted as per-face vertex colours (attribute "Col") and written to
    FBX as linear values, which is how Unreal's VertexColor node reads them.
    Vertex alpha 0 marks metal; Unreal's M_HeroArt reads it.
  * Material slot 0 "Art" is the plain look; slot 1 "Team" is tinted with the team colour.
"""
import math
import random

import bmesh
import bpy
from mathutils import Euler, Matrix, Quaternion, Vector

RNG = random.Random(7)


# ---------------------------------------------------------------------------------------------
# Palette (sRGB)
# ---------------------------------------------------------------------------------------------
SKIN = (0.86, 0.64, 0.50)
STEEL = (0.66, 0.68, 0.72)
IRON = (0.36, 0.37, 0.40)
GOLD = (0.86, 0.66, 0.26)
LEATHER = (0.45, 0.29, 0.17)
LEATHER_DARK = (0.27, 0.17, 0.10)
FUR = (0.40, 0.31, 0.22)
CLOTH = (0.50, 0.40, 0.28)
CLOTH_DARK = (0.30, 0.27, 0.24)
WOOD = (0.56, 0.38, 0.22)
WOOD_DARK = (0.33, 0.22, 0.13)
STONE = (0.64, 0.62, 0.58)
STONE_DARK = (0.46, 0.45, 0.43)
PLASTER = (0.90, 0.85, 0.72)
ROOF = (0.58, 0.27, 0.18)
THATCH = (0.78, 0.64, 0.36)
STRAW = (0.88, 0.76, 0.42)
HAIR = (0.30, 0.19, 0.11)
BEARD = (0.52, 0.29, 0.14)
BONE = (0.92, 0.87, 0.74)
DARK = (0.08, 0.08, 0.09)
GLASS = (0.20, 0.24, 0.30)
TEAM = (0.92, 0.92, 0.92)   # tinted in Unreal; lighter = brighter team colour
TEAM_DIM = (0.62, 0.62, 0.62)


def reset():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    global MAT_ART, MAT_TEAM, PARTS
    MAT_ART = bpy.data.materials.new("Art")
    MAT_TEAM = bpy.data.materials.new("Team")
    PARTS = []


MAT_ART = MAT_TEAM = None
PARTS = []


# ---------------------------------------------------------------------------------------------
# Primitive bmesh builders. Each returns a fresh bmesh in object space.
# ---------------------------------------------------------------------------------------------
def _xform(bm, loc=(0, 0, 0), rot=(0, 0, 0), matrix=None):
    m = matrix if matrix is not None else Matrix.Translation(Vector(loc)) @ Euler([math.radians(a) for a in rot]).to_matrix().to_4x4()
    bmesh.ops.transform(bm, matrix=m, verts=bm.verts)
    return bm


def _bevel(bm, amount):
    if amount > 0:
        bmesh.ops.bevel(bm, geom=list(bm.verts) + list(bm.edges), offset=amount, offset_type='OFFSET',
                        segments=1, profile=0.5, affect='EDGES', clamp_overlap=True)
    return bm


def box(size, loc=(0, 0, 0), rot=(0, 0, 0), bevel=0.0, taper=(1.0, 1.0), matrix=None):
    """Box of full size (x, y, z). taper scales the top face in x and y."""
    bm = bmesh.new()
    bmesh.ops.create_cube(bm, size=1.0)
    for v in bm.verts:
        t = taper if v.co.z > 0 else (1.0, 1.0)
        v.co = Vector((v.co.x * size[0] * t[0], v.co.y * size[1] * t[1], v.co.z * size[2]))
    _bevel(bm, bevel)
    return _xform(bm, loc, rot, matrix)


def cyl(r1, depth, loc=(0, 0, 0), rot=(0, 0, 0), r2=None, segs=8, matrix=None, bevel=0.0):
    """Cylinder (or cone when r2 differs) along Z, centred on loc."""
    bm = bmesh.new()
    bmesh.ops.create_cone(bm, cap_ends=True, cap_tris=False, segments=segs, radius1=r1,
                          radius2=r1 if r2 is None else r2, depth=depth)
    _bevel(bm, bevel)
    return _xform(bm, loc, rot, matrix)


def ball(r, loc=(0, 0, 0), scale=(1, 1, 1), rot=(0, 0, 0), subdiv=1):
    bm = bmesh.new()
    bmesh.ops.create_icosphere(bm, subdivisions=subdiv, radius=r)
    for v in bm.verts:
        v.co = Vector((v.co.x * scale[0], v.co.y * scale[1], v.co.z * scale[2]))
    return _xform(bm, loc, rot)


def hemi(r, loc=(0, 0, 0), scale=(1, 1, 1), rot=(0, 0, 0), segs=10, rings=4):
    """Upper half of a UV sphere, closed at the bottom."""
    bm = bmesh.new()
    bmesh.ops.create_uvsphere(bm, u_segments=segs, v_segments=rings * 2, radius=r)
    bmesh.ops.delete(bm, geom=[v for v in bm.verts if v.co.z < -1e-4], context='VERTS')
    edges = [e for e in bm.edges if e.is_boundary]
    if edges:
        bmesh.ops.holes_fill(bm, edges=edges)
    for v in bm.verts:
        v.co = Vector((v.co.x * scale[0], v.co.y * scale[1], v.co.z * scale[2]))
    return _xform(bm, loc, rot)


def poly(verts, faces, loc=(0, 0, 0), rot=(0, 0, 0)):
    bm = bmesh.new()
    vs = [bm.verts.new(Vector(v)) for v in verts]
    for f in faces:
        bm.faces.new([vs[i] for i in f])
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    return _xform(bm, loc, rot)


def prism(profile, length, axis='Y', loc=(0, 0, 0), rot=(0, 0, 0)):
    """Extrudes a 2D profile [(u, v), ...] (convex, counter-clockwise) by length.
    axis='Y': profile in XZ, extruded along Y. axis='X': profile in YZ along X."""
    n = len(profile)
    h = length / 2
    if axis == 'Y':
        verts = [(u, -h, v) for u, v in profile] + [(u, h, v) for u, v in profile]
    else:
        verts = [(-h, u, v) for u, v in profile] + [(h, u, v) for u, v in profile]
    faces = [list(range(n)), list(range(2 * n - 1, n - 1, -1))]
    faces += [[i, (i + 1) % n, n + (i + 1) % n, n + i] for i in range(n)]
    return poly(verts, faces, loc, rot)


def limb(a, b, r1, r2=None, segs=6, scale=(1, 1)):
    """Tapered cylinder from point a to point b."""
    a, b = Vector(a), Vector(b)
    d = b - a
    bm = cyl(r1, d.length, r2=r2, segs=segs)
    for v in bm.verts:
        v.co = Vector((v.co.x * scale[0], v.co.y * scale[1], v.co.z))
    q = Vector((0, 0, 1)).rotation_difference(d.normalized())
    m = Matrix.Translation((a + b) / 2) @ q.to_matrix().to_4x4()
    return _xform(bm, matrix=m)


# ---------------------------------------------------------------------------------------------
# Parts: a bmesh plus its look and the bone that carries it.
# ---------------------------------------------------------------------------------------------
def part(bm, color, bone=None, team=False, metal=False, jitter=0.05, name="part"):
    me = bpy.data.meshes.new(name)
    bm.to_mesh(me)
    bm.free()
    ob = bpy.data.objects.new(name, me)
    bpy.context.scene.collection.objects.link(ob)
    me.materials.append(MAT_ART)
    me.materials.append(MAT_TEAM)
    attr = me.color_attributes.new("Col", 'BYTE_COLOR', 'CORNER')
    for p in me.polygons:
        p.material_index = 1 if team else 0
        p.use_smooth = False
        j = 1.0 + RNG.uniform(-jitter, jitter)
        c = (min(1, color[0] * j), min(1, color[1] * j), min(1, color[2] * j), 0.0 if metal else 1.0)
        for li in p.loop_indices:
            attr.data[li].color_srgb = c
    if bone:
        vg = ob.vertex_groups.new(name=bone)
        vg.add(list(range(len(me.vertices))), 1.0, 'REPLACE')
    PARTS.append(ob)
    return ob


def mirror_x(fn):
    """Calls fn(side_sign, suffix) for the left (+X) and right (-X) side."""
    fn(1.0, "_l")
    fn(-1.0, "_r")


def join(name, parts=None):
    parts = parts or PARTS
    bpy.ops.object.select_all(action='DESELECT')
    for p in parts:
        p.select_set(True)
    bpy.context.view_layer.objects.active = parts[0]
    bpy.ops.object.join()
    ob = bpy.context.view_layer.objects.active
    ob.name = name
    ob.data.name = name
    # Weld touching duplicates inside each part only would be nicer; flat shading hides seams.
    PARTS.clear()
    return ob


# ---------------------------------------------------------------------------------------------
# Armature and posing
# ---------------------------------------------------------------------------------------------
def make_armature(bones):
    """bones: list of (name, head, tail, parent or None, connected)."""
    arm = bpy.data.armatures.new("Armature")
    ob = bpy.data.objects.new("Armature", arm)  # Unreal drops a root node named "Armature".
    bpy.context.scene.collection.objects.link(ob)
    bpy.context.view_layer.objects.active = ob
    bpy.ops.object.mode_set(mode='EDIT')
    for name, head, tail, parent, connect in bones:
        eb = arm.edit_bones.new(name)
        eb.head = Vector(head)
        eb.tail = Vector(tail)
        eb.roll = 0.0
        if parent:
            eb.parent = arm.edit_bones[parent]
            eb.use_connect = connect
    bpy.ops.object.mode_set(mode='OBJECT')
    for pb in ob.pose.bones:
        pb.rotation_mode = 'QUATERNION'
    return ob


def skin(mesh_ob, arm_ob):
    mesh_ob.parent = arm_ob
    mod = mesh_ob.modifiers.new("Armature", 'ARMATURE')
    mod.object = arm_ob


def aim(rest_dir, new_dir, rest_ref=None, new_ref=None):
    """Rotation taking rest_dir to new_dir, twisted so rest_ref lands as near new_ref as it can."""
    rd, nd = Vector(rest_dir).normalized(), Vector(new_dir).normalized()
    q = rd.rotation_difference(nd)
    if rest_ref is not None and new_ref is not None:
        r = q @ Vector(rest_ref)
        t = Vector(new_ref)
        r = (r - nd * r.dot(nd)).normalized()
        t = (t - nd * t.dot(nd)).normalized()
        ang = math.atan2(nd.dot(r.cross(t)), r.dot(t))
        q = Quaternion(nd, ang) @ q
    return q


def euler(x=0, y=0, z=0):
    return Euler((math.radians(x), math.radians(y), math.radians(z))).to_quaternion()


def apply_pose(arm_ob, pose):
    """pose: {bone: Quaternion (character space rotation) | ('aim', dir[, ref_rest, ref_new])},
    plus optional 'root_rot' (Quaternion), 'root_offset' and 'pelvis_offset' (Vector).
    Bones not named keep their parent's rotation, like holding a joint still."""
    arm = arm_ob.data
    root_rot = pose.get('root_rot', Quaternion())
    root_off = Vector(pose.get('root_offset', (0, 0, 0)))
    posed = {}
    rots = {}
    for b in _hierarchy(arm):
        rest = b.matrix_local
        rest_dir = (b.tail_local - b.head_local).normalized()
        spec = pose.get(b.name)
        if spec is None:
            q = rots[b.parent.name] if b.parent else Quaternion()
        elif isinstance(spec, Quaternion):
            q = spec
        else:
            q = aim(rest_dir, *spec[1:]) if len(spec) == 2 else aim(rest_dir, spec[1], spec[2], spec[3])
        rots[b.name] = q
        if b.parent:
            head = posed[b.parent.name] @ (b.parent.matrix_local.inverted() @ b.head_local)
            if b.name == 'pelvis':
                head = head + root_rot @ Vector(pose.get('pelvis_offset', (0, 0, 0)))
            final = root_rot @ q
        else:
            head = root_rot @ b.head_local + root_off
            final = root_rot
        m = Matrix.Translation(head) @ (final.to_matrix() @ rest.to_3x3()).to_4x4()
        posed[b.name] = m
    for b in _hierarchy(arm):
        pb = arm_ob.pose.bones[b.name]
        if b.parent:
            parent_rel = posed[b.parent.name] @ b.parent.matrix_local.inverted() @ b.matrix_local
        else:
            parent_rel = b.matrix_local
        basis = parent_rel.inverted() @ posed[b.name]
        loc, rot, _ = basis.decompose()
        pb.location = loc
        pb.rotation_quaternion = rot
        pb.scale = (1, 1, 1)


def _hierarchy(arm):
    out = []

    def visit(b):
        out.append(b)
        for c in b.children:
            visit(c)
    for b in arm.bones:
        if b.parent is None:
            visit(b)
    return out


def key_action(arm_ob, name, keys, fps=30, loop=False):
    """keys: list of (frame, pose). Returns the action."""
    arm_ob.animation_data_clear()
    arm_ob.animation_data_create()
    prev = None
    for frame, pose in keys:
        apply_pose(arm_ob, pose)
        for pb in arm_ob.pose.bones:
            if prev is not None and pb.rotation_quaternion.dot(prev[pb.name]) < 0:
                pb.rotation_quaternion.negate()  # keep the shortest path between keys
            pb.keyframe_insert('location', frame=frame)
            pb.keyframe_insert('rotation_quaternion', frame=frame)
        prev = {pb.name: pb.rotation_quaternion.copy() for pb in arm_ob.pose.bones}
    act = arm_ob.animation_data.action
    act.name = name
    bpy.context.scene.frame_start = keys[0][0]
    bpy.context.scene.frame_end = keys[-1][0]
    bpy.context.scene.render.fps = fps
    return act


# ---------------------------------------------------------------------------------------------
# Export
# ---------------------------------------------------------------------------------------------
def _select_only(objs):
    bpy.ops.object.select_all(action='DESELECT')
    for o in objs:
        o.select_set(True)
    bpy.context.view_layer.objects.active = objs[0]


def export_fbx(path, objs, anim=False, mesh=True):
    _select_only(objs)
    types = {'ARMATURE', 'MESH'} if mesh else {'ARMATURE'}
    bpy.ops.export_scene.fbx(
        filepath=path, use_selection=True, object_types=types, add_leaf_bones=False,
        mesh_smooth_type='FACE', colors_type='LINEAR', use_armature_deform_only=False,
        bake_anim=anim, bake_anim_use_all_actions=False, bake_anim_use_nla_strips=False,
        bake_anim_force_startend_keying=True, bake_anim_simplify_factor=0.0,
        apply_unit_scale=True, apply_scale_options='FBX_SCALE_ALL',
        axis_forward='-Z', axis_up='Y', armature_nodetype='NULL')
