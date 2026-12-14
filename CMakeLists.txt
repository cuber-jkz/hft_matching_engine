# 指定 CMake 的最低版本要求
cmake_minimum_required(VERSION 3.22)

# 定义项目名称和语言
project(LimitOrderBook LANGUAGES CXX)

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

# 开启严格告警（针对 GCC / Clang；如果是 MSVC 可用 /W4 /WX）
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(lob_core INTERFACE
        -Wall
        -Wextra
        -Wpedantic
        -Werror
    )
    # Release 模式下开启极速优化标志
    target_compile_options(lob_core INTERFACE
    $<$<CONFIG:Release>:-O3>
    $<$<CONFIG:Release>:-march=native>
    )
endif()

# 接入系统已装好的 GTest 并开启测试
find_package(GTest REQUIRED)
enable_testing()

add_subdirectory(tests)