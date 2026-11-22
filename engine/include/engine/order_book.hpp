#pragma once
#include "types.hpp"
#include <cstddef>
#include <cstdint>
#include <map>
#include <functional>
#include <optional>
#include <stdexcept>
#include <span>
#include <deque>
#include <cstddef>

template <typename T>
class BoundedQueue
{
    std::deque<T> data;
    size_t capacity;

public:
    explicit BoundedQueue(size_t max_size) : capacity{max_size} {}

    void push(T value)
    {
        if (capacity == 0)
            return;
        if (data.size() == capacity)
        {
            data.pop_front();
        }
        data.push_back(std::move(value));
    }

    T front()
    {
        return data.front();
    }

    void pop()
    {
        data.pop_front();
        return;
    }

    bool empty() const
    {
        return data.empty();
    }

    size_t size() const
    {
        return data.size();
    }

    const std::deque<T> &get() const
    {
        return data;
    }

    void clear()
    {
        data.clear();
    }
};
struct Level
{
    Price price;
    Qty qty;
};

class OrderBook
{
    std::map<Price, Qty> asks;
    std::map<Price, Qty, std::greater<Price>> bids;

public:
    void apply(Side side, Price price, Qty qty)
    {
        if (qty.lots < 0)
        {
            throw std::logic_error("qty can never be negative");
        }
        if (side == Side::Buy)
        {
            if (qty.lots == 0)
            {
                bids.erase(price);
            }
            else
                bids[price] = qty;
        }
        else
        {
            if (qty.lots == 0)
            {
                asks.erase(price);
            }
            else
            {
                asks[price] = qty;
            }
        }
    }

    void clear()
    {
        asks.clear();
        bids.clear();
    }

    std::optional<Level> best_bid() const
    {
        if (bids.empty())
        {
            return std::nullopt;
        }
        return Level(bids.begin()->first, bids.begin()->second);
    }
    std::optional<Level> best_ask() const
    {
        if (asks.empty())
        {
            return std::nullopt;
        }
        return Level(asks.begin()->first, asks.begin()->second);
    }

    bool is_crossed() const
    {
        if (asks.empty() || bids.empty())
            return false;
        return this->best_bid()->price >= this->best_ask()->price;
    }

    std::optional<int64_t> spread() const
    {
        if (asks.empty() || bids.empty())
            return std::nullopt;
        return this->best_ask()->price.ticks - this->best_bid()->price.ticks;
    }

    std::optional<double> mid() const
    {
        if (asks.empty() || bids.empty())
        {
            return std::nullopt;
        }

        return (this->best_ask()->price.ticks + this->best_bid()->price.ticks) / 2.0;
    }

    std::size_t top_n(Side side, std::span<Level> out) const
    {
        std::size_t count = 0;
        if (side == Side::Buy)
        {
            for (const auto &x : bids)
            {
                if (count == out.size())
                    break;
                out[count] = Level(x.first, x.second);
                count += 1;
            }
        }
        else
        {
            for (const auto &x : asks)
            {
                if (count == out.size())
                    break;
                out[count] = Level(x.first, x.second);
                count += 1;
            }
        }
        return count;
    }

    const OrderBook& get_book() const{
        return *this;
    }
};