#pragma once

// The five published groupings, the markets they are scored on, and the
// scoring itself.
//
// Shared by run_methods, which reports one market in detail, and run_seeds,
// which reports the spread of the same comparison across independent markets.
// One definition of each method, so the two binaries cannot drift apart and
// disagree about what "dominant runs, 15 s bins" means.

#include "study.hpp"

#include <impact/grouping.hpp>
#include <impact/stylized.hpp>
#include <impact/sim/latent_book.hpp>
#include <impact/sim/propagator.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <exception>
#include <functional>
#include <limits>
#include <string>
#include <vector>

namespace methods {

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
inline std::vector<Candidate> candidates(const impact::sim::FlowParams& truth) {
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

inline Scored score(const Candidate& candidate, const impact::Tape& tape,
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

/// The two market mechanisms, grown from one seed.
///
/// The latent book needs far more sessions than the kernel market to put the
/// same number of metaorders inside the fit window, because its metaorders are
/// longer; that factor is why the two are not simply given n_days each.
struct Market {
  std::string name;
  impact::Tape tape;
  impact::sim::FlowParams flow;
};

inline std::vector<Market> markets(const std::int32_t n_days, const std::uint64_t seed) {
  std::vector<Market> out;
  {
    impact::sim::PropagatorParams params;
    params.beta = 0.5;
    params.n_days = n_days;
    params.vol_log_sd = 0.0;
    params.seed = seed;
    out.push_back({"propagator", impact::sim::simulate(params), params.flow()});
  }
  {
    impact::sim::LatentBookParams params;
    params.flow = impact::sim::default_latent_flow();
    params.flow.n_days = std::max(n_days * 7, 100);
    params.flow.seed = seed;
    out.push_back({"latent_book", impact::sim::simulate(params), params.flow});
  }
  return out;
}

/// Everything one market yields: the truth, the window every method is scored
/// over, and every method scored on it.
///
/// The identity shuffle is built here rather than in candidates() because it
/// needs the true labels, which the ladder cannot see.
struct Evaluation {
  study::Arm oracle;
  impact::LmfCheck oracle_lmf;
  study::Window window;
  double oracle_x_lo = 0.0;  ///< the 10th and 90th percentile of the true sizes
  double oracle_x_hi = 0.0;
  std::vector<Scored> scored;
};

inline Evaluation evaluate(const Market& market, const std::int32_t n_boot) {
  Evaluation ev;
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
  ev.window = study::matched_window(oracle_obs, reference_obs);

  impact::FitConfig cfg;
  cfg.n_bins = 12;
  cfg.n_boot = n_boot;
  cfg.seed = 3;
  cfg.x_min = ev.window.lo;
  cfg.x_max = ev.window.hi;

  ev.oracle = study::summarise(oracle_obs, oracle_mo, cfg);
  ev.oracle_lmf = impact::lmf_check(market.tape, oracle_mo);
  ev.oracle_x_lo = study::quantile_x(oracle_obs, 0.10);
  ev.oracle_x_hi = study::quantile_x(oracle_obs, 0.90);

  {
    std::int32_t n_labels = 0;
    const auto ids = impact::shuffled_true_labels(market.tape, 21, &n_labels);
    impact::MappingParams shuffle = reference;
    shuffle.n_traders = n_labels;
    Candidate candidate{"identity_shuffle", "N=" + std::to_string(n_labels) + "(true)",
                        [ids, shuffle](const impact::Tape& tape) {
                          return impact::reconstruct(tape, ids, shuffle);
                        }};
    ev.scored.push_back(score(candidate, market.tape, days, cfg));
  }
  for (const auto& candidate : candidates(market.flow)) {
    ev.scored.push_back(score(candidate, market.tape, days, cfg));
  }
  return ev;
}

}  // namespace methods
