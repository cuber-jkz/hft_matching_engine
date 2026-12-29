# 若当前工具链默认无法解析 __cxa_call_terminate，就把系统运行库 libstdc++.so.6 追加到 CMAKE_CXX_STANDARD_LIBRARIES。
# 根本解决方式是让编译器使用与系统库匹配的 GCC 工具链，这里提供的是项目级兼容措施。

if(CMAKE_CROSSCOMPILING OR NOT CMAKE_SYSTEM_NAME STREQUAL "Linux")
    return()
endif()

if(NOT "stdc++" IN_LIST CMAKE_CXX_IMPLICIT_LINK_LIBRARIES)
    return()
endif()

include(CheckCXXSourceCompiles)
check_cxx_source_compiles([[
extern "C" void __cxa_call_terminate(void*);
int main() {
    __cxa_call_terminate(nullptr);
    return 0;
}
]] HFT_TOOLCHAIN_HAS_CXA_CALL_TERMINATE)

if(HFT_TOOLCHAIN_HAS_CXA_CALL_TERMINATE)
    return()
endif()

find_file(HFT_RUNTIME_LIBSTDCXX
        NAMES libstdc++.so.6
        PATHS /usr/lib/x86_64-linux-gnu /usr/lib64 /lib/x86_64-linux-gnu /lib64
        NO_DEFAULT_PATH)

if(NOT HFT_RUNTIME_LIBSTDCXX)
    message(WARNING
            "current C++ toolchain cannot analyse __cxa_call_terminate, and not found system libstdc++.so.6.")
    return()
endif()

set(CMAKE_REQUIRED_LIBRARIES "${HFT_RUNTIME_LIBSTDCXX}")
check_cxx_source_compiles([[
extern "C" void __cxa_call_terminate(void*);
int main() {
    __cxa_call_terminate(nullptr);
    return 0;
}
]] HFT_RUNTIME_LIBSTDCXX_HAS_CXA_CALL_TERMINATE)
unset(CMAKE_REQUIRED_LIBRARIES)

if(NOT HFT_RUNTIME_LIBSTDCXX_HAS_CXA_CALL_TERMINATE)
    message(WARNING
            "system libstdc++.so.6 (${HFT_RUNTIME_LIBSTDCXX}) cannot analyse __cxa_call_terminate，"
            "cannot fix ABI mismatch.")
    return()
endif()

set(CMAKE_CXX_STANDARD_LIBRARIES "${CMAKE_CXX_STANDARD_LIBRARIES} ${HFT_RUNTIME_LIBSTDCXX}")
message(STATUS
        "C++ toolchain don`t contain __cxa_call_terminate in libstdc++,"
        "${HFT_RUNTIME_LIBSTDCXX} system library have been appended.")
