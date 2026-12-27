#!/bin/sh
# Biên dịch runtime.wasm và compiler.wasm (cần clang có target wasm32 và wasm-ld).
set -e
cd "$(dirname "$0")"
CF="--target=wasm32 -O3 -ffreestanding -fno-exceptions -fno-rtti -fno-builtin-printf -nostdlib -mbulk-memory -std=c++17 -Wall -Wno-unused-function -Wno-unused-variable"
clang++ $CF -c runtime/rt.cpp -o /tmp/rt.o
wasm-ld --no-entry --export-dynamic --export-memory --initial-memory=16777216 --max-memory=1073741824 --global-base=4096 -z stack-size=262144 --strip-all -o dist/runtime.wasm /tmp/rt.o
clang++ $CF -c compiler/main.cpp -o /tmp/cc.o
wasm-ld --no-entry --export-dynamic --export-memory --initial-memory=16777216 --max-memory=1073741824 -z stack-size=1048576 --strip-all -o dist/compiler.wasm /tmp/cc.o
ls -l dist
