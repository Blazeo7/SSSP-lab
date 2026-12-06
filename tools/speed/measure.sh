#!/usr/bin/env bash
# Measures Duan (and the Dijkstra baseline) at a git revision for docs/speed_progress.md.
#
#   tools/speed/measure.sh [revision] [vertices] [runs]
#
# The revision defaults to the working tree. Its backend sources are compiled together with
# tools/speed/bench.cpp (always the current version) at -O3, and the benchmark runs pinned to one
# CPU. Compare numbers only when they were measured on the same machine in one session.
set -euo pipefail

revision="${1:-WORKTREE}"
vertices="${2:-1000000}"
runs="${3:-5}"
root="$(git -C "$(dirname "$0")" rev-parse --show-toplevel)"
work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT

if [[ "$revision" == "WORKTREE" ]]; then
  cp -r "$root/backend" "$work/backend"
else
  git -C "$root" archive "$revision" backend | tar -x -C "$work"
fi

sources=("$work"/backend/src/domain/graph/*.cpp "$work"/backend/src/application/graphs/*.cpp)
if [[ -d "$work/backend/src/domain/priority_queue" ]]; then
  sources+=("$work"/backend/src/domain/priority_queue/*.cpp)
fi

g++ -std=c++20 -O3 -DNDEBUG -I"$work/backend/include" "$root/tools/speed/bench.cpp" "${sources[@]}" \
  -o "$work/bench"

# Pin to the last CPU, away from CPU 0 (interrupts) as the backend's benchmark workers do.
cpu=$(( $(nproc) - 1 ))
taskset -c "$cpu" "$work/bench" "$vertices" "$runs"
