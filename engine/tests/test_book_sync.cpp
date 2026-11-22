#include <gtest/gtest.h>

#include <cstdint>

#include "engine/book_sync.hpp"

// Sequence ids follow the Binance rules in CLAUDE.md:
//   snapshot lastUpdateId = 100
//   stale   : u < 100                     -> dropped
//   bridge  : U <= 100 <= u               -> first applied event, book goes LIVE
//   next    : pu == previous u            -> applied
//   gap     : pu != previous u, or U > id -> resync

namespace
{

Snapshot make_snapshot(int64_t last_update_id)
{
    // One bid at 100 (qty 5) and one ask at 101 (qty 5).
    return Snapshot{last_update_id, 0, {{Price{100}, Qty{5}}}, {{Price{101}, Qty{5}}}};
}

// A depth update that sets the bid at price 100 to `bid_qty`.
DepthUpdate make_update(int64_t U, int64_t u, int64_t pu, int64_t bid_qty)
{
    return DepthUpdate{U, u, pu, 0, 0, {{Price{100}, Qty{bid_qty}}}, {}};
}

int64_t best_bid_qty(const BookSync &sync)
{
    auto bid = sync.get_book().best_bid();
    return bid ? bid->qty.lots : -1;
}

}  // namespace

TEST(BookSync, StartsNotLive)
{
    BookSync sync(8);
    EXPECT_FALSE(sync.is_live());
}

TEST(BookSync, SnapshotAloneIsNotLive)
{
    BookSync sync(8);
    sync.on_snapshot(make_snapshot(100));

    EXPECT_FALSE(sync.is_live());
    EXPECT_EQ(best_bid_qty(sync), 5);
}

TEST(BookSync, CleanRunGoesLiveAndAppliesUpdates)
{
    BookSync sync(8);
    sync.on_snapshot(make_snapshot(100));

    sync.on_update(make_update(95, 105, 90, 7));  // bridge
    ASSERT_TRUE(sync.is_live());
    EXPECT_EQ(best_bid_qty(sync), 7);

    sync.on_update(make_update(106, 110, 105, 9));  // next in the chain
    EXPECT_TRUE(sync.is_live());
    EXPECT_EQ(best_bid_qty(sync), 9);
    EXPECT_EQ(sync.resync_count(), 0);
}

TEST(BookSync, StaleEventAfterSnapshotIsDropped)
{
    BookSync sync(8);
    sync.on_snapshot(make_snapshot(100));

    sync.on_update(make_update(80, 90, 79, 1));  // u < 100: already in the snapshot

    EXPECT_FALSE(sync.is_live());
    EXPECT_EQ(best_bid_qty(sync), 5);  // book unchanged
    EXPECT_EQ(sync.resync_count(), 0);
}

// Seen in recorded data: the bridging event can arrive before the REST
// snapshot. It must be buffered and replayed once the snapshot lands.
TEST(BookSync, BridgeEventReceivedBeforeSnapshot)
{
    BookSync sync(8);
    sync.on_update(make_update(80, 90, 79, 1));   // stale
    sync.on_update(make_update(95, 105, 90, 7));  // bridge

    sync.on_snapshot(make_snapshot(100));

    ASSERT_TRUE(sync.is_live());
    EXPECT_EQ(best_bid_qty(sync), 7);
}

TEST(BookSync, PuGapWhileLiveTriggersResync)
{
    BookSync sync(8);
    sync.on_snapshot(make_snapshot(100));
    sync.on_update(make_update(95, 105, 90, 7));
    ASSERT_TRUE(sync.is_live());

    sync.on_update(make_update(120, 130, 115, 3));  // pu 115 != last u 105

    EXPECT_FALSE(sync.is_live());
    EXPECT_EQ(sync.resync_count(), 1);
    EXPECT_FALSE(sync.get_book().best_bid().has_value());  // book cleared
}

// Seen in recorded data: some snapshots have no bridging event at all.
TEST(BookSync, MissingBridgeEventTriggersResync)
{
    BookSync sync(8);
    sync.on_snapshot(make_snapshot(100));

    sync.on_update(make_update(120, 130, 115, 3));  // U 120 > 100: events in between are missing

    EXPECT_FALSE(sync.is_live());
    EXPECT_EQ(sync.resync_count(), 1);
}

TEST(BookSync, RecoversWithNextSnapshotAfterResync)
{
    BookSync sync(8);
    sync.on_snapshot(make_snapshot(100));
    sync.on_update(make_update(95, 105, 90, 7));
    sync.on_update(make_update(120, 130, 115, 3));  // gap -> resync; this event is kept
    ASSERT_FALSE(sync.is_live());

    sync.on_snapshot(make_snapshot(125));  // bridged by the kept event (120 <= 125 <= 130)

    ASSERT_TRUE(sync.is_live());
    EXPECT_EQ(best_bid_qty(sync), 3);
    EXPECT_EQ(sync.resync_count(), 1);
}

TEST(BookSync, SnapshotWhileLiveIsIgnored)
{
    BookSync sync(8);
    sync.on_snapshot(make_snapshot(100));
    sync.on_update(make_update(95, 105, 90, 7));
    ASSERT_TRUE(sync.is_live());

    sync.on_snapshot(Snapshot{200, 0, {{Price{50}, Qty{1}}}, {}});

    EXPECT_TRUE(sync.is_live());
    auto bid = sync.get_book().best_bid();
    ASSERT_TRUE(bid.has_value());
    EXPECT_EQ(bid->price, Price{100});
}

// The buffer holds only the newest N updates. If the bridging event was
// pushed out, the snapshot cannot be joined and the sync waits for the next one.
TEST(BookSync, BridgeEvictedFromFullBufferMeansNoSync)
{
    BookSync sync(2);
    sync.on_update(make_update(95, 105, 90, 7));     // bridge, evicted below
    sync.on_update(make_update(106, 110, 105, 8));
    sync.on_update(make_update(111, 115, 110, 9));

    sync.on_snapshot(make_snapshot(100));

    EXPECT_FALSE(sync.is_live());
    EXPECT_EQ(sync.resync_count(), 1);
}
