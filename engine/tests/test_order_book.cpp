#include <gtest/gtest.h>

#include <array>
#include <span>
#include <stdexcept>

#include "engine/order_book.hpp"

// Each test builds its own fresh book, so no test depends on another.

TEST(OrderBook, EmptyBookHasNoValues)
{
    OrderBook book;

    EXPECT_FALSE(book.best_bid().has_value());
    EXPECT_FALSE(book.best_ask().has_value());
    EXPECT_FALSE(book.spread().has_value());
    EXPECT_FALSE(book.mid().has_value());
    EXPECT_FALSE(book.is_crossed());
}

TEST(OrderBook, OneSidedBookHasNoSpreadOrMid)
{
    OrderBook book;
    book.apply(Side::Buy, Price{100}, Qty{5});

    EXPECT_TRUE(book.best_bid().has_value());
    EXPECT_FALSE(book.best_ask().has_value());
    EXPECT_FALSE(book.spread().has_value());
    EXPECT_FALSE(book.mid().has_value());
    EXPECT_FALSE(book.is_crossed());
}

TEST(OrderBook, BestBidIsHighestAndBestAskIsLowest)
{
    OrderBook book;
    book.apply(Side::Buy, Price{100}, Qty{5});
    book.apply(Side::Buy, Price{102}, Qty{7});
    book.apply(Side::Buy, Price{101}, Qty{1});
    book.apply(Side::Sell, Price{105}, Qty{2});
    book.apply(Side::Sell, Price{103}, Qty{9});

    auto bid = book.best_bid();
    auto ask = book.best_ask();
    ASSERT_TRUE(bid.has_value());
    ASSERT_TRUE(ask.has_value());
    EXPECT_EQ(bid->price, Price{102});
    EXPECT_EQ(bid->qty, Qty{7});
    EXPECT_EQ(ask->price, Price{103});
    EXPECT_EQ(ask->qty, Qty{9});
}

// Binance sends the new total at a price, not a change, so a second update
// at the same price replaces the first one.
TEST(OrderBook, UpdateOverwritesQuantity)
{
    OrderBook book;
    book.apply(Side::Buy, Price{100}, Qty{5});
    book.apply(Side::Buy, Price{100}, Qty{3});

    auto bid = book.best_bid();
    ASSERT_TRUE(bid.has_value());
    EXPECT_EQ(bid->qty, Qty{3});
}

TEST(OrderBook, ZeroQuantityRemovesLevel)
{
    OrderBook book;
    book.apply(Side::Buy, Price{100}, Qty{5});
    book.apply(Side::Buy, Price{101}, Qty{3});

    book.apply(Side::Buy, Price{101}, Qty{0});

    auto bid = book.best_bid();
    ASSERT_TRUE(bid.has_value());
    EXPECT_EQ(bid->price, Price{100});
}

TEST(OrderBook, RemovingMissingLevelIsNoOp)
{
    OrderBook book;
    book.apply(Side::Sell, Price{103}, Qty{9});

    EXPECT_NO_THROW(book.apply(Side::Sell, Price{999}, Qty{0}));

    std::array<Level, 10> out{};
    EXPECT_EQ(book.top_n(Side::Sell, out), 1u);
    EXPECT_EQ(out[0].price, Price{103});
}

TEST(OrderBook, NegativeQuantityThrows)
{
    OrderBook book;
    EXPECT_THROW(book.apply(Side::Buy, Price{100}, Qty{-1}), std::logic_error);
}

TEST(OrderBook, SpreadAndMidInTicks)
{
    OrderBook book;
    book.apply(Side::Buy, Price{102}, Qty{1});
    book.apply(Side::Sell, Price{103}, Qty{1});

    ASSERT_TRUE(book.spread().has_value());
    ASSERT_TRUE(book.mid().has_value());
    EXPECT_EQ(*book.spread(), 1);
    EXPECT_DOUBLE_EQ(*book.mid(), 102.5);
}

TEST(OrderBook, CrossedBookIsDetected)
{
    OrderBook book;
    book.apply(Side::Buy, Price{104}, Qty{1});
    book.apply(Side::Sell, Price{103}, Qty{1});

    EXPECT_TRUE(book.is_crossed());
}

TEST(OrderBook, LockedBookCountsAsCrossed)
{
    OrderBook book;
    book.apply(Side::Buy, Price{103}, Qty{1});
    book.apply(Side::Sell, Price{103}, Qty{1});

    EXPECT_TRUE(book.is_crossed());
    ASSERT_TRUE(book.spread().has_value());
    EXPECT_EQ(*book.spread(), 0);
}

TEST(OrderBook, TopNOrdersBidsHighToLowAndAsksLowToHigh)
{
    OrderBook book;
    book.apply(Side::Buy, Price{100}, Qty{5});
    book.apply(Side::Buy, Price{102}, Qty{7});
    book.apply(Side::Buy, Price{101}, Qty{1});
    book.apply(Side::Sell, Price{105}, Qty{2});
    book.apply(Side::Sell, Price{103}, Qty{9});

    std::array<Level, 10> out{};

    ASSERT_EQ(book.top_n(Side::Buy, out), 3u);
    EXPECT_EQ(out[0].price, Price{102});
    EXPECT_EQ(out[1].price, Price{101});
    EXPECT_EQ(out[2].price, Price{100});

    ASSERT_EQ(book.top_n(Side::Sell, out), 2u);
    EXPECT_EQ(out[0].price, Price{103});
    EXPECT_EQ(out[1].price, Price{105});
}

TEST(OrderBook, TopNStopsAtBufferSize)
{
    OrderBook book;
    book.apply(Side::Buy, Price{100}, Qty{5});
    book.apply(Side::Buy, Price{102}, Qty{7});
    book.apply(Side::Buy, Price{101}, Qty{1});

    std::array<Level, 2> out{};
    ASSERT_EQ(book.top_n(Side::Buy, out), 2u);
    EXPECT_EQ(out[0].price, Price{102});
    EXPECT_EQ(out[1].price, Price{101});

    EXPECT_EQ(book.top_n(Side::Buy, std::span<Level>{}), 0u);
}

TEST(OrderBook, ClearEmptiesBothSides)
{
    OrderBook book;
    book.apply(Side::Buy, Price{100}, Qty{5});
    book.apply(Side::Sell, Price{101}, Qty{5});

    book.clear();

    EXPECT_FALSE(book.best_bid().has_value());
    EXPECT_FALSE(book.best_ask().has_value());
}
