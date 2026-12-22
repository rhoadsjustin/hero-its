#!/bin/bash
# Regenerates the game's models from code and imports them into Content/Art:
#   1. Art/Blender/build_art.py builds every model and animation with Blender's Python module
#      (pip install bpy, no Blender UI) and exports FBX files.
#   2. Art/Unreal/import_art.py runs inside a headless editor and imports them as assets.
# Needs the engine (install-engine.sh) and a compiled editor (build.sh). Python 3.13 for bpy.
# Usage: scripts/cloud/import-art.sh [--environment] [--skip-blender]
#   --environment  only the ground, trees, rocks and ruins (Content/Art/Environment)
#   ART_ONLY=GearChest,MusterHorn scripts/cloud/import-art.sh   # just these; the rest stays as committed
set -euo pipefail
ENGINE="${UE_ROOT:-/opt/ue-rootfs/home/ue4/UnrealEngine}"
DIR="$(cd "$(dirname "$0")/../.." && pwd)"
EXPORT="$DIR/Art/Export"
VENV="${BPY_VENV:-/opt/bpyenv}"
export ART_ONLY="${ART_ONLY:-}"; SKIP=0
for A in "$@"; do
  case "$A" in
    --environment) ART_ONLY=Environment ;;
    --skip-blender) SKIP=1 ;;
    *) echo "Unknown option $A"; exit 2 ;;
  esac
done
if [ $SKIP = 0 ]; then
  if [ ! -x "$VENV/bin/python" ]; then
    python3.13 -m venv "$VENV" && "$VENV/bin/pip" install -q bpy
  fi
  rm -rf "$EXPORT"
  "$VENV/bin/python" "$DIR/Art/Blender/build_art.py" "$EXPORT" | grep -E "built|OK"
fi
RUNAS=$(getent passwd 1000 | cut -d: -f1)
chown -R 1000:1000 "$DIR"
LOG=/tmp/herorts-import-art.log
# Start clean: a re-import would reuse the old assets' import settings.
if [ -z "$ART_ONLY" ]; then
  rm -rf "$DIR/Content/Art"
elif [ "$ART_ONLY" = Environment ]; then
  rm -rf "$DIR/Content/Art/Environment"
else
  for n in ${ART_ONLY//,/ }; do find "$DIR/Content/Art" -name "*$n*.uasset" -delete; done
fi
CFG=$(mktemp -d); cp -a "$DIR/Config/." "$CFG/"
su -s /bin/bash "$RUNAS" -c "HERO_ART_SRC='$EXPORT' ART_ONLY='$ART_ONLY' '$ENGINE/Engine/Binaries/Linux/UnrealEditor-Cmd' '$DIR/HeroRTS.uproject' \
  -run=pythonscript -script='$DIR/Art/Unreal/import_art.py' -unattended -nullrhi -nosplash -nopause -stdout \
  -FullStdOutLogOutput" > "$LOG" 2>&1 || true
cp -a "$CFG/." "$DIR/Config/"
grep "HEROART|" "$LOG" | sed 's/.*HEROART| //'
grep -q "HEROART| IMPORT OK" "$LOG" || { echo "Import failed, see $LOG"; grep -E "Error|Traceback" "$LOG" | head -20; exit 1; }
