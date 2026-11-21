#pragma once

#include <limits>
#include <random>

namespace impact::detail {

/// A normal draw that tolerates a zero standard deviation.
///
/// `std::normal_distribution` requires `stddev > 0`. Constructing one with
/// sigma = 0 is undefined, and the two standard libraries disagree in practice:
/// libc++ returns the mean, libstdc++ asserts and aborts. Both are within their
/// rights, so code that relies on either is not portable, and this showed up as
/// a green test suite on one platform and a crashing one on the other.
///
/// Sigma = 0 is a deliberate setting here rather than a mistake. Equal trade
/// volumes are what make `Q` exactly proportional to child count, which is the
/// regime the main result is measured in; a market with no news and a constant
/// price path are both used to isolate the price machinery in tests. So scale a
/// standard normal rather than asking the library for a degenerate one.
///
/// The object is kept rather than constructed per call on purpose:
/// `std::normal_distribution` generates two deviates at a time and caches one,
/// so a fresh distribution for every draw would consume the generator twice as
/// fast and change every result that depends on the stream.
class Gaussian {
 public:
  [[nodiscard]] double operator()(std::mt19937_64& rng, const double mean, const double sd) {
    return mean + sd * standard_(rng);
  }

 private:
  std::normal_distribution<double> standard_{0.0, 1.0};
};

/// An exponential gap that tolerates a zero rate.
///
/// `std::exponential_distribution` requires `lambda > 0` and libstdc++ asserts
/// on anything else, for the same reason as above. A rate of zero means the
/// process never fires, so the natural answer is an infinite gap: a loop of the
/// form `for (t = gap(); t < horizon; t += gap())` then does nothing, which is
/// exactly right.
class Exponential {
 public:
  [[nodiscard]] double operator()(std::mt19937_64& rng, const double rate) {
    return rate > 0.0 ? unit_(rng) / rate : std::numeric_limits<double>::infinity();
  }

 private:
  std::exponential_distribution<double> unit_{1.0};
};

}  // namespace impact::detail
