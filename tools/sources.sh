# Fetches each source at its fixed version and applies our patches.
mkdir -p $W/src $W/dl
get() { # name, repository, revision, [patch], [submodules]
  local d=$W/src/$1 patch=${4:-} key=$3; [ -z "$patch" ] || key="$3 $(sha256sum < $patch | cut -c1-16)"
  have src-$1 "$key" && return
  echo "$1"; mkdir -p $d; [ -d $d/.git ] || { git -C $d init -q; git -C $d remote add origin https://github.com/$2; }
  git -C $d cat-file -e "$3^{commit}" 2>/dev/null || run fetch-$1 git -C $d fetch --depth 1 origin $3
  git -C $d checkout -qf $3; git -C $d clean -fdq
  [ -z "${5:-}" ] || run modules-$1 git -C $d submodule update --init --depth 1 --jobs 6
  [ -z "$patch" ] || git -C $d apply --whitespace=nowarn $patch
  mark src-$1 "$key"
}
file() { # address, hash
  local f=$W/dl/${1##*/}; [ -f $f ] && echo "$2  $f" | sha256sum -c --quiet 2>/dev/null && return
  echo "${1##*/}"; wget -q --tries=3 "$1" -O $f; echo "$2  $f" | sha256sum -c --quiet
}
get PS5_Vulkan mihawk-99/PS5_Vulkan $VULKAN_REV
get PS5_PayloadSDK mihawk-99/PS5_PayloadSDK $SDK_REV
get PS5_Mesa mihawk-99/PS5_Mesa $MESA_REV
get Vulkan-Headers KhronosGroup/Vulkan-Headers $VKHEADERS_REV
get VulkanMemoryAllocator GPUOpen-LibrariesAndSDKs/VulkanMemoryAllocator $VMA_REV
get rexglue-thp8 theokyr/rexglue-thp8 $LAYER_REV $R/patches/rexglue-thp8.patch modules
get Project8Native theokyr/Project8Native $GAME_REV $R/patches/project8native.patch
file $LLVM_URL $LLVM_SHA256; file $ICONV_URL $ICONV_SHA256; file $ZLIB_URL $ZLIB_SHA256
