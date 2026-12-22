#!/bin/bash
# Builds the V1 level (Content/Maps/ThreeHolds) from Art/Map/layout.py, in a headless editor. The
# navmesh is not baked: the game builds it when the map loads. Needs a compiled editor (build.sh) and
# the environment models (import-art.sh --environment). Usage: scripts/cloud/build-map.sh
set -euo pipefail
ENGINE="${UE_ROOT:-/opt/ue-rootfs/home/ue4/UnrealEngine}"
DIR="$(cd "$(dirname "$0")/../.." && pwd)"
LOG=/tmp/herorts-build-map.log
python3 "$DIR/Art/Map/layout.py"
RUNAS=$(getent passwd 1000 | cut -d: -f1)
chown -R 1000:1000 "$DIR"
CFG=$(mktemp -d); cp -a "$DIR/Config/." "$CFG/"
# The editor cannot replace a level it has open as the start map, so move the old one aside.
MAP="$DIR/Content/Maps/ThreeHolds.umap"; OLD=$(mktemp -d)/ThreeHolds.umap
[ -f "$MAP" ] && mv "$MAP" "$OLD"
trap '[ -f "$MAP" ] || { [ -f "$OLD" ] && mv "$OLD" "$MAP"; }; cp -a "$CFG/." "$DIR/Config/"' EXIT
EDITOR="'$ENGINE/Engine/Binaries/Linux/UnrealEditor-Cmd' '$DIR/HeroRTS.uproject' -unattended -nullrhi -nosplash -nopause -stdout -FullStdOutLogOutput"
su -s /bin/bash "$RUNAS" -c "$EDITOR -run=pythonscript -script='$DIR/Art/Unreal/build_map.py'" > "$LOG" 2>&1 || true
grep "HEROMAP|" "$LOG" | sed 's/.*HEROMAP| //'
if ! grep -q "HEROMAP| MAP OK" "$LOG"; then
  cp -a "$CFG/." "$DIR/Config/"
  echo "Map build failed, see $LOG"; grep -E "Error|Traceback" "$LOG" | head -20; exit 1
fi
cp -a "$CFG/." "$DIR/Config/"
ls -la "$DIR/Content/Maps"
