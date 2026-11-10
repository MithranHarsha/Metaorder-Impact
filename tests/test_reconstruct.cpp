#include <impact/estimate.hpp>
#include <impact/measure.hpp>
#include <impact/reconstruct.hpp>
#include <impact/sim/propagator.hpp>
#include <impact/types.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <map>
#include <random>
#include <stdexcept>
#include <vector>

namespace {

using impact::assign_trader_ids;
using impact::FreqDist;
using impact::MappingParams;
using impact::Metaorder;
using impact::reconstruct;
using impact::RunScope;
using impact::SamplingMode;
using impact::Tape;
using impact::Trade;

Tape test_tape(const std::int32_t n_days = 3, const std::uint64_t seed = 11) {
  impact::sim::PropagatorParams p;
  p.n_days = n_days;
  p.seconds_per_day = 20000.0;
  p.trade_rate = 1.0;
  p.metaorder_rate = 0.1;
  p.seed = seed;
  return impact::sim::simulate(p);
}

MappingParams mapping(const std::int32_t n = 20) {
  MappingParams m;
  m.n_traders = n;
  m.seed = 99;
  return m;
}

// ---------------------------------------------------------------------------
// The thing that must never happen
// ---------------------------------------------------------------------------

// The reconstruction's whole claim is that it works from an anonymous tape. If
// it read the ground-truth labels anywhere - even by accident, even through a
// field it only meant to copy - the validation study would be measuring
// nothing. Scrambling every label must leave the output bit for bit identical.
TEST(Reconstruct, IgnoresGroundTruthLabelsEntirely) {
  const Tape clean = test_tape();
  Tape scrambled = clean;
  std::mt19937_64 rng(4);
  std::uniform_int_distribution<std::int64_t> noise(0, 999);
  for (auto& trade : scrambled) {
    trade.true_metaorder = noise(rng);
  }

  const auto params = mapping();
  const auto ids_clean = assign_trader_ids(clean, params);
  const auto ids_scrambled = assign_trader_ids(scrambled, params);
  EXPECT_EQ(ids_clean, ids_scrambled) << "the mapping must not depend on the labels";

  const auto a = reconstruct(clean, ids_clean, params);
  const auto b = reconstruct(scrambled, ids_scrambled, params);
  ASSERT_EQ(a.size(), b.size());
  for (std::size_t i = 0; i < a.size(); ++i) {
    EXPECT_EQ(a[i].first_index, b[i].first_index) << "metaorder " << i;
    EXPECT_EQ(a[i].last_index, b[i].last_index) << "metaorder " << i;
    EXPECT_EQ(a[i].n_children, b[i].n_children) << "metaorder " << i;
    EXPECT_EQ(a[i].sign, b[i].sign) << "metaorder " << i;
    EXPECT_DOUBLE_EQ(a[i].Q, b[i].Q) << "metaorder " << i;
  }
}

// ---------------------------------------------------------------------------
// Algorithm 2: the mapping function
// ---------------------------------------------------------------------------

TEST(Mapping, EveryTradeGetsExactlyOneTraderInRange) {
  const Tape tape = test_tape();
  const auto params = mapping(20);
  const auto ids = assign_trader_ids(tape, params);
  ASSERT_EQ(ids.size(), tape.size());
  for (const auto id : ids) {
    EXPECT_GE(id, 0);
    EXPECT_LT(id, params.n_traders);
  }
}

TEST(Mapping, HomogeneousFrequenciesShareTheFlowEvenly) {
  const Tape tape = test_tape();
  auto params = mapping(10);
  params.freq = FreqDist::Homogeneous;
  const auto ids = assign_trader_ids(tape, params);

  std::vector<std::int64_t> counts(10, 0);
  for (const auto id : ids) {
    ++counts[static_cast<std::size_t>(id)];
  }
  const double expected = static_cast<double>(tape.size()) / 10.0;
  for (std::size_t i = 0; i < counts.size(); ++i) {
    EXPECT_NEAR(static_cast<double>(counts[i]), expected, 0.1 * expected) << "trader " << i;
  }
}

TEST(Mapping, PowerLawFrequenciesConcentrateTheFlow) {
  const Tape tape = test_tape();
  auto params = mapping(20);
  params.freq = FreqDist::PowerLaw;
  params.alpha = 2.0;
  params.f_min = 1.0;
  params.f_max = 1.0e3;
  params.redraw_each_day = false;  // one draw, so the shares are comparable
  const auto ids = assign_trader_ids(tape, params);

  std::vector<std::int64_t> counts(20, 0);
  for (const auto id : ids) {
    ++counts[static_cast<std::size_t>(id)];
  }
  std::sort(counts.begin(), counts.end(), std::greater<>());
  const double busiest = static_cast<double>(counts.front()) / static_cast<double>(tape.size());
  const double quietest = static_cast<double>(counts.back()) / static_cast<double>(tape.size());
  EXPECT_GT(busiest, 2.0 / 20.0) << "a power law should leave someone dominating the flow";
  EXPECT_LT(quietest, busiest / 5.0);
}

TEST(Mapping, FixedQuotaGivesExactShares) {
  const Tape tape = test_tape(2);
  auto params = mapping(8);
  params.sampling = SamplingMode::FixedQuota;
  params.freq = FreqDist::Homogeneous;
  const auto ids = assign_trader_ids(tape, params);

  // Homogeneous quotas over each session, so per-trader counts land within a
  // rounding unit of an equal split of every day.
  std::map<std::int32_t, std::vector<std::int64_t>> per_day;
  for (std::size_t i = 0; i < tape.size(); ++i) {
    auto& counts = per_day[tape[i].day];
    counts.resize(8, 0);
    ++counts[static_cast<std::size_t>(ids[i])];
  }
  for (const auto& [day, counts] : per_day) {
    const auto total = std::accumulate(counts.begin(), counts.end(), std::int64_t{0});
    const double expected = static_cast<double>(total) / 8.0;
    for (const auto c : counts) {
      EXPECT_NEAR(static_cast<double>(c), expected, 1.5) << "day " << day;
    }
  }
}

TEST(Mapping, IsDeterministicAndSeedDependent) {
  const Tape tape = test_tape();
  const auto a = assign_trader_ids(tape, mapping());
  const auto b = assign_trader_ids(tape, mapping());
  EXPECT_EQ(a, b);

  auto other = mapping();
  other.seed = 1234;
  EXPECT_NE(a, assign_trader_ids(tape, other));
}

TEST(Mapping, RejectsNonsense) {
  const Tape tape = test_tape(1);
  auto bad = mapping();
  bad.n_traders = 0;
  EXPECT_THROW(static_cast<void>(assign_trader_ids(tape, bad)), std::invalid_argument);

  bad = mapping();
  bad.freq = FreqDist::PowerLaw;
  bad.f_min = 0.0;
  EXPECT_THROW(static_cast<void>(assign_trader_ids(tape, bad)), std::invalid_argument);

  EXPECT_THROW(static_cast<void>(reconstruct(tape, {}, mapping())), std::invalid_argument);
}

// ---------------------------------------------------------------------------
// Algorithm 1: grouping into metaorders
// ---------------------------------------------------------------------------

TEST(Reconstruct, MetaordersAreSingleSignedAndWithinOneSession) {
  const Tape tape = test_tape();
  const auto params = mapping();
  const auto ids = assign_trader_ids(tape, params);
  const auto metaorders = reconstruct(tape, ids, params);
  ASSERT_FALSE(metaorders.empty());

  for (const auto& mo : metaorders) {
    ASSERT_GE(mo.first_index, 1) << "p_s needs a trade before the first child";
    ASSERT_LT(mo.last_index, static_cast<std::int64_t>(tape.size()) - 1)
        << "p_e needs a trade after the last child";
    EXPECT_GE(mo.n_children, 1);
    EXPECT_LE(mo.first_index, mo.last_index);
    EXPECT_TRUE(mo.sign == 1 || mo.sign == -1);

    const auto first = static_cast<std::size_t>(mo.first_index);
    const auto last = static_cast<std::size_t>(mo.last_index);
    EXPECT_EQ(tape[first].sign, mo.sign);
    EXPECT_EQ(tape[last].sign, mo.sign);
    EXPECT_FALSE(mo.crosses_day) << "runs are closed at the session boundary";
    EXPECT_GE(mo.duration_s, 0.0);
    EXPECT_GT(mo.phi, 0.0);
    EXPECT_LE(mo.phi, 1.0);
  }
}

// Each trade may belong to at most one synthetic metaorder: the metaorders
// partition the tape rather than overlapping. This is what the paper means by
// sampling trades "without replacement", and it says the property is essential.
TEST(Reconstruct, MetaordersPartitionTheTape) {
  const Tape tape = test_tape();
  const auto params = mapping();
  const auto ids = assign_trader_ids(tape, params);
  const auto metaorders = reconstruct(tape, ids, params);

  std::vector<int> owners(tape.size(), 0);
  for (const auto& mo : metaorders) {
    const auto first = static_cast<std::size_t>(mo.first_index);
    const auto last = static_cast<std::size_t>(mo.last_index);
    std::int64_t counted = 0;
    for (std::size_t i = first; i <= last; ++i) {
      // A trade inside the span belongs to this metaorder only if it is one of
      // this trader's own same-signed trades; the rest are other people's.
      if (ids[i] == ids[first] && tape[i].sign == mo.sign) {
        ++owners[i];
        ++counted;
      }
    }
    EXPECT_EQ(counted, mo.n_children) << "child count must match the trades in the span";
  }
  for (const auto count : owners) {
    EXPECT_LE(count, 1) << "a trade was claimed by two metaorders";
  }
}

TEST(Reconstruct, ChildVolumesSumToQ) {
  const Tape tape = test_tape(2);
  const auto params = mapping();
  const auto ids = assign_trader_ids(tape, params);
  const auto metaorders = reconstruct(tape, ids, params);
  ASSERT_FALSE(metaorders.empty());

  for (std::size_t k = 0; k < std::min<std::size_t>(metaorders.size(), 200); ++k) {
    const auto& mo = metaorders[k];
    const auto first = static_cast<std::size_t>(mo.first_index);
    const auto last = static_cast<std::size_t>(mo.last_index);
    double total = 0.0;
    for (std::size_t i = first; i <= last; ++i) {
      if (ids[i] == ids[first] && tape[i].sign == mo.sign) {
        total += tape[i].qty;
      }
    }
    EXPECT_NEAR(total, mo.Q, 1e-9 * std::max(1.0, mo.Q));
  }
}

// The two readings of "a sequence of trades of the same sign from the same
// trader" are not close. Taking it on the tape means any other trader's trade
// ends the run, which at N = 20 leaves essentially nothing but singletons - and
// the paper reports millions of multi-child metaorders lasting minutes. This
// test records how large that difference is, which is the evidence for the
// per-trader reading. notes/method.md s8 Q2.
TEST(Reconstruct, TapeScopedRunsCollapseToSingletons) {
  const Tape tape = test_tape();
  auto in_stream = mapping(20);
  in_stream.run_scope = RunScope::InTraderStream;
  auto on_tape = mapping(20);
  on_tape.run_scope = RunScope::OnTape;

  const auto ids = assign_trader_ids(tape, in_stream);
  const auto a = reconstruct(tape, ids, in_stream);
  const auto b = reconstruct(tape, ids, on_tape);

  const auto mean_children = [](const std::vector<Metaorder>& v) {
    std::int64_t total = 0;
    for (const auto& mo : v) {
      total += mo.n_children;
    }
    return v.empty() ? 0.0 : static_cast<double>(total) / static_cast<double>(v.size());
  };
  const auto multi_child = [](const std::vector<Metaorder>& v) {
    return std::count_if(v.begin(), v.end(), [](const Metaorder& mo) {
      return mo.n_children > 1;
    });
  };

  EXPECT_GT(mean_children(a), 1.5 * mean_children(b));
  const double survivors_on_tape =
      static_cast<double>(multi_child(b)) / static_cast<double>(b.size());
  EXPECT_LT(survivors_on_tape, 0.10)
      << "tape-scoped runs keep " << survivors_on_tape << " of metaorders past one child";
}

// Grouping runs of a correlated sign series must produce longer metaorders than
// grouping the same trades after their signs are shuffled. If it did not, the
// method would be finding structure that is not there.
TEST(Reconstruct, FindsLongerRunsThanInShuffledSigns) {
  const Tape tape = test_tape();
  Tape shuffled = tape;
  std::vector<std::int8_t> signs;
  signs.reserve(tape.size());
  for (const auto& trade : tape) {
    signs.push_back(trade.sign);
  }
  std::mt19937_64 rng(5);
  std::shuffle(signs.begin(), signs.end(), rng);
  for (std::size_t i = 0; i < shuffled.size(); ++i) {
    shuffled[i].sign = signs[i];
  }

  const auto params = mapping();
  const auto ids = assign_trader_ids(tape, params);
  const auto real = reconstruct(tape, ids, params);
  const auto fake = reconstruct(shuffled, ids, params);

  const auto mean_children = [](const std::vector<Metaorder>& v) {
    std::int64_t total = 0;
    for (const auto& mo : v) {
      total += mo.n_children;
    }
    return v.empty() ? 0.0 : static_cast<double>(total) / static_cast<double>(v.size());
  };
  EXPECT_GT(mean_children(real), mean_children(fake))
      << "real " << mean_children(real) << " vs shuffled " << mean_children(fake);
}

}  // namespace

namespace {

// Regression guard on the headline result. Not a check that the method is
// correct - a check that it is still as wrong as it was measured to be, so a
// change in the simulator, the grouping or the estimator cannot quietly move
// the finding. The full numbers are in notes/findings.md; this is a small,
// fast version of the same comparison.
TEST(Recovery, ReconstructionOverstatesTheExponentWithEqualVolumes) {
  impact::sim::PropagatorParams p;
  p.beta = 0.5;
  p.vol_log_sd = 0.0;  // Q is then exactly proportional to child count
  p.n_days = 10;
  p.seconds_per_day = 86400.0;
  p.seed = 7;
  const Tape tape = impact::sim::simulate(p);
  const auto days = impact::day_stats(tape);

  impact::FitConfig cfg;
  cfg.n_bins = 12;
  cfg.n_boot = 60;
  cfg.seed = 3;
  cfg.x_min = 3.0e-5;  // both arms over the same window, where both populations live
  cfg.x_max = 2.5e-4;

  const auto oracle = impact::bootstrap_by_day(
      impact::measure(impact::oracle_metaorders(tape), days, impact::MeasureFilters{}), cfg);

  auto m = mapping(20);
  const auto ids = assign_trader_ids(tape, m);
  const auto recon = impact::bootstrap_by_day(
      impact::measure(reconstruct(tape, ids, m), days, impact::MeasureFilters{}), cfg);

  EXPECT_GT(recon.delta, 1.4 * oracle.delta)
      << "oracle " << oracle.delta << ", reconstructed " << recon.delta;
  EXPECT_GT(recon.delta_lo, oracle.delta_hi)
      << "the intervals should not overlap: oracle up to " << oracle.delta_hi
      << ", reconstruction from " << recon.delta_lo;
}

// More synthetic traders means shorter runs and a steeper fitted exponent. The
// paper's robustness claim is that N barely matters; against a known truth it
// does, and this pins the direction.
TEST(Recovery, MoreTradersMeansASteeperExponent) {
  impact::sim::PropagatorParams p;
  p.beta = 0.5;
  p.vol_log_sd = 0.0;
  p.n_days = 10;
  p.seconds_per_day = 86400.0;
  p.seed = 7;
  const Tape tape = impact::sim::simulate(p);
  const auto days = impact::day_stats(tape);

  impact::FitConfig cfg;
  cfg.n_bins = 12;
  cfg.n_boot = 0;
  cfg.x_min = 3.0e-5;
  cfg.x_max = 2.5e-4;

  const auto delta_at = [&](const std::int32_t n) {
    auto m = mapping(n);
    return impact::bootstrap_by_day(
               impact::measure(reconstruct(tape, assign_trader_ids(tape, m), m), days,
                               impact::MeasureFilters{}),
               cfg)
        .delta;
  };

  const double few = delta_at(4);
  const double many = delta_at(40);
  EXPECT_GT(many, few) << "N=4 gave " << few << ", N=40 gave " << many;
  EXPECT_GT(many - few, 0.10) << "the swing with N should be large, not marginal";
}

}  // namespace
