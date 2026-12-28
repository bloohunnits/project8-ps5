# The Xbox 360 layer, twice: its code converter for this machine, and every other part for the PS5.
VK="-DVulkan_INCLUDE_DIR=$W/src/Vulkan-Headers/include -DREXGLUE_VMA_INCLUDE_DIR=$W/src/VulkanMemoryAllocator/include"
mkdir -p $W/host $W/layer
converter() (
  set -e; [ -f $W/libvulkan.so ] || echo 'void rex_vk_stub(void){}' | clang-20 -shared -fPIC -x c - -o $W/libvulkan.so
  cmake -S $L -B $W/host -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_COMPILER=clang-20 -DCMAKE_CXX_COMPILER=clang++-20 -DCMAKE_EXE_LINKER_FLAGS=-fuse-ld=lld-20 \
   -DCMAKE_SHARED_LINKER_FLAGS=-fuse-ld=lld-20 -DCMAKE_CXX_STANDARD=23 -DREXGLUE_BUILD_TESTS=OFF -DREXGLUE_ENABLE_TRACY=OFF -DVulkan_LIBRARY=$W/libvulkan.so $VK
  ninja -C $W/host -j$JOBS rexglue
)
layer() (
  set -e; source $SDK/toolchain/prospero.sh; unset DESTDIR
  [ -f $W/libvulkan_stub.a ] || { echo 'void rex_vk_stub(void){}' | $CC -x c -c - -o /tmp/s.o; $AR rcs $W/libvulkan_stub.a /tmp/s.o; }
  # SDL uses its own text conversion: libiconv needs a function the console does not give to apps.
  $CMAKE -S $L -B $W/layer -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_VERBOSE_MAKEFILE=OFF -DCMAKE_EXPORT_COMPILE_COMMANDS=ON \
   -DCMAKE_C_FLAGS=-march=znver2 -DCMAKE_CXX_FLAGS=-march=znver2 -DCMAKE_CXX_STANDARD=23 -DREXGLUE_BUILD_TESTS=OFF -DREXGLUE_ENABLE_TRACY=OFF -DREXGLUE_GPU_COUNTERS=ON -DLIBC_HAS_ICONV_H=0 -DICONV_IN_LIBC=0 -DICONV_IN_LIBICONV=0 -DVulkan_LIBRARY=$W/libvulkan_stub.a $VK
  cd $W/layer; ninja -t targets all | sed -n 's/: C\(XX\)\?_COMPILER__.*//p' | grep '\.o$' | grep -vE 'src/(codegen|rexglue)/' > $W/layer-objects.txt
  ninja -j$JOBS $(cat $W/layer-objects.txt)
)
run converter converter
export REXGLUE=$(find $L/out $W/host -type f -name rexglue -perm -1 | head -1); [ -n "$REXGLUE" ] || { echo "the converter was not built"; exit 1; }
run layer layer
echo "$(wc -l < $W/layer-objects.txt) parts"
