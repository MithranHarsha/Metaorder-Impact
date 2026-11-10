#pragma once

#include <complex>
#include <cstddef>
#include <vector>

/// Internal numerics. Not part of the public interface.
namespace impact::detail {

/// Smallest power of two >= n (and >= 1).
[[nodiscard]] std::size_t next_pow2(std::size_t n);

/// In-place iterative radix-2 Cooley-Tukey FFT. `a.size()` must be a power of
/// two. The inverse transform includes the 1/n normalisation.
void fft(std::vector<std::complex<double>>& a, bool inverse);

/// Causal discrete convolution
///
///   y[t] = sum_{k=0}^{min(t, L-1)} g[k] * x[t-k],   L = g.size()
///
/// computed by overlap-add with one FFT pair per block, so O(N log L) rather
/// than O(N*L). Returns a vector of x.size().
///
/// This is the price path of the propagator model: `x` is the signed order flow
/// and `g` the decay kernel. A single FFT over the whole tape would need an
/// array of the next power of two above 2N complex doubles, which stops being
/// practical in the tens of millions of trades; blocking keeps the working set
/// proportional to the kernel instead of the tape.
[[nodiscard]] std::vector<double> convolve_causal(const std::vector<double>& x,
                                                  const std::vector<double>& g);

/// Direct O(N*L) evaluation of the same sum. Reference implementation for
/// tests; never use it on a real tape.
[[nodiscard]] std::vector<double> convolve_causal_direct(const std::vector<double>& x,
                                                         const std::vector<double>& g);

}  // namespace impact::detail
