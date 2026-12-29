# 指定 CMake 的最低版本要求
cmake_minimum_required(VERSION 3.22)

# 定义项目名称和语言
project(LimitOrderBook LANGUAGES CXX)

# 兼容 clang 默认选中的 GCC 13 libstdc++.so 缺少 CXXABI_1.3.15 符号的问题
include(cmake/LibstdcxxCompat.cmake)

# 让 CTest 可以从构建根目录运行；tests/CMakeLists.txt 中仍保留 enable_testing()
enable_testing()

# 强制指定 C++ 标准（因为代码用了 namespace a::b，至少需要 C++17）
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# 创建纯头文件接口库 (Header-only INTERFACE library) 并暴露 include/ 目录
add_library(lob_core INTERFACE)
target_include_directories(lob_core INTERFACE
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:include>
)
target_compile_features(lob_core INTERFACE cxx_std_20)

# 开启严格告警，没有支持 MSVC 的设计故仅保留 GNUC 配置
target_compile_options(lob_core INTERFACE
        -Wall
        -Wextra
        -Wpedantic
        -Werror
)
# Release 模式下开启极速优化标志
target_compile_options(lob_core INTERFACE
        # O3 可能改变指令的排列和对齐方式，导致热点代码跨越缓存行或改变分支预测行为，在没有 benchmark 前回到 O2
        $<$<CONFIG:Release>:-O2>
        $<$<CONFIG:Release>:-march=native>
)

# 可选接入本机从源码构建的 NexusForce core 共享库（默认关闭，保持本库可独立移植）
option(HFT_USE_NEXUSFORCE_CORE "Link tests/benchmarks against a locally built NexusForce core shared library" OFF)
if(HFT_USE_NEXUSFORCE_CORE)
    include(cmake/NexusForceCore.cmake)
    # 只有真正 include NeForce 头文件的目标才会用到它；头文件目录按 SYSTEM 处理以免触发本库的 -Werror
    target_link_libraries(lob_core INTERFACE NexusForce::core_shared)
endif()

include(cmake/ClangFormat.cmake)

add_subdirectory(benchmark)
add_subdirectory(tests)
