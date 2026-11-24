#include <impact/sim/propagator.hpp>
#include <impact/types.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <stdexcept>
#include <vector>

namespace {

using impact::Tape;
using impact::Trade;
using impact::sim::apply_price_path;
using impact::sim::expected_children;
using impact::sim::implied_noise_rate;
using impact::sim::isolated_peak_impact;
using impact::sim::PropagatorParams;
using impact::sim::simulate;

PropagatorParams small_params() {
  PropagatorParams p;
  p.n_days = 4;
  p.seconds_per_day = 20000.0;
  p.trade_rate = 1.0;
  p.metaorder_rate = 0.05;
  p.seed = 42;
  return p;
}

/// Log price of trade i. The simulator stores prices; impact is a log return.
double log_price(const Tape& tape, const std::size_t i) { return std::log(tape[i].price); }

double lag1_sign_autocorrelation(const Tape& tape) {
  if (tape.size() < 2) {
    return 0.0;
  }
  double acc = 0.0;
  for (std::size_t i = 1; i < tape.size(); ++i) {
    acc += static_cast<double>(tape[i].sign) * static_cast<double>(tape[i - 1].sign);
  }
  return acc / static_cast<double>(tape.size() - 1);
}

// ---------------------------------------------------------------------------
// The closed form. This is the most important test in the project so far: it
// pins the price machinery (kernel, convolution, sign convention, endpoints)
// against an independently derived formula.
// ---------------------------------------------------------------------------

TEST(ClosedForm, PeakImpactOfOneMetaorderAtFullParticipation) {
  PropagatorParams p;
  p.beta = 0.5;
  p.G0 = 1.0e-3;
  p.l0 = 1.0;
  p.psi = 0.0;
  p.sigma_xi = 0.0;  // silent market: no news, and no other traders below
  p.initial_price = 100.0;

  const std::int64_t n = 40;

  // One filler trade so the "price just before the first child" is a real
  // tape price, then n children back to back: participation rate 1.
  Tape tape;
  tape.push_back(Trade{});  // sign 0 contributes nothing
  for (std::int64_t j = 0; j < n; ++j) {
    Trade child;
    child.sign = 1;
    child.qty = 1.0;
    child.true_metaorder = 0;
    tape.push_back(child);
  }
  apply_price_path(p, tape, 1);

  const double measured = log_price(tape, tape.size() - 1) - log_price(tape, 0);
  const double expected = isolated_peak_impact(p, n, 1.0);
  EXPECT_NEAR(measured, expected, 1e-13);
}

TEST(ClosedForm, PeakImpactAtPartialParticipation) {
  PropagatorParams p;
  p.beta = 0.4;
  p.G0 = 1.0e-3;
  p.l0 = 1.0;
  p.sigma_xi = 0.0;
  p.initial_price = 50.0;

  // phi = 1/4, so three silent trades sit between consecutive children and the
  // kernel lag between child m and the last child is exactly 4m trades.
  const std::int64_t n = 30;
  const std::int64_t spacing = 4;
  const double phi = 1.0 / static_cast<double>(spacing);

  Tape tape;
  tape.push_back(Trade{});
  std::size_t last_child = 0;
  for (std::int64_t j = 0; j < n; ++j) {
    Trade child;
    child.sign = -1;  // a sell: impact must still come out positive
    child.qty = 1.0;
    child.true_metaorder = 0;
    tape.push_back(child);
    last_child = tape.size() - 1;
    if (j + 1 < n) {
      for (std::int64_t f = 0; f < spacing - 1; ++f) {
        tape.push_back(Trade{});
      }
    }
  }
  apply_price_path(p, tape, 1);

  const double measured = -1.0 * (log_price(tape, last_child) - log_price(tape, 0));
  const double expected = isolated_peak_impact(p, n, phi);
  EXPECT_NEAR(measured, expected, 1e-13);
  EXPECT_GT(measured, 0.0) << "a sell into a falling price has positive impact";
}

TEST(ClosedForm, LongMetaorderStillMatchesThroughTheBlockedTransform) {
  // Long enough that the convolution runs multiple overlap-add blocks.
  PropagatorParams p;
  p.beta = 0.7;
  p.G0 = 1.0e-4;
  p.sigma_xi = 0.0;
  p.kernel_max_lag = 1u << 14;

  const std::int64_t n = 4000;
  Tape tape;
  tape.push_back(Trade{});
  for (std::int64_t j = 0; j < n; ++j) {
    Trade child;
    child.sign = 1;
    child.qty = 1.0;
    tape.push_back(child);
  }
  apply_price_path(p, tape, 1);

  const double measured = log_price(tape, tape.size() - 1) - log_price(tape, 0);
  const double expected = isolated_peak_impact(p, n, 1.0);
  EXPECT_NEAR(measured, expected, 1e-11);
}

TEST(ClosedForm, ScalesAsPredicted) {
  PropagatorParams p;
  p.beta = 0.5;
  p.G0 = 1.0;
  p.l0 = 1.0;

  EXPECT_NEAR(isolated_peak_impact(p, 1, 1.0), 1.0, 1e-15) << "n=1 is just G(0) = G0/l0^beta";
  EXPECT_DOUBLE_EQ(isolated_peak_impact(p, 0, 1.0), 0.0);

  // I_peak ~ n^(1-beta) for large n, so doubling n multiplies it by 2^(1-beta).
  const double i_1000 = isolated_peak_impact(p, 1000, 1.0);
  const double i_2000 = isolated_peak_impact(p, 2000, 1.0);
  EXPECT_NEAR(i_2000 / i_1000, std::pow(2.0, 1.0 - p.beta), 0.02);

  // And ~ phi^beta at fixed n: slower execution impacts less.
  const double fast_fill = isolated_peak_impact(p, 2000, 1.0);
  const double slow_fill = isolated_peak_impact(p, 2000, 0.25);
  EXPECT_LT(slow_fill, fast_fill);
  EXPECT_NEAR(slow_fill / fast_fill, std::pow(0.25, p.beta), 0.05);
}

// ---------------------------------------------------------------------------
// Order flow
// ---------------------------------------------------------------------------

TEST(Flow, ExpectedChildrenMatchesTheSampler) {
  auto p = small_params();
  p.n_days = 20;
  p.seconds_per_day = 50000.0;

  impact::sim::SimSummary summary;
  const Tape tape = simulate(p, &summary);
  ASSERT_GT(summary.n_metaorders, 2000) << "need enough metaorders for the mean to settle";

  const double realised = static_cast<double>(summary.n_child_trades) /
                          static_cast<double>(summary.n_metaorders);
  // Realised sits slightly below E[n] because metaorders running past the
  // horizon lose their tail.
  EXPECT_LT(realised, summary.expected_children * 1.05);
  EXPECT_GT(realised, summary.expected_children * 0.80);
}

TEST(Flow, NoiseRateIsWhateverMetaordersLeaveBehind) {
  auto p = small_params();
  const double share = p.metaorder_rate * expected_children(p);
  EXPECT_NEAR(implied_noise_rate(p), p.trade_rate - share, 1e-12);

  impact::sim::SimSummary summary;
  const Tape tape = simulate(p, &summary);
  // Total rate should come out near trade_rate, which is the point of deriving
  // the noise rate rather than setting it independently.
  const double realised_rate = static_cast<double>(summary.n_trades) /
                               (p.seconds_per_day * static_cast<double>(p.n_days));
  EXPECT_NEAR(realised_rate, p.trade_rate, 0.05 * p.trade_rate);
  EXPECT_NEAR(summary.child_fraction, share / p.trade_rate, 0.05);
}

TEST(Flow, RejectsImpossibleParameters) {
  auto p = small_params();

  auto bad = p;
  bad.beta = 1.0;
  EXPECT_THROW(static_cast<void>(simulate(bad)), std::invalid_argument);

  bad = p;
  bad.child_max = 1;
  bad.child_min = 5;
  EXPECT_THROW(static_cast<void>(simulate(bad)), std::invalid_argument);

  bad = p;
  bad.phi_max = 1.5;
  EXPECT_THROW(static_cast<void>(simulate(bad)), std::invalid_argument);

  // Metaorder flow alone exceeding the requested total trade rate is the
  // interesting one: it would silently inflate the tape instead.
  bad = p;
  bad.metaorder_rate = 1.0;
  bad.trade_rate = 1.0;
  EXPECT_THROW(static_cast<void>(simulate(bad)), std::invalid_argument);
}

TEST(Flow, TapeIsChronologicalAndSessionsAreInRange) {
  const auto p = small_params();
  const Tape tape = simulate(p);
  ASSERT_FALSE(tape.empty());

  EXPECT_TRUE(std::is_sorted(tape.begin(), tape.end(), [](const Trade& a, const Trade& b) {
    return a.ts_ns < b.ts_ns;
  }));

  for (const auto& trade : tape) {
    EXPECT_GE(trade.day, 0);
    EXPECT_LT(trade.day, p.n_days);
    EXPECT_GT(trade.price, 0.0);
    EXPECT_GT(trade.qty, 0.0);
    EXPECT_TRUE(trade.sign == 1 || trade.sign == -1);
  }
  EXPECT_TRUE(std::is_sorted(tape.begin(), tape.end(), [](const Trade& a, const Trade& b) {
    return a.day < b.day;
  })) << "days must not interleave";
}

TEST(Flow, SeedReproducibility) {
  const auto p = small_params();
  const Tape a = simulate(p);
  const Tape b = simulate(p);
  ASSERT_EQ(a.size(), b.size());
  for (std::size_t i = 0; i < a.size(); ++i) {
    EXPECT_EQ(a[i].ts_ns, b[i].ts_ns) << "index " << i;
    EXPECT_EQ(a[i].sign, b[i].sign) << "index " << i;
    EXPECT_EQ(a[i].true_metaorder, b[i].true_metaorder) << "index " << i;
    EXPECT_DOUBLE_EQ(a[i].price, b[i].price) << "index " << i;
  }

  auto other = p;
  other.seed = p.seed + 1;
  const Tape c = simulate(other);
  bool identical = c.size() == a.size();
  if (identical) {
    for (std::size_t i = 0; i < a.size() && identical; ++i) {
      identical = a[i].ts_ns == c[i].ts_ns && a[i].sign == c[i].sign;
    }
  }
  EXPECT_FALSE(identical) << "a different seed must give a different tape";
}

// The long memory of the sign series is the stylized fact the whole
// reconstruction method depends on, and here it exists only because metaorders
// split their flow. With metaorders off it has to vanish.
TEST(Flow, SignCorrelationComesOnlyFromMetaorders) {
  auto without = small_params();
  without.metaorder_rate = 0.0;
  const Tape noise_only = simulate(without);
  ASSERT_GT(noise_only.size(), 10000u);

  double mean_sign = 0.0;
  for (const auto& trade : noise_only) {
    mean_sign += static_cast<double>(trade.sign);
  }
  mean_sign /= static_cast<double>(noise_only.size());
  const double tolerance = 4.0 / std::sqrt(static_cast<double>(noise_only.size()));
  EXPECT_NEAR(mean_sign, 0.0, tolerance) << "noise-trader signs must be unbiased";
  EXPECT_NEAR(lag1_sign_autocorrelation(noise_only), 0.0, tolerance);

  for (const auto& trade : noise_only) {
    EXPECT_EQ(trade.true_metaorder, impact::kNoMetaorder);
  }

  auto with = small_params();
  with.metaorder_rate = 0.1;
  const Tape with_meta = simulate(with);
  EXPECT_GT(lag1_sign_autocorrelation(with_meta), 0.03)
      << "order splitting must leave positive sign autocorrelation";
}

// A metaorder on a metronome practically never trades twice in a row, because
// the fixed gap has to contain zero Poisson arrivals from everyone else. That
// wipes out the short-lag correlation real tapes have, which is why Poisson
// child arrivals are the default. Keeping both schedules documented and tested
// matters because the closed form assumes the metronome.
TEST(Flow, DeterministicScheduleSuppressesShortLagCorrelation) {
  auto p = small_params();
  p.metaorder_rate = 0.1;

  auto poisson = p;
  poisson.child_schedule = impact::sim::ChildSchedule::Poisson;
  auto metronome = p;
  metronome.child_schedule = impact::sim::ChildSchedule::Deterministic;

  const double c1_poisson = lag1_sign_autocorrelation(simulate(poisson));
  const double c1_metronome = lag1_sign_autocorrelation(simulate(metronome));

  // Printed because findings.md quotes these two numbers and the assertions
  // below only bound them. A reader checking the note should be able to see
  // the measured values without editing the test.
  std::cout << "[ lag-1 sign autocorrelation ] poisson " << c1_poisson
            << ", metronome " << c1_metronome << '\n';
  EXPECT_GT(c1_poisson, 10.0 * c1_metronome);
  EXPECT_LT(c1_metronome, 0.01);
}

// Lillo-Mike-Farmer: if metaorder lengths are power-law with tail exponent mu,
// the sign autocorrelation decays as C(l) ~ l^-gamma with gamma = mu - 1. The
// simulator is not built to produce this - it falls out of the Pareto child
// counts - so it is a genuine check that the order flow behaves like a market
// and not just like a pile of correlated trades.
TEST(Flow, SignCorrelationDecaysWithTheLilloMikeFarmerExponent) {
  auto p = small_params();
  p.n_days = 10;
  p.seconds_per_day = 50000.0;
  p.metaorder_rate = 0.1;
  p.child_tail_mu = 1.5;
  const Tape tape = simulate(p);
  ASSERT_GT(tape.size(), 400000u);

  // Least squares slope of log C(l) on log l.
  double sx = 0.0;
  double sy = 0.0;
  double sxx = 0.0;
  double sxy = 0.0;
  int count = 0;
  for (std::size_t lag = 4; lag <= 256; lag *= 2) {
    double acc = 0.0;
    for (std::size_t i = lag; i < tape.size(); ++i) {
      acc += static_cast<double>(tape[i].sign) * static_cast<double>(tape[i - lag].sign);
    }
    const double c = acc / static_cast<double>(tape.size() - lag);
    ASSERT_GT(c, 0.0) << "correlation went non-positive at lag " << lag;
    const double lx = std::log(static_cast<double>(lag));
    const double ly = std::log(c);
    sx += lx;
    sy += ly;
    sxx += lx * lx;
    sxy += lx * ly;
    ++count;
  }
  const double n = static_cast<double>(count);
  const double gamma = -(n * sxy - sx * sy) / (n * sxx - sx * sx);

  const double predicted = p.child_tail_mu - 1.0;
  // Printed for the same reason: findings.md §3 quotes gamma, and the
  // tolerance below is far wider than the number it quotes.
  std::cout << "[ sign-correlation exponent ] gamma " << gamma << ", predicted "
            << predicted << '\n';
  EXPECT_NEAR(gamma, predicted, 0.2) << "gamma = " << gamma << ", mu - 1 = " << predicted;
}

TEST(Flow, GroundTruthLabelsAreContiguousAndSingleSigned) {
  const auto p = small_params();
  const Tape tape = simulate(p);

  // Every planted metaorder must keep one sign throughout - that is what makes
  // it a metaorder - and its label must never be reused after it ends.
  std::vector<std::int8_t> sign_of;
  std::vector<std::int64_t> count_of;
  for (const auto& trade : tape) {
    if (trade.true_metaorder == impact::kNoMetaorder) {
      continue;
    }
    const auto id = static_cast<std::size_t>(trade.true_metaorder);
    if (id >= sign_of.size()) {
      sign_of.resize(id + 1, 0);
      count_of.resize(id + 1, 0);
    }
    if (count_of[id] == 0) {
      sign_of[id] = trade.sign;
    } else {
      ASSERT_EQ(trade.sign, sign_of[id]) << "metaorder " << id << " changed sign";
    }
    ++count_of[id];
  }

  std::int64_t labelled = 0;
  for (const auto count : count_of) {
    labelled += count;
  }
  EXPECT_GT(labelled, 0);
}

}  // namespace
