#include <benchmark/benchmark.h>
#include "lob/memory/fixed_block_memory_pool.hpp"
#include <cstddef>
#include <cstdint>
#include <vector>

#ifndef HFT_BENCH_IMPL
#    define HFT_BENCH_IMPL "unknown"
#endif

namespace {

    constexpr std::size_t kPoolCapacity = 1u << 18;
    constexpr std::size_t kPoolAlignment = 64;

    struct Node {
        std::uint64_t a;
        std::uint64_t b;
        std::uint64_t c;
        std::uint64_t d;
    };

    // 使用用户提供的构造函数，避免编译器把 construct/destroy 及其异常保护完全优化掉。
    struct Constructed {
        std::uint64_t value;
        explicit Constructed(std::uint64_t v) :
        value(v) {}
    };

    struct NothrowConstructed {
        std::uint64_t value;
        explicit NothrowConstructed(std::uint64_t v) noexcept :
        value(v) {}
    };

    using NodePool = lob::memory::FixedBlockMemoryPool<Node, kPoolCapacity, kPoolAlignment>;
    using ConstructedPool = lob::memory::FixedBlockMemoryPool<Constructed, kPoolCapacity, kPoolAlignment>;
    using NothrowConstructedPool = lob::memory::FixedBlockMemoryPool<NothrowConstructed, kPoolCapacity, kPoolAlignment>;

    void BM_AllocateDeallocate(benchmark::State& state) {
        state.SetLabel(HFT_BENCH_IMPL);
        NodePool pool;
        for (auto _: state) {
            void* block = pool.allocate();
            benchmark::DoNotOptimize(block);
            pool.deallocate(block);
        }
    }

    void BM_BatchAllocateDeallocate(benchmark::State& state) {
        state.SetLabel(HFT_BENCH_IMPL);
        const auto batch = static_cast<std::size_t>(state.range(0));
        NodePool pool;
        std::vector<void*> blocks(batch);

        for (auto _: state) {
            for (std::size_t i = 0; i < batch; ++i) {
                blocks[i] = pool.allocate();
            }
            benchmark::DoNotOptimize(blocks.data());
            for (std::size_t i = 0; i < batch; ++i) {
                pool.deallocate(blocks[i]);
            }
        }
    }

    void BM_ConstructDestroy(benchmark::State& state) {
        state.SetLabel(HFT_BENCH_IMPL);
        ConstructedPool pool;
        for (auto _: state) {
            Constructed* object = pool.construct(42);
            benchmark::DoNotOptimize(object->value);
            pool.destroy(object);
        }
    }

    void BM_BatchConstructDestroy(benchmark::State& state) {
        state.SetLabel(HFT_BENCH_IMPL);
        const auto batch = static_cast<std::size_t>(state.range(0));
        ConstructedPool pool;
        std::vector<Constructed*> objects(batch);

        for (auto _: state) {
            std::uint64_t sum = 0;
            for (std::size_t i = 0; i < batch; ++i) {
                objects[i] = pool.construct(static_cast<std::uint64_t>(i));
                sum += objects[i]->value;
            }
            benchmark::DoNotOptimize(sum);
            for (std::size_t i = 0; i < batch; ++i) {
                pool.destroy(objects[i]);
            }
        }
    }

    void BM_ConstructDestroy_Noexcept(benchmark::State& state) {
        state.SetLabel(HFT_BENCH_IMPL);
        NothrowConstructedPool pool;
        for (auto _: state) {
            NothrowConstructed* object = pool.construct(42);
            benchmark::DoNotOptimize(object->value);
            pool.destroy(object);
        }
    }

    void BM_BatchConstructDestroy_Noexcept(benchmark::State& state) {
        state.SetLabel(HFT_BENCH_IMPL);
        const auto batch = static_cast<std::size_t>(state.range(0));
        NothrowConstructedPool pool;
        std::vector<NothrowConstructed*> objects(batch);

        for (auto _: state) {
            std::uint64_t sum = 0;
            for (std::size_t i = 0; i < batch; ++i) {
                objects[i] = pool.construct(static_cast<std::uint64_t>(i));
                sum += objects[i]->value;
            }
            benchmark::DoNotOptimize(sum);
            for (std::size_t i = 0; i < batch; ++i) {
                pool.destroy(objects[i]);
            }
        }
    }

    BENCHMARK(BM_AllocateDeallocate);
    BENCHMARK(BM_BatchAllocateDeallocate)->Arg(64)->Arg(256)->Arg(1024);
    BENCHMARK(BM_ConstructDestroy);
    BENCHMARK(BM_BatchConstructDestroy)->Arg(64)->Arg(256)->Arg(1024);
    BENCHMARK(BM_ConstructDestroy_Noexcept);
    BENCHMARK(BM_BatchConstructDestroy_Noexcept)->Arg(64)->Arg(256)->Arg(1024);

} // namespace
