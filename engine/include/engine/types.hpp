#pragma once

#include <charconv>
#include <compare>
#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>

enum class Side
{
    Buy,
    Sell
};

// Price, Qty and Timestamp each hold one int64_t. Giving each its own struct
// means the compiler will not let you pass a Qty where a Price is expected.
//
// The `operator<=>` line tells the compiler to write all six comparisons
// (==, !=, <, <=, >, >=) for us, by comparing the single member.

struct Price
{
    int64_t ticks;
    auto operator<=>(const Price &) const = default;
};

struct Qty
{
    int64_t lots;
    auto operator<=>(const Qty &) const = default;
};

struct Timestamp
{
    int64_t ns;
    auto operator<=>(const Timestamp &) const = default;
};

namespace detail
{
    struct Decimal
    {
        int64_t digits;
        int32_t decimals;
    };

    inline Decimal parseDecimal(std::string_view text)
    {
        std::string_view before_dot = text;
        std::string_view after_dot;

        size_t dot = text.find('.');
        if (dot != std::string_view::npos)
        {
            before_dot = text.substr(0, dot);
            after_dot = text.substr(dot + 1);
        }

        std::string digits;
        digits += before_dot;
        digits += after_dot;

        if (digits.find_first_not_of("0123456789") != std::string::npos)
        {
            throw std::invalid_argument("parse_decimal: bad character in '" + std::string(text) + "'");
        }

        int64_t value = 0;
        const std::from_chars_result parsed = std::from_chars(digits.data(), digits.data() + digits.size(), value);

        if (parsed.ec != std::errc{})
        {
            throw std::invalid_argument("parse_decimal: empty or too large: '" + std::string(text) + "'");
        }

        return Decimal(value, static_cast<int32_t>(after_dot.size()));
    }
}

inline Price parse_price_to_ticks(std::string_view price_str, std::string_view tick_str)
{
    detail::Decimal price = detail::parseDecimal(price_str);
    detail::Decimal tick = detail::parseDecimal(tick_str);

    while (price.decimals < tick.decimals)
    {
        price.digits *= 10;
        price.decimals += 1;
    }

    while (tick.decimals < price.decimals)
    {
        tick.digits *= 10;
        tick.decimals += 1;
    }

    if (tick.digits == 0)
        throw std::invalid_argument("parse_price_to_ticks: tick size is zero");

    if (price.digits % tick.digits != 0)
        throw std::invalid_argument("parse_price_to_ticks: price '" + std::string(price_str) +
                                    "' does not align to tick size '" + std::string(tick_str) + "'");
    return Price(price.digits / tick.digits);
}
