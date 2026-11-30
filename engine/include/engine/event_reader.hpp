#pragma once
#include <string>
#include <filesystem>
#include <stdexcept>
#include <charconv>     
#include <fstream>      
#include <string_view>  
#include <system_error>
#include <variant>
#include <optional>
#include <cstdint>
#include "book_sync.hpp"


struct Instrument
{
    std::string tick_size;
    std::string lot_size;
};

using DepthEvent = std::variant<Snapshot, DepthUpdate>;


struct Row
{
    int64_t ts_exchange;
    int64_t ts_local;
    int64_t U;
    int64_t u;
    int64_t pu;
    Side side;
    Price price;
    Qty qty;
    bool is_snapshot;
};

template <typename T>
T parse_num(std::string_view sv)
{
    T val{};
    auto [ptr, ec] = std::from_chars(sv.data(), sv.data() + sv.size(), val);
    if (ec != std::errc() || ptr != sv.data() + sv.size())
    {
        throw std::runtime_error("Invalid Number in CSV");
    }
    return val;
}

inline Instrument read_instrument(const std::filesystem::path &dir)
{
    std::ifstream file(dir / "instrument.csv");

    if (!file)
    {
        throw std::runtime_error("File did not open");
    }

    std::string line;
    std::getline(file, line);

    if (!std::getline(file, line))
    {
        throw std::runtime_error("Did not find the Data Line");
    }

    if (!line.empty() && line.back() == '\r')
    {
        line.pop_back();
    }

    std::string_view sv{line};
    const auto comma = sv.find(',');
    if (comma == std::string_view::npos)
    {
        throw std::runtime_error("invalid CSV format");
    }

    // Kept as strings: parse_price_to_ticks takes the tick and lot size as text.
    return Instrument{.tick_size = std::string(sv.substr(0, comma)),
                      .lot_size = std::string(sv.substr(comma + 1))};
}

class DepthReader
{

    std::ifstream file;
    Instrument inst;
    std::optional<Row> pending_row;

public:
    void open(const std::filesystem::path &dir, const std::string hour)
    {
        inst = read_instrument(dir);
        file = std::ifstream(dir / (hour + "_depth.csv"));
    }

    std::optional<Row> read_row() 
    {
        std::string line;

        if (!std::getline(file, line))
        {
            return std::nullopt;
        }

        if(!line.empty() && line.back()=='\r')
        {
            line.pop_back();
        }

        std::array<std::string_view,9> cols;
        std::string_view sv{line};
        for(int i=0;i<8;i++)
        {
            const auto comma=sv.find(',');
            if(comma==std::string_view::npos)
            {
                throw std::runtime_error("Invalid csv row expected 9 columns\n");
            }
            cols[i]=sv.substr(comma);
            sv.remove_prefix(comma+1);
        }
        cols[8]=sv;

        Side side=(cols[5]=="bid" || cols[5]=="B")?Side::Buy:Side::Sell;
        bool is_snapshot=(cols[8]=="1" || cols[8]=="true");
        Price price=parse_price_to_ticks(cols[6],inst.tick_size);
        Qty qty{parse_price_to_ticks(cols[7],inst.lot_size).ticks};

        return Row{
            .ts_exchange=parse_num<int64_t>(cols[0]),
            .ts_local=parse_num<int64_t>(cols[1]),
            .U=parse_num<int64_t>(cols[2]),
            .u=parse_num<int64_t>(cols[3]),
            .pu=parse_num<int64_t>(cols[4]),
            .side=side,
            .price=price,
            .qty=qty,
            .is_snapshot=is_snapshot
        };
    }

    std::optional<DepthEvent> next()
    {
        std::optional<Row> first;
        if(pending_row)
        {
            first=std::move(pending_row);
            pending_row.reset();
        }

        else {
            read_row();
        }
        if(!first)
        {
            return std::nullopt;
        }

        decltype(Snapshot::bids) bids;
        decltype(Snapshot::asks) asks;

        auto add_level=[&](const Row& r)
        {
            if(r.side==Side::Buy)
            {
                bids.push_back({r.price,r.qty});
            }
            else {
                asks.push_back({r.price,r.qty});
            }
        };

        add_level(*first);

        while(auto row=read_row())
        {
            if(row->is_snapshot )
        }
    }
};