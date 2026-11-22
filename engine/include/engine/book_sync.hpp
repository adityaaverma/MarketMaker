#pragma once
#include "order_book.hpp"
#include "types.hpp"
#include <vector>

// TODO (Phase 1): Binance local order book sync state machine.
// WAITING_SNAPSHOT -> SYNCING -> LIVE
// - buffer @depth events while waiting for the REST snapshot
// - drop events with u < lastUpdateId
// - first applied event must satisfy U <= lastUpdateId <= u
// - every next event's pu must equal the previous event's u, else resync
//   from a fresh snapshot

enum class State
{
    WAITING_SNAPSHOT,
    SYNCING,
    LIVE
};

struct Snapshot
{
    int64_t last_updated_id;
    int64_t ts_local;
    std::vector<Level> bids;
    std::vector<Level> asks;
};
struct DepthUpdate
{
    int64_t U;
    int64_t u;
    int64_t pu;
    int64_t ts_exchange;
    int64_t ts_local;
    std::vector<Level> bids;
    std::vector<Level> asks;
};

class BookSync
{
    State state;
    OrderBook book;
    int64_t last_u;
    int64_t snapshot_id;
    int64_t resync_count_;
    BoundedQueue<DepthUpdate> recent;

public:
    BookSync(size_t maxsize) : state{State::WAITING_SNAPSHOT}, book{OrderBook()}, last_u{0},
                               snapshot_id{0}, resync_count_{0},
                               recent{maxsize} {}

    // 1. remove the explicit, then use (3)

    void on_snapshot(const Snapshot &snap)
    {
        if (state == State::LIVE)
            return;
        book.clear();
        for (const auto &x : snap.bids)
        {
            book.apply(Side::Buy, x.price, x.qty);
        }
        for (const auto &x : snap.asks)
        {
            book.apply(Side::Sell, x.price, x.qty);
        }

        snapshot_id = snap.last_updated_id;
        state = State::SYNCING;
        BoundedQueue<DepthUpdate> pending(recent);
        recent.clear();
        while (!pending.empty())
        {
            auto x = pending.front();
            pending.pop();
            on_update(x);
        }
    }

    void on_update(const DepthUpdate &upd)
    {
        if (state == State::WAITING_SNAPSHOT)
        {
            recent.push(upd);
            return;
        }

        if (state == State::SYNCING)
        {
            if (upd.u < snapshot_id)
            {
                return;
            }
            if (upd.U <= snapshot_id && snapshot_id <= upd.u)
            {
                for (const auto &x : upd.asks)
                {
                    book.apply(Side::Sell, x.price, x.qty);
                }
                for (const auto &x : upd.bids)
                {
                    book.apply(Side::Buy, x.price, x.qty);
                }
                last_u = upd.u;
                state = State::LIVE;
                return;
            }
            lose_sync(upd);
            return;
        }
        if (state == State::LIVE)
        {
            if (upd.pu != last_u)
            {
                lose_sync(upd);
                return;
            }
            for (const auto &x : upd.asks)
            {
                book.apply(Side::Sell, x.price, x.qty);
            }
            for (const auto &x : upd.bids)
            {
                book.apply(Side::Buy, x.price, x.qty);
            }
            last_u = upd.u;
        }
    }

    void lose_sync(DepthUpdate upd)
    {
        book.clear();
        state = State::WAITING_SNAPSHOT;
        resync_count_ += 1;
        recent.push(upd);
        return;
    }

    bool is_live() const
    {
        return state == State::LIVE;
    }

    const OrderBook &get_book()const{
        return book;
    }

    int64_t resync_count()const{
        return resync_count_;
    }
};
