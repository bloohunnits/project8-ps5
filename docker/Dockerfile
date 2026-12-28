# The PS5 toolchain for the build. It holds no game files.
FROM ubuntu:24.04
RUN apt-get update && DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends \
  clang-18 llvm-18-dev libclang-18-dev lld-18 libclang-cpp18-dev libclc-18 libclc-18-dev libllvmspirvlib-18-dev llvm-spirv-18 libclang-rt-18-dev \
  clang-20 llvm-20 lld-20 libc++-20-dev cmake ninja-build make g++ patch \
  spirv-tools glslang-tools bison flex pkg-config python3 python3-pip python3-mako python3-yaml python3-packaging python3-numpy python3-pil \
  git rsync wget unzip zip file xz-utils ca-certificates util-linux fonts-open-sans \
  libzstd-dev zlib1g-dev libelf-dev libdrm-dev libvulkan-dev libfreetype-dev libx11-dev libx11-xcb-dev libxcb1-dev libwayland-dev \
 && pip install --break-system-packages 'meson>=1.4,<1.10' zopfli \
 && cd /tmp && V=$(dpkg-query -W -f='${Version}' clang-18) \
 && wget -q "http://archive.ubuntu.com/ubuntu/pool/universe/l/llvm-toolchain-18/libclang-rt-18-dev_${V#*:}_amd64.deb" -O rt.deb \
 && dpkg-deb -x rt.deb rt && mkdir -p /usr/lib/llvm-18/lib/clang/18/lib/linux \
 && cp -n rt/usr/lib/llvm-18/lib/clang/18/lib/linux/libclang_rt.builtins-x86_64.a /usr/lib/llvm-18/lib/clang/18/lib/linux/ && rm -rf rt rt.deb \
 && for t in clang clang++ lld ld.lld llvm-ar llvm-ranlib llvm-nm llvm-strip llvm-objcopy llvm-config; do ln -sf /usr/lib/llvm-18/bin/$t /usr/local/bin/$t; done \
 && git config --system --add safe.directory '*' && git config --system advice.detachedHead false
