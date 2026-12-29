#include <gtest/gtest.h>
#include "lob/memory/fixed_block_memory_pool.hpp"
#include <NeForce/core/container/vector.hpp>

using lob::memory::FixedBlockMemoryPool;

// TODO: 需要通过 gcov 进行分支覆盖率统计

TEST(FixedBlockMemoryPoolTest, Alignment64Bytes) {
    constexpr neforce::size_t kCapacity = 16;
    constexpr neforce::size_t kAlign = 64;
    FixedBlockMemoryPool<neforce::uint64_t, kCapacity, kAlign> pool;

    neforce::vector<void*> ptrs;
    ptrs.reserve(kCapacity);

    for (neforce::size_t i = 0; i < kCapacity; ++i) {
        void* p = pool.allocate();
        ASSERT_NE(p, nullptr);
        EXPECT_EQ(reinterpret_cast<neforce::uintptr_t>(p) % kAlign, 0u);
        ptrs.push_back(p);
    }

    for (void* p: ptrs) {
        pool.deallocate(p);
    }
}

TEST(FixedBlockMemoryPoolTest, ExhaustionReturnsNullptr) {
    constexpr neforce::size_t kCapicity = 20;
    constexpr neforce::size_t kAlign = 64;
    FixedBlockMemoryPool<neforce::uint64_t, kCapicity, kAlign> pool;
    neforce::vector<void*> ptrs;
    ptrs.reserve(kCapicity);
    for (neforce::size_t i = 0; i < kCapicity; i++) {
        void* p = pool.allocate();
        ASSERT_NE(p, nullptr);
        EXPECT_EQ(reinterpret_cast<neforce::uintptr_t>(p) % kAlign, 0u);
        ptrs.push_back(p);
    }

    EXPECT_EQ(pool.free_count(), 0u);
    EXPECT_EQ(pool.allocate(), nullptr);
}

TEST(FixedBlockMemoryPoolTest, LifoHotCacheReuse) {
    constexpr neforce::size_t kCapicity = 20;
    constexpr neforce::size_t kAlign = 64;
    FixedBlockMemoryPool<neforce::uint64_t, kCapicity, kAlign> pool;
    void* p = pool.allocate();
    pool.deallocate(p);
    void* p2 = pool.allocate();
    EXPECT_EQ(p, p2);
}

namespace {
    struct TrackedObj {
        inline static int alive_count = 0;
        int value{0};

        explicit TrackedObj(int v) noexcept :
        value(v) {
            ++alive_count;
        }
        ~TrackedObj() noexcept { --alive_count; }
    };
} // namespace

TEST(FixedBlockMemoryPoolTest, ConstructAndDestroyLifecycle) {
    TrackedObj::alive_count = 0;
    FixedBlockMemoryPool<TrackedObj, 4> pool;
    TrackedObj* p1 = pool.construct(10);
    TrackedObj* p2 = pool.construct(20);
    ASSERT_NE(p1, nullptr);
    ASSERT_NE(p2, nullptr);
    EXPECT_EQ(p1->value, 10);
    EXPECT_EQ(p2->value, 20);
    EXPECT_EQ(TrackedObj::alive_count, 2);

    pool.destroy(p1);
    pool.destroy(p2);
    EXPECT_EQ(TrackedObj::alive_count, 0);
    EXPECT_EQ(pool.free_count(), 4u);

    pool.destroy(nullptr);
    EXPECT_EQ(TrackedObj::alive_count, 0);
    EXPECT_EQ(pool.free_count(), 4u);
}

TEST(FixedBlockMemoryPoolTest, SmallTypeNoCorruption) {
    constexpr neforce::size_t kCapicity = 8;
    FixedBlockMemoryPool<int, kCapicity> pool;
    neforce::vector<int*> p;
    for (neforce::size_t i = 0; i < kCapicity; i++) {
        p.push_back(pool.construct(static_cast<int>(i)));
    }
    for (neforce::size_t i = 0; i < kCapicity; i++) {
        ASSERT_NE(p[i], nullptr);
        EXPECT_EQ(*p[i], i);
    }
}
