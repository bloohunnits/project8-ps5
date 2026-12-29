#!/usr/bin/env bash
# Tony Hawk's Project 8 for PS5: builds the app folder from your own disc, in one step.
#
#   ./build.sh                          uses the .iso in the disc/ folder
#   ./build.sh /path/to/project8.iso    or a disc image anywhere
#   ./build.sh /path/to/folder         or a folder with the unpacked disc (default.xex is in it)
#   ./build.sh --anamod anamod-data.zip [disc.iso]    also adds AnaMod (download it yourself, see docs/guide.md)
#
# Needs Docker. The result is out/PPSA90608: copy that folder to your PS5.
set -euo pipefail
repo=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
full() { (cd -- "$(dirname -- "$1")" && printf '%s/%s\n' "$PWD" "$(basename -- "$1")"); }
stop() { echo "$*" >&2; exit 2; }
iso=; anamod=
while [ $# -gt 0 ]; do
  case $1 in
    --anamod) [ $# -gt 1 ] || stop "--anamod needs the path of anamod-data.zip"; anamod=$2; shift 2;;
    -h|--help) sed -n '2,9p' "${BASH_SOURCE[0]}" | sed 's/^# \{0,1\}//'; exit;;
    -*) stop "unknown option $1";;
    *) iso=$1; shift;;
  esac
done
if [ -z "$iso" ]; then
  for f in "$repo"/disc/*.iso "$repo"/disc/*.ISO; do [ -f "$f" ] && iso=$f && break; done
  [ -n "$iso" ] || stop "No disc image found. Put the .iso of your own disc in the disc/ folder, or run: ./build.sh /path/to/project8.iso"
fi
[ -f "$iso" ] || [ -f "$iso/default.xex" ] || stop "no disc image, or folder with default.xex, at: $iso"
[ -f "$repo/clang/ps5-clang.zip" ] || stop "clang/ps5-clang.zip is missing. clang/README.txt says where to get it."
[ -z "$anamod" ] || [ -f "$anamod" ] || stop "no such file: $anamod"
command -v docker >/dev/null || stop "Docker was not found. Install Docker Desktop (Windows, Mac) or Docker Engine (Linux) first."
docker info >/dev/null 2>&1 || stop "Docker is installed but not running. Start it and try again."
memory=$(docker info --format '{{.MemTotal}}')
[ "$memory" -ge 7500000000 ] || stop "Docker has less than 8 GB of memory. Raise it in Docker's settings, then try again."
image=${P8_IMAGE:-project8-ps5-builder}; volume=${P8_VOLUME:-project8-ps5-work}; out=${P8_OUT:-$repo/out}
mkdir -p "$out"; out=$(cd -- "$out" && pwd)
echo "Disc: $iso"
echo "== Toolchain (the first time downloads about 1 GB)"
docker build -q -t "$image" "$repo/docker" >/dev/null
at=/disc.iso; [ -f "$iso" ] || at=/disc
mounts=(-v "$repo":/repo:ro -v "$(full "$iso")":$at:ro -v "$volume":/work -v "$out":/out)
[ -z "$anamod" ] || mounts+=(-v "$(full "$anamod")":/anamod.zip:ro)
docker run --rm "${mounts[@]}" -e OWNER="$(id -u):$(id -g)" -e JOBS="${JOBS:-}" "$image" bash /repo/tools/build.sh
echo "Done: $out/PPSA90608"
echo "Copy that folder to /data/homebrew/ on your PS5. When updating, leave the user folder on the PS5 alone: it holds your saves."
