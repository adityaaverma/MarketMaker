#include <gtest/gtest.h>

#include <stdexcept>

#include "engine/types.hpp"

// Example of the pattern: TEST(group, name), EXPECT_EQ for values,
// EXPECT_THROW for inputs that must be rejected.

TEST(ParsePriceToTicks, ExactPriceOnTickGrid)
{
    EXPECT_EQ(parse_price_to_ticks("81771.10", "0.10"), Price{817711});
}

TEST(ParsePriceToTicks, PriceWithFewerDecimalsThanTick)
{
    EXPECT_EQ(parse_price_to_ticks("81771.1", "0.10"), Price{817711});
    EXPECT_EQ(parse_price_to_ticks("100", "0.01"), Price{10000});
}

TEST(ParsePriceToTicks, TickThatIsNotAPowerOfTen)
{
    EXPECT_EQ(parse_price_to_ticks("2500.00", "0.25"), Price{10000});
    EXPECT_EQ(parse_price_to_ticks("3.5", "0.5"), Price{7});
}

TEST(ParsePriceToTicks, PriceOffTheTickGridThrows)
{
    EXPECT_THROW(parse_price_to_ticks("81771.15", "0.10"), std::invalid_argument);
    EXPECT_THROW(parse_price_to_ticks("3.7", "0.5"), std::invalid_argument);
}

TEST(ParsePriceToTicks, ZeroTickSizeThrows)
{
    EXPECT_THROW(parse_price_to_ticks("1.0", "0"), std::invalid_argument);
}

TEST(ParsePriceToTicks, MalformedInputThrows)
{
    EXPECT_THROW(parse_price_to_ticks("", "0.1"), std::invalid_argument);
    EXPECT_THROW(parse_price_to_ticks("-5", "1"), std::invalid_argument);
    EXPECT_THROW(parse_price_to_ticks("1e5", "1"), std::invalid_argument);
    EXPECT_THROW(parse_price_to_ticks("1.2.3", "0.1"), std::invalid_argument);
}

TEST(ParsePriceToTicks, NumberTooLargeForInt64Throws)
{
    EXPECT_THROW(parse_price_to_ticks("99999999999999999999", "1"), std::invalid_argument);
}
