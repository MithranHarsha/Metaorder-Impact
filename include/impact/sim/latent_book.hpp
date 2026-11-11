#pragma once

#include <impact/sim/flow.hpp>
#include <impact/types.hpp>

#include <cstdint>

namespace impact::sim {

/// Simulator B: a latent-order-book market in the spirit of Toth et al. (2011)
/// and Donier, Bonart, Mastromatteo & Bouchaud (1412.0141), where the square
/// root EMERGES from locally linear latent liquidity instead of being imposed
/// through a kernel.
///
/// The signed latent density phi(y, t) over log price y obeys
///
///   d_t phi = D d_yy phi,      phi(y) -> -L (y - y_ref)  far from the price,
///
/// and a market order consumes the liquidity standing against it. The price is
/// where phi changes sign. Executing Q into a locally linear book of slope L
/// digs a hole of width sqrt(2Q/L), which is where the square root comes from:
/// nothing in the model fixes an exponent, and 1/2 is not a parameter here the
/// way 1 - beta is in Simulator A.
///
/// That is the whole reason this exists. A bias measured only against a decay
/// kernel could be an interaction with the way Simulator A manufactures impact.
/// Measured again on a mechanism where the exponent is structural, it is a
/// property of the reconstruction. Simulator B is therefore a fixed-truth point
/// test and not a sweep: delta_true = 1/2 and cannot be tuned. A tunable latent
/// book needs the fractional (sub-diffusive) extension - see
/// notes/related_work.md.
///
/// Both simulators draw their order flow from generate_flow(), so one seed
/// gives one tape of times, signs, sizes and true labels, priced two ways.
///
/// HOW THE PRICE IS BUILT, and why it is not one shared book.
///
/// A single book consumed by two-sided flow does not work, and the reason is
/// worth stating because it is easy to implement and wrong. Buys eat asks and
/// sells eat bids, so balanced flow hollows out a void around the price that
/// grows like sqrt(2 V_traded / L) without bound: pure diffusion refills it
/// only at rate D L, and D has to stay small or a metaorder's own hole is
/// smeared before it can produce a square root. The two requirements are in
/// direct conflict, and after a few thousand trades the book near the price is
/// empty and the price is meaningless. Adding Donier's deposition term does not
/// escape it either: bounded voids need 1/nu below a session, square-root
/// impact needs 1/nu above a metaorder's duration, and the memory length
/// sqrt(D/nu) then comes out several times smaller than the impact it has to
/// contain.
///
/// So the engine does what the analytical treatments do: it solves one book per
/// metaorder, in that metaorder's own stationary book, and superposes the
/// results.
///
///   log p_i = log p_0 + xi_i + sum over groups g of eps_g * I_g(i)
///
/// Every trade belongs to a group - a planted metaorder, or itself if it came
/// from a noise trader - and each group gets its own book, sized to its own
/// impact scale so the resolution is right whatever the size. Superposition is
/// an approximation, because the latent book is not linear; it is exactly the
/// approximation the propagator makes as well, which is what keeps the two
/// simulators comparable. The mechanism difference is the point: here the
/// exponent comes out of liquidity, there it is put in through a kernel.
///
/// Each group is followed for `decay_spans` of its own duration past its last
/// child and then held at the value it had reached. That truncation is the same
/// one Simulator A makes on its kernel, for the same reason: the tail is
/// non-summable, and impact is measured as a difference of log prices over a
/// metaorder's own span, where a slowly varying background largely cancels. The
/// held residual is a permanent component, and the random walk of those
/// residuals is what gives the price its session-scale volatility.
struct LatentBookParams {
  /// L, the slope of the latent book in volume per unit log price. Sets the
  /// scale of impact and nothing else: I(Q) = sqrt(2 Q / L).
  double latent_liquidity = 2.0e8;

  /// D, latent-order diffusivity in (log price)^2 per trade - trade time, not
  /// clock time, matching Simulator A's kernel lags. Small on purpose: D is
  /// what heals the hole a metaorder digs, so it controls the decay after
  /// execution, and raising it far enough to matter during execution is what
  /// destroys the square root.
  double diffusivity = 1.0e-11;

  /// Cells in each group's own grid. The grid is rescaled per group so that it
  /// spans `grid_span_in_impacts` times that group's own impact, which keeps
  /// both a two-trade metaorder and a three-hundred-trade one resolved.
  std::int32_t grid_cells = 256;
  double grid_span_in_impacts = 5.0;

  /// How far past its last child each group is followed, in multiples of its
  /// own span, before its contribution is held constant.
  double decay_spans = 6.0;

  /// Per-trade standard deviation of an exogenous news term, so that volatility
  /// is not purely trade-driven. Same role as in Simulator A.
  double sigma_xi = 1.0e-6;

  double initial_price = 100.0;

  /// Which price a trade prints at.
  ///
  ///   TransactionLevel - while a group is trading, the level its last unit
  ///              executed at, which the consumption reports exactly; once it
  ///              stops, that level plus however far the book's own mid-quote
  ///              has healed since. The two join continuously, and against an
  ///              isolated metaorder this reproduces sqrt(2Q/L) with a fitted
  ///              exponent of 0.500 (`LatentBook.IsolatedMetaorderIsSquareRoot`).
  ///   MidPrice - the mid-quote throughout: where latent demand gives way to
  ///              latent supply. Kept because it is the conventional choice and
  ///              because it is instructive about how much a price convention
  ///              can matter. A region the metaorder has consumed is a void,
  ///              and the mid-quote of a void sits in the middle of it, while
  ///              diffusion fills the void in from both sides at a rate set by
  ///              elapsed time rather than by volume. The result mixes a size
  ///              effect with a duration effect: at the default parameters the
  ///              fitted exponent comes out near 0.23 instead of 0.50, on a
  ///              market whose exponent is exactly 1/2 by construction. That is
  ///              an artefact of how the price was defined and has nothing to
  ///              do with the market.
  enum class PriceRule { TransactionLevel, MidPrice };
  PriceRule price_rule = PriceRule::TransactionLevel;

  FlowParams flow{};
};

/// Flow parameters sized for Simulator B. The price engine costs O(grid) per
/// trade where Simulator A costs O(log) amortised, so sessions are shorter and
/// metaorders smaller; the trade-off is spelled out in notes/method.md.
[[nodiscard]] FlowParams default_latent_flow();

struct LatentBookSummary {
  FlowSummary flow;
  std::int64_t n_groups = 0;         ///< metaorders plus one-trade noise groups
  std::int64_t book_steps = 0;       ///< diffusion steps taken, the cost of the run
  double single_trade_impact = 0.0;  ///< sqrt(2 E[v] / L)
  double largest_impact = 0.0;       ///< sqrt(2 child_max E[v] / L)
  double max_abs_log_return = 0.0;   ///< largest single-trade log return produced
  double permanent_share = 0.0;      ///< mean held residual over mean peak, across groups
};

/// Fill `tape[i].price` from the latent book, using the signs, sizes and ORDER
/// of the trades already on the tape. Exposed so the price engine can be
/// checked against isolated_book_impact() on a hand-built tape, exactly as
/// apply_price_path() is for Simulator A.
void apply_book_price_path(const LatentBookParams& params, Tape& tape,
                           LatentBookSummary* summary = nullptr);

/// Generate a tape with true metaorder labels, priced by the latent book.
[[nodiscard]] Tape simulate(const LatentBookParams& params,
                            LatentBookSummary* summary = nullptr);

/// Impact of consuming volume Q from a quiet locally linear book: sqrt(2 Q / L)
/// in log price. The no-refill limit, which is what the engine should reproduce
/// when D is small against the execution rate.
[[nodiscard]] double isolated_book_impact(const LatentBookParams& params, double Q);

}  // namespace impact::sim
