#!/bin/bash
# Packages the game for Linux and plays a match in the packaged build, headless.
# This is the closest check of a Windows package that can run without Windows: it uses the same
# cook and staging settings, so it catches missing assets and code that only breaks outside the editor.
# Usage: scripts/cloud/package.sh [Development|Shipping]   (default Development)
# Shipping only packages: the playtest bot is compiled out of shipping builds.
set -euo pipefail
CONFIG="${1:-Development}"
ENGINE="${UE_ROOT:-/opt/ue-rootfs/home/ue4/UnrealEngine}"
DIR="$(cd "$(dirname "$0")/../.." && pwd)"
OUT="${PACKAGE_OUT:-/tmp/herorts-package/$CONFIG}"
LOG="/tmp/herorts-package-$CONFIG.log"
RUNAS=$(getent passwd 1000 | cut -d: -f1)
rm -rf "$OUT"; mkdir -p "$OUT"
chown -R 1000:1000 "$DIR" "$OUT"
# The editor writes engine defaults into Config/ on launch; keep the committed config unchanged.
CFG=$(mktemp -d); cp -a "$DIR/Config/." "$CFG/"
trap 'cp -a "$CFG/." "$DIR/Config/"' EXIT
# -SkipZenStore: Epic's Zen storage server needs IPv6, which the cloud container doesn't have.
su -s /bin/bash "$RUNAS" -c "'$ENGINE/Engine/Build/BatchFiles/RunUAT.sh' BuildCookRun -project='$DIR/HeroRTS.uproject' \
  -noP4 -utf8output -unattended -platform=Linux -clientconfig=$CONFIG -build -cook -stage -pak -iostore \
  -archive -archivedirectory='$OUT' -ubtargs=-NoUBA \
  -AdditionalCookerOptions=-SkipZenStore" > "$LOG" 2>&1 || {
  grep -E "Error:|ERROR:|AutomationTool exiting" "$LOG" | tail -30; echo "Package failed, see $LOG"; exit 1; }
echo "Packaged $CONFIG: $OUT ($(du -sh "$OUT" | cut -f1)). Log: $LOG"
# Art that didn't get cooked shows up as grey placeholder shapes, not as an error, so check for it here.
MISSING=$(cd "$DIR" && find Content -name '*.uasset' -o -name '*.umap' | while read -r f; do
  [ -f "Saved/Cooked/Linux/HeroRTS/$f" ] || echo "  $f"; done)
[ -z "$MISSING" ] || { printf 'Not in the package:\n%s\n' "$MISSING"; exit 1; }
[ "$CONFIG" = Shipping ] && exit 0
PLAY=/tmp/herorts-package-playtest.log
su -s /bin/bash "$RUNAS" -c "timeout 3600 '$OUT/Linux/HeroRTS.sh' -nullrhi -nosound -unattended -nosplash -stdout -FullStdOutLogOutput -benchmark -fps=30 -HeroPlaytest -HeroPlaytestMaxSeconds=2700" > "$PLAY" 2>&1 || true
grep -q "PLAYTEST|RESULT|WIN" "$PLAY" && { echo "Packaged playtest: WIN. Log: $PLAY"; exit 0; }
echo "Packaged playtest did not end in a win. Log: $PLAY"; tail -5 "$PLAY"; exit 1
