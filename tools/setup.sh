# The setup program that runs once on the PS5, and the files it needs there (kit/). Nothing in them comes from the disc.
K=$W/kit C=$W/ps5-clang S=$W/src; O=$W/layer; B=$W/app; TOOL=$W/tool/ps5-native-tool; mkdir -p $K $W/setup
if [ ! -f $C/include/clang/Basic/Version.h ]; then
  rm -rf $C /tmp/pc; mkdir -p $C /tmp/pc; unzip -q /repo/clang/ps5-clang.zip -d /tmp/pc
  z=$(find /tmp/pc -name '*.tar.zst' | head -1); if [ -n "$z" ]; then (cd $C && cmake -E tar xf "$z"); else cp -r /tmp/pc/. $C/; fi
  [ -d $C/include ] || { d=$(dirname "$(find $C -maxdepth 3 -type d -name include | head -1)"); mv $d/* $C/; }; rm -rf /tmp/pc
fi
converter_parts() (
  set -e; export PS5_PAYLOAD_SDK=$SDK; source $SDK/toolchain/prospero.sh; unset DESTDIR; cd $O
  ninja -t targets all | sed -n 's/: C\(XX\)\?_COMPILER__.*//p' | grep '\.o$' | grep -E 'src/codegen/|thirdparty/disasm|disasm.dir' > $W/setup/objects.txt
  ninja -j$JOBS $(cat $W/setup/objects.txt)
)
run converter-ps5 converter_parts
# How the game's converted code is compiled, as plain compiler options, and every header it needs in one file
INC="-I/gen"; for d in $L/include $O/include $L/src $L/thirdparty $L/thirdparty/imgui $L/thirdparty/simde $L/thirdparty/spdlog/include $L/thirdparty/tomlplusplus/include $L/thirdparty/sdl3/include $S/Vulkan-Headers/include; do INC+=" -isystem $d"; done
kit() (
  set -e; export PS5_PAYLOAD_SDK=$SDK; rm -rf /gen /tmp/f; mkdir -p /tmp/f; cp -r $P/src/generated/upstream /gen; cd /tmp/f
  FLG="-march=znver2 -fPIC -ffunction-sections -fdata-sections -fvisibility=hidden -w -O3 -DNDEBUG -msse4.1 -fasynchronous-unwind-tables -g0 -fno-strict-aliasing -fno-char8_t -ffp-model=strict -DREXGLUE_BUILD_CONFIG=\"Release\" -DREX_PHYSICAL_OFFSET_IN_CODE=1 -fexceptions -fcxx-exceptions -frtti -ffile-prefix-map=$W/=./ -ffile-prefix-map=/gen/=./"
  touch /gen/X.cpp; sh $V/tooling/prospero-clang18 -### -x c++ -std=gnu++23 $FLG $INC -c /gen/X.cpp -o x.o 2>&1 | grep -- '"-cc1"' > line || true; rm /gen/X.cpp
  for f in /gen/*.cpp; do echo "$f"; done | FLG="$FLG" INC="$INC" xargs -P$JOBS -I{} sh -c 'sh $V/tooling/prospero-clang18 -x c++ -std=gnu++23 $FLG $INC -M -MF /tmp/f/$(basename {}).d {}'
  python3 $R/tools/make_kit.py line /tmp/f $K
  cp $B/game_glue.o $R/src/split/game.ld $R/src/split/game.map $K/; cp $R/src/setup/montserrat.raw $K/font.raw
  python3 $R/tools/make_background.py $R/sce_sys $K/background.raw; echo "$XEX_SHA256" > $K/disc.sha256
  sed -e "s#^game_root = .*#game_root = \"@DISC@\"#" -e "s#^file_path = .*#file_path = \"@DISC@/default.xex\"#" -e "s#^out_directory_path = .*#out_directory_path = \"@OUT@\"#" $G/thps_p8_manifest.toml > $K/manifest.toml
  (cd $K; cat args.txt headers.pack game_glue.o game.ld game.map manifest.toml disc.sha256; echo builder 1) | sha256sum | cut -c1-32 > $K/version.txt
  python3 $R/mods/ps5_buttons/draw.py $K/buttons.raw; sha256sum < $K/buttons.raw | cut -c1-32 > $K/buttons.txt
  cp $R/mods/hd_menu/menu.patch $K/menu.patch; sha256sum < $K/menu.patch | cut -c1-32 > $K/menu.txt
)
run kit kit
program() (
  set -e; export PS5_PAYLOAD_SDK=$SDK; cd $W/setup; X=$R/src/setup; T=$SDK/target
  COM="-target x86_64-unknown-freebsd9 -D__PROSPERO__=1 -D__SCE__=1 -fshort-wchar -fPIC -femulated-tls -fno-stack-protector -march=znver2 -nostdlibinc -O2 -w"
  for f in compiler_files linker; do /usr/lib/llvm-18/bin/clang++ $COM -nostdinc++ -isystem $T/include/c++/v1 -isystem $T/include -std=c++17 -fno-rtti -fno-exceptions -I$C/include -c $X/$f.cpp -o $f.o; done
  for f in disc loading buttons menu; do $SDK/bin/prospero-clang++ -std=gnu++20 -O3 -march=znver2 -fPIC -w -c $X/$f.cpp -o $f.o; done
  for f in screen fast_heap missing paths; do sh $V/tooling/prospero-clang18 -std=gnu17 -O2 -fPIC -march=znver2 -w -c $X/$f.c -o $f.o; done
  python3 $R/tools/compile_setup.py $X/setup.cpp setup.o
  source $V/tools/radv-link.sh; radv_link_recipe $V $SDK $V/.deps/native/radv-release/lib/libvulkan_radeon.ps5.a
  for n in fork link pathconf isatty mkstemp readlink setsid vfork realpath getcwd strsignal getpwnam_r statfs symlink wait4; do radv_link_flags+=("--defsym=$n=no_$n"); done
  for n in posix_madvise fstatfs umask getpwuid; do
    if $SDK/bin/llvm-nm --defined-only $T/lib/libps5platform.a 2>/dev/null | grep -q " T ps5_$n\$" && [[ ! " ${radv_link_flags[*]} " =~ "--defsym=$n=" ]]; then radv_link_flags+=("--defsym=$n=ps5_$n"); fi
  done
  echo '{ local: statfs; symlink; wait4; strsignal; getpwnam_r; sysconf; sbrk; realpath; getcwd; isatty; fork; link; pathconf; mkstemp; readlink; setsid; vfork; };' > local.map
  parts=$(sed "s#^#$O/#" objects.txt); kernel=$(grep -E 'src/(kernel|xam|xbdm)/' $B/layer.list | grep -v host_alloc_stub | sed "s#^#$O/#")
  /usr/bin/ld.lld-18 -m elf_x86_64 -pie -z max-page-size=0x4000 -mllvm -emulated-tls --hash-style=gnu "${radv_linker_script[@]}" --eh-frame-hdr --gc-sections "${radv_link_flags[@]}" \
    --version-script $N/app-symbols.map --exclude-libs=ALL --version-script local.map --no-dynamic-linker --error-limit=0 -e _start -o pie.elf \
    $B/app_crt_trace.o setup.o disc.o buttons.o menu.o loading.o screen.o compiler_files.o linker.o fast_heap.o missing.o paths.o $B/not_on_ps5.o $B/emutls.o $parts $kernel \
    --start-group $B/liblayer.a $C/lib/*.a $T/lib/libc++experimental.a $T/lib/libiconv.a --end-group $B/libSceAgc.so $B/libSceAgcDriver.so "${radv_link_inputs[@]}" --as-needed $T/lib/*.so
  $TOOL link --in pie.elf --out setup.elf --stub-dir $T/lib --stub $B/libSceAgc.so --stub $B/libSceAgcDriver.so --module-sdk 0x02000009 --companion-sdk 0x08050001 --file-name eboot.elf
  $TOOL self --sign --in setup.elf --out setup.bin --magic 0x1D3D154F; $TOOL self --inspect --file setup.bin | grep 'integrity: valid'
)
run setup program
