#!/usr/bin/env bash
# 从 NexusForce 2.0.0-rc1 构建 core-only 共享库。
#
# 用法：
#   scripts/build_nexusforce_core.sh
#   NEXUSFORCE_TARBALL=/path/to/nexusforce-2.0.0-rc1.tar.gz scripts/build_nexusforce_core.sh

set -euo pipefail

repo_root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
tarball="${NEXUSFORCE_TARBALL:-$HOME/下载/nexusforce-2.0.0-rc1.tar.gz}"
root="${NEXUSFORCE_ROOT:-$repo_root/build-nexusforce-rc1}"
compiler="${CXX:-clang++-20}"
jobs="${NEXUSFORCE_JOBS:-$(nproc)}"

if [[ ! -f "$tarball" ]]; then
    echo "cannot find NexusForce source core package: $tarball" >&2
    echo "please target path of nexusforce-2.0.0-rc1.tar.gz by NEXUSFORCE_TARBALL=..." >&2
    exit 1
fi

if [[ ! -f "$root/src/src/CMakeLists.txt" ]]; then
    mkdir -p "$root/src"
    tar xzf "$tarball" -C "$root/src"
fi

if ! grep -q "NexusForceCoreShared" "$root/src/src/CMakeLists.txt"; then
    patch -p1 -d "$root/src" < "$repo_root/scripts/patches/nexusforce-2.0.0-rc1-core-shared.patch"
fi

cmake -S "$root/src" -B "$root/build" -G Ninja \
    -DCMAKE_CXX_COMPILER="$compiler" \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_CXX_STANDARD=20 \
    -DNEXUSFORCE_ENABLE_POSTGRESQL=OFF \
    -DNEXUSFORCE_ENABLE_MYSQL=OFF \
    -DNEXUSFORCE_ENABLE_SQLITE3=OFF \
    -DNEXUSFORCE_ENABLE_REDIS=OFF \
    -DNEXUSFORCE_ENABLE_ZLIB=OFF \
    -DNEXUSFORCE_ENABLE_BROTLI=OFF \
    -DNEXUSFORCE_ENABLE_LZ4=OFF \
    -DNEXUSFORCE_ENABLE_ZSTD=OFF \
    -DNEXUSFORCE_ENABLE_ICU=OFF \
    -DNEXUSFORCE_ENABLE_LOCALE=OFF \
    -DNEXUSFORCE_USING_SQLCIPHER=OFF \
    -DNEXUSFORCE_MEMORY_POOL_GLOBAL_OVERRIDE=OFF \
    -DNEXUSFORCE_USING_VAES=OFF \
    -DNEXUSFORCE_BUILD_TESTS=OFF \
    -DNEXUSFORCE_BUILD_EXAMPLES=OFF \
    -DNEXUSFORCE_BUILD_BENCHMARKS=OFF \
    -DNEXUSFORCE_BUILD_DOCS=OFF \
    -DNEXUSFORCE_FORMAT=OFF \
    -DNEXUSFORCE_CLANG_TIDY=OFF

cmake --build "$root/build" --target NexusForceCoreShared -j "$jobs"

echo
echo "NexusForce core generated: $root/build/lib/Release/libNexusForceCore.so"
echo "open this library through: cmake -S . -B <build> -DHFT_USE_NEXUSFORCE_CORE=ON"
