#!/bin/sh
# Fetches the Smogon usage statistics tools/sets/make_trainer_sets.js reads: each line of tools/sets/stats.txt (a month and
# a format) as smogon.com/stats/<month>/chaos/<format>-1500.json (the all-ratings -0 file where there is no 1500 one),
# saved as <month>-<format>.json in DIR. About 450 MB.
#   tools/sets/fetch_stats.sh DIR
set -e
dir=${1:?usage: fetch_stats.sh DIR}
mkdir -p "$dir"
list="$(dirname "$0")/stats.txt"
cd "$dir"
xargs -P 8 -n 2 sh -c 'test -s "$0-$1.json" || curl -sf -o "$0-$1.json" "https://www.smogon.com/stats/$0/chaos/$1-1500.json" ||
  curl -sf -o "$0-$1.json" "https://www.smogon.com/stats/$0/chaos/$1-0.json" || echo "not fetched: $0 $1" >&2' < "$list"
