#!/bin/sh
# build.sh — эмулятор в WASM: web/wasm.c -> build/md.wasm
set -e
cd "$(dirname "$0")/.."
mkdir -p build
clang --target=wasm32 -std=gnu11 -O3 -nostdlib -ffreestanding -fno-math-errno -mbulk-memory -msign-ext -mmutable-globals -Iweb/inc -Iemu -Wall -Wextra -Wno-misleading-indentation -Wno-unused-function \
      -Wl,--no-entry -Wl,--strip-all -Wl,-z,stack-size=65536 web/wasm.c -o build/md.wasm
ls -l build/md.wasm | awk '{print "md.wasm:", $5, "байт"}'
