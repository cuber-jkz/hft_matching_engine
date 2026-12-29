# NexusForce 2.0.0-rc1 core

本项目可以通过 `NexusForce::core_shared` 使用从源码构建的 NexusForce core 动态库。

## 构建

```bash
scripts/build_nexusforce_core.sh
```

产物：

- 源码：`build-nexusforce-rc1/src`
- 共享库：`build-nexusforce-rc1/build/lib/Release/libNexusForceCore.so`

## 使用的配置子集

- C++20、Release、clang、Ninja
- 关闭 PostgreSQL/MySQL/SQLite/Redis/zlib/brotli/lz4/zstd/ICU，并关闭 locale 组件
- 关闭 tests/examples/benchmarks/docs、clang-format/clang-tidy、内存池全局 `new/delete` 覆盖
- SIMD 等级由 `config.json` 设为 AVX2；额外关闭 VAES，保留 AES-NI/PCLMUL

## 接入

在配置本项目时打开：

```bash
cmake -S . -B cmake-build-release-clang-x64 -DHFT_USE_NEXUSFORCE_CORE=ON
cmake --build cmake-build-release-clang-x64 --target test_nexusforce_core
ctest --test-dir cmake-build-release-clang-x64 -R nexusforce_core_smoke
```

启用后，`lob_core` 会以接口方式链接 `NexusForce::core_shared`。
