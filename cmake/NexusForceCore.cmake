# 导入本机从 NexusForce 2.0.0-rc1 源码构建的 core-only 共享库。
#
# 构建产物：
#   <root>/src/include/NeForce/...                   头文件
#   <root>/build/lib/Release/libNexusForceCore.so*   只含 core 模块的共享库

set(HFT_NEXUSFORCE_CORE_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/build-nexusforce-rc1"
        CACHE PATH "Root of the locally built NexusForce core (contains src/include and build/)")

find_library(HFT_NEXUSFORCE_CORE_LIBRARY
        NAMES NexusForceCore
        PATHS "${HFT_NEXUSFORCE_CORE_ROOT}/build/lib/Release"
              "${HFT_NEXUSFORCE_CORE_ROOT}/build/lib"
        NO_DEFAULT_PATH)
find_path(HFT_NEXUSFORCE_CORE_INCLUDE_DIR
        NAMES NeForce/core/memory/memory_pool.hpp
        PATHS "${HFT_NEXUSFORCE_CORE_ROOT}/src/include"
        NO_DEFAULT_PATH)

if(NOT HFT_NEXUSFORCE_CORE_LIBRARY OR NOT HFT_NEXUSFORCE_CORE_INCLUDE_DIR)
    message(FATAL_ERROR
            "HFT_USE_NEXUSFORCE_CORE=ON but cannot found local NexusForce core build results,"
            "please build shared core library under HFT_NEXUSFORCE_CORE_ROOT=${HFT_NEXUSFORCE_CORE_ROOT} first,"
            "or direct to correct path by -DHFT_NEXUSFORCE_CORE_ROOT=...")
endif()

if(NOT TARGET NexusForce::core_shared)
    add_library(NexusForce::core_shared SHARED IMPORTED)
    set_target_properties(NexusForce::core_shared PROPERTIES
            IMPORTED_LOCATION "${HFT_NEXUSFORCE_CORE_LIBRARY}"
            INTERFACE_INCLUDE_DIRECTORIES "${HFT_NEXUSFORCE_CORE_INCLUDE_DIR}"
            INTERFACE_SYSTEM_INCLUDE_DIRECTORIES "${HFT_NEXUSFORCE_CORE_INCLUDE_DIR}"
            INTERFACE_LINK_LIBRARIES "atomic;pthread"
            INTERFACE_COMPILE_DEFINITIONS
            "NEXUSFORCE_VERSION_MAJOR=2;NEXUSFORCE_VERSION_MINOR=0;NEXUSFORCE_VERSION_PATCH=0;NEXUSFORCE_VERSION=\"2.0.0\";NEFORCE_USING_AES_NI;NEFORCE_USING_PCLMUL"
    )
endif()

message(STATUS "NexusForce core: ${HFT_NEXUSFORCE_CORE_LIBRARY}")
message(STATUS "NexusForce include: ${HFT_NEXUSFORCE_CORE_INCLUDE_DIR}")
