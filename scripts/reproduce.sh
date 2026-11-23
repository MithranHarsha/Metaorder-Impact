#!/usr/bin/env bash
#
# Regenerate every committed number, then redraw every figure.
#
# The arguments below are not decoration: each binary takes [n_days] [n_boot],
# and several of the committed runs were made with something other than the
# built-in defaults. Running a binary bare therefore overwrites a long run with
# a short one, and the only sign is that the notes stop matching the CSV. That
# happened twice. This script is the record of what actually produced
# results/, so there is one command rather than eight remembered ones.
#
# Usage: scripts/reproduce.sh [out_dir]
#        BUILD=build/debug scripts/reproduce.sh

set -euo pipefail

BUILD=${BUILD:-build/release}
OUT=${1:-results}

if [[ ! -x "$BUILD/run_validation" ]]; then
  echo "no binaries under $BUILD - build them first:" >&2
  echo "  cmake --preset release && cmake --build --preset release" >&2
  exit 1
fi

mkdir -p "$OUT"

run() {
  local name=$1
  shift
  printf '%-20s' "$name"
  "$BUILD/$name" "$@" "$OUT" > /dev/null
  printf 'done\n'
}

#   binary              n_days  n_boot
run run_validation          40     150
run run_latent             300     150
run run_identification      40     150
run run_psi                 40     150
run run_estimators          40     120
run run_checks              40     150
run run_methods             40     120

# The seed sweep is the slow one: twenty markets per mechanism, about seven
# minutes, against three for everything above. It is in here anyway, because a
# ranking of methods that nobody can regenerate is not a ranking.
#   binary        n_seeds  n_days  n_boot
run run_seeds            20      40       0

# run_binance is deliberately not here. It needs the Binance archives, which
# are large and not committed, so it would fail on a clean checkout. Fetch them
# and run it by hand when the real-data arm needs refreshing:
#
#   scripts/fetch_binance.sh BTCUSDT 2026-11-01 2026-11-11 spot data/raw
#   $BUILD/run_binance data/raw BTCUSDT "$OUT"

if command -v uv > /dev/null 2>&1; then
  printf '%-20s' "figures"
  uv run python scripts/make_figures.py --results "$OUT" --out figures > /dev/null
  printf 'done\n'
else
  echo "uv not found - redraw the figures with:" >&2
  echo "  python scripts/make_figures.py --results $OUT --out figures" >&2
fi

echo
echo "if anything in $OUT changed, the code changed. git diff --stat $OUT"
