#!/bin/bash
# Installs Epic's Unreal Engine Linux dev image into a plain folder, without Docker.
# Layers are streamed straight into the folder, so only the unpacked engine uses disk (~45 GB).
# Needs: GHCR_TOKEN (classic GitHub token, read:packages, account in the EpicGames org)
#        and network access to ghcr.io and pkg-containers.githubusercontent.com.
set -euo pipefail
TAG="${UE_IMAGE_TAG:-dev-slim-5.8.4}"
ROOT="${UE_ROOTFS:-/opt/ue-rootfs}"
USER_NAME="${GHCR_USER:-rhoadsjustin}"
: "${GHCR_TOKEN:?set GHCR_TOKEN}"
ENGINE="$ROOT/home/ue4/UnrealEngine"
if [ -f "$ENGINE/Engine/Build/InstalledBuild.txt" ] && [ -f "$ROOT/.install-complete-$TAG" ]; then
  echo "Engine already installed at $ENGINE"; exit 0
fi
mkdir -p "$ROOT"
token() { curl -s -u "$USER_NAME:$GHCR_TOKEN" "https://ghcr.io/token?scope=repository:epicgames/unreal-engine:pull" | python3 -c 'import sys,json;print(json.load(sys.stdin)["token"])'; }
T=$(token)
curl -sf -H "Authorization: Bearer $T" -H "Accept: application/vnd.docker.distribution.manifest.v2+json" \
  "https://ghcr.io/v2/epicgames/unreal-engine/manifests/$TAG" > /tmp/ue-manifest.json
for d in $(python3 -c 'import json;[print(l["digest"]) for l in json.load(open("/tmp/ue-manifest.json"))["layers"]]'); do
  echo "$(date +%T) layer $d"
  ok=0
  for try in 1 2 3 4 5 6; do
    if curl -sSfL -H "Authorization: Bearer $T" "https://ghcr.io/v2/epicgames/unreal-engine/blobs/$d" | tar -xz -C "$ROOT" --numeric-owner; then ok=1; break; fi
    echo "  retry $try (GitHub may be rate limiting)"; sleep $((try*60)); T=$(token)
  done
  [ $ok = 1 ] || { echo "layer $d failed"; exit 1; }
  # Apply OCI whiteouts (files deleted by this layer).
  find "$ROOT" -name '.wh.*' -print0 | while IFS= read -r -d '' w; do
    b=$(basename "$w"); dir=$(dirname "$w")
    if [ "$b" = ".wh..wh..opq" ]; then rm -f "$w"; else rm -rf "$dir/${b#.wh.}" "$w"; fi
  done
done
# MetaHuman (~8 GB) is not used by this project. Do not trim other plugins: Chaos destruction
# depends on Takes (VirtualProduction) through ChaosCaching.
rm -rf "$ENGINE/Engine/Plugins/MetaHuman"
touch "$ROOT/.install-complete-$TAG"
echo "Installed $TAG at $ENGINE"
