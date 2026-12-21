#!/bin/bash
# Regenerates the game's sounds from code (Art/Audio/make_sounds.py, needs numpy) and imports them
# into Content/Audio with a headless editor. Needs the engine and a compiled editor (build.sh).
# Usage: scripts/cloud/import-audio.sh
set -euo pipefail
ENGINE="${UE_ROOT:-/opt/ue-rootfs/home/ue4/UnrealEngine}"
DIR="$(cd "$(dirname "$0")/../.." && pwd)"
EXPORT="$DIR/Art/Export/Audio"
python3 "$DIR/Art/Audio/make_sounds.py" "$EXPORT"
RUNAS=$(getent passwd 1000 | cut -d: -f1)
chown -R 1000:1000 "$DIR"
LOG=/tmp/herorts-import-audio.log
CFG=$(mktemp -d); cp -a "$DIR/Config/." "$CFG/"
su -s /bin/bash "$RUNAS" -c "HERO_AUDIO_SRC='$EXPORT' '$ENGINE/Engine/Binaries/Linux/UnrealEditor-Cmd' '$DIR/HeroRTS.uproject' \
  -run=pythonscript -script='$DIR/Art/Unreal/import_audio.py' -unattended -nullrhi -nosplash -nopause -stdout \
  -FullStdOutLogOutput" > "$LOG" 2>&1 || true
cp -a "$CFG/." "$DIR/Config/"
grep "HEROAUDIO|" "$LOG" | sed 's/.*HEROAUDIO| //'
grep -q "HEROAUDIO| IMPORT OK" "$LOG" || { echo "Import failed, see $LOG"; exit 1; }
