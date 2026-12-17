#!/bin/bash
# Two-player network smoke test, headless: a listen server (host) and a client on this machine,
# both with -HeroNetCheck (Source/HeroRTS/Playtest/HeroNetCheck.*). The client checks it can do a
# second player's basics through the server. Build first with scripts/cloud/build.sh.
# Usage: scripts/cloud/nettest.sh
set -uo pipefail
ENGINE="${UE_ROOT:-/opt/ue-rootfs/home/ue4/UnrealEngine}"
DIR="$(cd "$(dirname "$0")/../.." && pwd)"
PROJ="$DIR/HeroRTS.uproject"
EDITOR="$ENGINE/Engine/Binaries/Linux/UnrealEditor-Cmd"
MAP="/Engine/Maps/Templates/Template_Default"
PORT="${HERO_NET_PORT:-7777}"
HOST_LOG=/tmp/herorts-net-host.log
CLIENT_LOG=/tmp/herorts-net-client.log
RUNAS=$(getent passwd 1000 | cut -d: -f1)
chown -R 1000:1000 "$DIR"
CFG=$(mktemp -d); cp -a "$DIR/Config/." "$CFG/"
COMMON="-game -nullrhi -nosound -unattended -nosplash -nopause -stdout -FullStdOutLogOutput -HeroNetCheck"

su -s /bin/bash "$RUNAS" -c "timeout 900 '$EDITOR' '$PROJ' '$MAP?listen' -port=$PORT $COMMON" > "$HOST_LOG" 2>&1 &
HOST_PID=$!
# Wait for the host to be listening before the client tries to join.
for _ in $(seq 1 120); do
  grep -q "NETCHECK|START" "$HOST_LOG" 2>/dev/null && break
  sleep 2
done
su -s /bin/bash "$RUNAS" -c "timeout 600 '$EDITOR' '$PROJ' '127.0.0.1:$PORT' $COMMON" > "$CLIENT_LOG" 2>&1
CLIENT_CODE=$?
wait $HOST_PID
cp -a "$CFG/." "$DIR/Config/"

grep -h "NETCHECK|" "$HOST_LOG" "$CLIENT_LOG" | sed 's/.*NETCHECK|//'
if grep -q "NETCHECK|RESULT|.*|PASS|" "$CLIENT_LOG"; then
  echo "Net check: PASS. Logs: $HOST_LOG $CLIENT_LOG"; exit 0
fi
echo "Net check did not pass (client exit $CLIENT_CODE). Logs: $HOST_LOG $CLIENT_LOG"
exit 1
