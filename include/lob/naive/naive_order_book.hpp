#pragma once
#include <functional>
#include <list>
#include <map>
#include <optional>
#include <unordered_map>
#include <vector>
#include <algorithm>
#include "lob/common/types.hpp"

namespace lob::naive {

class NaiveOrderBook {
public:
    // 提交新订单（Limit 或 Market），返回本次触发产生的所有成交回报
    std::vector<TradeEvent> add_order(Order order) {
        std::vector<TradeEvent> trades;
        if(order.qty == 0 || order_index_.contains(order.id)) { return trades; }
        
        if(order.side == Side::Buy) {
            match_order(order, asks_, bids_, trades);
        }
        else {
            match_order(order, bids_, asks_, trades);
        }
        return trades;
    }

    // 按 OrderId 撤单，找到并撤销返回 true，不存在返回 false
    bool cancel_order(OrderId id) {
        auto map_it = order_index_.find(id);
        if(map_it == order_index_.end()) { return false; }
        const OrderLocator& loc = map_it->second;
        OrderList& list = (loc.side == Side::Buy ? bids_[loc.price] : asks_[loc.price]);
        list.erase(loc.it);
        if(list.empty()) {
            if(loc.side == Side::Buy) { bids_.erase(loc.price); }
            else { asks_.erase(loc.price); }
        }
        order_index_.erase(id);
        return true;
    }

    // 改单（常见实现：改数量/价格，或简化为撤单+重下，先思考两者时间优先级的区别！）
    std::vector<TradeEvent> modify_order(OrderId id, Price new_price, Qty new_qty) {
        std::vector<TradeEvent> trades;
        auto map_it = order_index_.find(id);
        if (map_it == order_index_.end()) {
            return trades;
        }
        Order old = *map_it->second.it;
        if (new_qty == 0) {
            cancel_order(id);
        }
        else if (new_price == old.price && new_qty <= old.remaining_qty()) {
            auto it = order_index_[id].it;
            it->qty = it->filled_qty + new_qty;
        }
        else {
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

    // 盘口查询（空盘时返回 std::nullopt）
    [[nodiscard]] std::optional<Price> best_bid() const noexcept {
        if(bids_.empty()) { return std::nullopt; }
        return bids_.begin()->first;
    }
    [[nodiscard]] std::optional<Price> best_ask() const noexcept {
        if(asks_.empty()) { return std::nullopt; }
        return asks_.begin()->first;
    }
    [[nodiscard]] std::size_t order_count() const noexcept {
        return order_index_.size();
    }

private:
    using OrderList = std::list<Order>;
    using BidBook   = std::map<Price, OrderList, std::greater<Price>>; // 买盘降序
    using AskBook   = std::map<Price, OrderList, std::less<Price>>;    // 卖盘升序

    struct OrderLocator {
        Side side;
        Price price;
        OrderList::iterator it; // 用来 O(1) 从 std::list 里原地删节点！
    };

    BidBook bids_;
    AskBook asks_;
    std::unordered_map<OrderId, OrderLocator> order_index_;

    // TODO: 抽出撮合辅助函数（如 match_buy / match_sell，或模板化避免重复代码）
    template <typename OppositeBook, typename OwnBook>
    void match_order(Order& order, OppositeBook& opposite, OwnBook& own,
                    std::vector<TradeEvent>& trades) {
        while (order.remaining_qty() > 0 && !opposite.empty()) {
            auto level_it = opposite.begin();
            Price best_price = level_it->first;

            // 1. 限价单检查价格是否交叉，不交叉立刻 break
            if (order.type == OrderType::Limit) {
                bool crossed = (order.side == Side::Buy)
                                ? (order.price >= best_price)
                                : (order.price <= best_price);
                if (!crossed) { break; }
            }

            // 2. TODO: 遍历 level_it->second (这个价位的 OrderList 队列)
            //    每次取队头 resting = list.front()，算 trade_qty，更新双方 filled_qty & status，
            //    记录 TradeEvent（成交价用 resting.price！），resting 满额就 pop_front + 删 order_index_
            OrderList& list = level_it->second;
            while (order.remaining_qty() > 0 && !list.empty()) {
                auto& resting = list.front();
                Qty trade_qry = std::min(order.remaining_qty(), resting.remaining_qty());
                order.filled_qty += trade_qry, resting.filled_qty += trade_qry;

                trades.push_back({resting.id, order.id, resting.price, 
                    order.timestamp, trade_qry});
                
                if(order.remaining_qty() == 0) {
                    order.status = OrderStatus::Filled;
                }
                else {
                    order.status = OrderStatus::PartiallyFilled;
                }
                if(resting.remaining_qty() == 0) {
                    resting.status = OrderStatus::Filled;
                    order_index_.erase(resting.id);
                    list.pop_front();
                }
                else {
                    resting.status = OrderStatus::PartiallyFilled;
                }
            }
            // 3. TODO: 如果这个价位的 list 空了，opposite.erase(level_it) 清理空档
            if(list.empty()) {
                opposite.erase(level_it);
            }
        }

        // 4. TODO: 循环结束后，若 order.remaining_qty() > 0 && order.type == OrderType::Limit，
        //    挂入 own[order.price] 队尾，并把迭代器记录进 order_index_
        if(order.remaining_qty() > 0 && order.type == OrderType::Limit) {
            auto& own_list = own[order.price];
            own_list.push_back(order);
            order_index_[order.id] = {order.side, order.price, std::prev(own_list.end())};
        }
    }
};

} // namespace lob::naive