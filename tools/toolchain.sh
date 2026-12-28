# Our copy of the PS5 payload SDK with LLVM 20's C++ runtime, zlib and libiconv, plus the packaging tool.
key="$(sha256sum < $R/patches/libcxx.patch | cut -c1-16) $SDK_REV $LLVM_SHA256 $ICONV_SHA256 $ZLIB_SHA256"
runtime() (
  source $SDK/toolchain/prospero.sh; rm -rf /tmp/b $SDK/target/include/c++/v1
  $CMAKE -G "Unix Makefiles" -S $W/src/llvm/runtimes -B /tmp/b -DCMAKE_INSTALL_PREFIX=$PS5_SYSROOT -DCMAKE_BUILD_TYPE=Release -DCMAKE_VERBOSE_MAKEFILE=OFF \
   -DCMAKE_CXX_FLAGS="-nostdlib++" -DLLVM_ENABLE_RUNTIMES="libunwind;libcxxabi;libcxx" -DLLVM_INCLUDE_TESTS=OFF \
   -DLIBCXX_INCLUDE_TESTS=OFF -DLIBCXX_INCLUDE_BENCHMARKS=OFF -DLIBCXXABI_INCLUDE_TESTS=OFF -DLIBUNWIND_INCLUDE_TESTS=OFF \
   -DLIBCXX_ENABLE_STATIC=YES -DLIBCXX_ENABLE_RTTI=YES -DLIBCXX_ENABLE_EXCEPTIONS=YES -DLIBCXX_ENABLE_THREADS=YES \
   -DLIBCXX_ENABLE_SHARED=NO -DLIBCXX_ENABLE_ABI_LINKER_SCRIPT=NO -DLIBCXX_CXX_ABI=libcxxabi \
   -DLIBCXXABI_ENABLE_STATIC=YES -DLIBCXXABI_ENABLE_EXCEPTIONS=YES -DLIBCXXABI_ENABLE_THREADS=YES \
   -DLIBCXXABI_USE_LLVM_UNWINDER=YES -DLIBCXXABI_ENABLE_SHARED=NO -DLIBCXXABI_USE_COMPILER_RT=NO \
   -DLIBUNWIND_ENABLE_STATIC=YES -DLIBUNWIND_ENABLE_THREADS=YES -DLIBUNWIND_IS_BAREMETAL=YES \
   -DLIBUNWIND_ENABLE_SHARED=NO -DLIBUNWIND_USE_COMPILER_RT=NO
  make -C /tmp/b -j$JOBS install DESTDIR=/
  grep -q '_LIBCPP_VERSION 2001' $PS5_SYSROOT/include/c++/v1/__config
  ls -la $PS5_SYSROOT/lib/{libc++,libc++abi,libunwind,libc++experimental}.a
)
libraries() (
  set -e; source $SDK/toolchain/prospero.sh; unset DESTDIR; rm -rf /tmp/z /tmp/i; mkdir /tmp/z /tmp/i
  tar xzf $W/dl/${ZLIB_URL##*/} -C /tmp/z --strip 1; cd /tmp/z
  CHOST=x86_64-pc-freebsd CFLAGS="-O2 -fPIC" ./configure --static --prefix=$PS5_SYSROOT; make -j$JOBS libz.a; cp libz.a $PS5_SYSROOT/lib/; cp zlib.h zconf.h $PS5_SYSROOT/include/
  tar xzf $W/dl/${ICONV_URL##*/} -C /tmp/i --strip 1; cd /tmp/i
  CFLAGS="-O2 -fPIC" ./configure --host=x86_64-pc-freebsd --enable-static --disable-shared --disable-nls --prefix=$PS5_SYSROOT
  make lib/localcharset.h; make -C lib -j$JOBS; cp lib/.libs/libiconv.a $PS5_SYSROOT/lib/; cp include/iconv.h.inst $PS5_SYSROOT/include/iconv.h
)
tool() (
  set -e; mkdir -p $W/tool; cd $W/tool
  clang++ -std=c++20 -O2 $N/native_app_builder.cpp $N/self_container.cpp $N/elf_object.cpp $N/sce_module_writer.cpp -lz -o ps5-native-tool
  clang++ -std=c++20 -O2 $N/libc_builder.cpp -o libc-builder; ./libc-builder $N/runtime/api-surface.txt $N/runtime/imports.txt libc.raw.elf
  ./ps5-native-tool self --sign --in libc.raw.elf --out libc.prx
  echo "$(cut -d' ' -f1 $V/runtime/libc.prx.sha256)  libc.prx" | sha256sum -c -
)
if ! have toolchain "$key"; then
  rm -rf $SDK $W/src/llvm; cp -a $V/.deps/native/ps5-payload-sdk $SDK; mkdir -p $W/src/llvm
  T=llvm-project-20.1.8.src; tar xJf $W/dl/${LLVM_URL##*/} -C $W/src/llvm --strip 1 $T/cmake $T/runtimes $T/libcxx $T/libcxxabi $T/libunwind $T/libc $T/llvm/cmake $T/llvm/utils $T/third-party
  patch -d $W/src/llvm -p1 -s < $R/patches/libcxx.patch
  run libcxx runtime; run libraries libraries; run tool tool
  mark toolchain "$key"
fi
