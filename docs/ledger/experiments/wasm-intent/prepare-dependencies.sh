#!/usr/bin/env bash
# Qualification-only. Provide already downloaded official pinned artifacts; no install/network.
set -euo pipefail
A=$(realpath "${1:?directory with official archive names}")
D=$(realpath -m "${2:?new isolated dependency directory}")
test ! -e "$D"
printf '%s  %s\n' \
 29ed95916613a311b8ce018163974f00bbc681953a45461fd413242c308b1a1d "$A/wasi-sdk.deb" \
 cb4a48bae3de3c0ca99a67e05debbe4bfe48bea7f25ac71ee42fb3fd681ef93c "$A/wasmtime.whl" \
 2335b6c582a52654f94612bf10d2f4672805d05329aa6568b1d8cd9e5c6fb8e6 "$A/lua-5.4.9.tar.gz" \
 98087fd181d9070724f3fbc65c7377db03038eb92bd882374daff44940138821 "$A/libxml2-2.15.4.tar.xz" | sha256sum --check
mkdir -p "$D/toolchain/root" "$D/wheel/root" "$D/deps" "$D/out/lua-obj"
dpkg-deb -x "$A/wasi-sdk.deb" "$D/toolchain/root"
unzip -q "$A/wasmtime.whl" -d "$D/wheel/root"
tar -xf "$A/lua-5.4.9.tar.gz" -C "$D/deps"
tar -xf "$A/libxml2-2.15.4.tar.xz" -C "$D/deps"
sdk="$D/toolchain/root/opt/wasi-sdk/bin"
for f in "$D"/deps/lua-5.4.9/src/*.c; do
 case "${f##*/}" in lua.c|luac.c|onelua.c|liolib.c|loslib.c|linit.c)continue;;esac
 "$sdk/clang" -Os -Dl_signalT=int -ffunction-sections -fdata-sections -mllvm -wasm-enable-sjlj -mllvm -wasm-use-legacy-eh=false -c "$f" -o "$D/out/lua-obj/$(basename "${f%.c}").o"
done
"$sdk/llvm-ar" rcs "$D/out/liblua54-wasm.a" "$D"/out/lua-obj/*.o
cd "$D/deps/libxml2-2.15.4"
CC="$sdk/clang" AR="$sdk/llvm-ar" RANLIB="$sdk/llvm-ranlib" CFLAGS=-Os ./configure --host=wasm32-unknown-wasi --disable-shared --enable-static --without-threads --without-modules --without-iconv --without-python --without-zlib --without-http --without-catalog --without-debug --without-html --without-regexps --without-schemas --without-xpath --without-xptr --without-xinclude --without-pattern --without-valid --without-reader --without-writer
make -j2
printf '%s  %s\n' 2df70145297e90f650f54aa631f7b447d5e885beb0a6cb95bd426be8ceb43012 "$D/out/liblua54-wasm.a" 091cb873e4c93b43feb2b4fd9421bb09b5f7a5a7cf12434785fabb78d72e8f9d "$D/deps/libxml2-2.15.4/.libs/libxml2.a" | sha256sum --check
