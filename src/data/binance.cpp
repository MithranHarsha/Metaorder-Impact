#include <impact/data/binance.hpp>

#include <algorithm>
#include <cctype>
#include <charconv>
#include <cstdio>
#include <fstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace impact::data {
namespace {

void require(const bool condition, const std::string& message) {
  if (!condition) {
    throw std::invalid_argument("data::binance: " + message);
  }
}

/// YYYY-MM-DD, checked rather than trusted: a malformed date silently produces
/// a URL that 404s, and finding that out from a download is slower than finding
/// it out here.
bool looks_like_a_date(std::string_view date) {
  if (date.size() != 10 || date[4] != '-' || date[7] != '-') {
    return false;
  }
  for (const std::size_t i : {0u, 1u, 2u, 3u, 5u, 6u, 8u, 9u}) {
    if (date[i] < '0' || date[i] > '9') {
      return false;
    }
  }
  return true;
}

/// One field of a comma-separated line, without copying it.
std::string_view field(std::string_view line, const int index) {
  std::size_t start = 0;
  for (int i = 0; i < index; ++i) {
    const std::size_t comma = line.find(',', start);
    if (comma == std::string_view::npos) {
      return {};
    }
    start = comma + 1;
  }
  const std::size_t comma = line.find(',', start);
  return line.substr(start, comma == std::string_view::npos ? std::string_view::npos
                                                            : comma - start);
}

bool parse_double(std::string_view text, double& out) {
  while (!text.empty() && (text.front() == ' ' || text.front() == '"')) {
    text.remove_prefix(1);
  }
  while (!text.empty() && (text.back() == ' ' || text.back() == '\r' || text.back() == '"')) {
    text.remove_suffix(1);
  }
  if (text.empty()) {
    return false;
  }
  const auto result = std::from_chars(text.data(), text.data() + text.size(), out);
  return result.ec == std::errc{} && result.ptr == text.data() + text.size();
}

bool parse_int(std::string_view text, std::int64_t& out) {
  while (!text.empty() && (text.front() == ' ' || text.front() == '"')) {
    text.remove_prefix(1);
  }
  while (!text.empty() && (text.back() == ' ' || text.back() == '\r' || text.back() == '"')) {
    text.remove_suffix(1);
  }
  if (text.empty()) {
    return false;
  }
  const auto result = std::from_chars(text.data(), text.data() + text.size(), out);
  return result.ec == std::errc{} && result.ptr == text.data() + text.size();
}

/// Booleans arrive as "true"/"false" in the headered futures files and as
/// "True"/"False" or 0/1 in older spot ones.
bool parse_bool(std::string_view text, bool& out) {
  while (!text.empty() && (text.front() == ' ' || text.front() == '"')) {
    text.remove_prefix(1);
  }
  while (!text.empty() && (text.back() == ' ' || text.back() == '\r' || text.back() == '"')) {
    text.remove_suffix(1);
  }
  if (text == "true" || text == "True" || text == "TRUE" || text == "1") {
    out = true;
    return true;
  }
  if (text == "false" || text == "False" || text == "FALSE" || text == "0") {
    out = false;
    return true;
  }
  return false;
}

std::int64_t to_nanoseconds(const std::int64_t raw, const TimeUnit unit) {
  switch (unit) {
    case TimeUnit::Milliseconds:
      return raw * 1'000'000;
    case TimeUnit::Microseconds:
      return raw * 1'000;
    case TimeUnit::Nanoseconds:
      return raw;
  }
  return raw;
}

}  // namespace

std::string archive_url(const DownloadSpec& spec) {
  require(!spec.symbol.empty(), "symbol must not be empty");
  require(looks_like_a_date(spec.date), "date must be YYYY-MM-DD, got '" + spec.date + "'");

  std::string symbol = spec.symbol;
  for (auto& c : symbol) {
    c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
  }

  const std::string base = "https://data.binance.vision/data/";
  const std::string segment =
      spec.market == Market::Spot ? "spot/daily/aggTrades/" : "futures/um/daily/aggTrades/";
  return base + segment + symbol + "/" + symbol + "-aggTrades-" + spec.date + ".zip";
}

TimeUnit detect_time_unit(const std::int64_t raw_timestamp) {
  // Binance switched spot aggTrades from milliseconds to microseconds during
  // 2025, and futures differ from spot, so the unit is read off the magnitude
  // rather than assumed. A millisecond timestamp for any plausible trading date
  // is about 1.5e12; microseconds 1.5e15; nanoseconds 1.5e18.
  require(raw_timestamp > 0, "timestamp must be positive");
  require(raw_timestamp >= 100'000'000'000LL,
          "timestamp " + std::to_string(raw_timestamp) +
              " is too small to be a millisecond epoch; the column is probably wrong");
  if (raw_timestamp < 100'000'000'000'000LL) {
    return TimeUnit::Milliseconds;
  }
  if (raw_timestamp < 100'000'000'000'000'000LL) {
    return TimeUnit::Microseconds;
  }
  return TimeUnit::Nanoseconds;
}

Schema sniff_schema(const std::filesystem::path& csv_path) {
  std::ifstream in(csv_path);
  if (!in) {
    throw std::runtime_error("sniff_schema: cannot open " + csv_path.string());
  }
  std::string line;
  if (!std::getline(in, line)) {
    throw std::runtime_error("sniff_schema: " + csv_path.string() + " is empty");
  }

  Schema schema;
  // Spot files historically ship headerless while futures files carry a header.
  // Sniffed, not hardcoded: the first field of a data row is an integer trade
  // id, and the first field of a header row is not.
  std::int64_t first_field = 0;
  schema.has_header = !parse_int(field(line, 0), first_field);
  if (schema.has_header) {
    if (!std::getline(in, line)) {
      throw std::runtime_error("sniff_schema: " + csv_path.string() + " has a header and no rows");
    }
  }

  std::int64_t raw_ts = 0;
  if (!parse_int(field(line, schema.col_timestamp), raw_ts)) {
    throw std::runtime_error("sniff_schema: column " + std::to_string(schema.col_timestamp) +
                             " of " + csv_path.string() + " is not an integer timestamp");
  }
  schema.time_unit = detect_time_unit(raw_ts);
  return schema;
}

Tape load_agg_trades(const std::filesystem::path& csv_path, const Schema& schema,
                     const std::int32_t day_index, const AggTradeMerge merge) {
  std::ifstream in(csv_path);
  if (!in) {
    throw std::runtime_error("load_agg_trades: cannot open " + csv_path.string());
  }
  std::vector<char> buffer(1 << 20);
  in.rdbuf()->pubsetbuf(buffer.data(), static_cast<std::streamsize>(buffer.size()));

  Tape tape;
  tape.reserve(1u << 20);

  std::string line;
  if (schema.has_header) {
    std::getline(in, line);
  }

  std::int64_t skipped = 0;
  while (std::getline(in, line)) {
    if (line.empty()) {
      continue;
    }
    const std::string_view view{line};
    double price = 0.0;
    double qty = 0.0;
    std::int64_t raw_ts = 0;
    bool buyer_is_maker = false;
    if (!parse_double(field(view, schema.col_price), price) ||
        !parse_double(field(view, schema.col_qty), qty) ||
        !parse_int(field(view, schema.col_timestamp), raw_ts) ||
        !parse_bool(field(view, schema.col_is_buyer_maker), buyer_is_maker)) {
      ++skipped;
      continue;
    }
    if (!(price > 0.0) || !(qty > 0.0)) {
      ++skipped;
      continue;
    }

    Trade trade;
    trade.ts_ns = to_nanoseconds(raw_ts, schema.time_unit);
    trade.price = price;
    trade.qty = qty;
    // The aggressor is the taker. If the buyer was the maker then the taker
    // sold, so the trade is a sell.
    trade.sign = buyer_is_maker ? static_cast<std::int8_t>(-1) : static_cast<std::int8_t>(1);
    trade.day = day_index;
    trade.true_metaorder = kNoMetaorder;  // real data has no labels. That is the point.
    tape.push_back(trade);
  }

  if (tape.empty()) {
    throw std::runtime_error("load_agg_trades: no usable rows in " + csv_path.string() +
                             " (" + std::to_string(skipped) + " skipped)");
  }

  // The archive is already in time order, but a stable sort costs little and
  // removes the assumption.
  std::stable_sort(tape.begin(), tape.end(),
                   [](const Trade& a, const Trade& b) { return a.ts_ns < b.ts_ns; });

  if (merge == AggTradeMerge::KeepRaw) {
    return tape;
  }

  // A taker order sweeping several price levels is published as several
  // aggTrades sharing one timestamp and one side. Merging them back together
  // reconstructs the market order that was actually sent, which is the unit the
  // grouping algorithms assume they are reading. The merged print takes the
  // last price, because that is where the book ended up.
  Tape merged;
  merged.reserve(tape.size());
  for (const auto& trade : tape) {
    if (!merged.empty() && merged.back().ts_ns == trade.ts_ns &&
        merged.back().sign == trade.sign) {
      merged.back().qty += trade.qty;
      merged.back().price = trade.price;
      continue;
    }
    merged.push_back(trade);
  }
  return merged;
}

}  // namespace impact::data
