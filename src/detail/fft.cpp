#include <impact/detail/fft.hpp>

#include <algorithm>
#include <cmath>
#include <numbers>
#include <stdexcept>

namespace impact::detail {

std::size_t next_pow2(std::size_t n) {
  std::size_t p = 1;
  while (p < n) {
    p <<= 1;
  }
  return p;
}

void fft(std::vector<std::complex<double>>& a, const bool inverse) {
  const std::size_t n = a.size();
  if (n == 0) {
    return;
  }
  if ((n & (n - 1)) != 0) {
    throw std::invalid_argument("fft: size must be a power of two");
  }
  if (n == 1) {
    return;
  }

  // Bit-reversal permutation.
  for (std::size_t i = 1, j = 0; i < n; ++i) {
    std::size_t bit = n >> 1;
    for (; (j & bit) != 0; bit >>= 1) {
      j ^= bit;
    }
    j ^= bit;
    if (i < j) {
      std::swap(a[i], a[j]);
    }
  }

  for (std::size_t len = 2; len <= n; len <<= 1) {
    const double theta = (inverse ? 2.0 : -2.0) * std::numbers::pi / static_cast<double>(len);
    const std::complex<double> step{std::cos(theta), std::sin(theta)};
    for (std::size_t i = 0; i < n; i += len) {
      std::complex<double> w{1.0, 0.0};
      for (std::size_t k = 0; k < len / 2; ++k) {
        const std::complex<double> u = a[i + k];
        const std::complex<double> v = a[i + k + len / 2] * w;
        a[i + k] = u + v;
        a[i + k + len / 2] = u - v;
        w *= step;
      }
    }
  }

  if (inverse) {
    const double inv = 1.0 / static_cast<double>(n);
    for (auto& z : a) {
      z *= inv;
    }
  }
}

std::vector<double> convolve_causal(const std::vector<double>& x, const std::vector<double>& g) {
  const std::size_t n = x.size();
  const std::size_t len_g = g.size();
  if (n == 0 || len_g == 0) {
    return std::vector<double>(n, 0.0);
  }

  // Below this a direct sum beats the transform outright.
  if (len_g <= 32 || n <= 64) {
    return convolve_causal_direct(x, g);
  }

  const std::size_t fft_size = next_pow2(2 * len_g);
  const std::size_t block = fft_size - len_g;  // >= len_g, so output fits in fft_size

  std::vector<std::complex<double>> g_hat(fft_size, {0.0, 0.0});
  for (std::size_t i = 0; i < len_g; ++i) {
    g_hat[i] = {g[i], 0.0};
  }
  fft(g_hat, false);

  std::vector<double> y(n, 0.0);
  std::vector<std::complex<double>> buf(fft_size);

  for (std::size_t off = 0; off < n; off += block) {
    const std::size_t take = std::min(block, n - off);
    std::fill(buf.begin(), buf.end(), std::complex<double>{0.0, 0.0});
    for (std::size_t i = 0; i < take; ++i) {
      buf[i] = {x[off + i], 0.0};
    }
    fft(buf, false);
    for (std::size_t i = 0; i < fft_size; ++i) {
      buf[i] *= g_hat[i];
    }
    fft(buf, true);

    // This block contributes to outputs [off, off + take + len_g - 1).
    const std::size_t produced = std::min(take + len_g - 1, n - off);
    for (std::size_t i = 0; i < produced; ++i) {
      y[off + i] += buf[i].real();
    }
  }

  return y;
}

std::vector<double> convolve_causal_direct(const std::vector<double>& x,
                                           const std::vector<double>& g) {
  const std::size_t n = x.size();
  const std::size_t len_g = g.size();
  std::vector<double> y(n, 0.0);
  for (std::size_t t = 0; t < n; ++t) {
    const std::size_t k_max = std::min(t + 1, len_g);
    double acc = 0.0;
    for (std::size_t k = 0; k < k_max; ++k) {
      acc += g[k] * x[t - k];
    }
    y[t] = acc;
  }
  return y;
}

}  // namespace impact::detail
