#!/bin/bash
# Plays a whole milestone 1 match headless with the scripted playtest bot (Source/HeroRTS/Playtest)
# and prints the bot's report lines. Build first with scripts/cloud/build.sh.
# Usage: scripts/cloud/playtest.sh [max game seconds, default 2700] [--gamepad]
#   --gamepad: the bot plays with Xbox pad buttons and the left stick only (no keys, no mouse).
set -uo pipefail
ENGINE="${UE_ROOT:-/opt/ue-rootfs/home/ue4/UnrealEngine}"
DIR="$(cd "$(dirname "$0")/../.." && pwd)"
PROJ="$DIR/HeroRTS.uproject"
MAX=2700
EXTRA=""
for ARG in "$@"; do
  case "$ARG" in
    --gamepad) EXTRA="-HeroPlaytestGamepad" ;;
    *) MAX="$ARG" ;;
  esac
done
LOG=/tmp/herorts-playtest.log
RUNAS=$(getent passwd 1000 | cut -d: -f1)
chown -R 1000:1000 "$DIR"
CFG=$(mktemp -d); cp -a "$DIR/Config/." "$CFG/"
# -benchmark -fps=30: fixed 1/30 s steps, run as fast as the CPU allows (game time, not wall time).
su -s /bin/bash "$RUNAS" -c "timeout 3600 '$ENGINE/Engine/Binaries/Linux/UnrealEditor-Cmd' '$PROJ' -game -nullrhi -nosound -unattended -nosplash -nopause -stdout -FullStdOutLogOutput -benchmark -fps=30 -HeroPlaytest -HeroPlaytestMaxSeconds=$MAX $EXTRA" > "$LOG" 2>&1
CODE=$?
cp -a "$CFG/." "$DIR/Config/"
grep -E "PLAYTEST\|(EVENT|RESULT)" "$LOG" | sed 's/.*PLAYTEST|//'
grep -q "PLAYTEST|RESULT|WIN" "$LOG" && { echo "Playtest: WIN. Full log: $LOG"; exit 0; }
echo "Playtest did not end in a win (exit $CODE). Full log: $LOG"
exit 1
