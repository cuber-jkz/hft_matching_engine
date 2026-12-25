#include <gtest/gtest.h>
#include <cstddef>
#include <vector>
#include <random>
#include <algorithm>
#include "lob/naive/naive_order_book.hpp"
#include "lob/common/types.hpp"

using lob::naive::NaiveOrderBook;
using namespace lob;

std::random_device rd;
std::mt19937_64 rng(rd());
size_t get(size_t L, size_t R) {
    return std::uniform_int_distribution<int>(L, R)(rng);
}

TEST(NaiveOrderBookTest, EmptyAndBestQuotes) {
    NaiveOrderBook book;
    EXPECT_EQ(book.best_ask(), std::nullopt);
    EXPECT_EQ(book.best_bid(), std::nullopt);

    size_t n = 100;
    Price bask = 10000, bbid = 1;
    for(size_t i = 0; i < n; i++) {
        Order order;
        order.id = i + 1;
        order.price = get(1, 10000);
        order.qty = i + 1;
        order.side = lob::Side::Buy;
        order.type = OrderType::Limit;
        book.add_order(order);
        bbid = std::max(bbid, order.price);
    }
    EXPECT_EQ(book.best_bid(), bbid);
    for(size_t i = 0; i < n; i++) book.cancel_order(i + 1);

    for(size_t i = 0; i < n; i++) {
        Order order;
        order.id = n + i + 1;
        order.price = get(1, 10000);
        order.qty = i + 1;
        order.side = Side::Sell;
        order.type = OrderType::Limit;
        book.add_order(order);
        bask = std::min(bask, order.price);
    }
    EXPECT_EQ(book.best_ask(), bask);
}

TEST(NaiveOrderBookTest, ExactAndPartialFillAtMakerPrice) {
    NaiveOrderBook book;
    Order sell_order;
    sell_order.id = 1;
    sell_order.price = 100;
    sell_order.qty = 10;
    sell_order.side = Side::Sell;
    sell_order.type = OrderType::Limit;
    book.add_order(sell_order);

    Order buy_order;    
    buy_order.id = 2;
    buy_order.price = 105;
    buy_order.qty = 6;
    buy_order.side = Side::Buy;
    buy_order.type = OrderType::Limit;
    std::vector<TradeEvent> trades = book.add_order(buy_order);
    
    ASSERT_EQ(trades.size(), 1u);
    TradeEvent trade = trades[0];
    EXPECT_EQ(trade.price, 100);
    EXPECT_EQ(trade.qty, 6);
    EXPECT_EQ(book.order_count(), 1u);
    EXPECT_EQ(book.best_ask(), 100);
}

TEST(NaiveOrderBookTest, FifoTimePriority) {
    NaiveOrderBook book;
    Order sell_order;
    sell_order.id = 1;
    sell_order.price = 100;
    sell_order.qty = 5;
    sell_order.side = Side::Sell;
    sell_order.type = OrderType::Limit;
    book.add_order(sell_order);
    
    sell_order.id = 2;
    book.add_order(sell_order);

    Order buy_order;
    buy_order.id = 3;
    buy_order.price = 105;
    buy_order.qty = 7;
    buy_order.side = Side::Buy;
    buy_order.type = OrderType::Limit;
    std::vector<TradeEvent> trades = book.add_order(buy_order);

    ASSERT_EQ(trades.size(), 2u);
    EXPECT_EQ(trades[0].maker_order_id, 1);
    EXPECT_EQ(trades[1].maker_order_id, 2);
}

TEST(NaiveOrderBookTest, MultiLevelSweepAndEmptyLevelCleanup) {
    NaiveOrderBook book;
    Order sell_order;
    sell_order.id = 1;
    sell_order.price = 100;
    sell_order.qty = 5;
    sell_order.side = Side::Sell;
    sell_order.type = OrderType::Limit;
    book.add_order(sell_order);
    
    sell_order.id = 2;
    sell_order.price = 101;
    book.add_order(sell_order);

    Order buy_order;
    buy_order.id = 3;
    buy_order.price = 105;
    buy_order.qty = 10;
    buy_order.side = Side::Buy;
    buy_order.type = OrderType::Limit;
    book.add_order(buy_order);

    EXPECT_EQ(book.best_ask(), std::nullopt);
    EXPECT_EQ(book.order_count(), 0u);
}

TEST(NaiveOrderBookTest, MarketOrderDoesNotRest) {
    NaiveOrderBook book;
    Order sell_order;
    sell_order.id = 1;
    sell_order.price = 100;
    sell_order.qty = 5;
    sell_order.side = Side::Sell;
    sell_order.type = OrderType::Limit;
    book.add_order(sell_order);

    Order buy_order;
    buy_order.id = 2;
    buy_order.price = 105;
    buy_order.qty = 20;
    buy_order.side = Side::Buy;
    buy_order.type = OrderType::Market;
    std::vector<TradeEvent> trades = book.add_order(buy_order);

    ASSERT_EQ(trades.size(), 1u);
    EXPECT_EQ(trades[0].qty, 5);
    EXPECT_EQ(book.best_bid(), std::nullopt);
    EXPECT_EQ(book.order_count(), 0u);
}

TEST(NaiveOrderBookTest, CancelAndModifyQueuePriority) {
    NaiveOrderBook book;
    
    EXPECT_FALSE(book.cancel_order(1));

    Order sell_order;
    sell_order.id = 1;
    sell_order.price = 100;
    sell_order.qty = 5;
    sell_order.side = Side::Sell;
    sell_order.type = OrderType::Limit;
    book.add_order(sell_order);

    sell_order.id = 2;
    sell_order.price = 105;
    book.add_order(sell_order);
    ASSERT_EQ(book.best_ask(), 100);

    EXPECT_TRUE(book.cancel_order(1));
    EXPECT_EQ(book.best_ask(), 105);
    EXPECT_TRUE(book.cancel_order(2));
    EXPECT_EQ(book.best_ask(), std::nullopt);

    // 价格不变减量
    sell_order.id = 1;
    sell_order.price = 100;
    sell_order.qty = 10;
    book.add_order(sell_order);
    sell_order.id = 2;
    book.add_order(sell_order);
    book.modify_order(1, 100, 5);

    Order buy_order;
    buy_order.id = 3;
    buy_order.price = 105;
    buy_order.qty = 5;
    buy_order.side = Side::Buy;
    buy_order.type = OrderType::Limit;
    std::vector<TradeEvent> trades = book.add_order(buy_order);
    ASSERT_EQ(trades.size(), 1u);
    EXPECT_EQ(trades[0].maker_order_id, 1);

    book.cancel_order(1);
    book.cancel_order(2);
    book.cancel_order(3);

    // 价格不变加量
    sell_order.id = 1;
    sell_order.price = 100;
    sell_order.qty = 10;
    book.add_order(sell_order);
    sell_order.id = 2;
    book.add_order(sell_order);
    book.modify_order(1, 100, 15);

    buy_order.id = 3;
    buy_order.price = 105;
    buy_order.qty = 5;
    buy_order.side = Side::Buy;
    buy_order.type = OrderType::Limit;
    trades = book.add_order(buy_order);
    ASSERT_EQ(trades.size(), 1u);
    EXPECT_EQ(trades[0].maker_order_id, 2);
}