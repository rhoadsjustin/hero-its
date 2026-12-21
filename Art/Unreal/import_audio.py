"""Imports the WAV files from Art/Audio/make_sounds.py into /Game/Audio. Runs inside the editor:
    scripts/cloud/import-audio.sh"""
import glob
import os

import unreal

SRC = os.environ['HERO_AUDIO_SRC']
ROOT = '/Game/Audio'
LOOPING = {'S_Wind'}
eal = unreal.EditorAssetLibrary

files = sorted(glob.glob(os.path.join(SRC, 'S_*.wav')))
tasks = []
for path in files:
    task = unreal.AssetImportTask()
    task.set_editor_property('filename', path)
    task.set_editor_property('destination_path', ROOT)
    task.set_editor_property('replace_existing', True)
    task.set_editor_property('automated', True)
    task.set_editor_property('save', False)
    tasks.append(task)
unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)

done = 0
for path in files:
    name = os.path.splitext(os.path.basename(path))[0]
    sound = unreal.load_asset('%s/%s' % (ROOT, name))
    if not isinstance(sound, unreal.SoundWave):
        unreal.log_warning('HEROAUDIO| missing %s' % name)
        continue
    sound.set_editor_property('looping', name in LOOPING)
    eal.save_loaded_asset(sound, False)
    done += 1
if files and done == len(files):
    unreal.log_warning('HEROAUDIO| IMPORT OK %d sounds' % done)
