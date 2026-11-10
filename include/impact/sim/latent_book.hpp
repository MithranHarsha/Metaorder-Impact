#pragma once

#include <impact/types.hpp>

namespace impact::sim {

/// Simulator B: a latent-order-book market in the spirit of Toth et al. (2011),
/// where the square root EMERGES from locally linear latent liquidity instead
/// of being imposed through a kernel.
///
/// This is on the critical path. Maitrier et al. report linear reconstructed
/// impact on a propagator tape with no planted metaorders (2503.18199 Fig. 8),
/// and the latent-book mechanism is the one their own follow-up (2509.05065)
/// argues generates the square root. Having two simulators with different
/// mechanisms is what makes a bias finding mechanism-independent rather than
/// an artefact of Simulator A.
/// See notes/method.md s7 and notes/related_work.md.
struct LatentBookParams {
  double latent_liquidity = 1.0;  ///< L, slope of the locally linear latent book
  double diffusivity = 1.0;       ///< D
  std::uint64_t seed = 0;
};

/// Not implemented yet.
[[nodiscard]] Tape simulate(const LatentBookParams& params);

}  // namespace impact::sim
