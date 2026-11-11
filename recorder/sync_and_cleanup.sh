#!/bin/bash
set -e
cd /home/aditya/MarketMaker/recorder
gcloud storage rsync -r data/raw gs://euphoric-truth-421609-market-maker-data/raw
find data/raw -name '*.jsonl.zst' -mmin +180 -delete
find data/raw -type d -empty -delete
