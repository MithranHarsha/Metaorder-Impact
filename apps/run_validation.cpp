// The validation study.
//
// Simulate propagator markets whose true impact exponent is known, measure that
// exponent from the TRUE metaorder labels (the oracle arm), then measure it
// again from the same tape using only times, signs and sizes via the
// synthetic-trader-ID reconstruction. Compare.
//
// Three stages, all written to results/:
//   1. recovery      - oracle against reconstructed, across a range of true
//                      exponents. This is the main figure.
//   2. sensitivity   - how the reconstructed exponent moves with the mapping's
//                      free parameters N and F, against a fixed truth.
//   4. fit range     - the oracle alone, fitted over the whole range and then
//                      over the top decade of Q/V_D, which is the measurement
//                      diagnostic behind the claim that the kernel exponent is
//                      recoverable and the shortfall is a property of the
//                      measurement rather than of the market.
//   3. own ranges    - the same N sweep with each arm fitted over its OWN
//                      support, under realistic volumes. This is the regime
//                      where the grouping bias and the errors-in-variables
//                      attenuation cancel, so the method can look correct by
//                      accident; stage 1 and 2 hold the window fixed instead.
// Stage 1 also writes the binned impact law itself, for the log-log figure.
//
// Each stage is run under two volume regimes. Equal volumes make Q exactly
// proportional to child count, so the size variable is unambiguous; lognormal
// volumes are realistic but introduce an errors-in-variables attenuation that
// hits the two arms differently. The comparison between the regimes is itself a
// result - see notes/findings.md.
//
// Usage: run_validation [n_days] [n_boot] [out_dir]

#include <impact/estimate.hpp>
#include <impact/io.hpp>
#include <impact/measure.hpp>
#include <impact/reconstruct.hpp>
#include <impact/sim/propagator.hpp>
#include <impact/version.hpp>

#include <algorithm>
#include <cstdlib>
#include <tuple>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <string>
#include <vector>

namespace {

// Window where both populations live, so the two arms are fitted over the same
// support. Reconstructed runs are short and never reach the top of the oracle's
// range; fitting each over its own range is not a like-for-like comparison.
constexpr double kWindowLo = 3.0e-5;
constexpr double kWindowHi = 2.5e-4;

// Lower cutoff for the top-decade fits of stage 4, where n is large enough that
// Q is a faithful proxy for it and the power law is allowed to dominate.
constexpr double kRestrictedLo = 3.0e-4;

struct Row {
  std::string volumes;  ///< "equal" | "lognormal"
  std::string arm;      ///< "oracle" | "reconstructed"
  double beta = 0.0;
  std::uint64_t seed = 0;
  std::int32_t n_traders = 0;
  std::string freq;
  bool matched_window = false;
  impact::Fit fit;
  std::int64_t n_metaorders = 0;
  double mean_children = 0.0;
};

struct Arm {
  impact::Fit fit;
  std::int64_t n_metaorders = 0;
  double mean_children = 0.0;
};

Arm fit_arm(const std::vector<impact::Metaorder>& metaorders,
            const std::vector<impact::DayStats>& days, const impact::FitConfig& cfg) {
  const auto obs = impact::measure(metaorders, days, impact::MeasureFilters{});
  Arm arm;
  arm.fit = impact::bootstrap_by_day(obs, cfg);
  arm.n_metaorders = static_cast<std::int64_t>(metaorders.size());
  std::int64_t children = 0;
  for (const auto& mo : metaorders) {
    children += mo.n_children;
  }
  arm.mean_children = metaorders.empty()
                          ? 0.0
                          : static_cast<double>(children) /
                                static_cast<double>(metaorders.size());
  return arm;
}

/// Quantile of the size variable, for the own-range fits of stage 3.
double quantile_x(std::vector<impact::Observation> obs, const double q) {
  if (obs.empty()) {
    return 0.0;
  }
  const auto k = static_cast<std::size_t>(q * static_cast<double>(obs.size() - 1));
  std::nth_element(
      obs.begin(), obs.begin() + static_cast<std::ptrdiff_t>(k), obs.end(),
      [](const impact::Observation& a, const impact::Observation& b) { return a.x < b.x; });
  return obs[k].x;
}

/// Fit one arm over its own 10th-to-90th percentile of Q/V_D, which is what a
/// practitioner holding only that arm's metaorders would do.
Arm fit_arm_own_range(const std::vector<impact::Metaorder>& metaorders,
                      const std::vector<impact::DayStats>& days, impact::FitConfig cfg) {
  const auto obs = impact::measure(metaorders, days, impact::MeasureFilters{});
  cfg.x_min = quantile_x(obs, 0.10);
  cfg.x_max = quantile_x(obs, 0.90);
  Arm arm;
  arm.fit = impact::bootstrap_by_day(obs, cfg);
  arm.n_metaorders = static_cast<std::int64_t>(metaorders.size());
  std::int64_t children = 0;
  for (const auto& mo : metaorders) {
    children += mo.n_children;
  }
  arm.mean_children = metaorders.empty()
                          ? 0.0
                          : static_cast<double>(children) /
                                static_cast<double>(metaorders.size());
  return arm;
}

const char* freq_name(const impact::FreqDist f) {
  return f == impact::FreqDist::Homogeneous ? "homogeneous" : "power_law";
}

void write_csv(const std::filesystem::path& path, const std::vector<Row>& rows) {
  std::ofstream out(path);
  out << "volumes,arm,beta,one_minus_beta,seed,n_traders,freq,matched_window,"
         "delta,delta_lo,delta_hi,Y,Y_lo,Y_hi,n_obs,n_days,n_boot,n_metaorders,"
         "mean_children\n";
  out << std::setprecision(10);
  for (const auto& r : rows) {
    out << r.volumes << ',' << r.arm << ',' << r.beta << ',' << (1.0 - r.beta) << ','
        << r.seed << ',' << r.n_traders << ',' << r.freq << ','
        << (r.matched_window ? 1 : 0) << ',' << r.fit.delta << ',' << r.fit.delta_lo << ','
        << r.fit.delta_hi << ',' << r.fit.Y << ',' << r.fit.Y_lo << ',' << r.fit.Y_hi << ','
        << r.fit.n_obs << ',' << r.fit.n_days << ',' << r.fit.n_boot << ',' << r.n_metaorders
        << ',' << r.mean_children << '\n';
  }
}

void write_json(const std::filesystem::path& path, const impact::sim::PropagatorParams& base,
                const impact::FitConfig& cfg, const std::vector<Row>& rows) {
  std::ofstream out(path);
  out << std::setprecision(10);
  out << "{\n  \"version\": \"" << impact::json_escape(impact::kVersion) << "\",\n";
  out << "  \"window\": {\"lo\": " << kWindowLo << ", \"hi\": " << kWindowHi << "},\n";
  out << "  \"simulator\": {\"G0\": " << base.G0 << ", \"l0\": " << base.l0
      << ", \"psi\": " << base.psi << ", \"sigma_xi\": " << base.sigma_xi
      << ", \"trade_rate\": " << base.trade_rate
      << ", \"metaorder_rate\": " << base.metaorder_rate
      << ", \"child_tail_mu\": " << base.child_tail_mu
      << ", \"child_min\": " << base.child_min << ", \"child_max\": " << base.child_max
      << ", \"phi_min\": " << base.phi_min << ", \"phi_max\": " << base.phi_max
      << ", \"n_days\": " << base.n_days
      << ", \"seconds_per_day\": " << base.seconds_per_day << "},\n";
  out << "  \"fit\": {\"n_bins\": " << cfg.n_bins << ", \"n_boot\": " << cfg.n_boot
      << ", \"seed\": " << cfg.seed << "},\n";
  out << "  \"rows\": [\n";
  for (std::size_t i = 0; i < rows.size(); ++i) {
    const auto& r = rows[i];
    out << "    {\"volumes\": \"" << r.volumes << "\", \"arm\": \"" << r.arm
        << "\", \"beta\": " << r.beta << ", \"seed\": " << r.seed
        << ", \"n_traders\": " << r.n_traders << ", \"freq\": \"" << r.freq
        << "\", \"matched_window\": " << (r.matched_window ? "true" : "false")
        << ", \"delta\": " << r.fit.delta << ", \"delta_lo\": " << r.fit.delta_lo
        << ", \"delta_hi\": " << r.fit.delta_hi << ", \"Y\": " << r.fit.Y
        << ", \"n_obs\": " << r.fit.n_obs << ", \"n_metaorders\": " << r.n_metaorders
        << ", \"mean_children\": " << r.mean_children << "}"
        << (i + 1 < rows.size() ? "," : "") << '\n';
  }
  out << "  ]\n}\n";
}

void write_curve(const std::filesystem::path& path, const std::vector<impact::Bin>& bins) {
  impact::CsvWriter curve(path.string(), {"x_mean", "y_mean", "count"});
  for (const auto& b : bins) {
    curve.row({b.x_mean, b.y_mean, static_cast<double>(b.count)});
  }
}

}  // namespace

int main(int argc, char** argv) {
  try {
    const std::int32_t n_days = argc > 1 ? std::atoi(argv[1]) : 40;
    const std::int32_t n_boot = argc > 2 ? std::atoi(argv[2]) : 150;
    const std::filesystem::path out_dir = argc > 3 ? argv[3] : "results";
    std::filesystem::create_directories(out_dir);

    impact::sim::PropagatorParams base;
    base.n_days = n_days;
    base.seconds_per_day = 86400.0;
    base.trade_rate = 1.0;
    base.metaorder_rate = 0.1;

    impact::FitConfig matched;
    matched.n_bins = 12;
    matched.n_boot = n_boot;
    matched.seed = 3;
    matched.x_min = kWindowLo;
    matched.x_max = kWindowHi;

    impact::MappingParams baseline_mapping;
    baseline_mapping.n_traders = 20;
    baseline_mapping.freq = impact::FreqDist::Homogeneous;
    baseline_mapping.seed = 99;

    const std::vector<double> betas{0.2, 0.3, 0.4, 0.5, 0.6, 0.7, 0.8};
    const std::vector<std::uint64_t> seeds{7, 8};
    std::vector<Row> rows;

    // ---- Stage 1: recovery ----
    for (const double vol_sd : {0.0, 1.0}) {
      const std::string regime = vol_sd == 0.0 ? "equal" : "lognormal";
      std::cout << "\n=== recovery, " << regime << " volumes ===\n";
      std::cout << " beta  seed |      oracle delta       |   reconstructed delta   |  ratio\n";
      for (const double beta : betas) {
        for (const std::uint64_t seed : seeds) {
          auto params = base;
          params.beta = beta;
          params.vol_log_sd = vol_sd;
          params.seed = seed;

          const impact::Tape tape = impact::sim::simulate(params);
          const auto days = impact::day_stats(tape);

          const Arm oracle = fit_arm(impact::oracle_metaorders(tape), days, matched);
          auto mapping = baseline_mapping;
          const auto ids = impact::assign_trader_ids(tape, mapping);
          const Arm recon = fit_arm(impact::reconstruct(tape, ids, mapping), days, matched);

          rows.push_back({regime, "oracle", beta, seed, 0, "n/a", true, oracle.fit,
                          oracle.n_metaorders, oracle.mean_children});
          rows.push_back({regime, "reconstructed", beta, seed, mapping.n_traders,
                          freq_name(mapping.freq), true, recon.fit, recon.n_metaorders,
                          recon.mean_children});

          std::cout << std::fixed << std::setprecision(2) << " " << beta << "    " << seed
                    << "  | " << std::setprecision(4) << oracle.fit.delta << " ["
                    << oracle.fit.delta_lo << "," << oracle.fit.delta_hi << "] | "
                    << recon.fit.delta << " [" << recon.fit.delta_lo << ","
                    << recon.fit.delta_hi << "] | " << std::setprecision(3)
                    << recon.fit.delta / oracle.fit.delta << '\n';

          if (beta == 0.5 && seed == seeds.front()) {
            const auto obs_o =
                impact::measure(impact::oracle_metaorders(tape), days,
                                impact::MeasureFilters{});
            const auto obs_r = impact::measure(impact::reconstruct(tape, ids, mapping), days,
                                               impact::MeasureFilters{});
            impact::FitConfig wide;
            wide.n_bins = 20;
            wide.n_boot = 0;
            write_curve(out_dir / ("curve_oracle_" + regime + ".csv"),
                        impact::bin_logspace(obs_o, wide));
            write_curve(out_dir / ("curve_reconstructed_" + regime + ".csv"),
                        impact::bin_logspace(obs_r, wide));
          }
        }
      }
    }

    // ---- Stage 2: sensitivity to the mapping's free parameters ----
    std::cout << "\n=== sensitivity to N and F, beta = 0.5, equal volumes ===\n";
    {
      auto params = base;
      params.beta = 0.5;
      params.vol_log_sd = 0.0;
      params.seed = seeds.front();
      const impact::Tape tape = impact::sim::simulate(params);
      const auto days = impact::day_stats(tape);
      const Arm oracle = fit_arm(impact::oracle_metaorders(tape), days, matched);
      std::cout << "truth on this tape: " << std::setprecision(4) << oracle.fit.delta << " ["
                << oracle.fit.delta_lo << ", " << oracle.fit.delta_hi << "]\n";
      std::cout << "          N  F            |  reconstructed delta     |  ratio\n";

      for (const std::int32_t n : {4, 10, 20, 40, 100}) {
        for (const auto f : {impact::FreqDist::Homogeneous, impact::FreqDist::PowerLaw}) {
          auto mapping = baseline_mapping;
          mapping.n_traders = n;
          mapping.freq = f;
          const auto ids = impact::assign_trader_ids(tape, mapping);
          const Arm recon = fit_arm(impact::reconstruct(tape, ids, mapping), days, matched);
          rows.push_back({"equal", "reconstructed", 0.5, seeds.front(), n, freq_name(f), true,
                          recon.fit, recon.n_metaorders, recon.mean_children});
          std::cout << std::setw(11) << n << "  " << std::setw(12) << std::left << freq_name(f)
                    << std::right << " | " << std::setprecision(4) << recon.fit.delta << " ["
                    << recon.fit.delta_lo << "," << recon.fit.delta_hi << "] | "
                    << std::setprecision(3) << recon.fit.delta / oracle.fit.delta << '\n';
        }
      }
    }

    // ---- Stage 3: each arm over its own range, where the two biases cancel ----
    std::cout << "\n=== own-range fits, lognormal volumes, beta = 0.5 ===\n";
    {
      auto params = base;
      params.beta = 0.5;
      params.vol_log_sd = 1.0;
      params.seed = seeds.front();
      const impact::Tape tape = impact::sim::simulate(params);
      const auto days = impact::day_stats(tape);
      const Arm oracle = fit_arm_own_range(impact::oracle_metaorders(tape), days, matched);
      rows.push_back({"lognormal", "oracle", 0.5, seeds.front(), 0, "n/a", false, oracle.fit,
                      oracle.n_metaorders, oracle.mean_children});
      std::cout << "truth on this tape, own range: " << std::setprecision(4)
                << oracle.fit.delta << " [" << oracle.fit.delta_lo << ", "
                << oracle.fit.delta_hi << "]\n";
      std::cout << "          N  F            |  reconstructed delta     |  ratio\n";

      for (const std::int32_t n : {4, 10, 20, 40, 100}) {
        for (const auto f : {impact::FreqDist::Homogeneous, impact::FreqDist::PowerLaw}) {
          auto mapping = baseline_mapping;
          mapping.n_traders = n;
          mapping.freq = f;
          const auto ids = impact::assign_trader_ids(tape, mapping);
          const Arm recon =
              fit_arm_own_range(impact::reconstruct(tape, ids, mapping), days, matched);
          rows.push_back({"lognormal", "reconstructed", 0.5, seeds.front(), n, freq_name(f),
                          false, recon.fit, recon.n_metaorders, recon.mean_children});
          std::cout << std::setw(11) << n << "  " << std::setw(12) << std::left << freq_name(f)
                    << std::right << " | " << std::setprecision(4) << recon.fit.delta << " ["
                    << recon.fit.delta_lo << "," << recon.fit.delta_hi << "] | "
                    << std::setprecision(3) << recon.fit.delta / oracle.fit.delta << '\n';
        }
      }
    }

    // ---- Stage 4: the oracle against the fit range ----
    std::cout << "\n=== oracle against the fit range, lognormal volumes ===\n";
    std::cout << " beta | full range              | Q/V_D > 3e-4\n";
    {
      std::ofstream diag(out_dir / "oracle_measurement.csv");
      diag << "beta,one_minus_beta,volumes,range,x_min,x_max,delta,delta_lo,delta_hi,n_obs\n";
      diag << std::setprecision(10);
      for (const double beta : {0.3, 0.5, 0.7}) {
        auto params = base;
        params.beta = beta;
        params.vol_log_sd = 1.0;
        params.seed = seeds.front();
        const impact::Tape tape = impact::sim::simulate(params);
        const auto days = impact::day_stats(tape);
        const auto mos = impact::oracle_metaorders(tape);

        impact::FitConfig full = matched;
        full.x_min = 0.0;
        full.x_max = 0.0;
        impact::FitConfig top = matched;
        top.x_min = kRestrictedLo;
        top.x_max = 0.0;

        const Arm a = fit_arm(mos, days, full);
        const Arm b = fit_arm(mos, days, top);
        for (const auto& [name, cfg, arm] :
             {std::tuple{"full", full, a}, std::tuple{"restricted", top, b}}) {
          diag << beta << ',' << (1.0 - beta) << ",lognormal," << name << ',' << cfg.x_min
               << ',' << cfg.x_max << ',' << arm.fit.delta << ',' << arm.fit.delta_lo << ','
               << arm.fit.delta_hi << ',' << arm.fit.n_obs << '\n';
        }
        std::cout << std::fixed << std::setprecision(2) << " " << beta << " | "
                  << std::setprecision(4) << a.fit.delta << " [" << a.fit.delta_lo << ","
                  << a.fit.delta_hi << "] | " << b.fit.delta << " [" << b.fit.delta_lo << ","
                  << b.fit.delta_hi << "]\n";
      }
      std::cout << "wrote " << (out_dir / "oracle_measurement.csv").string() << '\n';
    }

    write_csv(out_dir / "validation.csv", rows);
    write_json(out_dir / "validation.json", base, matched, rows);
    std::cout << "\nwrote " << (out_dir / "validation.csv").string() << " and "
              << (out_dir / "validation.json").string() << " (" << rows.size() << " rows)"
              << ", plus the binned curves\n";
    return EXIT_SUCCESS;
  } catch (const std::exception& e) {
    std::cerr << "run_validation failed: " << e.what() << '\n';
    return EXIT_FAILURE;
  }
}
