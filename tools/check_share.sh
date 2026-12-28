#!/bin/bash
# Run before publishing: fails if the project holds game files, code made from the game, build results or private details.
cd "$(dirname "${BASH_SOURCE[0]}")/.."; bad=0; no() { echo "FOUND $1:"; echo "$2" | head -10; bad=1; }
files=$(find . -type f -not -path './.git/*' -not -path './out/*' -not -path './disc/*' -not -name .DS_Store -not -name ps5-clang.zip -not -name my-build.sh -not -path './sce_sys/*.png' -not -path './sce_sys/*.dds' -not -path './sce_sys/*.at9')
x=$(find disc -type f ! -name README.txt 2>/dev/null; [ -d out ] && echo out); [ -z "$x" ] || echo "note: git ignores these, but do not zip them: $(echo $x)"
okay='^\./(docs/[a-z0-9-]+\.jpg|src/setup/montserrat\.raw)$'   # our screenshots, and an open font
x=$(echo "$files" | grep -vE "$okay" | grep -iE '\.(iso|xex|xen|pak|pab|bik|bin|elf|o|a|so|prx|at9|dds|xma|fsb|dll|exe|png|jpg)$'); [ -z "$x" ] || no "game files or build results" "$x"
x=$(echo "$files" | grep -vE "$okay" | tr '\n' '\0' | xargs -0 file | grep -vE 'text|JSON|empty|source'); [ -z "$x" ] || no "files that are not text" "$x"
x=$(echo "$files" | tr '\n' '\0' | xargs -0 grep -lE 'DEFINE_REX_FUNC|PPC_FUNC_IMPL|_recomp\.[0-9]+\.cpp' | grep -v check_share); [ -z "$x" ] || no "code made from the game" "$x"
x=$(echo "$files" | grep -vE "licenses/third-party/|tools/release.py" | tr '\n' '\0' | xargs -0 grep -nE '/Users/|/home/[a-z]|192\.168\.|10\.0\.[0-9]|[A-Za-z0-9._%+-]+@(gmail|icloud|outlook|yahoo)|(gh[pousr]_|sk-|AKIA)[A-Za-z0-9]{16}' | grep -v check_share); [ -z "$x" ] || no "private details" "$(echo "$x" | cut -c1-160)"
x=$(find . -type f -size +1M -not -path './.git/*' -not -path './clang/*' -not -path './sce_sys/*' -not -path './out/*' -not -path './disc/*'); [ -z "$x" ] || no "big files" "$x"
[ $bad = 0 ] && echo "clean: $(echo "$files" | wc -l | tr -d ' ') files"; exit $bad
