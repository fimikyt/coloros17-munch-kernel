#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
: "${LLVM_BIN:?Set LLVM_BIN to the bin directory of Android NDK r27d LLVM}"
export PATH="$LLVM_BIN:$PATH"
out=${OUT_DIR:-out}
mkdir -p "$out"
cp "${CONFIG_FILE:-e404-release-19.config}" "$out/.config"
make O="$out" ARCH=arm64 CC=clang HOSTCC=clang LD=ld.lld AR=llvm-ar NM=llvm-nm OBJCOPY=llvm-objcopy OBJDUMP=llvm-objdump READELF=llvm-readelf STRIP=llvm-strip CROSS_COMPILE=aarch64-linux-gnu- CLANG_TRIPLE=aarch64-linux-gnu- LLVM=1 LLVM_IAS=1 CRYPTO_LIBS=-l:libcrypto.so.3 olddefconfig
make O="$out" ARCH=arm64 CC=clang HOSTCC=clang LD=ld.lld AR=llvm-ar NM=llvm-nm OBJCOPY=llvm-objcopy OBJDUMP=llvm-objdump READELF=llvm-readelf STRIP=llvm-strip CROSS_COMPILE=aarch64-linux-gnu- CLANG_TRIPLE=aarch64-linux-gnu- LLVM=1 LLVM_IAS=1 CRYPTO_LIBS=-l:libcrypto.so.3 -j"${JOBS:-4}" Image dtb dtbo.img
