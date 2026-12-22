#!/bin/bash
# Like playtest.sh, but renders with Vulkan on the CPU (Mesa lavapipe) on a virtual display and
# saves screenshots to Saved/Screenshots/LinuxEditor/HeroPlaytest/. Slow: about 1 frame a second,
# so the match runs at 6 game frames a second (a 5 minute match takes about 45 minutes).
# Needs once per container: apt-get install -y mesa-vulkan-drivers xvfb xauth
# Usage: scripts/cloud/playtest-render.sh [seconds between screenshots, default 15]
set -uo pipefail
ENGINE="${UE_ROOT:-/opt/ue-rootfs/home/ue4/UnrealEngine}"
DIR="$(cd "$(dirname "$0")/../.." && pwd)"
EVERY="${1:-15}"
# Extra bot arguments, for example: PLAYTEST_ARGS="-HeroPlaytestGearFirst" MAX_SECONDS=45
MAX="${MAX_SECONDS:-900}"
LOG=/tmp/herorts-playtest-render.log
RUNAS=$(getent passwd 1000 | cut -d: -f1)
chown -R 1000:1000 "$DIR"
CFG=$(mktemp -d); cp -a "$DIR/Config/." "$CFG/"
RS='[/Script/Engine.RendererSettings]'
# lavapipe is a CPU device that fails Unreal's SM5 profile check, hence the three Allow/Skip flags.
# Lumen and virtual shadow maps are switched off: far too slow on a CPU.
su -s /bin/bash "$RUNAS" -c "VK_ICD_FILENAMES=/usr/share/vulkan/icd.d/lvp_icd.json xvfb-run -a -s '-screen 0 960x540x24' \
  timeout 10800 '$ENGINE/Engine/Binaries/Linux/UnrealEditor' '$DIR/HeroRTS.uproject' -game -vulkan \
  -SkipVulkanProfileCheck -AllowCPUDevices -AllowSoftwareRendering -ResX=960 -ResY=540 -windowed -nosound \
  -unattended -nosplash -stdout -FullStdOutLogOutput -benchmark -fps=6 -HeroPlaytest -HeroPlaytestShots \
  -HeroPlaytestShotEvery=$EVERY -HeroPlaytestMaxSeconds=$MAX ${PLAYTEST_ARGS:-} \
  '-ExecCmds=r.MotionBlurQuality 0,r.DepthOfFieldQuality 0' \
  '-ini:Engine:$RS:r.DynamicGlobalIlluminationMethod=0,$RS:r.ReflectionMethod=0,$RS:r.Shadow.Virtual.Enable=0'" > "$LOG" 2>&1
cp -a "$CFG/." "$DIR/Config/"
grep -E "PLAYTEST\|RESULT" "$LOG" | sed 's/.*PLAYTEST|//'
ls "$DIR/Saved/Screenshots/LinuxEditor/HeroPlaytest/" 2>/dev/null | wc -l | xargs echo "screenshots:"
