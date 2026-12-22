#!/bin/bash
# Saves a picture of every screen (UHeroUiTour): start, controls, fight, command view, pause, result,
# with Vulkan on the CPU (Mesa lavapipe) on a virtual display. Screenshots go to
# Saved/Screenshots/LinuxEditor/HeroUi/. Takes a few minutes.
# Needs once per container: apt-get install -y mesa-vulkan-drivers xvfb xauth
# Usage: scripts/cloud/ui-tour.sh [width] [height]
set -uo pipefail
ENGINE="${UE_ROOT:-/opt/ue-rootfs/home/ue4/UnrealEngine}"
DIR="$(cd "$(dirname "$0")/../.." && pwd)"
W="${1:-1920}"; H="${2:-1080}"
LOG=/tmp/herorts-ui-tour.log
RUNAS=$(getent passwd 1000 | cut -d: -f1)
rm -rf "$DIR/Saved/Screenshots/LinuxEditor/HeroUi"
chown -R 1000:1000 "$DIR"
CFG=$(mktemp -d); cp -a "$DIR/Config/." "$CFG/"
RS='[/Script/Engine.RendererSettings]'
# Same flags as playtest-render.sh: lavapipe fails the SM5 profile check; Lumen and virtual
# shadow maps are off because they are far too slow on a CPU.
su -s /bin/bash "$RUNAS" -c "VK_ICD_FILENAMES=/usr/share/vulkan/icd.d/lvp_icd.json xvfb-run -a -s '-screen 0 ${W}x${H}x24' \
  timeout 3600 '$ENGINE/Engine/Binaries/Linux/UnrealEditor' '$DIR/HeroRTS.uproject' -game -vulkan \
  -SkipVulkanProfileCheck -AllowCPUDevices -AllowSoftwareRendering -ResX=$W -ResY=$H -windowed -nosound \
  -unattended -nosplash -stdout -FullStdOutLogOutput -benchmark -fps=6 -HeroUiTour \
  '-ExecCmds=r.MotionBlurQuality 0,r.DepthOfFieldQuality 0' \
  '-ini:Engine:$RS:r.DynamicGlobalIlluminationMethod=0,$RS:r.ReflectionMethod=0,$RS:r.Shadow.Virtual.Enable=0'" > "$LOG" 2>&1
cp -a "$CFG/." "$DIR/Config/"
grep "UITOUR|" "$LOG" | sed 's/.*UITOUR| //'
ls "$DIR/Saved/Screenshots/LinuxEditor/HeroUi/" 2>/dev/null
