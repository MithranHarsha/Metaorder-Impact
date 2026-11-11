#pragma once

#include <impact/types.hpp>

#include <cstdint>

namespace impact {

/// Null tapes: the same market with one specific piece of structure destroyed.
///
/// Every one of these should collapse the measured impact law. If a null still
/// returns a clean exponent then the pipeline is fitting something other than
/// impact, and nothing else in the study means anything. These are the first
/// thing a reader asks for, and the versions below mirror the checks run on
/// real data in 2503.18199's appendix and in 2606.24019.
///
/// Where a null would make the true labels meaningless the labels are cleared,
/// so the oracle arm cannot be run on them by accident.

/// Permute the aggressor signs within each session, leaving times, sizes and
/// the price path exactly as they were. Runs of same-signed trades still exist
/// - a random sign series has runs - but they no longer line up with anything
/// that moved the price. True labels are cleared: a permuted sign series has no
/// consistent parent orders left.
[[nodiscard]] Tape shuffle_signs(const Tape& tape, std::uint64_t seed);

/// Permute the order of the flow within each session: trade slots keep their
/// timestamps and prices, and the (sign, size) pairs are dealt out among them
/// at random. This destroys the chronology that order splitting creates while
/// preserving every marginal distribution. True labels are cleared.
[[nodiscard]] Tape shuffle_chronology(const Tape& tape, std::uint64_t seed);

/// Replace the price path with a Gaussian random walk of the same per-trade
/// return volatility, keeping the flow and the true labels intact. Here the
/// oracle arm is still meaningful and should also return nothing: this is the
/// null that separates "impact exists and we measure it" from "any grouping of
/// trades against any price series produces a power law".
[[nodiscard]] Tape random_walk_prices(const Tape& tape, std::uint64_t seed);

}  // namespace impact
