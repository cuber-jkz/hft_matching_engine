#pragma once
#include <concepts>
#include <cstdint>

namespace lob {

using OrderId   = std::uint64_t;
using Price     = std::int64_t;   // 整型定点数，如 100.25 -> 1002500
using Qty       = std::uint32_t;
using Timestamp = std::uint64_t;  // 纳秒时间戳或单调递增序号

// C++20 Concept：编译期约束价格必须是整型（杜绝误传 float/double）
template <typename T>
concept IntegralPrice = std::integral<T>;

enum class Side : std::uint8_t {
    Buy  = 0,
    Sell = 1
};

enum class OrderType : std::uint8_t {
    Limit  = 0,
    Market = 1
};

enum class OrderStatus : std::uint8_t {
    New = 0,
    PartiallyFilled,
    Filled,
    Canceled
};

constexpr Side opposite(Side s) noexcept {
    return static_cast<Side>(static_cast<std::uint8_t>(s) ^ 1);
}

// TODO 1: 设计 struct Order（包含 id, price, qty, filled_qty, timestamp, side, type, status）
struct Order {
    OrderId id;
    Price price;
    Timestamp timestamp{0};
    Qty qty;
    Qty filled_qty{0};
    Side side;
    OrderType type;
    OrderStatus status{OrderStatus::New};
    [[nodiscard]] Qty remaining_qty() const noexcept { return qty - filled_qty; }
};
static_assert(sizeof(Order) == 40, "Order size must be 40 bytes");

// TODO 2: 设计 struct TradeEvent（成交回报：maker_order_id, taker_order_id, price, qty, timestamp）
struct TradeEvent {
    OrderId maker_order_id;
    OrderId taker_order_id;
    Price price;
    Timestamp timestamp;
    Qty qty;
};
static_assert(sizeof(TradeEvent) == 40, "TradeEvent size must be 40 bytes");

} // namespace lob