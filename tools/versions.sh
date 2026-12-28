# Every outside source, fixed to one version.
XEX_SHA256=cfc732340e55defda400e25f03231aa9bb65fd9545b618212f69a4952384a5dd
LAYER_REV=9e927984667d6c81f5b099562607099bf50444f7     # github.com/theokyr/rexglue-thp8
GAME_REV=50ce2c5187d7a08c3fa084c654601fc5a83466d0      # github.com/theokyr/Project8Native
VULKAN_REV=7f492b4c6f67a4e8c8c67a4272cfeef22abea9cc    # github.com/mihawk-99/PS5_Vulkan
SDK_REV=b83202be73e930050e00de0f1b4d9ec46c0391bf       # github.com/mihawk-99/PS5_PayloadSDK
MESA_REV=1ba9874f478657ccf6da72ce55f0260164cc0bd0      # github.com/mihawk-99/PS5_Mesa
VKHEADERS_REV=2fa203425eb4af9dfc6b03f97ef72b0b5bcb8350 # github.com/KhronosGroup/Vulkan-Headers
VMA_REV=29b35ea4232688c0f42cdff0c10848290760a417       # github.com/GPUOpen-LibrariesAndSDKs/VulkanMemoryAllocator
LLVM_URL=https://github.com/llvm/llvm-project/releases/download/llvmorg-20.1.8/llvm-project-20.1.8.src.tar.xz
LLVM_SHA256=6898f963c8e938981e6c4a302e83ec5beb4630147c7311183cf61069af16333d
ICONV_URL=https://ftp.gnu.org/gnu/libiconv/libiconv-1.18.tar.gz
ICONV_SHA256=3b08f5f4f9b4eb82f151a7040bfd6fe6c6fb922efe4b1659c66ea933276965e8
ZLIB_URL=https://github.com/madler/zlib/releases/download/v1.3.1/zlib-1.3.1.tar.gz
ZLIB_SHA256=9a93b2b7dfdac77ceba5a558a580e74667dd6fede4585b91eefb60f03b72df23
# Names used by all steps
V=$W/src/PS5_Vulkan; N=$V/tooling/native; L=$W/src/rexglue-thp8; P=$W/src/Project8Native; SDK=$W/sdk
export V N L P SDK LAYER_REV
