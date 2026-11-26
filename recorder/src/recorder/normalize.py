"""Raw Binance JSONL -> normalized CSV (decision 0002, option B).

Only the format changes here: JSON lines become flat CSV rows. Prices and
quantities stay as the exact decimal strings Binance sent; the C++
event_reader turns them into integer ticks/lots with parse_price_to_ticks,
using the tick and lot size written to instrument.csv. No float is involved
anywhere.

Output, one folder per symbol and day:
    data/normalized/{symbol}/{date}/instrument.csv
    data/normalized/{symbol}/{date}/{hour}_depth.csv    depth diffs + REST snapshots
    data/normalized/{symbol}/{date}/{hour}_trades.csv
    data/normalized/{symbol}/{date}/{hour}_ticker.csv

Run from the recorder/ folder:
    python -m recorder.normalize
"""

import csv
import io
import json
from pathlib import Path

import yaml
import zstandard

DEPTH_HEADER = ["ts_exchange_ns", "ts_local_ns", "U", "u", "pu", "side", "price", "qty", "is_snapshot"]
TRADE_HEADER = ["ts_exchange_ns", "ts_local_ns", "price", "qty", "aggressor_side"]
TICKER_HEADER = ["ts_exchange_ns", "ts_local_ns", "bid_price", "bid_qty", "ask_price", "ask_qty"]


def write_instrument(out_dir: Path, symbol: str, config: dict):
    inst = config["instruments"][symbol]
    out_dir.mkdir(parents=True, exist_ok=True)
    with open(out_dir / "instrument.csv", "w", newline="") as f:
        w = csv.writer(f)
        w.writerow(["tick_size", "lot_size"])
        w.writerow([inst["tick_size"], inst["lot_size"]])


def ms_to_ns(ms: int) -> int:
    return ms * 1_000_000  # ms is already an int, so this stays exact


def read_lines(path: Path, counts: dict):
    """Yields (recv_ns, data) for every line of a .jsonl.zst file.

    The writer appends ("ab") after a restart, so one file can hold several
    zstd frames; read_across_frames=True reads all of them. A line cut off by
    a crash is counted in counts["bad"] and skipped.
    """
    if not path.exists():
        return

    with open(path, "rb") as f:
        reader = zstandard.ZstdDecompressor().stream_reader(f, read_across_frames=True)
        for line in io.TextIOWrapper(reader, encoding="utf-8"):
            try:
                obj = json.loads(line)
            except json.JSONDecodeError:
                counts["bad"] += 1
                continue
            counts["lines"] += 1
            yield obj["recv_ns"], obj["msg"]["data"]


def write_csv(path: Path, header: list, rows: list):
    with open(path, "w", newline="") as f:
        w = csv.writer(f)
        w.writerow(header)
        w.writerows(rows)


def normalize_hour(raw: Path, out: Path, date: str, hour: str, seen_trades: set, counts: dict):
    # 1. depth diffs and REST snapshots go in one file, in receive order, so
    #    the replay sees a snapshot exactly where it arrived in the stream.
    rows = []
    depth_file = raw / "depth@100ms" / date / f"{hour}.jsonl.zst"
    for recv, d in read_lines(depth_file, counts["depth"]):
        for price, qty in d["b"]:
            rows.append((ms_to_ns(d["T"]), recv, d["U"], d["u"], d["pu"], "BUY", price, qty, 0))
        for price, qty in d["a"]:
            rows.append((ms_to_ns(d["T"]), recv, d["U"], d["u"], d["pu"], "SELL", price, qty, 0))

    # A snapshot has no U/u/pu. lastUpdateId goes in both U and u, pu is 0.
    snapshot_file = raw / "snapshot" / date / f"{hour}.jsonl.zst"
    for recv, d in read_lines(snapshot_file, counts["snapshot"]):
        last_id = d["lastUpdateId"]
        for price, qty in d["bids"]:
            rows.append((ms_to_ns(d["T"]), recv, last_id, last_id, 0, "BUY", price, qty, 1))
        for price, qty in d["asks"]:
            rows.append((ms_to_ns(d["T"]), recv, last_id, last_id, 0, "SELL", price, qty, 1))

    # Python's sort is stable: the levels of one message share a recv time and
    # keep their original order.
    rows.sort(key=lambda r: r[1])
    write_csv(out / f"{hour}_depth.csv", DEPTH_HEADER, rows)

    # 2. trades. They come from REST polling, so the same trade can appear in
    #    two polls; seen_trades spans the whole day, not just this hour.
    #    ts_local is the poll time, not the time the trade happened (decision 0001).
    trades = []
    trade_file = raw / "aggTrade" / date / f"{hour}.jsonl.zst"
    for recv, d in read_lines(trade_file, counts["trades"]):
        if d["a"] in seen_trades:
            counts["trades"]["duplicate"] += 1
            continue
        seen_trades.add(d["a"])

        # m = "buyer is the maker", so the seller was the aggressor
        aggressor = "SELL" if d["m"] else "BUY"
        trades.append((ms_to_ns(d["T"]), recv, d["p"], d["q"], aggressor))

    trades.sort(key=lambda t: t[1])
    write_csv(out / f"{hour}_trades.csv", TRADE_HEADER, trades)

    # 3. top of book, used by validate_main to check the reconstructed book
    tickers = []
    ticker_file = raw / "bookTicker" / date / f"{hour}.jsonl.zst"
    for recv, d in read_lines(ticker_file, counts["ticker"]):
        tickers.append((ms_to_ns(d["T"]), recv, d["b"], d["B"], d["a"], d["A"]))

    tickers.sort(key=lambda t: t[1])
    write_csv(out / f"{hour}_ticker.csv", TICKER_HEADER, tickers)


def new_counts() -> dict:
    return {
        "depth": {"lines": 0, "bad": 0},
        "snapshot": {"lines": 0, "bad": 0},
        "trades": {"lines": 0, "bad": 0, "duplicate": 0},
        "ticker": {"lines": 0, "bad": 0},
    }


def main():
    with open("config.yaml") as f:
        config = yaml.safe_load(f)

    raw_root = Path(config["output_dir"])  # data/raw/binance
    normalized_root = raw_root.parent.parent / "normalized"  # data/normalized

    for symbol in config["symbols"]:
        raw = raw_root / symbol
        depth_dir = raw / "depth@100ms"
        if not depth_dir.exists():
            print(f"{symbol}: no raw depth data, skipped")
            continue

        # One day at a time, driven by which depth files exist.
        for date_dir in sorted(p for p in depth_dir.iterdir() if p.is_dir()):
            date = date_dir.name
            out = normalized_root / symbol / date
            write_instrument(out, symbol, config)

            seen_trades = set()
            counts = new_counts()
            hours = sorted(p.name.removesuffix(".jsonl.zst") for p in date_dir.glob("*.jsonl.zst"))
            for hour in hours:
                normalize_hour(raw, out, date, hour, seen_trades, counts)

            print(f"{symbol} {date}: {len(hours)} hours  {counts}")


if __name__ == "__main__":
    main()
