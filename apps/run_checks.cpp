// The checks a reader asks for before believing any of the rest.
//
// 1. Nulls. Destroy one piece of structure at a time and confirm the pipeline
//    stops finding impact. If a null still returns a clean exponent then the
//    fit is picking up something other than impact and nothing else means
//    anything. Three of them: permuted signs, permuted chronology, and a
//    random-walk price path with the real flow left intact.
//
// 2. The other two stylized facts. The square-root law is one of three things
//    the reconstruction is claimed to recover; the others are the concave
//    profile during execution and the decay afterwards. A method that gets the
//    shape right and the exponent wrong is a different finding from one that
//    gets everything wrong, and until these are measured there is no way to
//    tell which this is.
//
// 3. The identity shuffle against Algorithm 2. Permuting the real owner labels
//    preserves the number of owners and their trade counts, so it has no free N
//    at all. Comparing it with the parametric mapping separates "inventing
//    identities does the damage" from "grouping anonymous flow does the damage".
//
// Usage: run_checks [n_days] [n_boot] [out_dir]

#include "study.hpp"

#include <impact/io.hpp>
#include <impact/nulls.hpp>
#include <impact/sim/propagator.hpp>

#include <cmath>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <iostream>
#include <limits>
#include <string>
#include <vector>

namespace {

/// Mean impact over the top half of the fit window, with its standard error.
/// On a null this is the number that has to be indistinguishable from zero;
/// quoting it next to the fit matters because a log-log fit on a null can throw
/// instead of reporting, and "the fit failed" is not the same statement as
/// "there is no impact".
struct MeanImpact {
  double mean = 0.0;
  double stderr_mean = 0.0;
  double t_stat = 0.0;
  std::int64_t count = 0;
};

MeanImpact top_half_impact(const std::vector<impact::Observation>& obs, const double lo,
                           const double hi) {
  const double mid = std::sqrt(lo * hi);
  double sum = 0.0;
  double sum_sq = 0.0;
  std::int64_t n = 0;
  for (const auto& o : obs) {
    if (!(o.x >= mid) || !(o.x <= hi)) {
      continue;
    }
    sum += o.y;
    sum_sq += o.y * o.y;
    ++n;
  }
  MeanImpact out;
  out.count = n;
  if (n < 2) {
    return out;
  }
  const auto d = static_cast<double>(n);
  out.mean = sum / d;
  const double var = std::max(0.0, sum_sq / d - out.mean * out.mean);
  out.stderr_mean = std::sqrt(var / (d - 1.0));
  out.t_stat = out.stderr_mean > 0.0 ? out.mean / out.stderr_mean : 0.0;
  return out;
}

void write_profile(const std::filesystem::path& path,
                   const std::vector<impact::ProfilePoint>& points) {
  impact::CsvWriter out(path.string(), {"z", "mean_I", "stderr_I", "count"});
  for (const auto& p : points) {
    out.row({p.z, p.mean_I, p.stderr_I, static_cast<double>(p.count)});
  }
}

}  // namespace

int main(int argc, char** argv) {
  try {
    const std::int32_t n_days = argc > 1 ? std::atoi(argv[1]) : 40;
    const std::int32_t n_boot = argc > 2 ? std::atoi(argv[2]) : 150;
    const std::filesystem::path out_dir = argc > 3 ? argv[3] : "results";
    std::filesystem::create_directories(out_dir);

    impact::sim::PropagatorParams params;
    params.beta = 0.5;
    params.n_days = n_days;
    params.seed = 7;
    params.vol_log_sd = 0.0;

    impact::MappingParams mapping;
    mapping.n_traders = 20;
    mapping.seed = 99;

    const impact::Tape tape = impact::sim::simulate(params);
    const auto days = impact::day_stats(tape);
    impact::ChildIndices oracle_children;
    const auto oracle_mo = impact::oracle_metaorders(tape, &oracle_children);
    const auto oracle_obs = impact::measure(oracle_mo, days, {});
    const auto ids = impact::assign_trader_ids(tape, mapping);
    impact::ChildIndices recon_children;
    const auto recon_mo = impact::reconstruct(tape, ids, mapping, &recon_children);
    const auto recon_obs = impact::measure(recon_mo, days, {});
    const study::Window window = study::matched_window(oracle_obs, recon_obs);

    impact::FitConfig cfg;
    cfg.n_bins = 12;
    cfg.n_boot = n_boot;
    cfg.seed = 3;
    cfg.x_min = window.lo;
    cfg.x_max = window.hi;

    // ---------------- 1. nulls ----------------
    study::Table nulls({"tape", "arm", "delta", "delta_lo", "delta_hi", "Y", "fit_converged",
                        "mean_I_top_half", "stderr_I", "t_stat", "n_top_half", "n_obs"});
    std::cout << "=== nulls, beta = 0.5, equal volumes ===\n"
              << "tape                 arm                 delta            mean I/sigma over "
                 "the top half      t\n";

    struct Variant {
      std::string name;
      impact::Tape tape;
      bool labels_survive;
    };
    std::vector<Variant> variants;
    variants.push_back({"as_simulated", tape, true});
    variants.push_back({"sign_shuffled", impact::shuffle_signs(tape, 11), false});
    variants.push_back({"chronology_shuffled", impact::shuffle_chronology(tape, 12), false});
    variants.push_back({"random_walk_prices", impact::random_walk_prices(tape, 13), true});

    for (const auto& variant : variants) {
      const auto variant_days = impact::day_stats(variant.tape);
      const auto variant_ids = impact::assign_trader_ids(variant.tape, mapping);

      struct NamedArm {
        std::string arm;
        std::vector<impact::Metaorder> metaorders;
      };
      std::vector<NamedArm> arms;
      if (variant.labels_survive) {
        arms.push_back({"oracle", impact::oracle_metaorders(variant.tape)});
      }
      arms.push_back(
          {"reconstructed", impact::reconstruct(variant.tape, variant_ids, mapping)});

      for (const auto& arm : arms) {
        const auto obs = impact::measure(arm.metaorders, variant_days, {});
        const MeanImpact mi = top_half_impact(obs, window.lo, window.hi);
        impact::Fit fit;
        bool converged = true;
        try {
          fit = impact::bootstrap_by_day(obs, cfg);
        } catch (const std::exception&) {
          converged = false;
          fit.delta = std::numeric_limits<double>::quiet_NaN();
          fit.Y = std::numeric_limits<double>::quiet_NaN();
          fit.delta_lo = fit.delta;
          fit.delta_hi = fit.delta;
        }
        nulls.row() << variant.name << arm.arm << fit.delta << fit.delta_lo << fit.delta_hi
                    << fit.Y << converged << mi.mean << mi.stderr_mean << mi.t_stat
                    << mi.count << fit.n_obs;
        std::cout << std::left << std::setw(21) << variant.name << std::setw(16) << arm.arm
                  << std::right << std::fixed << std::setprecision(4) << std::setw(9)
                  << fit.delta << "   " << std::setw(12) << mi.mean << " +/- " << std::setw(10)
                  << mi.stderr_mean << "   " << std::setprecision(1) << std::setw(8)
                  << mi.t_stat << (converged ? "" : "   (fit did not converge)") << '\n';
      }
    }
    std::cout << std::defaultfloat;

    // ---------------- 2. the other two stylized facts ----------------
    // No size window here. A metaorder needs more children than the profile has
    // bins for its shape to mean anything, and metaorders that long are larger
    // than the top of the fit window - so conditioning on both at once selects
    // nothing. The profile is conditioned on length only, and the counts are
    // reported so it is clear what it was measured on.
    impact::ProfileConfig profile;
    profile.n_bins = 16;
    profile.min_children = 8;
    profile.z_max = 4.0;

    const auto exec_oracle =
        impact::execution_profile(tape, oracle_mo, oracle_children, days, profile);
    const auto exec_recon =
        impact::execution_profile(tape, recon_mo, recon_children, days, profile);
    const auto decay_oracle =
        impact::decay_profile(tape, oracle_mo, oracle_children, days, profile);
    const auto decay_recon =
        impact::decay_profile(tape, recon_mo, recon_children, days, profile);

    write_profile(out_dir / "profile_execution_oracle.csv", exec_oracle);
    write_profile(out_dir / "profile_execution_reconstructed.csv", exec_recon);
    write_profile(out_dir / "profile_decay_oracle.csv", decay_oracle);
    write_profile(out_dir / "profile_decay_reconstructed.csv", decay_recon);

    // Concavity, as one number: the slope of log(mean I) on log z over the
    // execution profile. The square root predicts about 0.5, a linear profile 1.
    const auto concavity = [](const std::vector<impact::ProfilePoint>& pts) {
      double sx = 0.0;
      double sy = 0.0;
      double sxx = 0.0;
      double sxy = 0.0;
      double w = 0.0;
      for (const auto& p : pts) {
        if (!(p.z > 0.0) || !(p.mean_I > 0.0) || p.count < 2) {
          continue;
        }
        const double lx = std::log(p.z);
        const double ly = std::log(p.mean_I);
        const auto c = static_cast<double>(p.count);
        w += c;
        sx += c * lx;
        sy += c * ly;
        sxx += c * lx * lx;
        sxy += c * lx * ly;
      }
      const double denom = w * sxx - sx * sx;
      return std::abs(denom) > 1e-300 ? (w * sxy - sx * sy) / denom
                                      : std::numeric_limits<double>::quiet_NaN();
    };

    study::Table shape({"arm", "execution_concavity", "peak_mean_I", "decay_at_z2",
                        "decay_at_zmax", "decay_fraction_kept", "n_execution_points",
                        "n_decay_points"});
    for (const auto& [name, exec_pts, decay_pts] :
         {std::tuple{"oracle", &exec_oracle, &decay_oracle},
          std::tuple{"reconstructed", &exec_recon, &decay_recon}}) {
      const double peak = exec_pts->empty() ? 0.0 : exec_pts->back().mean_I;
      double at2 = std::numeric_limits<double>::quiet_NaN();
      double at_max = std::numeric_limits<double>::quiet_NaN();
      for (const auto& p : *decay_pts) {
        if (std::abs(p.z - 2.0) < 0.2) {
          at2 = p.mean_I;
        }
        at_max = p.mean_I;
      }
      shape.row() << name << concavity(*exec_pts) << peak << at2 << at_max
                  << (peak > 0.0 ? at_max / peak : 0.0)
                  << static_cast<std::int64_t>(exec_pts->size())
                  << static_cast<std::int64_t>(decay_pts->size());
      std::cout << "\n" << name << ": execution profile exponent " << concavity(*exec_pts)
                << ", peak I/sigma " << peak << ", impact kept at z = " << profile.z_max
                << ": " << (peak > 0.0 ? at_max / peak : 0.0);
    }
    std::cout << '\n';

    // ---------------- 3. identity shuffle against Algorithm 2 ----------------
    study::Table shuffle({"method", "n_identities", "freq", "delta", "delta_lo", "delta_hi",
                          "Y", "oracle_delta", "ratio_to_oracle", "n_metaorders",
                          "mean_children"});
    const study::Arm oracle_arm = study::summarise(oracle_obs, oracle_mo, cfg);
    shuffle.row() << "oracle" << static_cast<std::int64_t>(0) << "n/a" << oracle_arm.fit.delta
                  << oracle_arm.fit.delta_lo << oracle_arm.fit.delta_hi << oracle_arm.fit.Y
                  << oracle_arm.fit.delta << 1.0 << oracle_arm.n_metaorders
                  << oracle_arm.mean_children;

    std::cout << "\n=== inventing identities against permuting the real ones ===\n"
              << "method              identities  F             delta                    "
                 "ratio\n";
    std::cout << std::left << std::setw(20) << "oracle (truth)" << std::right << std::setw(10)
              << 0 << "  " << std::left << std::setw(12) << "n/a" << std::right << std::fixed
              << std::setprecision(4) << oracle_arm.fit.delta << " ["
              << oracle_arm.fit.delta_lo << ", " << oracle_arm.fit.delta_hi << "]   1.000\n";

    std::int32_t n_labels = 0;
    const auto shuffled_ids = impact::shuffled_true_labels(tape, 21, &n_labels);
    auto shuffle_params = mapping;
    shuffle_params.n_traders = n_labels;
    const auto shuffle_mo = impact::reconstruct(tape, shuffled_ids, shuffle_params);
    const study::Arm shuffle_arm = study::fit_arm(shuffle_mo, days, cfg);
    shuffle.row() << "identity_shuffle" << static_cast<std::int64_t>(n_labels) << "true"
                  << shuffle_arm.fit.delta << shuffle_arm.fit.delta_lo
                  << shuffle_arm.fit.delta_hi << shuffle_arm.fit.Y << oracle_arm.fit.delta
                  << (oracle_arm.fit.delta != 0.0
                          ? shuffle_arm.fit.delta / oracle_arm.fit.delta
                          : 0.0)
                  << shuffle_arm.n_metaorders << shuffle_arm.mean_children;
    std::cout << std::left << std::setw(20) << "identity shuffle" << std::right << std::setw(10)
              << n_labels << "  " << std::left << std::setw(12) << "true" << std::right
              << shuffle_arm.fit.delta << " [" << shuffle_arm.fit.delta_lo << ", "
              << shuffle_arm.fit.delta_hi << "]   " << std::setprecision(3)
              << (oracle_arm.fit.delta != 0.0 ? shuffle_arm.fit.delta / oracle_arm.fit.delta
                                              : 0.0)
              << std::setprecision(4) << '\n';

    // The last entry matches Algorithm 2's N to the number of real owners the
    // shuffle found, so the two differ only in whether the identities were
    // invented or permuted from the truth.
    for (const std::int32_t n : {4, 20, 100, n_labels}) {
      for (const auto f : {impact::FreqDist::Homogeneous, impact::FreqDist::PowerLaw}) {
        auto m = mapping;
        m.n_traders = n;
        m.freq = f;
        const auto arm_ids = impact::assign_trader_ids(tape, m);
        const study::Arm arm =
            study::fit_arm(impact::reconstruct(tape, arm_ids, m), days, cfg);
        shuffle.row() << "algorithm_2" << static_cast<std::int64_t>(n) << study::freq_name(f)
                      << arm.fit.delta << arm.fit.delta_lo << arm.fit.delta_hi << arm.fit.Y
                      << oracle_arm.fit.delta
                      << (oracle_arm.fit.delta != 0.0 ? arm.fit.delta / oracle_arm.fit.delta
                                                      : 0.0)
                      << arm.n_metaorders << arm.mean_children;
        std::cout << std::left << std::setw(20) << "Algorithm 2" << std::right << std::setw(10)
                  << n << "  " << std::left << std::setw(12) << study::freq_name(f)
                  << std::right << arm.fit.delta << " [" << arm.fit.delta_lo << ", "
                  << arm.fit.delta_hi << "]   " << std::setprecision(3)
                  << (oracle_arm.fit.delta != 0.0 ? arm.fit.delta / oracle_arm.fit.delta : 0.0)
                  << std::setprecision(4) << '\n';
      }
    }
    std::cout << std::defaultfloat;

    nulls.write(out_dir / "nulls.csv");
    shape.write(out_dir / "profile_summary.csv");
    shuffle.write(out_dir / "identity_shuffle.csv");
    std::cout << "\nwrote nulls.csv (" << nulls.size() << " rows), profile_summary.csv ("
              << shape.size() << " rows), identity_shuffle.csv (" << shuffle.size()
              << " rows) and four profile_*.csv\n";
    return EXIT_SUCCESS;
  } catch (const std::exception& e) {
    std::cerr << "run_checks failed: " << e.what() << '\n';
    return EXIT_FAILURE;
  }
}
