#!/usr/bin/env bash
# Exports the last commit for submission into submit/ (uncommitted changes are left out):
#
#   submit/src/                the sources, without docs and AI harness files; builds with CMake or Nix
#   submit/documentation.pdf
#   submit/experiments/        measured data: benchmarks/ (Benchmark view), data/ (tools/experiments)
#
#   tools/submit.sh
set -euo pipefail

root="$(git -C "$(dirname "$0")" rev-parse --show-toplevel)"
out="$root/submit"

if [[ -n "$(git -C "$root" status --porcelain --untracked-files=no)" ]]; then
  echo "warning: uncommitted changes are not exported" >&2
fi

rm -rf "$out"
mkdir -p "$out/src" "$out/experiments"

# The README shows two screenshots, so they stay with the sources.
git -C "$root" archive HEAD -- . ':!docs' ':!CLAUDE.md' ':!rules.md' ':!.claude' | tar -x -C "$out/src"
git -C "$root" archive HEAD docs/screenshots/visualize.png docs/screenshots/benchmark.png | tar -x -C "$out/src"
git -C "$root" archive HEAD docs/documentation.pdf | tar -x -O > "$out/documentation.pdf"
git -C "$root" archive HEAD docs/benchmarks docs/data | tar -x -C "$out/experiments" --strip-components=1

echo "exported $(git -C "$root" rev-parse --short HEAD) to $out"
