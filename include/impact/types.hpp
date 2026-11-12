#pragma once

#include <cstdint>
#include <vector>

namespace impact {

/// Sentinel for "this trade belongs to no known metaorder".
inline constexpr std::int64_t kNoMetaorder = -1;

/// One market order on the tape, in chronological order.
///
/// On a simulated tape `true_metaorder` carries the ground-truth parent-order
/// label; on a real tape it stays `kNoMetaorder`. Reconstruction code must
/// never read this field - that is the whole point of the validation study.
struct Trade {
  std::int64_t ts_ns = 0;                        ///< event time, ns since epoch
  double price = 0.0;                            ///< trade price
  double qty = 0.0;                              ///< signed-agnostic size, native units
  std::int8_t sign = 0;                          ///< aggressor side: +1 buy, -1 sell
  std::int32_t day = 0;                          ///< session index (UTC day for crypto)
  std::int64_t true_metaorder = kNoMetaorder;    ///< ground truth, simulated tapes only
};

/// Per-session normalisation constants. Definitions follow Maitrier et al.
/// (2503.18199) eq. 1 exactly - see notes/method.md s1.
struct DayStats {
  std::int32_t day = 0;
  double volume = 0.0;      ///< V_D = sum of q_i over the session
  double sigma = 0.0;       ///< sigma_D = (max p - min p) / p_0, the intraday RANGE
  double first_price = 0.0; ///< p_0, denominator of sigma_D
  std::int64_t n_trades = 0;
};

/// A metaorder: a run of same-signed trades by one trader within one session.
/// Produced either from ground-truth labels (oracle) or by reconstruction.
struct Metaorder {
  std::int64_t id = 0;
  std::int32_t day = 0;
  std::int8_t sign = 0;
  std::int64_t n_children = 0;
  double Q = 0.0;              ///< total executed volume
  double log_p_start = 0.0;    ///< log p_s: just before the first child
  double log_p_end = 0.0;      ///< log p_e: just before the trade FOLLOWING the last child
  double duration_s = 0.0;     ///< clock time, last child - first child
  std::int64_t start_ts_ns = 0;  ///< first child's timestamp, for intraday normalisation
  double phi = 0.0;            ///< participation rate: Q / (volume traded over the span)
  std::int64_t first_index = 0;  ///< index into the tape
  std::int64_t last_index = 0;
  bool crosses_day = false;      ///< first and last child fell in different sessions

  /// Signed impact I = eps * (log p_e - log p_s). See notes/method.md s1.
  [[nodiscard]] double impact() const { return static_cast<double>(sign) * (log_p_end - log_p_start); }
};

using Tape = std::vector<Trade>;

/// Tape indices of one metaorder's own child trades, ascending.
using Children = std::vector<std::int64_t>;

/// Parallel to a vector of metaorders: `children[k]` lists the tape indices
/// belonging to `metaorders[k]`.
///
/// A Metaorder records only its first and last index, which is all the
/// square-root fit needs. Following impact *during* execution needs the trades
/// in between, and for a reconstructed metaorder those are not recoverable from
/// the endpoints - the run's own trades are interleaved with everybody else's.
/// So both builders can hand this back on request, and the profile measurements
/// take it as an argument rather than trying to rediscover it.
using ChildIndices = std::vector<Children>;

}  // namespace impact
