#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/.."

export CC_ARM=${CC_ARM:-aarch64-linux-gnu-gcc}
bash build.sh
LV2_PATH="$PWD/build/native" "${LV2INFO:-lv2info}" urn:plugarikehitys:usva >build/lv2info.txt
test "$(grep -c 'Port [0-9].*:' build/lv2info.txt)" = 14
build/native-host build/native/Usva.lv2/usva.so | tee results/native.txt
build/native-host build/native/Usva.lv2/usva.so bench | tee -a results/native.txt
"${QEMU:-qemu-aarch64}" -L "${ARM_SYSROOT:-$("$CC_ARM" -print-sysroot)}" build/dwarf-host build/dwarf/Usva.lv2/usva.so | tee results/qemu.txt
flags=(-g -O1 -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all -Isrc)
gcc "${flags[@]}" -fPIC -shared src/usva.c -lm -o build/san.so
gcc "${flags[@]}" tests/host.c -ldl -lm -o build/san-host
build/san-host build/san.so
sdk=${LV2_SDK:-/usr/include}
if [[ -f "$sdk/lilv-0/lilv/lilv.h" ]]; then sdk="$sdk/lilv-0"; fi
gcc -Wall -Wextra -I"$sdk/lv2" -I"$sdk/lilv" tests/lilv.c -l:liblilv-0.so.0 -lm -o build/lilv
LV2_PATH="$PWD/build/native" build/lilv
