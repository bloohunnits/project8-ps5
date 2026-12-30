# Converts the game's program from your disc to C++ and compiles it for the PS5. This code is made from the game: never share it.
G=$W/game; mkdir -p $G/cmake $P/src/generated/upstream
sed -e "s#^game_root = .*#game_root = \"$D\"#" -e "s#^file_path = .*#file_path = \"$D/default.xex\"#" $P/src/config/thps_p8_manifest.toml > $P/src/config/thps_p8_manifest.local.toml
{ sed -e "s#^out_directory_path = .*#out_directory_path = \"$P/src/generated/upstream\"#" -e 's#^sdk_version = .*#sdk_version = "0.11.0"#' $P/src/config/thps_p8_manifest.local.toml; echo; cat $P/src/config/upstream-mmio-site-probe.toml; } > $G/thps_p8_manifest.toml
key="$(python3 $R/tools/game_key.py $G/thps_p8_manifest.toml $R/patches/rexglue-thp8.patch $LAYER_REV | cut -c1-16) $LAYER_REV"   # only what the game code depends on
convert() ( cd $G; $REXGLUE codegen thps_p8_manifest.toml )
if ! have converted "$key"; then run convert convert; mark converted "$key"; fi
sed -e "s#@L@#$L#g" -e "s#@O@#$W/layer#g" -e "s#@W@#$W#g" -e "s#@REXGLUE@#$REXGLUE#g" $R/tools/rexglueConfig.cmake.in > $G/cmake/rexglueConfig.cmake
compile() (
  set -e; source $SDK/toolchain/prospero.sh; unset DESTDIR
  $CMAKE -S $P/src/build -B $G/out -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_EXPORT_COMPILE_COMMANDS=ON \
   -DCMAKE_CXX_FLAGS="-march=znver2 -fPIC -ffunction-sections -fdata-sections -fvisibility=hidden -w" -Drexglue_DIR=$G/cmake \
   -DTHPS_P8_REXGLUE_HOST_EXECUTABLE=$REXGLUE -DTHPS_NATIVE_PRESENTER=OFF -DBUILD_TESTING=OFF -DTHPS_NATIVE_REPLACEMENT=OFF -DTHPS_P8_ZLIB_STATIC=$SDK/target/lib/libz.a
  cd $G/out; ninja -t inputs thps_p8 | grep '\.o$' | grep -E 'recompiled.dir|retired_material_dispatch|cmake_pch' | sort -u > $G/objects.txt
  ninja -j$JOBS $(cat $G/objects.txt)
)
run game compile
echo "$(wc -l < $G/objects.txt) parts"
