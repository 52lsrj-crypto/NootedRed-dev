#!/bin/bash
# NootedRed 手动构建（无 Xcode，仅 CLT）。在 Mac 上以 admin 用户运行。
# 用法: bash ~/nr_dev/build_nred.sh [输出目录]
set -u
SRC="$HOME/nr_dev"
OUT="${1:-$HOME/nr_build_out2}"
CLANG=$(xcrun --find clang++ 2>/dev/null || echo /usr/bin/clang++)
SDKROOT=$(xcrun --show-sdk-path 2>/dev/null || echo "")

mkdir -p "$OUT"
cd "$SRC" || exit 1

INCS="-I$SRC/Lilu/Lilu -I$SRC/Lilu/Lilu/Headers -I$SRC/MacKernelSDK/Headers -I$SRC/NootedRed"
FLAGS="-std=c++20 -O2 -arch x86_64 -mmacosx-version-min=10.15 -mkernel -fapple-kext \
 -fno-exceptions -fno-rtti -fno-common -fno-builtin -fvisibility=hidden \
 -D__KERNEL__ -DKERNEL -DLILU_VERSION=170 \
 -nostdinc++ -isystem $SRC/MacKernelSDK/Headers"

ok=0; fail=0
: > "$OUT/build.log"
for f in $(find NootedRed -name '*.cpp' | sort); do
  o="$OUT/$(echo "$f" | tr '/' '_').o"
  if $CLANG $FLAGS $INCS -c "$f" -o "$o" 2>>"$OUT/build.log"; then
    ok=$((ok+1))
  else
    echo "FAILED: $f" >> "$OUT/build.log"
    fail=$((fail+1))
  fi
done
echo "compiled=$ok failed=$fail" | tee -a "$OUT/build.log"
[ "$fail" -ne 0 ] && { echo "BUILD FAILED, see $OUT/build.log"; exit 1; }

$CLANG -nostdlib -Wl,-kext -arch x86_64 -mmacosx-version-min=10.15 \
  -o "$OUT/NootedRed.bin" "$OUT"/*.o 2>>"$OUT/build.log"
echo "link_exit=$?" | tee -a "$OUT/build.log"
ls -l "$OUT/NootedRed.bin" | tee -a "$OUT/build.log"
file "$OUT/NootedRed.bin" | tee -a "$OUT/build.log"
