// Simulator B against its own analytical limit.
//
// The latent order book exists to provide a market whose impact exponent is not
// a parameter. That claim is worth nothing unless the engine actually
// reproduces the exponent the model predicts, so these tests plant a single
// metaorder in an otherwise silent market and check the measured impact against
// sqrt(2Q/L) over two decades of size and over a range of participation rates.

#include <impact/measure.hpp>
#include <impact/reconstruct.hpp>
#include <impact/sim/latent_book.hpp>

#include <gtest/gtest.h>

#include <cmath>
#include <iostream>
#include <vector>

namespace {

/// A tape holding one metaorder of `n` children of size `v`, executing at
/// participation `phi` into an otherwise silent market. Trades with sign 0
/// contribute no flow, so they move the clock and nothing else.
impact::Tape one_metaorder(const int n, const double v, const double phi) {
  impact::Tape tape;
  impact::Trade lead;
  lead.sign = 0;
  lead.qty = 0.0;
  tape.push_back(lead);
  const auto gap = static_cast<int>(std::lround(1.0 / phi));
  for (int j = 0; j < n; ++j) {
    impact::Trade child;
    child.sign = 1;
    child.qty = v;
    child.true_metaorder = 0;
    tape.push_back(child);
    for (int k = 1; k < gap; ++k) {
      impact::Trade silent;
      silent.sign = 0;
      silent.qty = 0.0;
      tape.push_back(silent);
    }
  }
  impact::Trade trail;
  trail.sign = 0;
  trail.qty = 0.0;
  tape.push_back(trail);
  return tape;
}

std::size_t last_child_index(const int n, const double phi) {
  const auto gap = static_cast<std::size_t>(std::lround(1.0 / phi));
  return 1 + static_cast<std::size_t>(n - 1) * gap;
}

/// Peak impact of the single metaorder on such a tape, in log price.
double peak_impact(const impact::sim::LatentBookParams& params, const int n, const double v,
                   const double phi) {
  impact::Tape tape = one_metaorder(n, v, phi);
  impact::sim::apply_book_price_path(params, tape);
  return std::log(tape[last_child_index(n, phi)].price / tape.front().price);
}

/// Slope of log impact on log size over a ladder of child counts.
double fitted_exponent(const impact::sim::LatentBookParams& params, const double phi,
                       double* worst_ratio = nullptr) {
  const double v = std::exp(0.5);
  double sx = 0.0;
  double sy = 0.0;
  double sxx = 0.0;
  double sxy = 0.0;
  double count = 0.0;
  double worst = 0.0;
  for (const int n : {2, 4, 8, 16, 32, 64, 100}) {
    const double I = peak_impact(params, n, v, phi);
    const double Q = static_cast<double>(n) * v;
    const double analytic = impact::sim::isolated_book_impact(params, Q);
    worst = std::max(worst, std::abs(I / analytic - 1.0));
    const double lx = std::log(Q);
    const double ly = std::log(I);
    sx += lx;
    sy += ly;
    sxx += lx * lx;
    sxy += lx * ly;
    count += 1.0;
  }
  if (worst_ratio != nullptr) {
    *worst_ratio = worst;
  }
  return (count * sxy - sx * sy) / (count * sxx - sx * sx);
}

TEST(LatentBook, IsolatedMetaorderIsSquareRoot) {
  impact::sim::LatentBookParams params;
  params.sigma_xi = 0.0;  // no news term, so the only thing moving the price is the book

  for (const double phi : {1.0, 0.3, 0.1}) {
    double worst = 0.0;
    const double exponent = fitted_exponent(params, phi, &worst);
    // Printed because the notes quote these two numbers, and the assertions
    // below are deliberately much looser bands than the values they bound.
    std::cout << "[ latent book ] phi " << phi << ", fitted exponent " << exponent
              << ", worst deviation from sqrt(2Q/L) " << worst << '\n';
    EXPECT_NEAR(exponent, 0.5, 0.01)
        << "the latent book has no exponent parameter; 1/2 is structural. phi = " << phi;
    EXPECT_LT(worst, 0.08) << "impact should match sqrt(2Q/L), not merely scale like it. phi = "
                           << phi;
  }
}

TEST(LatentBook, ImpactMatchesTheClosedFormPointwise) {
  impact::sim::LatentBookParams params;
  params.sigma_xi = 0.0;
  const double v = std::exp(0.5);
  for (const int n : {2, 16, 100}) {
    const double measured = peak_impact(params, n, v, 0.3);
    const double analytic =
        impact::sim::isolated_book_impact(params, static_cast<double>(n) * v);
    EXPECT_NEAR(measured / analytic, 1.0, 0.08) << "n = " << n;
  }
}

// The mid-quote of a region a metaorder has already eaten is not a measure of
// what that metaorder paid, and the error is not a constant factor: the far
// edge of the void moves with volume while the near edge refills with time. The
// exponent it reports is badly wrong on a market whose exponent is exactly 1/2,
// which is worth having on record as a property of the price convention.
TEST(LatentBook, MidQuoteConventionWrecksTheExponent) {
  impact::sim::LatentBookParams params;
  params.sigma_xi = 0.0;
  params.price_rule = impact::sim::LatentBookParams::PriceRule::MidPrice;
  const double exponent = fitted_exponent(params, 0.3);
  EXPECT_LT(exponent, 0.4) << "expected the mid-quote convention to understate the exponent";
  EXPECT_GT(exponent, 0.0);
}

TEST(LatentBook, DiffusivityDoesNotSetTheExponent) {
  // Both the refill-free and the partly-refilled regimes give a square root in
  // the continuum. The engine is accurate in the first; this checks that an
  // order of magnitude in D does not move the exponent much, so the exponent is
  // not an artefact of one setting.
  impact::sim::LatentBookParams low;
  low.sigma_xi = 0.0;
  low.diffusivity = 1.0e-12;
  impact::sim::LatentBookParams high;
  high.sigma_xi = 0.0;
  high.diffusivity = 1.0e-11;
  EXPECT_NEAR(fitted_exponent(low, 0.3), fitted_exponent(high, 0.3), 0.03);
}

TEST(LatentBook, SimulateLabelsTheTapeAndPricesIt) {
  impact::sim::LatentBookParams params;
  params.flow = impact::sim::default_latent_flow();
  params.flow.n_days = 3;
  params.flow.seed = 5;

  impact::sim::LatentBookSummary summary;
  const impact::Tape tape = impact::sim::simulate(params, &summary);

  ASSERT_GT(tape.size(), 100u);
  EXPECT_GT(summary.flow.n_metaorders, 0);
  EXPECT_GT(summary.n_groups, summary.flow.n_metaorders)
      << "every noise trade is its own group, so there are more groups than metaorders";
  for (const auto& trade : tape) {
    EXPECT_GT(trade.price, 0.0);
    EXPECT_TRUE(std::isfinite(trade.price));
  }
  EXPECT_FALSE(impact::oracle_metaorders(tape).empty());
}

TEST(LatentBook, RejectsAnUnresolvableGrid) {
  impact::sim::LatentBookParams params;
  params.grid_cells = 2;
  impact::Tape tape = one_metaorder(4, 1.0, 1.0);
  EXPECT_THROW(impact::sim::apply_book_price_path(params, tape), std::invalid_argument);
}

}  // namespace
