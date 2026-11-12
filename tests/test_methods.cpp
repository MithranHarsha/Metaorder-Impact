// The other published grouping methods, the stylized-fact measurements they are
// judged by, and the intraday normalisation arm.

#include <impact/estimate.hpp>
#include <impact/grouping.hpp>
#include <impact/measure.hpp>
#include <impact/reconstruct.hpp>
#include <impact/sim/propagator.hpp>
#include <impact/stylized.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <numeric>
#include <random>
#include <set>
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

// ------------------------------------------------- the shared finaliser

// Every grouping in the study has to build its metaorders the same way, or a
// convention difference shows up in the comparison as a bias. This pins the
// shared helper to what the two original builders already do.
TEST(Finalise, AgreesWithTheOracleBuilder) {
  const impact::Tape tape = impact::sim::simulate(small_market());
  impact::ChildIndices children;
  const auto metaorders = impact::oracle_metaorders(tape, &children);
  ASSERT_EQ(children.size(), metaorders.size());
  ASSERT_GT(metaorders.size(), 50u);

  for (std::size_t k = 0; k < metaorders.size(); ++k) {
    impact::Metaorder rebuilt;
    ASSERT_TRUE(impact::finalise_metaorder(tape, children[k], metaorders[k].id, &rebuilt))
        << "metaorder " << k;
    const auto& original = metaorders[k];
    EXPECT_EQ(rebuilt.day, original.day);
    EXPECT_EQ(rebuilt.sign, original.sign);
    EXPECT_EQ(rebuilt.n_children, original.n_children);
    EXPECT_EQ(rebuilt.first_index, original.first_index);
    EXPECT_EQ(rebuilt.last_index, original.last_index);
    EXPECT_EQ(rebuilt.crosses_day, original.crosses_day);
    EXPECT_DOUBLE_EQ(rebuilt.Q, original.Q);
    EXPECT_DOUBLE_EQ(rebuilt.log_p_start, original.log_p_start);
    EXPECT_DOUBLE_EQ(rebuilt.log_p_end, original.log_p_end);
    EXPECT_DOUBLE_EQ(rebuilt.duration_s, original.duration_s);
    EXPECT_DOUBLE_EQ(rebuilt.phi, original.phi);
    EXPECT_DOUBLE_EQ(rebuilt.impact(), original.impact());
  }
}

TEST(Finalise, AgreesWithTheReconstructionBuilder) {
  const impact::Tape tape = impact::sim::simulate(small_market());
  impact::MappingParams mapping;
  mapping.n_traders = 8;
  mapping.seed = 4;
  const auto ids = impact::assign_trader_ids(tape, mapping);
  impact::ChildIndices children;
  const auto metaorders = impact::reconstruct(tape, ids, mapping, &children);
  ASSERT_GT(metaorders.size(), 50u);

  for (std::size_t k = 0; k < metaorders.size(); ++k) {
    impact::Metaorder rebuilt;
    ASSERT_TRUE(impact::finalise_metaorder(tape, children[k], metaorders[k].id, &rebuilt));
    EXPECT_DOUBLE_EQ(rebuilt.Q, metaorders[k].Q);
    EXPECT_DOUBLE_EQ(rebuilt.impact(), metaorders[k].impact());
    EXPECT_DOUBLE_EQ(rebuilt.phi, metaorders[k].phi);
    EXPECT_EQ(rebuilt.n_children, metaorders[k].n_children);
  }
}

TEST(Finalise, RejectsGroupsAtTheEdgesOfTheTape) {
  impact::Tape tape(5);
  for (std::size_t i = 0; i < tape.size(); ++i) {
    tape[i].price = 100.0;
    tape[i].qty = 1.0;
    tape[i].sign = 1;
    tape[i].ts_ns = static_cast<std::int64_t>(i) * 1'000'000'000;
  }
  impact::Metaorder mo;
  // p_s is the price before the first child, so a group starting at index 0 has
  // nowhere to read it from.
  EXPECT_FALSE(impact::finalise_metaorder(tape, {0, 1}, 0, &mo));
  // and a group whose last child is the final trade has no following trade.
  EXPECT_FALSE(impact::finalise_metaorder(tape, {3, 4}, 0, &mo));
  EXPECT_FALSE(impact::finalise_metaorder(tape, {}, 0, &mo));
  EXPECT_TRUE(impact::finalise_metaorder(tape, {1, 2, 3}, 7, &mo));
  EXPECT_EQ(mo.id, 7);
  EXPECT_EQ(mo.n_children, 3);
}

// ------------------------------------------------- the size-informed proxy

TEST(SizeProxy, GroupsOneSideAtATimeAndRespectsItsBounds) {
  const impact::Tape tape = impact::sim::simulate(small_market());
  impact::SizeProxyParams params;
  params.size_min = 2;
  params.size_max = 12;
  params.seed = 5;
  impact::ChildIndices children;
  const auto metaorders = impact::group_size_proxy(tape, params, &children);

  ASSERT_GT(metaorders.size(), 100u);
  ASSERT_EQ(children.size(), metaorders.size());
  for (std::size_t k = 0; k < metaorders.size(); ++k) {
    const auto& mo = metaorders[k];
    EXPECT_GE(mo.n_children, 1);
    EXPECT_LE(mo.n_children, params.size_max);
    EXPECT_TRUE(std::is_sorted(children[k].begin(), children[k].end()));
    for (const std::int64_t i : children[k]) {
      EXPECT_EQ(tape[static_cast<std::size_t>(i)].sign, mo.sign)
          << "a proxy groups same-side trades only";
    }
  }
}

TEST(SizeProxy, NeverSpansASession) {
  const impact::Tape tape = impact::sim::simulate(small_market());
  impact::SizeProxyParams params;
  params.seed = 6;
  impact::ChildIndices children;
  const auto metaorders = impact::group_size_proxy(tape, params, &children);
  for (std::size_t k = 0; k < metaorders.size(); ++k) {
    const auto first = tape[static_cast<std::size_t>(children[k].front())].day;
    for (const std::int64_t i : children[k]) {
      EXPECT_EQ(tape[static_cast<std::size_t>(i)].day, first);
    }
  }
}

TEST(SizeProxy, TheGapThresholdShortensGroups) {
  const impact::Tape tape = impact::sim::simulate(small_market());
  impact::SizeProxyParams loose;
  loose.seed = 7;
  impact::SizeProxyParams tight = loose;
  tight.max_gap_trades = 2;

  const auto wide = impact::group_size_proxy(tape, loose);
  const auto narrow = impact::group_size_proxy(tape, tight);

  const auto mean_children = [](const std::vector<impact::Metaorder>& v) {
    double acc = 0.0;
    for (const auto& mo : v) {
      acc += static_cast<double>(mo.n_children);
    }
    return v.empty() ? 0.0 : acc / static_cast<double>(v.size());
  };
  EXPECT_LT(mean_children(narrow), mean_children(wide))
      << "a tighter inter-trade threshold has to break groups up";
  EXPECT_GT(narrow.size(), wide.size());
}

// ------------------------------------------------- dominant-side runs

TEST(DominantRuns, TakesOnlyTheDominantSideOfEachBin) {
  const impact::Tape tape = impact::sim::simulate(small_market());
  impact::DominantRunParams params;
  params.bin_seconds = 30.0;
  impact::ChildIndices children;
  const auto metaorders = impact::group_dominant_runs(tape, params, &children);

  ASSERT_GT(metaorders.size(), 20u);
  for (std::size_t k = 0; k < metaorders.size(); ++k) {
    const auto& mo = metaorders[k];
    EXPECT_TRUE(std::is_sorted(children[k].begin(), children[k].end()));
    for (const std::int64_t i : children[k]) {
      EXPECT_EQ(tape[static_cast<std::size_t>(i)].sign, mo.sign);
      EXPECT_EQ(tape[static_cast<std::size_t>(i)].day, mo.day);
    }
  }
}

TEST(DominantRuns, LongerBinsMakeLargerMetaorders) {
  const impact::Tape tape = impact::sim::simulate(small_market());
  const auto mean_q = [&tape](const double seconds) {
    impact::DominantRunParams params;
    params.bin_seconds = seconds;
    const auto v = impact::group_dominant_runs(tape, params);
    double acc = 0.0;
    for (const auto& mo : v) {
      acc += mo.Q;
    }
    return v.empty() ? 0.0 : acc / static_cast<double>(v.size());
  };
  EXPECT_LT(mean_q(5.0), mean_q(60.0))
      << "this is the knob that decides how big a reconstructed metaorder is, and it is "
         "exactly the free parameter the method does not admit to having";
}

// ------------------------------------------------- stylized facts

TEST(Stylized, HillRecoversAPlantedParetoTail) {
  std::mt19937_64 rng(11);
  std::uniform_real_distribution<double> unit(0.0, 1.0);
  constexpr double kMu = 1.5;
  std::vector<impact::Metaorder> metaorders(200000);
  for (auto& mo : metaorders) {
    // P(N > n) = (n/2)^-mu on [2, inf), by inversion.
    const double raw = 2.0 * std::pow(1.0 - unit(rng), -1.0 / kMu);
    mo.n_children = static_cast<std::int64_t>(std::llround(raw));
  }
  const double mu = impact::size_tail_exponent(metaorders, 0.05, 2);
  EXPECT_NEAR(mu, kMu, 0.05);
}

TEST(Stylized, SignCorrelationFollowsTheSplittingExponent) {
  auto params = small_market();
  params.n_days = 2;
  params.seconds_per_day = 200000.0;
  params.child_tail_mu = 1.5;
  const impact::Tape tape = impact::sim::simulate(params);

  const double gamma = impact::sign_autocorrelation_exponent(tape, 4, 256);
  // Lillo-Mike-Farmer predicts gamma = mu - 1 = 0.5 for these child counts.
  // Nothing in the generator imposes it; it falls out of the splitting.
  EXPECT_GT(gamma, 0.25);
  EXPECT_LT(gamma, 0.85);

  const auto truth = impact::oracle_metaorders(tape);
  const impact::LmfCheck check = impact::lmf_check(tape, truth);
  EXPECT_NEAR(check.gamma, gamma, 1e-12);
  EXPECT_GT(check.mu, 1.0);
  EXPECT_LT(std::abs(check.residual), 0.35)
      << "the true labels should satisfy the relation they were generated from";
}

TEST(Stylized, RejectsImpossibleLagRanges) {
  const impact::Tape tape = impact::sim::simulate(small_market());
  EXPECT_THROW(static_cast<void>(impact::sign_autocorrelation_exponent(tape, 0, 10)),
               std::invalid_argument);
  EXPECT_THROW(static_cast<void>(impact::sign_autocorrelation_exponent(tape, 10, 5)),
               std::invalid_argument);
}

// ------------------------------------------------- intraday normalisation

TEST(Intraday, BinsPartitionEachSession) {
  const impact::Tape tape = impact::sim::simulate(small_market());
  constexpr int kBins = 8;
  const auto stats = impact::intraday_stats(tape, kBins);
  const auto daily = impact::day_stats(tape);

  ASSERT_EQ(stats.bins_per_session, kBins);
  ASSERT_EQ(stats.cells.size(), daily.size() * kBins);

  for (std::size_t d = 0; d < daily.size(); ++d) {
    if (daily[d].n_trades == 0) {
      continue;
    }
    double volume = 0.0;
    std::int64_t trades = 0;
    for (int b = 0; b < kBins; ++b) {
      const auto& cell = stats.cells[d * kBins + static_cast<std::size_t>(b)];
      volume += cell.volume;
      trades += cell.n_trades;
    }
    EXPECT_EQ(trades, daily[d].n_trades) << "session " << d;
    EXPECT_NEAR(volume, daily[d].volume, 1e-6 * daily[d].volume) << "session " << d;
  }
}

TEST(Intraday, ABinRangeIsNoWiderThanTheSession) {
  const impact::Tape tape = impact::sim::simulate(small_market());
  const auto stats = impact::intraday_stats(tape, 12);
  const auto daily = impact::day_stats(tape);
  for (std::size_t d = 0; d < daily.size(); ++d) {
    if (!(daily[d].sigma > 0.0)) {
      continue;
    }
    for (int b = 0; b < stats.bins_per_session; ++b) {
      const auto& cell = stats.cells[d * 12 + static_cast<std::size_t>(b)];
      if (cell.n_trades > 1) {
        // A fifteen-minute range cannot exceed the day's range by much; it can
        // slightly, because each is taken against its own first price.
        EXPECT_LT(cell.sigma, daily[d].sigma * 1.5 + 1e-12) << "session " << d << " bin " << b;
      }
    }
  }
}

TEST(Intraday, OneBinReproducesTheDailyNormalisation) {
  const impact::Tape tape = impact::sim::simulate(small_market());
  const auto daily = impact::day_stats(tape);
  const auto stats = impact::intraday_stats(tape, 1);
  const auto metaorders = impact::oracle_metaorders(tape);

  const auto a = impact::measure(metaorders, daily, {});
  const auto b = impact::measure_intraday(metaorders, stats, {});
  ASSERT_EQ(a.size(), b.size());
  for (std::size_t i = 0; i < a.size(); ++i) {
    EXPECT_DOUBLE_EQ(a[i].x, b[i].x);
    EXPECT_DOUBLE_EQ(a[i].y, b[i].y);
    EXPECT_EQ(a[i].day, b[i].day);
  }
}

TEST(Intraday, KeepsTheSessionAsTheBootstrapUnit) {
  const impact::Tape tape = impact::sim::simulate(small_market());
  const auto stats = impact::intraday_stats(tape, 16);
  const auto obs = impact::measure_intraday(impact::oracle_metaorders(tape), stats, {});
  ASSERT_FALSE(obs.empty());
  std::set<std::int32_t> days;
  for (const auto& o : obs) {
    days.insert(o.day);
    EXPECT_GE(o.day, 0);
    EXPECT_LT(o.day, small_market().n_days);
  }
  EXPECT_LE(days.size(), static_cast<std::size_t>(small_market().n_days))
      << "bins within a day share a price path, so the resampling unit must stay the session";
}

TEST(Intraday, NarrowerBinsChangeTheSizeVariable) {
  const impact::Tape tape = impact::sim::simulate(small_market());
  const auto metaorders = impact::oracle_metaorders(tape);
  const auto daily = impact::measure(metaorders, impact::day_stats(tape), {});
  const auto binned = impact::measure_intraday(metaorders, impact::intraday_stats(tape, 16), {});

  const auto mean_log_x = [](const std::vector<impact::Observation>& v) {
    double acc = 0.0;
    for (const auto& o : v) {
      acc += std::log(o.x);
    }
    return v.empty() ? 0.0 : acc / static_cast<double>(v.size());
  };
  // Q/V over a sixteenth of a session is about sixteen times Q/V over the whole
  // of it, so the size variable shifts by roughly log 16.
  EXPECT_NEAR(mean_log_x(binned) - mean_log_x(daily), std::log(16.0), 0.6);
}

// The intraday profile exists so that a de-seasonalising arm has something to
// remove. If the tape were flat, binning the normalisation could only ever be a
// null result, and reporting it as a robustness check would be misleading.
TEST(Intraday, TheActivityProfileIsUShapedAndPreservesTheMeanRate) {
  auto flat = small_market();
  flat.n_days = 6;
  auto profiled = flat;
  profiled.intraday_amplitude = 0.6;

  const impact::Tape flat_tape = impact::sim::simulate(flat);
  const impact::Tape profiled_tape = impact::sim::simulate(profiled);

  // The modulation averages to one over a session, so the overall trade count
  // is unchanged up to Poisson noise.
  const double ratio = static_cast<double>(profiled_tape.size()) /
                       static_cast<double>(flat_tape.size());
  EXPECT_NEAR(ratio, 1.0, 0.05) << "the profile redistributes activity, it does not add any";

  constexpr int kBins = 12;
  const auto stats = impact::intraday_stats(profiled_tape, kBins);
  std::vector<double> volume(kBins, 0.0);
  for (std::size_t d = 0; d * kBins < stats.cells.size(); ++d) {
    for (int b = 0; b < kBins; ++b) {
      volume[static_cast<std::size_t>(b)] += stats.cells[d * kBins + static_cast<std::size_t>(b)].volume;
    }
  }
  const double ends = volume.front() + volume.back();
  const double middle = volume[kBins / 2 - 1] + volume[kBins / 2];
  EXPECT_GT(ends, middle * 1.5)
      << "activity should peak at both ends of a session, as it does in a real one";

  // And the flat tape must stay flat, or the control arm means nothing.
  const auto flat_stats = impact::intraday_stats(flat_tape, kBins);
  std::vector<double> flat_volume(kBins, 0.0);
  for (std::size_t d = 0; d * kBins < flat_stats.cells.size(); ++d) {
    for (int b = 0; b < kBins; ++b) {
      flat_volume[static_cast<std::size_t>(b)] +=
          flat_stats.cells[d * kBins + static_cast<std::size_t>(b)].volume;
    }
  }
  const double flat_ends = flat_volume.front() + flat_volume.back();
  const double flat_middle = flat_volume[kBins / 2 - 1] + flat_volume[kBins / 2];
  EXPECT_NEAR(flat_ends / flat_middle, 1.0, 0.15);
}

TEST(Intraday, RejectsAnImpossibleAmplitude) {
  auto params = small_market();
  params.intraday_amplitude = 1.0;
  EXPECT_THROW(static_cast<void>(impact::sim::simulate(params)), std::invalid_argument);
  params.intraday_amplitude = -0.1;
  EXPECT_THROW(static_cast<void>(impact::sim::simulate(params)), std::invalid_argument);
}

TEST(Intraday, RejectsZeroBins) {
  const impact::Tape tape = impact::sim::simulate(small_market());
  EXPECT_THROW(static_cast<void>(impact::intraday_stats(tape, 0)), std::invalid_argument);
}

}  // namespace
