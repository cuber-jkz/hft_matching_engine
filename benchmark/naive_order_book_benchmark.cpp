#include <benchmark/benchmark.h>
#include "lob/naive/naive_order_book.hpp"
#include <algorithm>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <random>
#include <vector>

#ifdef HFT_BENCH_USE_POOL_ALLOCATOR
#    include <NeForce/core/memory/memory_pool.hpp>
#endif

#ifndef HFT_BENCH_IMPL
#    define HFT_BENCH_IMPL "unknown"
#endif

namespace {

#ifdef HFT_BENCH_USE_POOL_ALLOCATOR
    using BenchBook = lob::naive::BasicNaiveOrderBook<neforce::pool_allocator>;
#else
    using BenchBook = lob::naive::NaiveOrderBook;
#endif

    template <typename Book>
    std::unique_ptr<Book> make_book(const std::size_t expected_orders) {
        // 组件支持 expected_orders 构造时，利用 flat_unordered_map::reserve 预留索引容量；
        // 旧 std 头文件没有该构造，自动退化为默认构造，保证同一份基准源码可分别编译。
        if constexpr (std::constructible_from<Book, std::size_t>) {
            return std::make_unique<Book>(expected_orders);
        } else {
            static_cast<void>(expected_orders);
            return std::make_unique<Book>();
        }
    }

    constexpr std::uint64_t kPriceSeed = 0x9E3779B97F4A7C15ULL;
    constexpr std::uint64_t kCancelSeed = 0xD1B54A32D192ED03ULL;

    lob::Order make_order(std::uint64_t id, lob::Price price, lob::Qty qty, lob::Side side,
                          lob::OrderType type = lob::OrderType::Limit) {
        lob::Order order{};
        order.id = id;
        order.price = price;
        order.qty = qty;
        order.filled_qty = 0;
        order.timestamp = id;
        order.side = side;
        order.type = type;
        order.status = lob::OrderStatus::New;
        return order;
    }

    // 为每个订单生成互不相同的随机价格；固定种子保证 std/NeForce 两个实现使用完全相同的输入序列。
    std::vector<lob::Order> make_unique_price_orders(std::size_t count, lob::Side side, lob::Qty qty) {
        std::vector<lob::Price> prices(count);
        for (std::size_t i = 0; i < count; ++i) {
            prices[i] = static_cast<lob::Price>(i + 1);
        }
        std::mt19937_64 rng(kPriceSeed);
        std::shuffle(prices.begin(), prices.end(), rng);

        std::vector<lob::Order> orders;
        orders.reserve(count);
        for (std::size_t i = 0; i < count; ++i) {
            orders.push_back(make_order(static_cast<lob::OrderId>(i + 1), prices[i], qty, side));
        }
        return orders;
    }

    std::vector<lob::Order> make_same_price_orders(std::size_t count, lob::Price price, lob::Side side, lob::Qty qty) {
        std::vector<lob::Order> orders;
        orders.reserve(count);
        for (std::size_t i = 0; i < count; ++i) {
            orders.push_back(make_order(static_cast<lob::OrderId>(i + 1), price, qty, side));
        }
        return orders;
    }

    std::vector<lob::OrderId> make_shuffled_ids(std::size_t count) {
        std::vector<lob::OrderId> ids(count);
        for (std::size_t i = 0; i < count; ++i) {
            ids[i] = static_cast<lob::OrderId>(i + 1);
        }
        std::mt19937_64 rng(kCancelSeed);
        std::shuffle(ids.begin(), ids.end(), rng);
        return ids;
    }

    template <typename Book>
    void populate_book(Book& book, const std::vector<lob::Order>& orders) {
        for (const auto& order: orders) {
            auto trades = book.add_order(order);
            benchmark::DoNotOptimize(trades.size());
        }
    }

    void BM_AddOrder_UniquePrice(benchmark::State& state) {
        state.SetLabel(HFT_BENCH_IMPL);
        const auto count = static_cast<std::size_t>(state.range(0));
        const auto orders = make_unique_price_orders(count, lob::Side::Buy, 1);

        for (auto _: state) {
            state.PauseTiming();
            auto book = make_book<BenchBook>(count);
            state.ResumeTiming();

            std::size_t trade_count = 0;
            for (const auto& order: orders) {
                auto trades = book->add_order(order);
                trade_count += trades.size();
            }
            benchmark::DoNotOptimize(trade_count);
            benchmark::DoNotOptimize(book->order_count());

            state.PauseTiming();
            book.reset();
            state.ResumeTiming();
        }
    }

    void BM_AddOrder_SamePrice(benchmark::State& state) {
        state.SetLabel(HFT_BENCH_IMPL);
        const auto count = static_cast<std::size_t>(state.range(0));
        const auto orders = make_same_price_orders(count, 1'000'000, lob::Side::Buy, 1);

        for (auto _: state) {
            state.PauseTiming();
            auto book = make_book<BenchBook>(count);
            state.ResumeTiming();

            std::size_t trade_count = 0;
            for (const auto& order: orders) {
                auto trades = book->add_order(order);
                trade_count += trades.size();
            }
            benchmark::DoNotOptimize(trade_count);
            benchmark::DoNotOptimize(book->order_count());

            state.PauseTiming();
            book.reset();
            state.ResumeTiming();
        }
    }

    void BM_CancelOrder_Random(benchmark::State& state) {
        state.SetLabel(HFT_BENCH_IMPL);
        const auto count = static_cast<std::size_t>(state.range(0));
        const auto orders = make_unique_price_orders(count, lob::Side::Buy, 1);
        const auto cancel_ids = make_shuffled_ids(count);

        for (auto _: state) {
            state.PauseTiming();
            auto book = make_book<BenchBook>(count);
            populate_book(*book, orders);
            state.ResumeTiming();

            std::size_t removed = 0;
            for (auto id: cancel_ids) {
                removed += book->cancel_order(id) ? 1u : 0u;
            }
            benchmark::DoNotOptimize(removed);

            state.PauseTiming();
            book.reset();
            state.ResumeTiming();
        }
    }

    void BM_ModifyOrder_InPlace(benchmark::State& state) {
        state.SetLabel(HFT_BENCH_IMPL);
        const auto count = static_cast<std::size_t>(state.range(0));
        const auto orders = make_unique_price_orders(count, lob::Side::Buy, 10);

        for (auto _: state) {
            state.PauseTiming();
            auto book = make_book<BenchBook>(count);
            populate_book(*book, orders);
            state.ResumeTiming();

            std::size_t trade_count = 0;
            for (const auto& order: orders) {
                auto trades = book->modify_order(order.id, order.price, 5);
                trade_count += trades.size();
            }
            benchmark::DoNotOptimize(trade_count);
            benchmark::DoNotOptimize(book->order_count());

            state.PauseTiming();
            book.reset();
            state.ResumeTiming();
        }
    }

    void BM_MatchSweep_MultiLevel(benchmark::State& state) {
        state.SetLabel(HFT_BENCH_IMPL);
        const auto count = static_cast<std::size_t>(state.range(0));
        const auto asks = make_unique_price_orders(count, lob::Side::Sell, 1);
        const auto market_buy = make_order(static_cast<lob::OrderId>(count + 1), 0, static_cast<lob::Qty>(count),
                                           lob::Side::Buy, lob::OrderType::Market);

        for (auto _: state) {
            state.PauseTiming();
            auto book = make_book<BenchBook>(count);
            populate_book(*book, asks);
            state.ResumeTiming();

            auto trades = book->add_order(market_buy);
            benchmark::DoNotOptimize(trades.size());
            benchmark::DoNotOptimize(book->order_count());

            state.PauseTiming();
            book.reset();
            state.ResumeTiming();
        }
    }

    void BM_MatchSweep_SingleLevel(benchmark::State& state) {
        state.SetLabel(HFT_BENCH_IMPL);
        const auto count = static_cast<std::size_t>(state.range(0));
        const auto asks = make_same_price_orders(count, 1'000'000, lob::Side::Sell, 1);
        const auto market_buy = make_order(static_cast<lob::OrderId>(count + 1), 0, static_cast<lob::Qty>(count),
                                           lob::Side::Buy, lob::OrderType::Market);

        for (auto _: state) {
            state.PauseTiming();
            auto book = make_book<BenchBook>(count);
            populate_book(*book, asks);
            state.ResumeTiming();

            auto trades = book->add_order(market_buy);
            benchmark::DoNotOptimize(trades.size());
            benchmark::DoNotOptimize(book->order_count());

            state.PauseTiming();
            book.reset();
            state.ResumeTiming();
        }
    }

    void BM_BestQuote(benchmark::State& state) {
        state.SetLabel(HFT_BENCH_IMPL);
        const auto count = static_cast<std::size_t>(state.range(0));
        const auto bids = make_same_price_orders(count, 100, lob::Side::Buy, 1);
        const auto asks = make_same_price_orders(count, 200, lob::Side::Sell, 1);
        auto book = make_book<BenchBook>(count * 2);
        populate_book(*book, bids);
        populate_book(*book, asks);

        for (auto _: state) {
            auto bid = book->best_bid();
            auto ask = book->best_ask();
            benchmark::DoNotOptimize(bid.has_value());
            benchmark::DoNotOptimize(ask.has_value());
        }
    }

    BENCHMARK(BM_AddOrder_UniquePrice)->Arg(1024)->Arg(4096);
    BENCHMARK(BM_AddOrder_SamePrice)->Arg(1024)->Arg(4096);
    BENCHMARK(BM_CancelOrder_Random)->Arg(1024)->Arg(4096);
    BENCHMARK(BM_ModifyOrder_InPlace)->Arg(1024)->Arg(4096);
    BENCHMARK(BM_MatchSweep_MultiLevel)->Arg(1024)->Arg(4096);
    BENCHMARK(BM_MatchSweep_SingleLevel)->Arg(1024)->Arg(4096);
    BENCHMARK(BM_BestQuote)->Arg(4096);

} // namespace
