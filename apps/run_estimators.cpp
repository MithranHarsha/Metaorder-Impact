// Does the binning do some of the damage, and can the attenuation be undone?
//
// The published recipe averages impact inside logarithmic bins of Q/V_D and
// regresses the logs of the bin means. Binning first discards information, so
// the same observations are also fitted with the binning removed. Comparing
// BinnedLogLog with UnbinnedLogLog isolates exactly that - same loss, same
// data, one difference.
//
// Then the attenuation correction. The errors-in-variables effect of
// notes/findings.md s2a is usually something a paper argues about; here the
// measurement-error variance is known, because the simulator set the size
// distribution. So the correction can be applied and scored against the truth,
// which is the one thing nobody working on real data can do.
//
// Usage: run_estimators [n_days] [n_boot] [out_dir]

#include "study.hpp"

#include <impact/sim/propagator.hpp>

#include <cmath>
#include <string>

#include <cstdlib>
#include <exception>
#include <filesystem>
#include <iostream>
#include <vector>

int main(int argc, char** argv) {
  try {
    const std::int32_t n_days = argc > 1 ? std::atoi(argv[1]) : 40;
    const std::int32_t n_boot = argc > 2 ? std::atoi(argv[2]) : 150;
    const std::filesystem::path out_dir = argc > 3 ? argv[3] : "results";
    std::filesystem::create_directories(out_dir);

    impact::sim::PropagatorParams base;
    base.n_days = n_days;
    base.seed = 7;

    impact::MappingParams mapping;
    mapping.n_traders = 20;
    mapping.seed = 99;

    study::Table fits({"volumes", "vol_log_sd", "beta", "arm", "estimator", "delta", "delta_lo",
                       "delta_hi", "Y", "n_obs", "n_days", "n_boot"});
    study::Table eiv({"volumes", "vol_log_sd", "beta", "arm", "delta_raw", "delta_corrected",
                      "tau2", "var_log_x", "reliability", "usable", "oracle_count_delta",
                      "n_obs"});
    // Eq. 1 divides by a whole session's volume and range, but both follow a
    // strong intraday profile, so Q/V_D depends on when a metaorder ran as well
    // as on how large it was. 2502.16246 and 2606.24019 both normalise on
    // roughly fifteen-minute bins instead. Whether that choice moves the
    // exponent, and whether it moves the two arms differently, is the question.
    study::Table normalisation({"intraday_amplitude", "beta", "bins_per_session",
                                "minutes_per_bin", "arm", "delta", "delta_lo", "delta_hi", "Y",
                                "ratio_to_oracle", "n_obs", "window_lo", "window_hi"});

    for (const double vol_sd : {0.0, 1.0}) {
      const char* regime = vol_sd == 0.0 ? "equal" : "lognormal";
      for (const double beta : {0.3, 0.5, 0.7}) {
        auto params = base;
        params.beta = beta;
        params.vol_log_sd = vol_sd;

        const impact::Tape tape = impact::sim::simulate(params);
        const auto days = impact::day_stats(tape);
        const auto oracle_mo = impact::oracle_metaorders(tape);
        const auto oracle_obs = impact::measure(oracle_mo, days, {});
        const auto ids = impact::assign_trader_ids(tape, mapping);
        const auto recon_mo = impact::reconstruct(tape, ids, mapping);
        const auto recon_obs = impact::measure(recon_mo, days, {});

        const study::Window window = study::matched_window(oracle_obs, recon_obs);

        // The count-based fit is the attenuation-free reference: replacing Q/V_D
        // by the child count over the session's trade count removes the volume
        // noise entirely, so its exponent is what the corrected volume-based
        // fit should be aiming at.
        double oracle_count_delta = 0.0;
        {
          std::vector<impact::Observation> counts;
          counts.reserve(oracle_mo.size());
          for (const auto& mo : oracle_mo) {
            if (mo.crosses_day || mo.day < 0 ||
                static_cast<std::size_t>(mo.day) >= days.size()) {
              continue;
            }
            const auto& day = days[static_cast<std::size_t>(mo.day)];
            if (day.n_trades == 0 || !(day.sigma > 0.0) || mo.n_children < 2) {
              continue;
            }
            impact::Observation o;
            o.x = static_cast<double>(mo.n_children) / static_cast<double>(day.n_trades);
            o.y = mo.impact() / day.sigma;
            o.phi = mo.phi;
            o.n_children = mo.n_children;
            o.day = mo.day;
            if (o.x > 0.0 && std::isfinite(o.y)) {
              counts.push_back(o);
            }
          }
          impact::FitConfig cc;
          cc.n_bins = 12;
          cc.n_boot = 0;
          cc.estimator = impact::Estimator::UnbinnedLogLog;
          // Same quantile band, but in the count variable.
          cc.x_min = study::quantile_x(counts, 0.10);
          cc.x_max = study::quantile_x(counts, 0.90);
          oracle_count_delta = impact::bootstrap_by_day(counts, cc).delta;
        }

        for (const auto estimator :
             {impact::Estimator::BinnedLogLog, impact::Estimator::BinnedNls,
              impact::Estimator::UnbinnedLogLog, impact::Estimator::UnbinnedNls}) {
          impact::FitConfig cfg;
          cfg.n_bins = 12;
          cfg.n_boot = n_boot;
          cfg.seed = 3;
          cfg.x_min = window.lo;
          cfg.x_max = window.hi;
          cfg.estimator = estimator;

          for (const auto& [name, obs] : {std::pair{"oracle", &oracle_obs},
                                          std::pair{"reconstructed", &recon_obs}}) {
            const impact::Fit fit = impact::bootstrap_by_day(*obs, cfg);
            fits.row() << regime << vol_sd << beta << name << study::estimator_name(estimator)
                       << fit.delta << fit.delta_lo << fit.delta_hi << fit.Y << fit.n_obs
                       << fit.n_days << static_cast<std::int64_t>(fit.n_boot);
          }
        }

        // Correct the unbinned log-log slope for the known measurement error.
        // Over the whole range, not the matched window: see the note on
        // correct_attenuation about what a window does to the two variances.
        impact::FitConfig unbinned;
        unbinned.n_bins = 12;
        unbinned.n_boot = 0;
        unbinned.estimator = impact::Estimator::UnbinnedLogLog;

        for (const auto& [name, obs] :
             {std::pair{"oracle", &oracle_obs}, std::pair{"reconstructed", &recon_obs}}) {
          const impact::Fit raw = impact::bootstrap_by_day(*obs, unbinned);
          const auto corrected = impact::correct_attenuation(*obs, raw.delta, vol_sd);
          eiv.row() << regime << vol_sd << beta << name << corrected.delta_raw
                    << corrected.delta_corrected << corrected.tau2 << corrected.var_log_x
                    << corrected.reliability << corrected.usable << oracle_count_delta
                    << corrected.n_obs;
        }

        std::cout << "beta " << beta << ", " << regime << " volumes: count-based oracle delta "
                  << oracle_count_delta << '\n';
      }
    }

    // ---- normalisation: whole session against intraday bins ----
    //
    // Run on a flat tape and on a tape with a realistic intraday activity
    // profile. The flat one is the control: if binning moved the answer there,
    // it would be the binning doing it rather than the seasonality.
    std::cout << "\n=== normalisation window, beta = 0.5, lognormal volumes ===\n"
              << "seasonality   bin        truth    reconstructed   ratio\n";
    for (const double amplitude : {0.0, 0.6}) {
      auto params = base;
      params.beta = 0.5;
      params.vol_log_sd = 1.0;
      params.intraday_amplitude = amplitude;

      const impact::Tape tape = impact::sim::simulate(params);
      const auto days = impact::day_stats(tape);
      const auto oracle_mo = impact::oracle_metaorders(tape);
      const auto ids = impact::assign_trader_ids(tape, mapping);
      const auto recon_mo = impact::reconstruct(tape, ids, mapping);

      for (const int bins : {1, 4, 16, 96}) {
        const auto stats = impact::intraday_stats(tape, bins);
        const auto oracle_binned = impact::measure_intraday(oracle_mo, stats, {});
        const auto recon_binned = impact::measure_intraday(recon_mo, stats, {});
        study::Window w;
        try {
          w = study::matched_window(oracle_binned, recon_binned);
        } catch (const std::exception&) {
          continue;
        }
        impact::FitConfig bcfg;
        bcfg.n_bins = 12;
        bcfg.n_boot = n_boot;
        bcfg.seed = 3;
        bcfg.x_min = w.lo;
        bcfg.x_max = w.hi;

        const impact::Fit o = impact::bootstrap_by_day(oracle_binned, bcfg);
        const impact::Fit r = impact::bootstrap_by_day(recon_binned, bcfg);
        const double minutes = base.seconds_per_day / 60.0 / static_cast<double>(bins);
        for (const auto& [name, fit] : {std::pair{"oracle", o}, std::pair{"reconstructed", r}}) {
          normalisation.row() << amplitude << 0.5 << static_cast<std::int64_t>(bins) << minutes
                              << name << fit.delta << fit.delta_lo << fit.delta_hi << fit.Y
                              << (o.delta != 0.0 ? fit.delta / o.delta : 0.0) << fit.n_obs
                              << w.lo << w.hi;
        }
        std::cout << std::fixed << std::setprecision(1) << std::left << std::setw(14)
                  << (amplitude > 0.0 ? "profiled" : "flat") << std::right << std::setw(5)
                  << static_cast<int>(minutes) << " min  " << std::setprecision(4)
                  << std::setw(8) << o.delta << "   " << std::setw(10) << r.delta << "   "
                  << std::setprecision(3) << std::setw(6)
                  << (o.delta != 0.0 ? r.delta / o.delta : 0.0) << '\n';
      }
    }
    std::cout << std::defaultfloat;

    fits.write(out_dir / "estimators.csv");
    eiv.write(out_dir / "eiv.csv");
    normalisation.write(out_dir / "normalisation.csv");
    std::cout << "wrote " << (out_dir / "estimators.csv").string() << " (" << fits.size()
              << " rows) and " << (out_dir / "eiv.csv").string() << " (" << eiv.size()
              << " rows), plus normalisation.csv (" << normalisation.size() << " rows)\n";
    return EXIT_SUCCESS;
  } catch (const std::exception& e) {
    std::cerr << "run_estimators failed: " << e.what() << '\n';
    return EXIT_FAILURE;
  }
}
