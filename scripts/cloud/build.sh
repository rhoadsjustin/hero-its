#!/bin/bash
# Compiles the editor and game targets on Linux, then loads the project in a headless editor.
# Usage: scripts/cloud/build.sh [--no-smoke]
set -euo pipefail
ENGINE="${UE_ROOT:-/opt/ue-rootfs/home/ue4/UnrealEngine}"
PROJ="$(cd "$(dirname "$0")/../.." && pwd)/HeroRTS.uproject"
BUILD="$ENGINE/Engine/Build/BatchFiles/Linux/Build.sh"
# -NoUBA: the build accelerator's sandbox can't find /bin/rm on this host and fails the link step.
"$BUILD" HeroRTSEditor Linux Development -Project="$PROJ" -WaitMutex -NoUBA
"$BUILD" HeroRTS Linux Development -Project="$PROJ" -WaitMutex -NoUBA
[ "${1:-}" = "--no-smoke" ] && exit 0
# The editor refuses to run as root, so run it as the engine files' owner (uid 1000).
RUNAS=$(getent passwd 1000 | cut -d: -f1)
chown -R 1000:1000 "$(dirname "$PROJ")"
LOG=/tmp/herorts-smoke.log
# The editor writes engine defaults into Config/ on launch; keep the committed config unchanged.
CFG=$(mktemp -d); cp -a "$(dirname "$PROJ")/Config/." "$CFG/"
su -s /bin/bash "$RUNAS" -c "'$ENGINE/Engine/Binaries/Linux/UnrealEditor-Cmd' '$PROJ' -unattended -nullrhi -nosplash -nopause -stdout -FullStdOutLogOutput -ExecCmds='Automation RunTests HeroRTS;Quit'" > "$LOG" 2>&1 || true
cp -a "$CFG/." "$(dirname "$PROJ")/Config/"
grep -q "InternalLoadLibrary: 'HeroRTS'" "$LOG" || { echo "HeroRTS module did not load, see $LOG"; exit 1; }
grep -E "Test Completed" "$LOG" || echo "No HeroRTS tests found"
if grep -q "Result={Fail" "$LOG"; then echo "Automation tests failed, see $LOG"; exit 1; fi
echo "Smoke test log: $LOG"
