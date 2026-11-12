// The real-data run.
//
// Everything else in this project measures a reconstruction against a known
// answer. This one cannot: a public crypto tape has no parent-order labels,
// which is the whole reason the method being tested exists. So this binary is
// not a validation. It is the demonstration of what the simulated results are
// *about* - it runs the same five groupings on a real tape and shows how far
// apart their answers are, on data anyone can download and check.
//
// The spread between the methods here is the point. On the simulated tapes we
// know which of those answers is closest to the truth; here nobody does.
//
// Archives come from data.binance.vision - no account, no API key - via
// scripts/fetch_binance.sh, which verifies the published checksum before
// extracting. This binary reads the extracted CSVs.
//
// Usage: run_binance <csv_dir> [symbol] [out_dir]

#include "study.hpp"

#include <impact/data/binance.hpp>
#include <impact/grouping.hpp>
#include <impact/stylized.hpp>

#include <algorithm>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <iostream>
#include <limits>
#include <string>
#include <vector>

namespace {

struct Session {
  std::string date;
  std::filesystem::path path;
};

/// Every <SYMBOL>-aggTrades-YYYY-MM-DD.csv in the directory, in date order.
std::vector<Session> find_sessions(const std::filesystem::path& dir, const std::string& symbol) {
  const std::string prefix = symbol + "-aggTrades-";
  std::vector<Session> out;
  for (const auto& entry : std::filesystem::directory_iterator(dir)) {
    if (!entry.is_regular_file() || entry.path().extension() != ".csv") {
      continue;
    }
    const std::string name = entry.path().stem().string();
    if (name.rfind(prefix, 0) != 0) {
      continue;
    }
    out.push_back({name.substr(prefix.size()), entry.path()});
  }
  std::sort(out.begin(), out.end(),
            [](const Session& a, const Session& b) { return a.date < b.date; });
  return out;
}

}  // namespace

int main(int argc, char** argv) {
  try {
    if (argc < 2) {
      std::cerr << "usage: run_binance <csv_dir> [symbol] [out_dir]\n"
                << "fetch the archives first:\n"
                << "  scripts/fetch_binance.sh BTCUSDT 2026-11-01 2026-11-14 spot data/raw\n";
      return EXIT_FAILURE;
    }
    const std::filesystem::path csv_dir = argv[1];
    const std::string symbol = argc > 2 ? argv[2] : "BTCUSDT";
    const std::filesystem::path out_dir = argc > 3 ? argv[3] : "results";
    std::filesystem::create_directories(out_dir);

    const auto sessions = find_sessions(csv_dir, symbol);
    if (sessions.empty()) {
      std::cerr << "no " << symbol << " aggTrades CSVs under " << csv_dir << '\n';
      return EXIT_FAILURE;
    }

    std::cout << "loading " << sessions.size() << " sessions of " << symbol << '\n';
    impact::Tape tape;
    std::int64_t raw_rows = 0;
    for (std::size_t i = 0; i < sessions.size(); ++i) {
      const auto schema = impact::data::sniff_schema(sessions[i].path);
      const auto day = impact::data::load_agg_trades(
          sessions[i].path, schema, static_cast<std::int32_t>(i),
          impact::data::AggTradeMerge::MergeSameTimestampSameSide);
      const auto raw = impact::data::load_agg_trades(sessions[i].path, schema,
                                                     static_cast<std::int32_t>(i),
                                                     impact::data::AggTradeMerge::KeepRaw);
      raw_rows += static_cast<std::int64_t>(raw.size());
      std::cout << "  " << sessions[i].date << "  " << raw.size() << " aggTrades -> "
                << day.size() << " market orders  (header "
                << (schema.has_header ? "yes" : "no") << ", "
                << (schema.time_unit == impact::data::TimeUnit::Milliseconds  ? "ms"
                    : schema.time_unit == impact::data::TimeUnit::Microseconds ? "us"
                                                                               : "ns")
                << ")\n";
      tape.insert(tape.end(), day.begin(), day.end());
    }

    const auto days = impact::day_stats(tape);
    std::cout << "\n" << tape.size() << " market orders from " << raw_rows
              << " aggTrades, " << sessions.size() << " sessions\n";

    // A reference grouping fixes the window every method is scored over, the
    // same discipline the simulated runs use. Without a truth to anchor it,
    // the window is the central eight deciles of the reference's own sizes.
    impact::MappingParams reference;
    reference.n_traders = 20;
    reference.seed = 99;
    const auto reference_obs = impact::measure(
        impact::reconstruct(tape, impact::assign_trader_ids(tape, reference), reference), days,
        {});
    study::Window window;
    window.lo = study::quantile_x(reference_obs, 0.10);
    window.hi = study::quantile_x(reference_obs, 0.90);

    impact::FitConfig cfg;
    cfg.n_bins = 12;
    cfg.n_boot = 400;
    cfg.seed = 3;
    cfg.x_min = window.lo;
    cfg.x_max = window.hi;

    impact::MeasureFilters filters;
    filters.min_duration_s = 30.0;  // read off the paper's Fig. 3, for real data

    // Two fits per method, because they answer different questions.
    //
    // The shared window is the comparable one: every method scored over the
    // same sizes, which is the only way the numbers can be set beside each
    // other. The own-range fit is what a practitioner using that method alone
    // would publish - each method over the sizes it actually produces - and it
    // is what the literature reports. They differ, and the difference is the
    // support mismatch this project keeps running into.
    study::Table table({"symbol", "sessions", "method", "settings", "shared_delta",
                        "shared_delta_lo", "shared_delta_hi", "shared_Y", "shared_fitted",
                        "own_delta", "own_delta_lo", "own_delta_hi", "own_Y", "own_x_lo",
                        "own_x_hi", "gamma", "mu", "lmf_residual", "n_metaorders",
                        "mean_children", "n_obs", "window_lo", "window_hi"});

    std::cout << "\nmethod          settings                 over the shared window"
                 "      over its own sizes\n";

    const auto report = [&](const std::string& method, const std::string& settings,
                            const std::vector<impact::Metaorder>& metaorders) {
      const auto obs = impact::measure(metaorders, days, filters);
      const double own_lo = study::quantile_x(obs, 0.10);
      const double own_hi = study::quantile_x(obs, 0.90);

      impact::Fit shared;
      bool shared_fitted = true;
      try {
        shared = impact::bootstrap_by_day(obs, cfg);
      } catch (const std::exception&) {
        shared_fitted = false;
        shared.delta = std::numeric_limits<double>::quiet_NaN();
        shared.delta_lo = shared.delta;
        shared.delta_hi = shared.delta;
        shared.Y = shared.delta;
      }

      impact::FitConfig own = cfg;
      own.x_min = own_lo;
      own.x_max = own_hi;
      impact::Fit own_fit;
      try {
        own_fit = impact::bootstrap_by_day(obs, own);
      } catch (const std::exception&) {
        own_fit.delta = std::numeric_limits<double>::quiet_NaN();
        own_fit.delta_lo = own_fit.delta;
        own_fit.delta_hi = own_fit.delta;
        own_fit.Y = own_fit.delta;
      }

      const impact::Fit& fit = shared;
      const auto lmf = impact::lmf_check(tape, metaorders);
      double children = 0.0;
      for (const auto& mo : metaorders) {
        children += static_cast<double>(mo.n_children);
      }
      const double mean_children =
          metaorders.empty() ? 0.0 : children / static_cast<double>(metaorders.size());

      table.row() << symbol << static_cast<std::int64_t>(sessions.size()) << method << settings
                  << shared.delta << shared.delta_lo << shared.delta_hi << shared.Y
                  << shared_fitted << own_fit.delta << own_fit.delta_lo << own_fit.delta_hi
                  << own_fit.Y << own_lo << own_hi << lmf.gamma << lmf.mu << lmf.residual
                  << static_cast<std::int64_t>(metaorders.size()) << mean_children
                  << fit.n_obs << window.lo << window.hi;

      std::cout << std::left << std::setw(16) << method << std::setw(24) << settings
                << std::right << std::fixed << std::setprecision(3);
      if (shared_fitted) {
        std::cout << std::setw(7) << shared.delta << " [" << shared.delta_lo << ","
                  << shared.delta_hi << "]";
      } else {
        std::cout << std::setw(7) << "-" << "  no overlap  ";
      }
      std::cout << "   " << std::setw(7) << own_fit.delta << " [" << own_fit.delta_lo << ","
                << own_fit.delta_hi << "]  over " << std::setprecision(1) << std::scientific
                << own_lo << "-" << own_hi << std::defaultfloat << std::fixed << '\n';
    };

    for (const std::int32_t n : {4, 10, 20, 40, 100}) {
      for (const auto f : {impact::FreqDist::Homogeneous, impact::FreqDist::PowerLaw}) {
        auto mapping = reference;
        mapping.n_traders = n;
        mapping.freq = f;
        report("synthetic_ids", "N=" + std::to_string(n) + "," + study::freq_name(f),
               impact::reconstruct(tape, impact::assign_trader_ids(tape, mapping), mapping));
      }
    }
    for (const std::int64_t gap : {std::int64_t{0}, std::int64_t{4}}) {
      impact::SizeProxyParams proxy;
      proxy.size_tail_mu = 1.5;
      proxy.max_gap_trades = gap;
      proxy.seed = 77;
      report("size_proxy", "mu=1.5,gap=" + std::to_string(gap),
             impact::group_size_proxy(tape, proxy));
    }
    for (const double seconds : {5.0, 15.0, 30.0, 60.0}) {
      impact::DominantRunParams runs;
      runs.bin_seconds = seconds;
      report("dominant_runs", "bin=" + std::to_string(static_cast<int>(seconds)) + "s",
             impact::group_dominant_runs(tape, runs));
    }

    table.write(out_dir / "real_table.csv");
    std::cout << std::defaultfloat << "\nwrote " << (out_dir / "real_table.csv").string() << " ("
              << table.size() << " rows)\n"
              << "\nNo arm here is the truth. On the simulated tapes the same spread of answers "
                 "is\nbracketed by a known one; that is what makes this table interesting rather "
                 "than\na measurement.\n";
    return EXIT_SUCCESS;
  } catch (const std::exception& e) {
    std::cerr << "run_binance failed: " << e.what() << '\n';
    return EXIT_FAILURE;
  }
}
