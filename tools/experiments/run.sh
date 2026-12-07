#!/usr/bin/env bash
# Runs the documentation experiments and writes docs/data/<mode>.csv.
#
#   tools/experiments/run.sh [mode...]     # defaults: scaling density params twolevel
#
# Builds experiments.cpp with the working tree's backend sources at -O3 and runs it pinned to the
# last CPU, as tools/speed/measure.sh does. Don't run anything else while it measures.
set -euo pipefail

root="$(git -C "$(dirname "$0")" rev-parse --show-toplevel)"
work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT

backend="$root/backend"
g++ -std=c++20 -O3 -DNDEBUG -I"$backend/include" "$root/tools/experiments/experiments.cpp" \
  "$backend"/src/domain/graph/*.cpp "$backend"/src/application/graphs/*.cpp \
  "$backend"/src/domain/priority_queue/*.cpp -o "$work/experiments"

cpu=$(( $(nproc) - 1 ))
modes=("$@")
[[ ${#modes[@]} -eq 0 ]] && modes=(scaling density params twolevel)
for mode in "${modes[@]}"; do
  taskset -c "$cpu" "$work/experiments" "$mode" | grep -v '^#' > "$root/docs/data/$mode.csv"
done
