#!/usr/bin/env bash
# Download, verify and extract public Binance aggTrades archives.
#
# No account and no API key: these are static files under data.binance.vision.
# Every archive ships a .CHECKSUM companion and this refuses to extract one that
# does not match, because a truncated download produces a short tape rather than
# an error and a short tape produces a plausible wrong number.
#
#   scripts/fetch_binance.sh BTCUSDT 2026-11-01 2026-11-07 [spot|futures] [outdir]

set -euo pipefail

SYMBOL="${1:?usage: fetch_binance.sh SYMBOL START_DATE END_DATE [market] [outdir]}"
START="${2:?missing start date (YYYY-MM-DD)}"
END="${3:?missing end date (YYYY-MM-DD)}"
MARKET="${4:-spot}"
OUTDIR="${5:-data/raw}"

case "$MARKET" in
  spot)    SEGMENT="spot/daily/aggTrades" ;;
  futures) SEGMENT="futures/um/daily/aggTrades" ;;
  *) echo "market must be 'spot' or 'futures', got '$MARKET'" >&2; exit 2 ;;
esac

mkdir -p "$OUTDIR"

# Portable date arithmetic: BSD date on macOS, GNU date elsewhere.
next_day() {
  if date -v+1d -j -f %Y-%m-%d "$1" +%Y-%m-%d >/dev/null 2>&1; then
    date -v+1d -j -f %Y-%m-%d "$1" +%Y-%m-%d
  else
    date -u -d "$1 + 1 day" +%Y-%m-%d
  fi
}

day="$START"
fetched=0
while [[ "$day" < "$END" || "$day" == "$END" ]]; do
  name="${SYMBOL}-aggTrades-${day}"
  csv="$OUTDIR/${name}.csv"
  if [[ -f "$csv" ]]; then
    echo "have   $name.csv"
    day="$(next_day "$day")"
    continue
  fi

  url="https://data.binance.vision/data/${SEGMENT}/${SYMBOL}/${name}.zip"
  zip="$OUTDIR/${name}.zip"
  if ! curl -fsS --retry 3 --retry-delay 2 -o "$zip" "$url"; then
    echo "miss   $name (no archive for that day)" >&2
    rm -f "$zip"
    day="$(next_day "$day")"
    continue
  fi
  curl -fsS --retry 3 -o "$zip.CHECKSUM" "$url.CHECKSUM"

  expected="$(awk '{print $1}' "$zip.CHECKSUM")"
  if command -v sha256sum >/dev/null 2>&1; then
    actual="$(sha256sum "$zip" | awk '{print $1}')"
  else
    actual="$(shasum -a 256 "$zip" | awk '{print $1}')"
  fi
  if [[ "$expected" != "$actual" ]]; then
    echo "BAD CHECKSUM for $name - refusing to extract" >&2
    rm -f "$zip" "$zip.CHECKSUM"
    exit 1
  fi

  unzip -qo "$zip" -d "$OUTDIR"
  rm -f "$zip" "$zip.CHECKSUM"
  echo "got    $name.csv"
  fetched=$((fetched + 1))
  day="$(next_day "$day")"
done

echo "$fetched archives downloaded into $OUTDIR"
