# 接入系统已装好的 GTest 并开启测试
find_package(GTest REQUIRED)

enable_testing()

include(GoogleTest)

add_executable(test_memory_pool test_memory_pool.cpp)
target_link_libraries(test_memory_pool PRIVATE lob_core GTest::gtest_main)
gtest_discover_tests(test_memory_pool)

add_executable(test_naive_order_book test_naive_order_book.cpp)
target_link_libraries(test_naive_order_book PRIVATE lob_core GTest::gtest_main)
gtest_discover_tests(test_naive_order_book)
