#!/bin/bash
# Compiles our PS5 code, links everything, and signs it for a jailbroken console. Output: $W/app/eboot.bin
set -euo pipefail
export PS5_PAYLOAD_SDK=$SDK; B=$W/app; O=$W/layer; TOOL=$W/tool/ps5-native-tool; CXX=$SDK/bin/prospero-clang++; CC=$SDK/bin/prospero-clang
mkdir -p $B; cd $B
$CXX -std=c++20 -O2 -fPIC -w -c $R/src/start_ps5.cpp -o start_ps5.o
sh $V/tooling/prospero-clang18 -std=c++20 -O2 -fno-exceptions -fno-rtti -DP8_TEXT_END=0xA000000 -c $R/src/app_crt_trace.cpp -o app_crt_trace.o
$CC -O2 -fPIC -c $R/src/not_on_ps5.c -o not_on_ps5.o
# thread_local storage must outlive the thread's destructors: the runtime only waits for them on Android.
sed -E 's/(define EMUTLS_SKIP_DESTRUCTOR_ROUNDS) 0/\1 2/' $W/src/PS5_PayloadSDK/libc/emutls.c > emutls.c; grep -q 'ROUNDS 2' emutls.c
$CC -O2 -fPIC -fvisibility=hidden -w -c emutls.c -o emutls.o
stub() { sh $V/tooling/prospero-clang18 -std=c11 -O2 -fPIC -c "$V/vendor/ps5/sdk/stubs/$2" -o $1.stub.o; $SDK/bin/prospero-lld --shared -soname $1.prx -o $1.so $1.stub.o; }
stub libSceAgc agc_canary_link_stub.c; stub libSceAgcDriver agc_driver_canary_link_stub.c
grep -vE 'cmake_pch|thirdparty/catch2|test' $W/layer-objects.txt > layer.list
rm -f liblayer.a; (cd $O; xargs $SDK/bin/llvm-ar rcs $B/liblayer.a < $B/layer.list)
# Our sources use the flags of the game's own main.cpp
python3 - <<'PY'
import json,os,shlex,subprocess,sys
from concurrent.futures import ThreadPoolExecutor
E=os.environ; W,R,L,P=E['W'],E['R'],E['L'],E['P']
c=[x for x in json.load(open(W+'/game/out/compile_commands.json')) if x['file'].endswith('build/src/main.cpp')][0]
a=shlex.split(c['command']); a[a.index('-c')+1]='@SRC'
a=[x for k,x in enumerate(a) if 'compat/' not in x and not (x=='-include' and 'compat/' in a[k+1])]
a+=['-I'+L+'/thirdparty/imgui','-I'+R+'/src','-I'+R+'/src/shim','-I'+P+'/src/build/src','-I'+P+'/src/generated/upstream']
def one(n):
    b=[R+'/src/'+n+'.cpp' if x=='@SRC' else x for x in a]; b[b.index('-o')+1]=W+'/app/'+n+'.o'
    return n,subprocess.run(b,cwd=c['directory'],capture_output=True,text=True)
bad=0
with ThreadPoolExecutor(int(E['JOBS'])) as ex:
    for n,r in ex.map(one,'plain_app unused_hooks shots hud fast_clock guest_timing guest_jobs guest_unpack remote profile zone tv delay'.split()):
        if r.returncode: bad=1; print(n,'\n'.join(l for l in r.stderr.splitlines() if 'error' in l)[:3000])
sys.exit(bad)
PY
source $V/tools/radv-link.sh
radv_link_recipe $V $SDK $V/.deps/native/radv-release/lib/libvulkan_radeon.ps5.a
for n in fork link pathconf isatty mkstemp readlink setsid vfork; do radv_link_flags+=("--defsym=$n=no_$n"); done
game="plain_app.o unused_hooks.o shots.o hud.o fast_clock.o guest_timing.o guest_jobs.o guest_unpack.o remote.o profile.o zone.o tv.o delay.o $(grep -v cmake_pch $W/game/objects.txt | sed "s#^#$W/game/out/#")"
if [ "${SPLIT:-1}" = 1 ]; then
  # The app without any game code, and the game code on its own in game_code.so. The compiled game files are the same ones as for one program.
  python3 $R/tools/game_key.py $W/game/thps_p8_manifest.toml $R/patches/rexglue-thp8.patch $LAYER_REV > $W/game/layer.key
  python3 $R/tools/split.py $B
  for f in game_glue app_glue; do $CC -fPIC -c $f.s -o $f.o; done
  for f in game_loader game_loader_ps5 connect; do $CC -std=gnu11 -O2 -fPIC -fvisibility=hidden -c $R/src/split/$f.c -o $f.o; done
  $CXX -std=c++20 -O2 -fPIC -w -DP8_SPLIT=1 -c $R/src/start_ps5.cpp -o start_ps5.o
  /usr/bin/ld.lld-18 -m elf_x86_64 -shared -z max-page-size=0x4000 -z now --hash-style=both --no-gc-sections -T $R/src/split/game.ld -soname game_code.so --version-script=$R/src/split/game.map -o game_code.full.so \
    game_glue.o $(cat game_objects.txt) > $W/logs/link-game.log 2>&1 || { sort $W/logs/link-game.log | uniq -c | sort -rn | head -30; exit 1; }
  $SDK/bin/llvm-strip -s game_code.full.so -o game_code.so
  game="plain_app.o unused_hooks.o shots.o hud.o fast_clock.o guest_timing.o guest_jobs.o guest_unpack.o remote.o profile.o zone.o tv.o delay.o app_glue.o game_loader.o game_loader_ps5.o connect.o $(cat app_objects.txt)"
fi
# The Xbox system functions are named by weak references only, which do not pull a file out of an archive.
kernel=$(grep -E 'src/(kernel|xam|xbdm)/' layer.list | grep -v host_alloc_stub | sed "s#^#$O/#")
# LLVM 18's linker: 20's turns the driver's optional commands into imports, 18's leaves them NULL as RADV expects.
/usr/bin/ld.lld-18 -m elf_x86_64 -pie -z max-page-size=0x4000 -mllvm -emulated-tls --hash-style=gnu "${radv_linker_script[@]}" --eh-frame-hdr --gc-sections "${radv_link_flags[@]}" \
  --version-script $N/app-symbols.map --exclude-libs=ALL --version-script $R/src/local.map --no-dynamic-linker --error-limit=0 --wrap=main --wrap=clock_gettime --wrap=pread --wrap=open --wrap=_ZN3rex8platform8SleepForENSt3__16chrono8durationIxNS1_5ratioILl1ELl1000000EEEEE \
  --wrap=_ZN3rex8platform6detail21RegisterCurrentThreadEv --wrap=_ZN3rex8platform20SetCurrentThreadNameENSt3__117basic_string_viewIcNS1_11char_traitsIcEEEE \
  --wrap=sceVideoOutOpen --wrap=sceVideoOutSubmitFlip --wrap=__imp__VdSwap --wrap=__imp__XamInputGetState -e _start -o pie.elf \
  app_crt_trace.o start_ps5.o not_on_ps5.o emutls.o $game $kernel --start-group liblayer.a $SDK/target/lib/libc++experimental.a $SDK/target/lib/libiconv.a --end-group \
  libSceAgc.so libSceAgcDriver.so "${radv_link_inputs[@]}" --as-needed $SDK/target/lib/*.so > $W/logs/link.log 2>&1 || { grep error $W/logs/link.log | sort | uniq -c | sort -rn | head -40; exit 1; }
# Imports that only modules an app cannot load would give: they would be address 0 on the console, so there must be none.
null=$(comm -23 <($SDK/bin/llvm-nm -D --undefined-only pie.elf | awk '$1=="U"{sub(/@.*/,"",$2);print $2}' | sort -u) \
  <(for l in $SDK/target/lib/*.so libSceAgc.so libSceAgcDriver.so; do case ${l##*/} in (libkernel_sys.so|libScePosixForWebKit.so) continue;; esac; $SDK/bin/llvm-nm -D --defined-only $l 2>/dev/null | awk '{print $NF}'; done | sort -u))
[ -z "$null" ] || { echo "The PS5 does not give apps these functions: $null"; exit 1; }
$TOOL link --in pie.elf --out eboot.elf --stub-dir $SDK/target/lib --stub libSceAgc.so --stub libSceAgcDriver.so --module-sdk 0x02000009 --companion-sdk 0x08050001 --file-name eboot.elf
$TOOL self --sign --in eboot.elf --out eboot.bin --magic 0x1D3D154F
$TOOL self --inspect --file eboot.bin | tail -3
