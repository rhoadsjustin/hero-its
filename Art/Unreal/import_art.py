"""Imports the FBX files from Art/Blender/build_art.py into Content/Art. Runs inside the editor:
    scripts/cloud/import-art.sh [fbx_dir]
Re-running replaces the assets in place, so references from code keep working."""
import os
import re
import sys

import unreal

SRC = os.environ.get('HERO_ART_SRC') or (sys.argv[-1] if sys.argv[-1].endswith('Export') else '')
if not SRC or not os.path.isdir(SRC):
    raise RuntimeError('Set HERO_ART_SRC to the folder with the exported FBX files (got %r)' % SRC)

# The legacy FBX importer is the one with full Python options; turn Interchange off for FBX.
unreal.SystemLibrary.execute_console_command(None, 'Interchange.FeatureFlags.Import.FBX false')

ROOT = '/Game/Art'
# Blender's FBX comes in at 1 unit per metre; Unreal works in centimetres.
SCALE = 100.0
tools = unreal.AssetToolsHelpers.get_asset_tools()
mel = unreal.MaterialEditingLibrary
eal = unreal.EditorAssetLibrary
MP = unreal.MaterialProperty


def log(msg):
    unreal.log_warning('HEROART| ' + msg)  # warning level so it shows without full log output


# ---------------------------------------------------------------------------------------------
# Materials: vertex colour art (alpha 0 = metal) and a team-tinted variant with a Color parameter.
# ---------------------------------------------------------------------------------------------
def make_material(name, team):
    path = '%s/Materials/%s' % (ROOT, name)
    if eal.does_asset_exist(path):
        eal.delete_asset(path)
    m = tools.create_asset(name, ROOT + '/Materials', unreal.Material, unreal.MaterialFactoryNew())
    vc = mel.create_material_expression(m, unreal.MaterialExpressionVertexColor, -800, 0)
    if team:
        color = mel.create_material_expression(m, unreal.MaterialExpressionVectorParameter, -800, -250)
        color.set_editor_property('parameter_name', 'Color')
        color.set_editor_property('default_value', unreal.LinearColor(0.1, 0.35, 1.0, 1.0))
        mul = mel.create_material_expression(m, unreal.MaterialExpressionMultiply, -400, -100)
        mel.connect_material_expressions(color, '', mul, 'A')
        mel.connect_material_expressions(vc, 'R', mul, 'B')
        mel.connect_material_property(mul, '', MP.MP_BASE_COLOR)
        rough = mel.create_material_expression(m, unreal.MaterialExpressionConstant, -400, 150)
        rough.set_editor_property('r', 0.8)
        mel.connect_material_property(rough, '', MP.MP_ROUGHNESS)
    else:
        # VertexColor's first output ('') is RGB.
        mel.connect_material_property(vc, '', MP.MP_BASE_COLOR)
        metal = mel.create_material_expression(m, unreal.MaterialExpressionOneMinus, -500, 150)
        mel.connect_material_expressions(vc, 'A', metal, '')
        # Not fully metallic: without reflections (Lumen off) pure metal renders black.
        metallic = mel.create_material_expression(m, unreal.MaterialExpressionMultiply, -300, 100)
        mel.connect_material_expressions(metal, '', metallic, 'A')
        metallic.set_editor_property('const_b', 0.6)
        mel.connect_material_property(metallic, '', MP.MP_METALLIC)
        rough = mel.create_material_expression(m, unreal.MaterialExpressionLinearInterpolate, -250, 250)
        rough.set_editor_property('const_a', 0.8)
        rough.set_editor_property('const_b', 0.35)
        mel.connect_material_expressions(metal, '', rough, 'Alpha')
        mel.connect_material_property(rough, '', MP.MP_ROUGHNESS)
    m.set_editor_property('used_with_skeletal_mesh', True)
    mel.recompile_material(m)
    eal.save_loaded_asset(m)
    return m


# With ART_ONLY (see import-art.sh) the committed materials and all other assets are left untouched.
if os.environ.get('ART_ONLY'):
    MAT_ART = unreal.load_asset(ROOT + '/Materials/M_HeroArt')
    MAT_TEAM = unreal.load_asset(ROOT + '/Materials/M_HeroArtTeam')
    if not MAT_ART or not MAT_TEAM:
        raise RuntimeError('ART_ONLY needs the materials already in Content/Art (git lfs pull)')
else:
    MAT_ART = make_material('M_HeroArt', False)
    MAT_TEAM = make_material('M_HeroArtTeam', True)


def material_for(slot):
    return MAT_TEAM if str(slot).startswith('Team') else MAT_ART


# ---------------------------------------------------------------------------------------------
# Import helpers
# ---------------------------------------------------------------------------------------------
def task(fbx, dest, options):
    t = unreal.AssetImportTask()
    t.set_editor_property('filename', fbx)
    t.set_editor_property('destination_path', dest)
    t.set_editor_property('replace_existing', True)
    t.set_editor_property('automated', True)
    t.set_editor_property('save', False)
    t.set_editor_property('options', options)
    tools.import_asset_tasks([t])
    paths = list(t.get_editor_property('imported_object_paths'))
    if not paths:
        raise RuntimeError('Import failed: ' + fbx)
    return paths


def base_ui():
    ui = unreal.FbxImportUI()
    ui.set_editor_property('import_materials', False)
    ui.set_editor_property('import_textures', False)
    ui.set_editor_property('automated_import_should_detect_type', False)
    return ui


def import_static(fbx, dest, exact_collision=False):
    """exact_collision: things bump into the triangles themselves (ground, rocks, walls, and trees
    for cursor traces). Buildings and weapons bring their own collision."""
    ui = base_ui()
    ui.set_editor_property('import_mesh', True)
    ui.set_editor_property('import_as_skeletal', False)
    ui.set_editor_property('mesh_type_to_import', unreal.FBXImportType.FBXIT_STATIC_MESH)
    sm = ui.get_editor_property('static_mesh_import_data')
    sm.set_editor_property('combine_meshes', True)
    sm.set_editor_property('import_uniform_scale', SCALE)
    sm.set_editor_property('vertex_color_import_option', unreal.VertexColorImportOption.REPLACE)
    sm.set_editor_property('auto_generate_collision', False)
    sm.set_editor_property('generate_lightmap_u_vs', False)
    sm.set_editor_property('normal_import_method', unreal.FBXNormalImportMethod.FBXNIM_COMPUTE_NORMALS)
    paths = task(fbx, dest, ui)
    mesh = [unreal.load_asset(p) for p in paths if isinstance(unreal.load_asset(p), unreal.StaticMesh)][0]
    mats = mesh.get_editor_property('static_materials')
    for i, sm_mat in enumerate(mats):
        mesh.set_material(i, material_for(sm_mat.get_editor_property('material_slot_name')))
    if exact_collision:
        mesh.get_editor_property('body_setup').set_editor_property(
            'collision_trace_flag', unreal.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE)
    box = mesh.get_bounding_box()
    log('static %s min=%s max=%s' % (mesh.get_path_name(), box.min, box.max))
    eal.save_loaded_asset(mesh)
    return mesh


def import_skeletal(fbx, dest, skeleton=None):
    """skeleton: import onto an existing skeleton (per-age gear and head variants of a character
    share the plain mesh's skeleton, so its animations play on them)."""
    ui = base_ui()
    if skeleton:
        ui.set_editor_property('skeleton', skeleton)
    ui.set_editor_property('import_mesh', True)
    ui.set_editor_property('import_as_skeletal', True)
    ui.set_editor_property('import_animations', False)
    ui.set_editor_property('create_physics_asset', False)
    ui.set_editor_property('mesh_type_to_import', unreal.FBXImportType.FBXIT_SKELETAL_MESH)
    sk = ui.get_editor_property('skeletal_mesh_import_data')
    sk.set_editor_property('vertex_color_import_option', unreal.VertexColorImportOption.REPLACE)
    sk.set_editor_property('import_morph_targets', False)
    sk.set_editor_property('import_uniform_scale', SCALE)
    sk.set_editor_property('normal_import_method', unreal.FBXNormalImportMethod.FBXNIM_COMPUTE_NORMALS)
    paths = task(fbx, dest, ui)
    mesh = [unreal.load_asset(p) for p in paths if isinstance(unreal.load_asset(p), unreal.SkeletalMesh)][0]
    mats = []
    for m in mesh.get_editor_property('materials'):
        slot = m.get_editor_property('material_slot_name')
        mats.append(unreal.SkeletalMaterial(material_interface=material_for(slot), material_slot_name=slot))
    mesh.set_editor_property('materials', mats)
    for m in mesh.get_editor_property('materials'):
        if not m.get_editor_property('material_interface'):
            raise RuntimeError('Material not set on %s slot %s' % (mesh.get_name(), m.get_editor_property('material_slot_name')))
    b = mesh.get_bounds()
    log('skeletal %s origin=%s extent=%s skeleton=%s' % (mesh.get_path_name(), b.origin, b.box_extent,
        mesh.get_editor_property('skeleton').get_path_name()))
    eal.save_loaded_asset(mesh)
    eal.save_loaded_asset(mesh.get_editor_property('skeleton'))
    return mesh


def import_anim(fbx, dest, skeleton):
    ui = base_ui()
    ui.set_editor_property('import_mesh', False)
    ui.set_editor_property('import_as_skeletal', True)
    ui.set_editor_property('import_animations', True)
    ui.set_editor_property('skeleton', skeleton)
    ui.set_editor_property('mesh_type_to_import', unreal.FBXImportType.FBXIT_ANIMATION)
    ad = ui.get_editor_property('anim_sequence_import_data')
    ad.set_editor_property('animation_length', unreal.FBXAnimationLengthImportType.FBXALIT_EXPORTED_TIME)
    ad.set_editor_property('import_bone_tracks', True)
    ad.set_editor_property('import_uniform_scale', SCALE)
    paths = task(fbx, dest, ui)
    for p in paths:
        a = unreal.load_asset(p)
        if isinstance(a, unreal.AnimSequence):
            want = os.path.splitext(os.path.basename(fbx))[0]
            if a.get_name() != want:
                eal.rename_asset(a.get_path_name(), '%s/%s' % (dest, want))
                a = unreal.load_asset('%s/%s' % (dest, want))
            log('anim %s length=%.2f' % (a.get_path_name(), a.get_play_length()))
            eal.save_loaded_asset(a)
            return a
    raise RuntimeError('No animation imported from ' + fbx)


GEAR = ('GearChest', 'GearChestOpen', 'RuneWhetstone', 'BearhideCloak', 'StormGauntlet',
        'JarlsBanner', 'StewardsRing', 'MusterHorn')

files = sorted(os.listdir(SRC))
ENVIRONMENT = ('SM_Pine', 'SM_Stone', 'SM_Outcrop', 'SM_OldRing', 'SM_Shrine', 'SM_Ruin', 'SM_Ground', 'SM_Backdrop')
# SK_<Name>.fbx is a character's plain mesh; SK_<Name>_A2.fbx, SK_<Name>_V2.fbx and
# SK_<Name>_A2_V3.fbx are its per-age gear and head variants, imported onto the same skeleton.
VARIANT = re.compile(r'^SK_(?P<name>[A-Za-z]+)(_A\d)?(_V\d)?\.fbx$')
skeletons = {}
for f in files:
    m = VARIANT.match(f)
    if m and f == 'SK_%s.fbx' % m.group('name'):
        name = m.group('name')
        dest = '%s/Characters/%s' % (ROOT, name)
        mesh = import_skeletal(os.path.join(SRC, f), dest)
        skel = mesh.get_editor_property('skeleton')
        skeletons[name] = skel
        for a in files:
            if a.startswith('A_%s_' % name) and a.endswith('.fbx'):
                import_anim(os.path.join(SRC, a), dest, skel)
for f in files:
    m = VARIANT.match(f)
    if m and f != 'SK_%s.fbx' % m.group('name'):
        name = m.group('name')
        if name not in skeletons:
            raise RuntimeError('No plain mesh SK_%s.fbx for %s' % (name, f))
        import_skeletal(os.path.join(SRC, f), '%s/Characters/%s' % (ROOT, name), skeletons[name])
for f in files:
    if f.startswith('SM_') and f.endswith('.fbx'):
        name = f[3:-4]
        environment = f.startswith(ENVIRONMENT)
        if os.environ.get('ART_ONLY') == 'Environment' and not environment:
            continue
        if environment:
            sub = 'Environment'
        elif name in ('TownHall', 'Barracks', 'Tower'):
            sub = 'Buildings'
        elif name in GEAR:
            sub = 'Gear'
        else:
            sub = 'Weapons'
        import_static(os.path.join(SRC, f), '%s/%s' % (ROOT, sub), exact_collision=environment)
if not os.environ.get('ART_ONLY'):
    eal.save_directory(ROOT)
log('IMPORT OK')
