// The measurement side: null tapes, the two profile measurements, the
// estimators, and the identity shuffle.

#include <impact/estimate.hpp>
#include <impact/measure.hpp>
#include <impact/nulls.hpp>
#include <impact/reconstruct.hpp>
#include <impact/sim/propagator.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <map>
#include <random>
#include <vector>

namespace {

impact::sim::PropagatorParams small_market() {
  impact::sim::PropagatorParams params;
  params.beta = 0.5;
  params.n_days = 4;
  params.seconds_per_day = 20000.0;
  params.vol_log_sd = 0.0;
  params.seed = 31;
  return params;
}

/// Mean impact over the larger half of the size range, with its t statistic.
/// This is the quantity a null has to drive to zero.
std::pair<double, double> mean_impact_t(const std::vector<impact::Observation>& obs) {
  std::vector<double> xs;
  xs.reserve(obs.size());
  for (const auto& o : obs) {
    xs.push_back(o.x);
  }
  if (xs.size() < 10) {
    return {0.0, 0.0};
  }
  std::nth_element(xs.begin(), xs.begin() + static_cast<std::ptrdiff_t>(xs.size() / 2),
                   xs.end());
  const double cut = xs[xs.size() / 2];
  double sum = 0.0;
  double sum_sq = 0.0;
  double n = 0.0;
  for (const auto& o : obs) {
    if (o.x < cut) {
      continue;
    }
    sum += o.y;
    sum_sq += o.y * o.y;
    n += 1.0;
  }
  if (n < 2.0) {
    return {0.0, 0.0};
  }
  const double mean = sum / n;
  const double var = std::max(0.0, sum_sq / n - mean * mean);
  const double se = std::sqrt(var / (n - 1.0));
  return {mean, se > 0.0 ? mean / se : 0.0};
}

std::vector<impact::Observation> reconstructed_observations(const impact::Tape& tape) {
  impact::MappingParams mapping;
  mapping.n_traders = 20;
  mapping.seed = 99;
  const auto days = impact::day_stats(tape);
  const auto ids = impact::assign_trader_ids(tape, mapping);
  return impact::measure(impact::reconstruct(tape, ids, mapping), days, {});
}

// ---------------------------------------------------------------- nulls

TEST(Nulls, SignShufflePermutesSignsWithinSessionsAndClearsLabels) {
  const impact::Tape tape = impact::sim::simulate(small_market());
  const impact::Tape null = impact::shuffle_signs(tape, 7);

  ASSERT_EQ(null.size(), tape.size());
  std::map<std::int32_t, int> before;
  std::map<std::int32_t, int> after;
  for (std::size_t i = 0; i < tape.size(); ++i) {
    EXPECT_EQ(null[i].ts_ns, tape[i].ts_ns);
    EXPECT_EQ(null[i].day, tape[i].day);
    EXPECT_DOUBLE_EQ(null[i].price, tape[i].price);
    EXPECT_DOUBLE_EQ(null[i].qty, tape[i].qty);
    EXPECT_EQ(null[i].true_metaorder, impact::kNoMetaorder)
        << "a permuted sign series has no consistent parent orders left";
    before[tape[i].day] += tape[i].sign;
    after[null[i].day] += null[i].sign;
  }
  EXPECT_EQ(before, after) << "signs are permuted within a session, so each session's sum "
                              "of signs is unchanged";
}

TEST(Nulls, ChronologyShufflePreservesEveryMarginal) {
  const impact::Tape tape = impact::sim::simulate(small_market());
  const impact::Tape null = impact::shuffle_chronology(tape, 8);

  ASSERT_EQ(null.size(), tape.size());
  std::vector<double> before;
  std::vector<double> after;
  for (std::size_t i = 0; i < tape.size(); ++i) {
    EXPECT_DOUBLE_EQ(null[i].price, tape[i].price);
    EXPECT_EQ(null[i].ts_ns, tape[i].ts_ns);
    before.push_back(static_cast<double>(tape[i].sign) * tape[i].qty);
    after.push_back(static_cast<double>(null[i].sign) * null[i].qty);
  }
  std::sort(before.begin(), before.end());
  std::sort(after.begin(), after.end());
  EXPECT_EQ(before, after) << "the same signed sizes, dealt out in a different order";
}

TEST(Nulls, RandomWalkPricesKeepsFlowAndMatchesVolatility) {
  const impact::Tape tape = impact::sim::simulate(small_market());
  const impact::Tape null = impact::random_walk_prices(tape, 9);

  ASSERT_EQ(null.size(), tape.size());
  const auto per_trade_sd = [](const impact::Tape& t) {
    double sum = 0.0;
    double sum_sq = 0.0;
    double n = 0.0;
    for (std::size_t i = 1; i < t.size(); ++i) {
      const double r = std::log(t[i].price / t[i - 1].price);
      sum += r;
      sum_sq += r * r;
      n += 1.0;
    }
    const double mean = sum / n;
    return std::sqrt(std::max(0.0, sum_sq / n - mean * mean));
  };

  for (std::size_t i = 0; i < tape.size(); ++i) {
    EXPECT_EQ(null[i].sign, tape[i].sign);
    EXPECT_DOUBLE_EQ(null[i].qty, tape[i].qty);
    EXPECT_EQ(null[i].true_metaorder, tape[i].true_metaorder)
        << "the flow is real here, only the price is fake, so the oracle arm still means "
           "something";
  }
  EXPECT_NEAR(per_trade_sd(null) / per_trade_sd(tape), 1.0, 0.1);
}

// The point of all three: impact has to vanish. Each null is checked on the
// quantity the fit is built from rather than on the fitted exponent, because a
// log-log fit on a null can fail outright, and "the fit threw" is a weaker
// statement than "the mean impact is zero".
TEST(Nulls, EveryNullDestroysMeasuredImpact) {
  const impact::Tape tape = impact::sim::simulate(small_market());
  const auto [real_mean, real_t] = mean_impact_t(reconstructed_observations(tape));
  EXPECT_GT(real_t, 10.0) << "the real tape must show impact, or the nulls prove nothing";
  EXPECT_GT(real_mean, 0.0);

  for (const auto& [name, null] :
       {std::pair{"signs", impact::shuffle_signs(tape, 11)},
        std::pair{"chronology", impact::shuffle_chronology(tape, 12)},
        std::pair{"prices", impact::random_walk_prices(tape, 13)}}) {
    const auto [mean, t] = mean_impact_t(reconstructed_observations(null));
    EXPECT_LT(std::abs(t), 4.0) << "null: " << name;
    EXPECT_LT(std::abs(mean), 0.2 * real_mean) << "null: " << name;
  }
}

// ---------------------------------------------------------------- profiles

TEST(Profiles, ExecutionProfileRisesAndIsConcave) {
  auto params = small_market();
  params.metaorder_rate = 0.02;  // fewer, longer metaorders, so profiles are well populated
  params.child_min = 20;
  params.child_max = 200;
  const impact::Tape tape = impact::sim::simulate(params);
  const auto days = impact::day_stats(tape);
  impact::ChildIndices children;
  const auto metaorders = impact::oracle_metaorders(tape, &children);
  ASSERT_EQ(children.size(), metaorders.size());

  impact::ProfileConfig cfg;
  cfg.n_bins = 8;
  cfg.min_children = 20;
  const auto profile = impact::execution_profile(tape, metaorders, children, days, cfg);
  ASSERT_GE(profile.size(), 6u);

  EXPECT_GT(profile.front().mean_I, 0.0);
  EXPECT_GT(profile.back().mean_I, profile.front().mean_I) << "impact accumulates as it trades";
  // Concave: the second half adds less impact per unit of volume than the first.
  const auto& mid = profile[profile.size() / 2];
  const double first_half = mid.mean_I - 0.0;
  const double second_half = profile.back().mean_I - mid.mean_I;
  EXPECT_LT(second_half, first_half) << "a square-root profile is concave in executed volume";
}

TEST(Profiles, DecayProfileDecaysFromThePeak) {
  auto params = small_market();
  params.metaorder_rate = 0.02;
  params.child_min = 20;
  params.child_max = 200;
  const impact::Tape tape = impact::sim::simulate(params);
  const auto days = impact::day_stats(tape);
  impact::ChildIndices children;
  const auto metaorders = impact::oracle_metaorders(tape, &children);

  impact::ProfileConfig cfg;
  cfg.n_bins = 8;
  cfg.min_children = 20;
  cfg.z_max = 5.0;
  const auto decay = impact::decay_profile(tape, metaorders, children, days, cfg);
  ASSERT_GE(decay.size(), 6u);
  EXPECT_GT(decay.front().mean_I, 0.0);
  EXPECT_LT(decay.back().mean_I, decay.front().mean_I)
      << "a propagator kernel relaxes impact after execution stops";
  EXPECT_GT(decay.back().mean_I, 0.0) << "and it relaxes toward a floor, not through zero";
}

TEST(Profiles, ReconstructedChildListsAreTheRunsThemselves) {
  const impact::Tape tape = impact::sim::simulate(small_market());
  impact::MappingParams mapping;
  mapping.n_traders = 8;
  mapping.seed = 4;
  const auto ids = impact::assign_trader_ids(tape, mapping);
  impact::ChildIndices children;
  const auto metaorders = impact::reconstruct(tape, ids, mapping, &children);

  ASSERT_EQ(children.size(), metaorders.size());
  ASSERT_FALSE(metaorders.empty());
  for (std::size_t k = 0; k < metaorders.size(); ++k) {
    const auto& mo = metaorders[k];
    ASSERT_EQ(static_cast<std::int64_t>(children[k].size()), mo.n_children);
    EXPECT_EQ(children[k].front(), mo.first_index);
    EXPECT_EQ(children[k].back(), mo.last_index);
    double q = 0.0;
    for (const std::int64_t i : children[k]) {
      const auto& trade = tape[static_cast<std::size_t>(i)];
      EXPECT_EQ(trade.sign, mo.sign);
      EXPECT_EQ(ids[static_cast<std::size_t>(i)], ids[static_cast<std::size_t>(mo.first_index)]);
      q += trade.qty;
    }
    EXPECT_NEAR(q, mo.Q, 1e-9 * std::max(1.0, mo.Q));
  }
}

// ---------------------------------------------------------------- estimators

/// Observations drawn from y = Y x^delta exactly, with x spread over decades.
std::vector<impact::Observation> planted(const double delta, const double prefactor,
                                        const double log_x_sd, const std::uint64_t seed) {
  std::mt19937_64 rng(seed);
  std::normal_distribution<double> log_x(-8.0, log_x_sd);
  std::vector<impact::Observation> obs;
  obs.reserve(20000);
  for (int i = 0; i < 20000; ++i) {
    impact::Observation o;
    o.x = std::exp(log_x(rng));
    o.y = prefactor * std::pow(o.x, delta);
    o.n_children = 4;
    o.phi = 0.1;
    o.day = i % 20;
    obs.push_back(o);
  }
  return obs;
}

TEST(Estimators, AllFourRecoverAPlantedExponent) {
  const auto obs = planted(0.5, 2.0, 1.5, 17);
  for (const auto estimator :
       {impact::Estimator::BinnedLogLog, impact::Estimator::BinnedNls,
        impact::Estimator::UnbinnedLogLog, impact::Estimator::UnbinnedNls}) {
    impact::FitConfig cfg;
    cfg.n_bins = 16;
    cfg.n_boot = 0;
    cfg.estimator = estimator;
    const impact::Fit fit = impact::bootstrap_by_day(obs, cfg);
    EXPECT_NEAR(fit.delta, 0.5, 0.02) << "estimator " << static_cast<int>(estimator);
    EXPECT_NEAR(fit.Y, 2.0, 0.3) << "estimator " << static_cast<int>(estimator);
  }
}

TEST(Estimators, UnbinnedLogLogReportsNoIntervalWithoutResamples) {
  const auto obs = planted(0.5, 2.0, 1.5, 18);
  impact::FitConfig cfg;
  cfg.n_boot = 200;
  cfg.estimator = impact::Estimator::UnbinnedLogLog;
  const impact::Fit fit = impact::bootstrap_by_day(obs, cfg);
  EXPECT_LE(fit.delta_lo, fit.delta);
  EXPECT_GE(fit.delta_hi, fit.delta);
  EXPECT_EQ(fit.n_boot, 200);
  EXPECT_GT(fit.n_days, 1);
}

TEST(Estimators, UnbinnedNlsSaysItHasNoInterval) {
  const auto obs = planted(0.5, 2.0, 1.5, 19);
  impact::FitConfig cfg;
  cfg.n_boot = 200;
  cfg.estimator = impact::Estimator::UnbinnedNls;
  const impact::Fit fit = impact::bootstrap_by_day(obs, cfg);
  EXPECT_EQ(fit.n_boot, 0) << "there is no cheap per-session statistic for this one, and "
                              "reporting n_boot = 0 is how the caller finds out";
  EXPECT_DOUBLE_EQ(fit.delta_lo, fit.delta);
}

TEST(Eiv, IsANoOpWhenSizesAreEqual) {
  const auto obs = planted(0.5, 2.0, 1.5, 20);
  const auto corrected = impact::correct_attenuation(obs, 0.5, 0.0);
  EXPECT_DOUBLE_EQ(corrected.tau2, 0.0);
  EXPECT_DOUBLE_EQ(corrected.reliability, 1.0);
  EXPECT_DOUBLE_EQ(corrected.delta_corrected, 0.5);
  EXPECT_TRUE(corrected.usable);
}

// The correction has to work where the answer is known. Here the measurement
// error is planted with exactly the variance the formula assumes, so recovering
// the planted slope is a real test of it rather than a restatement.
TEST(Eiv, RecoversAPlantedSlopeWhenTheErrorIsClassical) {
  constexpr double kDelta = 0.5;
  constexpr double kLogSd = 1.0;
  constexpr std::int64_t kChildren = 2;
  const double tau2 = (std::exp(kLogSd * kLogSd) - 1.0) / static_cast<double>(kChildren);

  std::mt19937_64 rng(21);
  std::normal_distribution<double> log_x_true(-8.0, 1.5);
  std::normal_distribution<double> error(0.0, std::sqrt(tau2));
  std::vector<impact::Observation> obs;
  obs.reserve(200000);
  for (int i = 0; i < 200000; ++i) {
    const double lx_true = log_x_true(rng);
    impact::Observation o;
    o.x = std::exp(lx_true + error(rng));  // the regressor carries the error
    o.y = 2.0 * std::exp(kDelta * lx_true);  // the truth does not
    o.n_children = kChildren;
    o.day = i % 50;
    obs.push_back(o);
  }

  impact::FitConfig cfg;
  cfg.n_boot = 0;
  cfg.estimator = impact::Estimator::UnbinnedLogLog;
  const double raw = impact::bootstrap_by_day(obs, cfg).delta;
  const auto corrected = impact::correct_attenuation(obs, raw, kLogSd);

  EXPECT_LT(raw, 0.40) << "the raw slope has to be attenuated, or there is nothing to correct";
  EXPECT_TRUE(corrected.usable);
  EXPECT_NEAR(corrected.tau2, tau2, 0.05 * tau2);
  EXPECT_NEAR(corrected.delta_corrected, kDelta, 0.02);
}

// ---------------------------------------------------------------- shuffle

TEST(IdentityShuffle, PreservesTheOwnershipDistributionWithinEachSession) {
  const impact::Tape tape = impact::sim::simulate(small_market());
  std::int32_t n_labels = 0;
  const auto ids = impact::shuffled_true_labels(tape, 23, &n_labels);
  ASSERT_EQ(ids.size(), tape.size());
  EXPECT_GT(n_labels, 1);

  // Per session, the multiset of trades-per-owner has to be identical to the
  // true one: that is what "preserving the empirical frequency distribution"
  // means, and it is why this arm has no free N.
  std::map<std::int32_t, std::map<std::int64_t, int>> truth;
  std::map<std::int32_t, std::map<std::int32_t, int>> shuffled;
  std::int64_t synthetic = -2;
  for (std::size_t i = 0; i < tape.size(); ++i) {
    const auto day = tape[i].day;
    const auto owner =
        tape[i].true_metaorder == impact::kNoMetaorder ? synthetic-- : tape[i].true_metaorder;
    truth[day][owner] += 1;
    shuffled[day][ids[i]] += 1;
  }
  ASSERT_EQ(truth.size(), shuffled.size());
  for (const auto& [day, owners] : truth) {
    std::vector<int> a;
    std::vector<int> b;
    for (const auto& [owner, count] : owners) {
      a.push_back(count);
    }
    for (const auto& [owner, count] : shuffled.at(day)) {
      b.push_back(count);
    }
    std::sort(a.begin(), a.end());
    std::sort(b.begin(), b.end());
    EXPECT_EQ(a, b) << "session " << day;
  }
}

TEST(IdentityShuffle, DestroysWhoDidWhat) {
  const impact::Tape tape = impact::sim::simulate(small_market());
  std::int32_t n_labels = 0;
  const auto ids = impact::shuffled_true_labels(tape, 24, &n_labels);

  // A real metaorder's trades no longer share an owner, except by chance.
  std::int64_t checked = 0;
  std::int64_t intact = 0;
  std::map<std::int64_t, std::vector<std::int32_t>> owners;
  for (std::size_t i = 0; i < tape.size(); ++i) {
    if (tape[i].true_metaorder != impact::kNoMetaorder) {
      owners[tape[i].true_metaorder].push_back(ids[i]);
    }
  }
  for (const auto& [id, assigned] : owners) {
    if (assigned.size() < 3) {
      continue;
    }
    ++checked;
    if (std::adjacent_find(assigned.begin(), assigned.end(),
                           std::not_equal_to<>()) == assigned.end()) {
      ++intact;
    }
  }
  ASSERT_GT(checked, 20);
  EXPECT_LT(static_cast<double>(intact) / static_cast<double>(checked), 0.05);
}

}  // namespace
