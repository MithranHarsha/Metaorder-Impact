#pragma once

#include <impact/types.hpp>

#include <cstdint>
#include <vector>

namespace impact {

/// The other published ways of grouping anonymous flow into metaorders.
///
/// The synthetic-trader-ID mapping of 2503.18199 lives in reconstruct.hpp,
/// along with the identity shuffle of 2502.16246. These two complete the set,
/// so that all the methods in the literature can be scored against the same
/// known truth rather than against each other on data where nobody knows the
/// answer. That comparison is worth more than testing any one of them.

/// The size-informed proxy of 2509.05065 s5.
///
/// Split the tape by side; on each side, draw a size s from the metaorder size
/// law and group the next s same-side trades, subject to an inter-trade gap
/// threshold. Then repeat.
///
/// What makes this one different from Algorithm 2 is that it is *handed the
/// generating parameters*: the size law it draws from is the one the simulator
/// used. That is the whole reason it works in the paper that introduced it, and
/// it is why a result from it says less than it appears to - which is testable
/// here by feeding it a size law the market does not have.
///
/// Its threshold is ambiguous in the source rather than in the reading of it.
/// 2509.05065 sets C = 4*phi and then compares the observed gap against C/phi,
/// which is 4 and carries no time unit, and never reconciles the two; s_max for
/// the size draw is not given either. Both forms are therefore exposed below,
/// because the answer moves the measured exponent more than anything else about
/// this method: max_gap_trades = 4 is the literal reading and the one to quote,
/// while disabling the threshold is a variant that returns a negative exponent.
/// What their section 5 does settle is that a proxy closed early by the
/// threshold is kept at the size it reached rather than discarded, which is
/// what this code does, subject to the usual minimum child count.
struct SizeProxyParams {
  double size_tail_mu = 1.5;        ///< psi(s) ~ s^(-1-mu), the truncated Pareto tail
  std::int64_t size_min = 2;
  std::int64_t size_max = 10000;
  /// Close a proxy whose next same-side trade is further away than this. The
  /// paper sets it to 4 mean child gaps, which at participation phi is 4/phi
  /// trades. Zero disables the threshold.
  std::int64_t max_gap_trades = 0;
  double max_gap_s = 0.0;           ///< the same idea in clock time; zero disables
  std::uint64_t seed = 0;
};

[[nodiscard]] std::vector<Metaorder> group_size_proxy(const Tape& tape,
                                                      const SizeProxyParams& params,
                                                      ChildIndices* children = nullptr);

/// Dominant-side runs in fixed clock bins, as in 2606.24019.
///
/// Cut the session into bins, take the side with the larger signed volume in
/// each, and call a maximal run of consecutive bins sharing a dominant side one
/// metaorder; its children are the trades on that side inside those bins.
///
/// This is the method that paper uses to reconstruct about a thousand AAPL
/// metaorders, and it names the failure mode itself: a dominant-side run
/// absorbs same-signed flow from everyone else and over-counts the size. It
/// then corrects the prefactor for that and leaves the exponent fixed at 1/2.
/// Whether the exponent survives the same over-counting is exactly what this
/// project can answer and that one cannot.
struct DominantRunParams {
  double bin_seconds = 30.0;
  std::int64_t min_bins = 1;  ///< drop runs shorter than this many bins
};

[[nodiscard]] std::vector<Metaorder> group_dominant_runs(const Tape& tape,
                                                         const DominantRunParams& params,
                                                         ChildIndices* children = nullptr);

}  // namespace impact
