#!/bin/bash
# Builds the patched dock with Rust's GNU toolchain and Windhawk's clang.
# Usage: build-dock.sh [cargo arguments, default: build --release -p muelle]
set -e
T="$HOME/.rustup/toolchains/stable-x86_64-pc-windows-gnu/lib/rustlib/x86_64-pc-windows-gnu/bin"
export CC_x86_64_pc_windows_gnu="C:/PROGRA~1/Windhawk/Compiler/bin/clang-20.exe"
export CFLAGS_x86_64_pc_windows_gnu="--target=x86_64-w64-mingw32 -ffile-prefix-map=$USERPROFILE=src"
export AR_x86_64_pc_windows_gnu="$(cygpath -m "$T/llvm-ar.exe")"
# GNU ld lays out the import table wrongly for this program; LLD does not.
export CARGO_TARGET_X86_64_PC_WINDOWS_GNU_LINKER="$(cygpath -m "$T/rust-lld.exe")"
export CARGO_TARGET_X86_64_PC_WINDOWS_GNU_RUSTFLAGS="-Clinker-flavor=ld.lld -Clink-self-contained=yes --remap-path-prefix=$USERPROFILE\\.cargo=cargo --remap-path-prefix=$USERPROFILE\\.rustup=rustup --remap-path-prefix=E:\\MacUI=src"
export CARGO_TARGET_DIR="E:/MacUI/build/target-goi"
export PATH="/e/MacUI/build/tools:$T/self-contained:$PATH"
cd /e/MacUI/Muelle
[ $# = 0 ] && set -- build --release -p muelle
exec cargo +stable-x86_64-pc-windows-gnu "$@"
