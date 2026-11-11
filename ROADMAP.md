# ROADMAP — crypto-mm-research

**Goal:** a flagship QR project that holds up to a 30-minute interview drill.
**Central question:** *Which order-book signals predict short-horizon price moves in crypto perpetuals, how fast do they decay, and how much of that predictive power survives when a market maker actually trades on it?*

**Timeline:** 8 Oct 2026 → 8 Feb 2027. Re-dated on 11 Nov 2026 after a three-week pause (MT2 coursework + RA work + probability/statistics prep). The original Phase 1 window (15 Oct – 4 Nov) was never used — the dates below are the live ones.

**Hard checkpoint:** Phase 2's central finding must exist by **21 Dec 2026**. That is the resume line for the January application push, and everything else bends around it.

### Scope discipline (added 11 Nov 2026)
The project is five weeks behind and the real time budget is ~8 hr/week (~1 hr on weekdays plus a 3 hr Saturday block), not the 10.5 originally assumed. The response is narrower scope, not a longer calendar.
- Phase 1 is infrastructure. Two weeks, then it closes in whatever state it is in. No polish.
- Phase 2 ships **one signal end to end** first — L1 OFI, with IC, decay, regimes, cost threshold and an out-of-sample check. That alone is a defensible 30-minute interview story. Everything else is an extension.
- An unticked box in a phase whose window has closed is dropped, not carried forward. It moves to `docs/ideas.md`.
**Weighting:** Phase 2 (research) is the core. Phase 1 is kept lean: correct and tested, not hyper-optimised.
**If coursework or exams collide:** slip Phase 3. Never cut rigour in Phase 2.

---

## Repository structure

```
crypto-mm-research/
├── CLAUDE.md                     # rules + context for Claude Code
├── ROADMAP.md                    # this file
├── README.md                     # architecture, results, how to reproduce (Phase 4)
├── .gitignore                    # data/, build/, .venv/, *.zst, *.parquet
│
├── docs/
│   ├── research_log.md           # dated entries: what was run, result, config
│   ├── decisions/                # one short .md per design decision (ADR-lite)
│   │   └── 0001-normalized-event-format.md
│   ├── ideas.md                  # parking lot for scope creep — not built until Phase 4 is done
│   ├── INTERVIEW_PREP.md         # Phase 4
│   └── writeup/                  # final research note
│
├── data/                         # gitignored
│   ├── raw/{exchange}/{symbol}/{stream}/YYYY-MM-DD/HH.jsonl.zst
│   ├── raw/tardis/...            # free first-day-of-month samples
│   ├── normalized/               # engine input (one schema for all sources)
│   └── processed/                # Parquet for research
│
├── recorder/                     # Python — Phase 0
│   ├── pyproject.toml
│   ├── config.yaml               # symbols, streams, output dir, snapshot interval
│   ├── src/recorder/
│   │   ├── main.py               # entrypoint, asyncio loop
│   │   ├── ws_client.py          # connect, reconnect w/ backoff, heartbeat
│   │   ├── snapshots.py          # periodic + on-reconnect REST depth snapshots
│   │   ├── writer.py             # hourly-rotated, zstd-compressed JSONL
│   │   ├── normalize.py          # raw Binance / Tardis → normalized schema (Phase 1)
│   │   └── health.py             # msgs/hour, pu/u breaks, disconnect report
│   └── tests/
│
├── engine/                       # C++20 — Phases 1 & 3
│   ├── CMakeLists.txt
│   ├── include/engine/
│   │   ├── types.hpp             # Side, Price(ticks), Qty(lots), Timestamp(ns), decimal→ticks
│   │   ├── order_book.hpp        # L2 book: apply, remove, best, top-N, mid, spread
│   │   ├── event_reader.hpp      # streams normalized events from disk
│   │   ├── book_sync.hpp         # Binance snapshot+diff state machine
│   │   ├── replay.hpp            # merges depth/trade streams by local time, dispatches callbacks
│   │   ├── sampler.hpp           # exports top-N snapshots for research
│   │   └── mm/
│   │       ├── strategy.hpp          # interface: on_book, on_trade, on_fill, on_timer
│   │       ├── avellaneda_stoikov.hpp
│   │       ├── signal_skew.hpp
│   │       ├── order_sim.hpp         # latency, place/cancel delays
│   │       ├── queue_model.hpp       # queue-position fill model
│   │       └── pnl.hpp               # accounting + PnL decomposition + mark-outs
│   ├── src/
│   ├── apps/
│   │   ├── replay_main.cpp
│   │   ├── validate_main.cpp     # reconstructed top-of-book vs recorded bookTicker
│   │   ├── sample_main.cpp       # export snapshots for Phase 2
│   │   └── backtest_main.cpp     # Phase 3
│   ├── tests/                    # GoogleTest
│   └── bench/                    # Google Benchmark
│
├── research/                     # Python — Phase 2
│   ├── pyproject.toml
│   ├── src/research/
│   │   ├── io.py                 # load processed Parquet, filter gap windows
│   │   ├── qa.py                 # data quality checks
│   │   ├── labels.py             # forward mid returns (event-time + clock-time)
│   │   ├── features.py           # OFI, multi-level OFI, imbalance, microprice, trade imbalance
│   │   ├── evaluate.py           # IC, decay curves, regime splits, walk-forward OOS
│   │   ├── costs.py              # fees, half-spread, breakeven thresholds
│   │   └── plots.py
│   ├── notebooks/                # exploration only, numbered: 01_qa.ipynb, ...
│   └── tests/
│
├── experiments/                  # existing habit, one folder per day
│   ├── INTUITION_LOG.md
│   └── YYYY-MM-DD_short-name/{config.json, output.csv, notes.md}
│
└── scripts/
    └── plot_experiment.py
```

---

## Phase 0 — Data foundation · 8 Oct → ongoing

Data accumulates with time, so this starts immediately and runs in the background for the whole project.

**Status (11 Nov 2026): running in production.** The recorder is deployed on a Google Cloud VM at `/home/aditya/MarketMaker/recorder`. `sync_and_cleanup.sh` rsyncs `data/raw` to `gs://euphoric-truth-421609-market-maker-data/raw` and then deletes local `.jsonl.zst` files older than 180 minutes, so the VM disk stays flat and **GCS is the archive of record**.

Symbols: BTCUSDT, ETHUSDT, AVAXUSDT (mid-cap, ~rank 29 by 24h quote volume). Streams: `depth@100ms` and `bookTicker` over websocket; `aggTrade` plus funding / mark / index / open-interest by REST polling (decision 0001). Working: hourly zstd rotation, REST depth snapshots hourly and on reconnect, reconnect with exponential backoff, gap logging, and 429 backoff across all REST polls.

*The `Market-Maker` folder on the laptop is a stale working copy — its `recorder/data` ends on 20 Oct 2026, which is when recording moved to the VM. Read data from GCS, never from that folder.*

Open items before Phase 0 can close:

- [ ] **Commit `sync_and_cleanup.sh`** — it is currently untracked. It is the one file that defines where the project's data lives, and it exists only on the laptop and the VM.
- [ ] **Decision doc for the GCP deployment:** VM type and region, bucket name and lifecycle rule, how the recorder process is supervised, how the sync is scheduled, and what happens on VM reboot. This is interview material and it will not be remembered in February.
- [ ] **Verify the silent-failure paths.** Supervision is systemd (per the comment in `rest_poll.py`), so process death is covered — but confirm the unit comes up on boot, and that `sync_and_cleanup.sh` runs on a timer rather than by hand. A stopped sync looks like a normal day until the VM disk fills.

**Symbols:** BTCUSDT, ETHUSDT, plus one mid-liquidity perp (volume rank ~20–40) for contrast.
**Streams per symbol:** `@depth@100ms` (L2 diffs), `@aggTrade` (trades), `@bookTicker` (real-time top of book, used to validate the engine).

- [x] **Access check from Singapore.** Hit the REST snapshot endpoint and open a websocket from your machine. If blocked, decide between a VPS in an allowed region or switching to Bybit/OKX. Record the decision in `docs/decisions/`.
- [ ] Download Tardis.dev free samples (first day of each month) for BTCUSDT perp — L2 incremental, trades, quotes — for ~3 months. Develop against these while your own data accumulates.
- [x] Recorder: combined websocket stream; store each raw message **unchanged** plus local receive time in ns; hourly file rotation; zstd compression.
- [x] Reconnect with exponential backoff; log every disconnect with timestamps to a gaps file.
- [x] REST depth snapshot hourly **and** after every reconnect, stored alongside the raw stream (the engine needs these to sync).
- [ ] `health.py`: messages per hour per stream, `pu ≠ previous u` breaks, disconnect summary. **Still a stub** — Phase 0 cannot close without it, and the gap list is what makes Phase 2's data QA honest.
- [x] Run it 24/7 (always-on machine or small VPS) — **Google Cloud VM, since ~20 Oct 2026.**

**Definition of done:** 48 hours of continuous recording for all three symbols, plus a health report that lists every gap. **As of 11 Nov 2026:** continuous recording is running on the VM, but there is still no health report, so the gap list does not exist. Check the 48-hour criterion against GCS, not the laptop copy.

---

## Phase 1 — C++ order book engine · 11 Nov → 25 Nov · ⏱ hard time-box

Lean, correct, tested. This replaces the existing LOB line on the resume.

**Status (11 Nov 2026):** started. `types.hpp` is written — fixed-point `Price`/`Qty`/`Timestamp` as distinct int64 types with `operator<=>`, and decimal-string → ticks without passing through `double`. Everything else is a TODO stub; `engine/src` and `engine/tests` are empty.

**Two weeks, then this phase closes in whatever state it is in.** It is the least interview-valuable part of the project and the easiest to lose a month inside — L2 diffs, sequence gaps, snapshot resync and benchmark tuning are all rabbit holes. And the resume line it yields ("L2 order book in C++") largely duplicates the LOB line it is replacing. The line that actually differentiates comes out of Phase 2, so Phase 1 ships correct and plain.

Order of work, each step gated by its own tests:
1. `order_book.hpp`
2. `book_sync.hpp`
3. `normalize.py` (Binance raw → normalized; Tardis only if the recorded data turns out insufficient)
4. `replay.hpp`
5. `validate_main`
6. `sample_main` — this is what feeds Phase 2, so it is the real finish line, not the benchmark

- [x] **Decision doc on the normalized event schema**, shared by Binance and Tardis inputs — written as `docs/decisions/0002-normalized-event-format.md` (0001 went to the aggTrade issue).
  Depth rows: `ts_exchange_ns, ts_local_ns, U, u, pu, side, price_ticks, qty_lots, is_snapshot`.
  Trade rows: `ts_exchange_ns, ts_local_ns, price_ticks, qty_lots, aggressor_side`.
  Ticker rows: `ts_exchange_ns, ts_local_ns, bid_ticks, bid_qty, ask_ticks, ask_qty`.
  Start with CSV; switch to a flat binary format only if parsing dominates the benchmark.
- [ ] `normalize.py`: raw Binance JSONL → normalized; Tardis CSV → same schema (Tardis has no U/u/pu — engine runs in "pre-sequenced" mode for it).
- [x] `types.hpp`: decimal string → integer ticks without going through `double`. *Unit tests for the tricky inputs still to be written — fold them into the first test file.*
- [ ] `order_book.hpp` using `std::map` per side: absolute-quantity updates, remove on zero, best bid/ask, top-N, mid, spread, crossed-book detection.
- [ ] Tests: empty book, insert/update/remove, removing a missing level (must be a no-op), crossed book, top-N ordering.
- [ ] `book_sync.hpp`: state machine `WAITING_SNAPSHOT → SYNCING → LIVE`, implementing the Binance rules in `CLAUDE.md`; resync on `pu` break.
- [ ] Sync tests with synthetic sequences: clean run, stale events before snapshot, snapshot landing mid-stream, `pu` gap → resync.
- [ ] `replay.hpp`: merge depth + trade streams by local timestamp; dispatch `on_book_update` / `on_trade` callbacks. Strategies and samplers plug into this interface.
- [ ] `validate_main`: compare reconstructed best bid/ask against recorded bookTicker (nearest prior timestamp). Report match rate and classify mismatches as timing vs. bug.
- [ ] `sample_main`: export top-10 levels on every book update to `data/processed/` for Phase 2.
- [ ] One benchmark figure: updates/sec on one day of BTC, Release build. No tuning and no p99 chasing — a single number for the README.
- ~~*Stretch:* array-based price ladder vs `std::map`~~ — **cut 11 Nov 2026**, moved to `docs/ideas.md`. An interviewer asks how you *would* do it; they do not need you to have done it.

**Definition of done:** all tests pass under ASan/UBSan; validation report written with the match rate explained; one benchmark figure in the README; and `sample_main` has produced at least one full day of top-10 snapshots that Phase 2 can load.
**Resume checkpoint:** replace the existing LOB line with this engine.

---

## Phase 2 — Signal research · 26 Nov → 21 Dec · ★ core

**One signal, end to end, is the deliverable.** L1 OFI through IC, decay, regimes, costs and an out-of-sample check. Breadth is what turns this into a five-week phase; depth on one signal is what survives twenty interview follow-ups.

- [ ] **Data QA** (`qa.py`): gap windows, crossed books, stale periods, outliers. Excluded windows are listed explicitly.
- [ ] **Split** by date: train / validation / test. Write the dates in `research_log.md` before running anything.
- [ ] **Labels:** forward mid-price returns at 1s, 5s, 30s, 1m, 5m (clock time) and at k book updates (event time).
- [ ] **Core feature — L1 order flow imbalance** (Cont–Kukanov–Stoikov), aggregated over a window. This is the one that must be finished end to end.
- [ ] *Extensions, in this order, and only once the core is done and dated in `research_log.md`:*
  - [ ] Queue imbalance at L1
  - [ ] Microprice minus mid (Stoikov)
  - [ ] Signed trade-flow imbalance from aggTrades
  - [ ] Multi-level OFI (levels 1–5) and queue imbalance L1–5
- [ ] **Univariate evaluation:** Spearman IC and regression slope/R² per feature per horizon → **decay curves**.
- [ ] **Regime splits (core):** realized-vol terciles, and Asia / Europe / US sessions. Weekday vs weekend is an extension — it needs more weeks of data than will exist by 21 Dec.
- [ ] *Extension:* **cross-symbol** — BTC vs ETH vs AVAX. Does predictability rise as liquidity falls?
- [ ] *Extension:* **combined model** — ridge regression on all features, walk-forward out-of-sample on validation. Not needed for the core story: one well-understood signal defends better in an interview than a weakly-understood ensemble.
- [ ] **Economics:** how often does the predicted move exceed half-spread + taker fee? (Taker economics vs. maker skew — this motivates Phase 3.)
- [ ] **Test period:** run once, at the end. Record the result whatever it is.
- [ ] Count the variants tried; record it for the write-up.
- [ ] Draft write-up sections: data, method, results.

**Definition of done (by 21 Dec 2026):** for L1 OFI — decay plot, out-of-sample table, regime table, a **one-sentence central finding**, and a limitations list. It must include:
  - Binance `@depth@100ms` is aggregated, so true event-level OFI is not observable.
  - **Trade and depth timestamps are not comparable on local time.** Depth and bookTicker arrive over websocket, so `ts_local_ns` is a real receive time. `aggTrade` is REST-polled on a ~3 s loop (decision 0001), so its `ts_local_ns` is a *poll* time that can lag the trade by seconds. Any feature that mixes depth and trade flow must be ordered on the exchange timestamp, not local time — otherwise the replay interleaves them wrongly and a trade can appear to follow a book change it actually caused. Decide the rule, write it in a decision doc, and state the residual uncertainty.
**Resume checkpoint:** add the central finding.

---

## Phase 3 — Market maker on real replay · 22 Dec → 25 Jan

Mandatory — the `cpp-market-maker` project is still incomplete, so this is where the market-making line comes from. But it sits *after* the resume checkpoint: if exams or the January application push collide, this is the phase that slips, because Phase 2's finding is already on the resume by then.

- [ ] `strategy.hpp` interface: `on_book`, `on_trade`, `on_fill`, `on_timer` → quote intents.
- [ ] `order_sim.hpp`: configurable latency (fixed + jitter) for placements and cancels.
- [ ] `queue_model.hpp`: on placement, queue-ahead = displayed size at that price; decrement by trades at that price; cancellations handled under an explicit assumption. Implement **pessimistic and optimistic** variants and report both.
- [ ] Fees from config (maker / taker). Check current Binance fee tiers; never hard-code.
- [ ] **Decision doc:** Avellaneda–Stoikov assumes a finite horizon; perps don't have one. Choose rolling horizon vs. the Guéant–Lehalle–Fernandez-Tapia stationary approximation, and justify.
- [ ] Baseline: port AS from your existing options market-maker project (re-derive it for perps — don't copy blindly).
- [ ] Signal skew: shift the reservation price by β × predicted move from the Phase 2 model (trained on the train period only).
- [ ] `pnl.hpp`: inventory, realized and mark-to-market PnL; **decomposition** into spread capture, adverse selection (mark-outs at 1s / 5s / 30s after each fill), and inventory PnL.
- [ ] Experiments: baseline vs. skew × symbols × regimes × latency × queue assumption. Use the daily `experiments/` habit.

**Definition of done:** comparison table; mark-out curves for baseline vs. skew; a clear answer to *"what fraction of the signal survives execution"*, with sensitivity to fill assumptions.

---

## Phase 4 — Write-up & interview readiness · 26 Jan → 8 Feb

- [ ] Research note, 10–15 pages: question, data, methodology, results, limitations, what next.
- [ ] README: architecture diagram, key figures, exact commands to reproduce.
- [ ] Final resume line (formal English, numbers filled in).
- [ ] `docs/INTERVIEW_PREP.md`: ~25 likely questions with your own answers. Must include:
  - How does book desync happen and how did you detect/recover?
  - Why fixed-point prices?
  - Define OFI. Why should it predict returns? Why does it decay?
  - How did you prevent look-ahead bias?
  - Which AS assumptions break in crypto, and what did you do about it?
  - What does your queue model assume, and how wrong could it be?
  - What was your most surprising result? What failed?
  - What would you do with more data or more time?
- [ ] Mock-explain the whole project out loud in 5 minutes, then in 30.

---

## Weekly rhythm
- **Sunday, 2 min, before anything else:** confirm `gs://euphoric-truth-421609-market-maker-data/raw` has files for all three symbols and all streams on each of the last seven days. Silent recorder death is the one failure that cannot be repaired after the fact.
- **Sunday, 30 min:** tick boxes here, update `research_log.md`, update "Current phase" in `CLAUDE.md`.
- New ideas go to `docs/ideas.md`, not into the code.

## Risks
| Risk | Mitigation |
|---|---|
| Binance blocked from Singapore | VPS in an allowed region, or Bybit/OKX (decided in Phase 0) |
| Recorder downtime | GCP VM + GCS archive; Tardis samples as backup. The real risk is now *silent* failure — process dies, sync stops, or a 429 storm thins the data — mitigated by `health.py` and the weekly check below |
| Phase 1 overruns its two weeks | Close it anyway at 25 Nov with book + sync + replay + sample working; the rest goes to `ideas.md` |
| Disk fills (~1.3 GB/day) | Retention policy in Phase 0; thin the low-value streams |
| Exam season | Slip Phase 3, protect Phase 2 |
| Scope creep | `ideas.md` parking lot; nothing new until Phase 4 is done |
| Signal turns out weak | That is a valid finding — the write-up explains why |

## Reading list (only what the project uses)
- Cont, Kukanov & Stoikov (2014), *The Price Impact of Order Book Events* — OFI.
- Stoikov (2018), *The Micro-Price* — microprice.
- Avellaneda & Stoikov (2008), *High-Frequency Trading in a Limit Order Book* — baseline market maker.
- Guéant, Lehalle & Fernandez-Tapia (2013), *Dealing with the Inventory Risk* — stationary approximation.
- Cartea, Jaimungal & Penalva (2015), *Algorithmic and High-Frequency Trading* — reference chapters on market making and order flow.
- Binance USDⓈ-M docs: *How to manage a local order book correctly*.
