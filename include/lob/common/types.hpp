#pragma once
#include <NeForce/core/typeinfo/types.hpp>

namespace lob {

    /**
     * @brief 订单唯一标识
     */
    using OrderId = neforce::uint64_t;

    /**
     * @brief 订单价格
     */
    using Price = neforce::int64_t;

    /**
     * @brief 订单数量
     */
    using Qty = neforce::uint32_t;

    /**
     * @brief 时间戳
     *
     * 纳秒或调用方约定的单调递增序号
     */
    using Timestamp = neforce::uint64_t;

    /**
     * @brief 订单方向
     */
    enum class Side : neforce::uint8_t {
        Buy = 0, ///< 买入
        Sell = 1 ///< 卖出
    };

    /**
     * @brief 订单类型
     */
    enum class OrderType : neforce::uint8_t {
        Limit = 0, ///< 限价单，按指定价格撮合
        Market = 1 ///< 市价单，立即尽可能成交
    };

    /**
     * @brief 订单生命周期
     */
    enum class OrderStatus : neforce::uint8_t {
        New = 0,         ///< 新订单
        PartiallyFilled, ///< 部分成交
        Filled,          ///< 全部成交
        Canceled         ///< 已撤销
    };

    /**
     * @brief 获取相反的交易方向
     * @param s 订单方向
     * @return Buy 返回 Sell，Sell 返回 Buy
     */
    constexpr Side opposite(Side s) noexcept { return static_cast<Side>(static_cast<neforce::uint8_t>(s) ^ 1); }

    /**
     * @brief 订单领域模型
     *
     * 描述一笔委托的身份、价格、数量、成交进度与状态
     *
     * @note id 在订单簿内必须唯一
     * @note 未显式初始化的字段由调用方负责设置
     */
    struct Order {
        OrderId id;                           ///< 订单唯一标识
        Price price;                          ///< 委托价格，市价单撮合时忽略此字段
        Timestamp timestamp{0};               ///< 订单时间戳
        Qty qty;                              ///< 原始委托数量
        Qty filled_qty{0};                    ///< 已成交数量
        Side side;                            ///< 买卖方向
        OrderType type;                       ///< 订单类型
        OrderStatus status{OrderStatus::New}; ///< 订单当前状态

        /**
         * @brief 获取剩余未成交数量。
         * @return qty - filled_qty
         * @pre filled_qty 不得大于 qty
         */
        NEFORCE_NODISCARD Qty remaining_qty() const noexcept { return qty - filled_qty; }
    };
    static_assert(sizeof(Order) == 40, "Order size must be 40 bytes");

    /**
     * @brief 成交回报事件
     *
     * 记录一次撮合成交的双方订单、成交价格、数量和时间
     *
     * @note 当前撮合实现以被动方的挂单价作为成交价，并使用主动方订单的 timestamp 作为成交时间戳
     */
    struct TradeEvent {
        OrderId maker_order_id; ///< 被动方订单标识
        OrderId taker_order_id; ///< 主动方订单标识
        Price price;            ///< 成交价格，取 maker 挂单价
        Timestamp timestamp;    ///< 成交时间戳，取 taker 订单 timestamp
        Qty qty;                ///< 本次成交数量
    };
    static_assert(sizeof(TradeEvent) == 40, "TradeEvent size must be 40 bytes");

} // namespace lob
