#include <impact/detail/fft.hpp>

#include <gtest/gtest.h>

#include <cmath>
#include <complex>
#include <numbers>
#include <random>
#include <stdexcept>
#include <vector>

namespace {

using impact::detail::convolve_causal;
using impact::detail::convolve_causal_direct;
using impact::detail::fft;
using impact::detail::next_pow2;

std::vector<double> random_series(const std::size_t n, const std::uint64_t seed) {
  std::mt19937_64 rng(seed);
  std::normal_distribution<double> gauss(0.0, 1.0);
  std::vector<double> v(n);
  for (auto& x : v) {
    x = gauss(rng);
  }
  return v;
}

/// A power-law kernel, the shape the simulator actually uses.
std::vector<double> power_kernel(const std::size_t len, const double beta) {
  std::vector<double> g(len);
  for (std::size_t l = 0; l < len; ++l) {
    g[l] = std::pow(1.0 + static_cast<double>(l), -beta);
  }
  return g;
}

TEST(Fft, NextPow2) {
  EXPECT_EQ(next_pow2(0), 1u);
  EXPECT_EQ(next_pow2(1), 1u);
  EXPECT_EQ(next_pow2(2), 2u);
  EXPECT_EQ(next_pow2(3), 4u);
  EXPECT_EQ(next_pow2(1024), 1024u);
  EXPECT_EQ(next_pow2(1025), 2048u);
}

TEST(Fft, RejectsNonPowerOfTwo) {
  std::vector<std::complex<double>> a(6, {1.0, 0.0});
  EXPECT_THROW(fft(a, false), std::invalid_argument);
}

TEST(Fft, MatchesDirectDft) {
  const std::size_t n = 16;
  const auto x = random_series(n, 7);
  std::vector<std::complex<double>> a(n);
  for (std::size_t i = 0; i < n; ++i) {
    a[i] = {x[i], 0.0};
  }
  fft(a, false);

  for (std::size_t k = 0; k < n; ++k) {
    std::complex<double> acc{0.0, 0.0};
    for (std::size_t t = 0; t < n; ++t) {
      const double angle = -2.0 * std::numbers::pi * static_cast<double>(k * t) /
                           static_cast<double>(n);
      acc += x[t] * std::complex<double>{std::cos(angle), std::sin(angle)};
    }
    EXPECT_NEAR(a[k].real(), acc.real(), 1e-12) << "bin " << k;
    EXPECT_NEAR(a[k].imag(), acc.imag(), 1e-12) << "bin " << k;
  }
}

TEST(Fft, InverseRecoversInput) {
  const std::size_t n = 256;
  const auto x = random_series(n, 11);
  std::vector<std::complex<double>> a(n);
  for (std::size_t i = 0; i < n; ++i) {
    a[i] = {x[i], 0.0};
  }
  fft(a, false);
  fft(a, true);
  for (std::size_t i = 0; i < n; ++i) {
    EXPECT_NEAR(a[i].real(), x[i], 1e-12);
    EXPECT_NEAR(a[i].imag(), 0.0, 1e-12);
  }
}

// The blocked transform must agree with the plain sum everywhere, including
// across block seams - an off-by-one in the overlap-add would show up as a
// periodic error that a single-block test would never catch.
TEST(Convolve, MatchesDirectAcrossBlockBoundaries) {
  struct Case {
    std::size_t n;
    std::size_t len_g;
  };
  for (const auto& c : {Case{300, 40}, Case{500, 64}, Case{1000, 100},
                        Case{2049, 128}, Case{65, 33}, Case{4096, 37}}) {
    const auto x = random_series(c.n, 1000 + c.n);
    const auto g = power_kernel(c.len_g, 0.5);
    const auto fast = convolve_causal(x, g);
    const auto slow = convolve_causal_direct(x, g);
    ASSERT_EQ(fast.size(), c.n);
    ASSERT_EQ(slow.size(), c.n);
    double worst = 0.0;
    for (std::size_t i = 0; i < c.n; ++i) {
      worst = std::max(worst, std::abs(fast[i] - slow[i]));
    }
    EXPECT_LT(worst, 1e-9) << "n=" << c.n << " len_g=" << c.len_g;
  }
}

TEST(Convolve, KernelLongerThanInput) {
  const auto x = random_series(50, 3);
  const auto g = power_kernel(500, 0.3);
  const auto fast = convolve_causal(x, g);
  const auto slow = convolve_causal_direct(x, g);
  for (std::size_t i = 0; i < x.size(); ++i) {
    EXPECT_NEAR(fast[i], slow[i], 1e-12) << "index " << i;
  }
}

TEST(Convolve, IsCausal) {
  // A single unit impulse at index 0 must reproduce the kernel, and nothing
  // may appear before it.
  std::vector<double> x(100, 0.0);
  x[10] = 1.0;
  const auto g = power_kernel(64, 0.5);
  const auto y = convolve_causal(x, g);
  for (std::size_t i = 0; i < 10; ++i) {
    // The transform rounds; what matters is no real signal before the impulse.
    EXPECT_NEAR(y[i], 0.0, 1e-12) << "leaked backwards to index " << i;
  }
  for (std::size_t i = 10; i < 100; ++i) {
    const std::size_t lag = i - 10;
    const double expected = lag < g.size() ? g[lag] : 0.0;
    EXPECT_NEAR(y[i], expected, 1e-12) << "lag " << lag;
  }
}

TEST(Convolve, EmptyInputs) {
  EXPECT_TRUE(convolve_causal({}, power_kernel(10, 0.5)).empty());
  const auto y = convolve_causal(random_series(5, 1), {});
  ASSERT_EQ(y.size(), 5u);
  for (const double v : y) {
    EXPECT_DOUBLE_EQ(v, 0.0);
  }
}

}  // namespace
