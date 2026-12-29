# Google Benchmark 性能测试套件

find_package(benchmark CONFIG QUIET)
if(NOT TARGET benchmark::benchmark OR NOT TARGET benchmark::benchmark_main)
    message(WARNING "Google Benchmark not found — skipping benchmark build.")
    return()
endif()

if(NOT HFT_USE_NEXUSFORCE_CORE)
    message(WARNING "HFT_USE_NEXUSFORCE_CORE=OFF — NeForce benchmark suite is skipped.")
    return()
endif()

function(add_hft_benchmark target source)
    add_executable(${target} ${source})
    target_link_libraries(${target} PRIVATE lob_core benchmark::benchmark_main)
    set(_impl "NeForce")
    if(ARGC GREATER 2)
        set(_impl "${ARGV2}")
    endif()
    target_compile_definitions(${target} PRIVATE HFT_BENCH_IMPL="${_impl}")
endfunction()

add_hft_benchmark(bench_memory_pool memory_pool_benchmark.cpp)
add_hft_benchmark(bench_naive_order_book naive_order_book_benchmark.cpp)
add_hft_benchmark(bench_naive_order_book_pool naive_order_book_benchmark.cpp "NeForce+pool_allocator")
target_compile_definitions(bench_naive_order_book_pool PRIVATE HFT_BENCH_USE_POOL_ALLOCATOR)

add_executable(bench_naive_order_book_pool_warm
        naive_order_book_benchmark.cpp
        warm_system_pool_main.cpp)
target_link_libraries(bench_naive_order_book_pool_warm PRIVATE lob_core benchmark::benchmark)
target_compile_definitions(bench_naive_order_book_pool_warm PRIVATE
        HFT_BENCH_USE_POOL_ALLOCATOR
        HFT_BENCH_IMPL="NeForce+pool_allocator_warmed")
