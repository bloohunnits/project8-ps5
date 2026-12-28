#!/bin/bash
# Runs inside the container. /repo: this project, /disc.iso: your disc, /work: sources and objects (kept between builds), /out: the result.
set -euo pipefail
export R=/repo W=/work ID=PPSA99808 D=/work/disc
source $R/tools/versions.sh
A=/out/$ID; LOG=$W/logs; mkdir -p $LOG $W/done $A
trap 'chown -R "${OWNER:-0:0}" /out 2>/dev/null || true' EXIT
step() { printf '\n== %s (%s)\n' "$1" "$(date +%H:%M:%S)"; }
# run <name> <command...>: quiet, with the end of its log when it fails. Any failing line inside stops it (a plain "||" would switch that off).
run() {
  local n=$1 r; shift; set +e; ( set -e; "$@" ) > "$LOG/$n.log" 2>&1; r=$?; set -e
  [ $r = 0 ] || { echo "FAILED: $n"; grep -E 'error|FAILED' "$LOG/$n.log" | head -20 || true; tail -15 "$LOG/$n.log"; exit 1; }
}
have() { [ -f $W/done/$1 ] && [ "$(cat $W/done/$1)" = "$2" ]; }
mark() { echo "$2" > $W/done/$1; }
cores=$(nproc); room=$(( $(awk '/MemTotal/{print $2}' /proc/meminfo) / 1700000 )); export JOBS=${JOBS:-$(( room < 1 ? 1 : room < cores ? room : cores ))}

step "1/9 Your disc"
if [ -f /disc/default.xex ]; then export D=/disc
elif [ ! -f /disc.iso ]; then echo "Docker cannot see your disc image. Put it in this project's disc folder, or share its folder in Docker's settings."; exit 1
elif ! have disc "$XEX_SHA256" || [ ! -f $D/default.xex ]; then
  rm -rf $D; python3 -I $R/tools/unpack_disc.py /disc.iso $D
fi
echo "$XEX_SHA256  $D/default.xex" | sha256sum -c --quiet || { echo "This is not the supported release (World v1.0, USA and Europe). See docs/install.md."; exit 1; }
[ $D = /disc ] || mark disc "$XEX_SHA256"

step "2/9 Public sources"
source $R/tools/sources.sh

step "3/9 PS5 toolchain"
run sdk bash $V/tools/setup-native-dependencies.sh
source $R/tools/toolchain.sh

step "4/9 Graphics driver"
# It must find LLVM 18, not the parts of LLVM 20 that the other steps use.
mv /usr/bin/llvm-config-20 /usr/bin/hidden-llvm-config-20
run radv bash $V/tools/build-radv.sh release
mv /usr/bin/hidden-llvm-config-20 /usr/bin/llvm-config-20

step "5/9 Xbox 360 layer"
source $R/tools/layer.sh

step "6/9 Converting your copy of the game"
source $R/tools/game.sh

step "7/9 Linking"
bash $R/tools/link.sh

step "8/9 Setup program for the PS5"
[ -f $R/clang/ps5-clang.zip ] || { echo "clang/ps5-clang.zip is missing. See clang/README.txt."; exit 1; }
source $R/tools/setup.sh

step "9/9 App folder"
rm -rf $A/kit $A/sce_sys $A/sce_module $A/mods/ps5_buttons; mkdir -p $A/kit $A/sce_sys $A/sce_module $A/mods
cp $W/app/eboot.bin $W/setup/setup.bin $A/; cp $W/kit/* $A/kit/; cp $W/tool/libc.prx $A/sce_module/; cp $R/sce_sys/param.json $A/sce_sys/
python3 $R/tools/make_icon.py $R/sce_sys $A/sce_sys/icon0.png
for f in pic0.dds pic1.dds snd0.at9; do [ ! -f $R/sce_sys/$f ] || cp $R/sce_sys/$f $A/sce_sys/; done
P8_DISC=$D python3 $R/mods/ps5_buttons/make.py $A/mods/ps5_buttons
if [ -f /anamod.zip ]; then rm -rf $A/mods/z_anamod; run anamod env P8_DISC=$D python3 $R/tools/make_anamod.py /anamod.zip $A/mods/z_anamod; echo "AnaMod added"; fi
du -sh $A | cut -f1
