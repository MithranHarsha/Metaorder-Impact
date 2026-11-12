// All five published ways of grouping anonymous flow, scored against one truth.
//
// Until now the study tested the synthetic-trader-ID mapping of 2503.18199 and
// the identity shuffle of 2502.16246. Three more exist: the size-informed proxy
// of 2509.05065, the dominant-side runs of 2606.24019, and the parameter grid
// search of 2602.19590. Nobody can rank them on real data, because real data
// has no labels. Here they all read the same tape and the answer is known.
//
// The second half reproduces Goliath & Gebbie's tension with a ground truth in
// hand. They report that reconstruction settings tuned to reproduce metaorder
// impact conflict with settings tuned to reproduce order splitting, and cannot
// say which is wrong. So: search each method's parameters under both criteria,
// and report the exponent each selection delivers against the truth.
//
// Usage: run_methods [n_days] [n_boot] [out_dir]

#include "study.hpp"

#include <impact/grouping.hpp>
#include <impact/stylized.hpp>
#include <impact/sim/latent_book.hpp>
#include <impact/sim/propagator.hpp>

#include <cmath>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <functional>
#include <iostream>
#include <limits>
#include <string>
#include <vector>

namespace {

/// One way of grouping a tape, with the settings it was run at.
struct Candidate {
  std::string method;
  std::string settings;
  std::function<std::vector<impact::Metaorder>(const impact::Tape&)> group;
};

struct Scored {
  Candidate candidate;
  study::Arm arm;
  impact::LmfCheck lmf;
  double impact_loss = 0.0;     ///< distance from the square root with the usual prefactor
  double splitting_loss = 0.0;  ///< distance from the Lillo-Mike-Farmer relation
  double own_x_lo = 0.0;        ///< the 10th and 90th percentile of the sizes it produces
  double own_x_hi = 0.0;
  bool comparable = true;       ///< false when its metaorders miss the shared window entirely
};

/// Every grouping on offer, at a ladder of settings.
std::vector<Candidate> candidates(const impact::sim::FlowParams& truth) {
  std::vector<Candidate> out;

  for (const std::int32_t n : {4, 10, 20, 40, 100}) {
    for (const auto f : {impact::FreqDist::Homogeneous, impact::FreqDist::PowerLaw}) {
      impact::MappingParams mapping;
      mapping.n_traders = n;
      mapping.freq = f;
      mapping.seed = 99;
      out.push_back({"synthetic_ids", "N=" + std::to_string(n) + "," + study::freq_name(f),
                     [mapping](const impact::Tape& tape) {
                       return impact::reconstruct(tape, impact::assign_trader_ids(tape, mapping),
                                                  mapping);
                     }});
    }
  }

  // The size-informed proxy, run twice: once handed the market's real size law,
  // which is what its own paper does, and once handed a wrong one. The gap
  // between those two is how much of its performance is borrowed from knowing
  // the answer.
  for (const double mu : {truth.child_tail_mu, 1.0, 2.5}) {
    // gap = 0 disables the threshold; 40 trades is about four mean child gaps
    // at the participation rates in play, which is what the paper specifies and
    // which turns out never to bind; 4 is tight enough that it does.
    for (const std::int64_t gap : {std::int64_t{0}, std::int64_t{40}, std::int64_t{4}}) {
      impact::SizeProxyParams proxy;
      proxy.size_tail_mu = mu;
      proxy.size_min = truth.child_min;
      proxy.size_max = truth.child_max;
      proxy.max_gap_trades = gap;
      proxy.seed = 77;
      const bool informed = std::abs(mu - truth.child_tail_mu) < 1e-12;
      out.push_back({"size_proxy",
                     "mu=" + std::to_string(mu).substr(0, 4) +
                         (informed ? "(true)" : "(wrong)") + ",gap=" + std::to_string(gap),
                     [proxy](const impact::Tape& tape) {
                       return impact::group_size_proxy(tape, proxy);
                     }});
    }
  }

  for (const double seconds : {5.0, 15.0, 30.0, 60.0, 300.0}) {
    impact::DominantRunParams runs;
    runs.bin_seconds = seconds;
    out.push_back({"dominant_runs", "bin=" + std::to_string(static_cast<int>(seconds)) + "s",
                   [runs](const impact::Tape& tape) {
                     return impact::group_dominant_runs(tape, runs);
                   }});
  }

  return out;
}

Scored score(const Candidate& candidate, const impact::Tape& tape,
             const std::vector<impact::DayStats>& days, const impact::FitConfig& cfg) {
  Scored scored;
  scored.candidate = candidate;
  const auto metaorders = candidate.group(tape);
  const auto obs = impact::measure(metaorders, days, {});
  scored.own_x_lo = study::quantile_x(obs, 0.10);
  scored.own_x_hi = study::quantile_x(obs, 0.90);
  scored.lmf = impact::lmf_check(tape, metaorders);

  // A method whose metaorders are all far larger or far smaller than the window
  // the other arms are compared over cannot be scored on it, and saying so is a
  // result: dominant-side runs over long bins swallow most of the session, so
  // the objects they call metaorders are not the same kind of object. The
  // alternative - fitting each method over its own support - is the comparison
  // error this study exists to avoid.
  try {
    scored.arm = study::summarise(obs, metaorders, cfg);
  } catch (const std::exception&) {
    scored.comparable = false;
    scored.arm = study::Arm{};
    scored.arm.fit.delta = std::numeric_limits<double>::quiet_NaN();
    scored.arm.fit.delta_lo = scored.arm.fit.delta;
    scored.arm.fit.delta_hi = scored.arm.fit.delta;
    scored.arm.fit.Y = scored.arm.fit.delta;
    scored.arm.n_metaorders = static_cast<std::int64_t>(metaorders.size());
    scored.impact_loss = std::numeric_limits<double>::infinity();
    scored.splitting_loss = std::numeric_limits<double>::infinity();
    return scored;
  }

  // What an analyst with no labels can check: does it look like a square root
  // with the usual prefactor, and does it satisfy the order-splitting relation?
  const double d = scored.arm.fit.delta - 0.5;
  const double y = scored.arm.fit.Y > 0.0 ? std::log(scored.arm.fit.Y / 0.5) : 10.0;
  scored.impact_loss = std::sqrt(d * d + 0.25 * y * y);
  scored.splitting_loss = std::isfinite(scored.lmf.residual)
                              ? std::abs(scored.lmf.residual)
                              : std::numeric_limits<double>::infinity();
  return scored;
}

}  // namespace

int main(int argc, char** argv) {
  try {
    const std::int32_t n_days = argc > 1 ? std::atoi(argv[1]) : 40;
    const std::int32_t n_boot = argc > 2 ? std::atoi(argv[2]) : 150;
    const std::filesystem::path out_dir = argc > 3 ? argv[3] : "results";
    std::filesystem::create_directories(out_dir);

    study::Table table({"simulator", "method", "settings", "delta", "delta_lo", "delta_hi", "Y",
                        "oracle_delta", "ratio_to_oracle", "gamma", "mu", "lmf_residual",
                        "impact_loss", "splitting_loss", "comparable", "own_x_lo", "own_x_hi",
                        "n_metaorders", "mean_children", "window_lo", "window_hi"});
    study::Table picks({"simulator", "criterion", "method", "settings", "delta", "delta_lo",
                        "delta_hi", "Y", "oracle_delta", "ratio_to_oracle", "lmf_residual"});

    struct Market {
      std::string name;
      impact::Tape tape;
      impact::sim::FlowParams flow;
    };
    std::vector<Market> markets;

    {
      impact::sim::PropagatorParams params;
      params.beta = 0.5;
      params.n_days = n_days;
      params.vol_log_sd = 0.0;
      params.seed = 7;
      markets.push_back({"propagator", impact::sim::simulate(params), params.flow()});
    }
    {
      impact::sim::LatentBookParams params;
      params.flow = impact::sim::default_latent_flow();
      params.flow.n_days = std::max(n_days * 7, 100);
      params.flow.seed = 7;
      markets.push_back({"latent_book", impact::sim::simulate(params), params.flow});
    }

    for (const auto& market : markets) {
      const auto days = impact::day_stats(market.tape);
      const auto oracle_mo = impact::oracle_metaorders(market.tape);
      const auto oracle_obs = impact::measure(oracle_mo, days, {});

      impact::MappingParams reference;
      reference.n_traders = 20;
      reference.seed = 99;
      const auto reference_obs = impact::measure(
          impact::reconstruct(market.tape, impact::assign_trader_ids(market.tape, reference),
                              reference),
          days, {});
      const study::Window window = study::matched_window(oracle_obs, reference_obs);

      impact::FitConfig cfg;
      cfg.n_bins = 12;
      cfg.n_boot = n_boot;
      cfg.seed = 3;
      cfg.x_min = window.lo;
      cfg.x_max = window.hi;

      const study::Arm oracle = study::summarise(oracle_obs, oracle_mo, cfg);
      const impact::LmfCheck oracle_lmf = impact::lmf_check(market.tape, oracle_mo);

      std::cout << "\n=== " << market.name << " ===\n"
                << "truth: delta " << std::fixed << std::setprecision(4) << oracle.fit.delta
                << " [" << oracle.fit.delta_lo << ", " << oracle.fit.delta_hi << "], Y "
                << oracle.fit.Y << ", gamma " << oracle_lmf.gamma << ", mu " << oracle_lmf.mu
                << " (splitting relation off by " << oracle_lmf.residual << ")\n"
                << std::defaultfloat
                << "\nmethod          settings                   delta            ratio   "
                   "lmf residual\n";

      table.row() << market.name << "oracle" << "true labels" << oracle.fit.delta
                  << oracle.fit.delta_lo << oracle.fit.delta_hi << oracle.fit.Y
                  << oracle.fit.delta << 1.0 << oracle_lmf.gamma << oracle_lmf.mu
                  << oracle_lmf.residual << 0.0 << std::abs(oracle_lmf.residual) << true
                  << study::quantile_x(oracle_obs, 0.10) << study::quantile_x(oracle_obs, 0.90)
                  << oracle.n_metaorders << oracle.mean_children << window.lo << window.hi;

      // The identity shuffle is its own candidate but needs the true labels to
      // build, so it is added here rather than in the ladder.
      std::vector<Scored> scored;
      {
        std::int32_t n_labels = 0;
        const auto ids = impact::shuffled_true_labels(market.tape, 21, &n_labels);
        impact::MappingParams shuffle = reference;
        shuffle.n_traders = n_labels;
        Candidate candidate{"identity_shuffle", "N=" + std::to_string(n_labels) + "(true)",
                            [ids, shuffle](const impact::Tape& tape) {
                              return impact::reconstruct(tape, ids, shuffle);
                            }};
        scored.push_back(score(candidate, market.tape, days, cfg));
      }
      for (const auto& candidate : candidates(market.flow)) {
        scored.push_back(score(candidate, market.tape, days, cfg));
      }

      for (const auto& s : scored) {
        const double ratio =
            oracle.fit.delta != 0.0 ? s.arm.fit.delta / oracle.fit.delta : 0.0;
        table.row() << market.name << s.candidate.method << s.candidate.settings
                    << s.arm.fit.delta << s.arm.fit.delta_lo << s.arm.fit.delta_hi
                    << s.arm.fit.Y << oracle.fit.delta << ratio << s.lmf.gamma << s.lmf.mu
                    << s.lmf.residual << s.impact_loss << s.splitting_loss << s.comparable
                    << s.own_x_lo << s.own_x_hi << s.arm.n_metaorders << s.arm.mean_children
                    << window.lo << window.hi;
        std::cout << std::left << std::setw(16) << s.candidate.method << std::setw(26)
                  << s.candidate.settings << std::right << std::fixed << std::setprecision(4);
        if (s.comparable) {
          std::cout << s.arm.fit.delta << " [" << s.arm.fit.delta_lo << ","
                    << s.arm.fit.delta_hi << "]  " << std::setprecision(3) << std::setw(6)
                    << ratio << "   " << std::setw(7) << s.lmf.residual << '\n';
        } else {
          std::cout << std::setprecision(2) << std::scientific << "  sizes "
                    << s.own_x_lo << " to " << s.own_x_hi << ", no overlap with the window"
                    << std::defaultfloat << '\n';
        }
      }

      // --- the two criteria, and what each one selects ---
      for (const auto& [criterion, loss] :
           {std::pair<std::string, double Scored::*>{"impact_facts", &Scored::impact_loss},
            std::pair<std::string, double Scored::*>{"order_splitting",
                                                     &Scored::splitting_loss}}) {
        const Scored* best = nullptr;
        for (const auto& s : scored) {
          if (!s.comparable) {
            continue;
          }
          if (best == nullptr || s.*loss < best->*loss) {
            best = &s;
          }
        }
        if (best == nullptr) {
          continue;
        }
        const double ratio =
            oracle.fit.delta != 0.0 ? best->arm.fit.delta / oracle.fit.delta : 0.0;
        picks.row() << market.name << criterion << best->candidate.method
                    << best->candidate.settings << best->arm.fit.delta
                    << best->arm.fit.delta_lo << best->arm.fit.delta_hi << best->arm.fit.Y
                    << oracle.fit.delta << ratio << best->lmf.residual;
        std::cout << "\nchosen by " << std::left << std::setw(16) << criterion << ": "
                  << best->candidate.method << " " << best->candidate.settings
                  << " -> delta " << std::fixed << std::setprecision(4) << best->arm.fit.delta
                  << " against a truth of " << oracle.fit.delta << " (ratio "
                  << std::setprecision(3) << ratio << ")" << std::defaultfloat;
      }
      std::cout << '\n';
    }

    table.write(out_dir / "methods.csv");
    picks.write(out_dir / "method_selection.csv");
    std::cout << "\nwrote methods.csv (" << table.size() << " rows) and method_selection.csv ("
              << picks.size() << " rows)\n";
    return EXIT_SUCCESS;
  } catch (const std::exception& e) {
    std::cerr << "run_methods failed: " << e.what() << '\n';
    return EXIT_FAILURE;
  }
}
