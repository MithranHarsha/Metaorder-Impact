#include <impact/data/binance.hpp>

#include <stdexcept>

namespace impact::data {

std::string archive_url(const DownloadSpec&) { throw std::logic_error("archive_url: not implemented"); }

TimeUnit detect_time_unit(std::int64_t) { throw std::logic_error("detect_time_unit: not implemented"); }

Schema sniff_schema(const std::filesystem::path&) {
  throw std::logic_error("sniff_schema: not implemented");
}

Tape load_agg_trades(const std::filesystem::path&, const Schema&, std::int32_t, AggTradeMerge) {
  throw std::logic_error("load_agg_trades: not implemented");
}

}  // namespace impact::data
