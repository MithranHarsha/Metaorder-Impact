#pragma once

#include <impact/types.hpp>

#include <cstdint>
#include <filesystem>
#include <string>

namespace impact::data {

/// Public daily archives at data.binance.vision. No account or API key.
enum class Market {
  Spot,          ///< /data/spot/daily/aggTrades/<SYM>/<SYM>-aggTrades-YYYY-MM-DD.zip
  UsdMFutures,   ///< /data/futures/um/daily/aggTrades/...
};

struct DownloadSpec {
  Market market = Market::Spot;
  std::string symbol = "BTCUSDT";
  std::string date;                    ///< YYYY-MM-DD, UTC day
  bool verify_checksum = true;         ///< every archive has a .CHECKSUM companion
};

[[nodiscard]] std::string archive_url(const DownloadSpec& spec);

/// Timestamp unit varies: spot switched from milliseconds to microseconds
/// during 2025, and futures differ from spot. Detected from magnitude, never
/// assumed.
enum class TimeUnit { Milliseconds, Microseconds, Nanoseconds };

[[nodiscard]] TimeUnit detect_time_unit(std::int64_t raw_timestamp);

/// Spot files historically ship with no header row while futures files have
/// one. Sniffed from the first line rather than hardcoded.
struct Schema {
  bool has_header = false;
  int col_price = 1;
  int col_qty = 2;
  int col_timestamp = 5;
  int col_is_buyer_maker = 6;
  TimeUnit time_unit = TimeUnit::Milliseconds;
};

[[nodiscard]] Schema sniff_schema(const std::filesystem::path& csv_path);

/// A taker order sweeping several price levels appears as several aggTrades
/// sharing one timestamp. Merging them reconstructs the actual market order,
/// which is the unit the paper's algorithm consumes.
/// Merging is the default, but both settings are to be tested.
enum class AggTradeMerge { MergeSameTimestampSameSide, KeepRaw };

/// Parse one extracted aggTrades CSV into a tape.
/// Aggressor sign: eps = -1 if is_buyer_maker else +1 (buyer was the maker =>
/// the taker sold).
/// Not implemented yet.
[[nodiscard]] Tape load_agg_trades(const std::filesystem::path& csv_path, const Schema& schema,
                                   std::int32_t day_index, AggTradeMerge merge);

}  // namespace impact::data
