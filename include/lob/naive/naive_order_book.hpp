#pragma once
#include "lob/common/types.hpp"
#include <NeForce/core/container/flat_unordered_map.hpp>
#include <NeForce/core/container/list.hpp>
#include <NeForce/core/container/map.hpp>
#include <NeForce/core/container/vector.hpp>
#include <NeForce/core/functional/functor.hpp>
#include <NeForce/core/hash/hash.hpp>
#include <NeForce/core/memory/memory_pool.hpp>
#include <NeForce/core/memory/standard_allocator.hpp>
#include <NeForce/core/utility/optional.hpp>

namespace lob::naive {

    /**
     * @brief 基准订单簿
     * @tparam Alloc 容器分配器模板
     *
     * 使用按价格排序的红黑树维护价格档位，每个档位内使用 FIFO 订单链表，
     * 并通过 OrderId 到订单位置的扁平哈希索引支持撤单和改单。
     *
     * 撮合遵循价格-时间优先原则。
     *
     * @warning 本类不是线程安全的
     */
    template <template <typename> class Alloc = neforce::pool_allocator>
    class BasicNaiveOrderBook {
    public:
        /**
         * @brief 单次操作返回的成交回报序列类型
         */
        using TradeVector = neforce::vector<TradeEvent, Alloc<TradeEvent>>;

        /**
         * @brief 构造空订单簿
         * @param expected_orders 预计同时活跃的订单数，大于 0 时据此预留订单索引容量
         */
        explicit BasicNaiveOrderBook(const neforce::size_t expected_orders = 0) {
            if (expected_orders > 0) {
                order_index_.reserve(expected_orders);
            }
        }

        /**
         * @brief 提交新订单并执行撮合
         * @param order 新订单，id 必须唯一，qty 为 0 时忽略该订单，Market 订单不使用 price
         * @return 本订单触发的成交回报，无成交时为空
         *
         * 新订单作为 taker 先与对手盘按价格-时间优先撮合，若是限价单且仍有剩余数量，
         * 剩余部分会挂入本方盘口，同一价格档位内按 FIFO 顺序成交。
         *
         * @note id 已存在时订单会被忽略并返回空结果
         * @note 调用方通常应将 filled_qty 设为 0、status 设为 New
         * @note Market 订单不会挂单，流动性不足时未成交部分直接丢弃
         */
        TradeVector add_order(Order order) {
            TradeVector trades;
            if (order.qty == 0 || order_index_.contains(order.id)) {
                return trades;
            }

            if (order.side == Side::Buy) {
                this->match_order(order, asks_, bids_, trades);
            } else {
                this->match_order(order, bids_, asks_, trades);
            }
            return trades;
        }

        /**
         * @brief 撤销一笔挂单
         * @param id 待撤销订单的标识
         * @return 找到并撤销成功返回 true，订单不存在返回 false
         * @note 已完全成交或已撤销的订单不在索引中
         */
        bool cancel_order(OrderId id) {
            auto map_it = order_index_.find(id);
            if (map_it == order_index_.end()) {
                return false;
            }
            const OrderLocator& loc = map_it->second;
            const Order& order = *loc.it;
            const Side side = order.side;
            const Price price = order.price;
            OrderList& list = (side == Side::Buy ? bids_[price] : asks_[price]);
            list.erase(loc.it);
            if (list.empty()) {
                if (side == Side::Buy) {
                    bids_.erase(price);
                } else {
                    asks_.erase(price);
                }
            }
            order_index_.erase(map_it);
            return true;
        }

        /**
         * @brief 修改订单的价格和/或剩余数量
         * @param id 待修改订单的标识
         * @param new_price 新价格
         * @param new_qty 新的剩余数量
         * @return 重新提交路径产生的成交回报，原地修改、撤单或订单不存在时为空
         *
         * new_qty 表示新的剩余数量，而不是包含已成交部分的累计总量：
         * - new_qty == 0：撤销该订单，返回空结果
         * - 价格不变且 new_qty <= 当前剩余数量：原地更新数量，保留原有队列时间优先级
         * - 价格变化或剩余量增加：撤销后以相同 id、新价格和新数量重新提交，重置 filled_qty/status 并按新订单重新撮合，失去原有时间优先级
         *
         * @note 重新提交的订单沿用原订单 id，并可能立即与对手盘成交
         */
        TradeVector modify_order(OrderId id, Price new_price, Qty new_qty) {
            TradeVector trades;
            auto map_it = order_index_.find(id);
            if (map_it == order_index_.end()) {
                return trades;
            }
            Order& old = *map_it->second.it;
            if (new_qty == 0) {
                cancel_order(id);
            } else if (new_price == old.price && new_qty <= old.remaining_qty()) {
                old.qty = old.filled_qty + new_qty;
            } else {
                Order next = old;
                cancel_order(id);
                next.filled_qty = 0;
                next.status = OrderStatus::New;
                next.qty = new_qty;
                next.price = new_price;
                trades = add_order(next);
            }
            return trades;
        }

        /**
         * @brief 获取当前最优买价
         * @return 买盘最高价，买盘为空时返回 neforce::none
         */
        NEFORCE_NODISCARD neforce::optional<Price> best_bid() const noexcept {
            if (bids_.empty()) {
                return neforce::none;
            }
            return bids_.begin()->first;
        }
        /**
         * @brief 获取当前最优卖价
         * @return 卖盘最低价，卖盘为空时返回 neforce::none
         */
        NEFORCE_NODISCARD neforce::optional<Price> best_ask() const noexcept {
            if (asks_.empty()) {
                return neforce::none;
            }
            return asks_.begin()->first;
        }
        /**
         * @brief 获取当前挂单数量
         * @return 订单索引中的活跃挂单数量
         */
        NEFORCE_NODISCARD neforce::size_t order_count() const noexcept { return order_index_.size(); }

        /**
         * @brief 预留订单索引容量
         * @param expected_orders 预计同时活跃的订单数
         */
        void reserve(const neforce::size_t expected_orders) { order_index_.reserve(expected_orders); }

    private:
        using OrderList = neforce::list<Order, Alloc<neforce::list_node<Order>>>;

        using BidBook = neforce::map<Price, OrderList, neforce::greater<Price>,
                                     Alloc<neforce::rb_tree_node<neforce::pair<const Price, OrderList>>>>; // 买盘降序

        using AskBook = neforce::map<Price, OrderList, neforce::less<Price>,
                                     Alloc<neforce::rb_tree_node<neforce::pair<const Price, OrderList>>>>; // 卖盘升序

        struct OrderLocator {
            OrderList::iterator it;
        };

        using OrderIndex =
                neforce::flat_unordered_map<OrderId, OrderLocator, neforce::hash<OrderId>, neforce::equal_to<OrderId>,
                                            Alloc<neforce::pair<OrderId, OrderLocator>>>;

        BidBook bids_;
        AskBook asks_;
        OrderIndex order_index_;

        // TODO: 抽出撮合辅助函数（如 match_buy / match_sell，或模板化避免重复代码）
        template <typename OppositeBook, typename OwnBook>
        void match_order(Order& order, OppositeBook& opposite, OwnBook& own, TradeVector& trades) {
            while (order.remaining_qty() > 0 && !opposite.empty()) {
                auto level_it = opposite.begin();
                Price best_price = level_it->first;

                // 1. 限价单检查价格是否交叉，不交叉立刻 break
                if (order.type == OrderType::Limit) {
                    bool crossed =
                            (order.side == Side::Buy) ? (order.price >= best_price) : (order.price <= best_price);
                    if (!crossed) {
                        break;
                    }
                }

                // 2. TODO: 遍历 level_it->second (这个价位的 OrderList 队列)
                //    每次取队头 resting = list.front()，算 trade_qty，更新双方 filled_qty & status，
                //    记录 TradeEvent（成交价用 resting.price！），resting 满额就 pop_front + 删 order_index_
                OrderList& list = level_it->second;
                while (order.remaining_qty() > 0 && !list.empty()) {
                    auto& resting = list.front();
                    Qty trade_qry = neforce::min(order.remaining_qty(), resting.remaining_qty());
                    order.filled_qty += trade_qry, resting.filled_qty += trade_qry;

                    trades.push_back({resting.id, order.id, resting.price, order.timestamp, trade_qry});

                    if (order.remaining_qty() == 0) {
                        order.status = OrderStatus::Filled;
                    } else {
                        order.status = OrderStatus::PartiallyFilled;
                    }
                    if (resting.remaining_qty() == 0) {
                        resting.status = OrderStatus::Filled;
                        order_index_.erase(resting.id);
                        list.pop_front();
                    } else {
                        resting.status = OrderStatus::PartiallyFilled;
                    }
                }
                // 3. TODO: 如果这个价位的 list 空了，opposite.erase(level_it) 清理空档
                if (list.empty()) {
                    opposite.erase(level_it);
                }
            }

            // 4. TODO: 循环结束后，若 order.remaining_qty() > 0 && order.type == OrderType::Limit，
            //    挂入 own[order.price] 队尾，并把迭代器记录进 order_index_
            if (order.remaining_qty() > 0 && order.type == OrderType::Limit) {
                auto& own_list = own[order.price];
                own_list.push_back(order);
                order_index_.emplace(order.id, OrderLocator{neforce::prev(own_list.end())});
            }
        }
    };

    /**
     * @brief 使用 neforce::standard_allocator 的基准订单簿
     */
    using StandardNaiveOrderBook = BasicNaiveOrderBook<neforce::standard_allocator>;

    /**
     * @brief 默认订单簿，使用 neforce::pool_allocator
     */
    using NaiveOrderBook = BasicNaiveOrderBook<neforce::pool_allocator>;

} // namespace lob::naive
