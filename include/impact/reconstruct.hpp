#pragma once

#include <impact/types.hpp>

#include <cstdint>
#include <vector>

namespace impact {

/// Law F for synthetic trader trading frequencies (Algorithm 2 of 2503.18199).
enum class FreqDist {
  Homogeneous,  ///< f == f_0, so p_i = 1/N. Used for most figures in the paper.
  PowerLaw,     ///< P(f) ~ f^-alpha. Paper uses alpha = 2; support is unspecified.
};

/// Where a "run of consecutive same-sign trades" is consecutive.
/// The paper's Algorithm 1 sorts by (trader, timestamp) first, which implies
/// InTraderStream. See notes/method.md s8 Q2 - both are to be tested.
enum class RunScope {
  InTraderStream,  ///< consecutive within that trader's own ordered trades (literal reading)
  OnTape,          ///< consecutive on the tape, i.e. a run is broken by any other trader
};

/// How trader IDs are drawn. Algorithm 2 as printed is iid-with-replacement,
/// but the paper calls the mapping "sampling without replacement" and says
/// that feature is essential. See notes/method.md s8 Q1.
enum class SamplingMode {
  IidCategorical,  ///< literal Algorithm 2: one categorical draw per trade
  FixedQuota,      ///< each trader gets exactly round(p_i * n_trades) trades, shuffled
};

struct MappingParams {
  std::int32_t n_traders = 20;              ///< N
  FreqDist freq = FreqDist::Homogeneous;    ///< F
  double alpha = 2.0;                       ///< PowerLaw exponent
  double f_min = 1.0;                       ///< PowerLaw support, not given by the paper
  double f_max = 1.0e3;
  RunScope run_scope = RunScope::InTraderStream;
  SamplingMode sampling = SamplingMode::IidCategorical;
  bool redraw_each_day = true;              ///< new f_i and new IDs per session
  std::uint64_t seed = 0;
};

/// Algorithm 2: assign a synthetic trader ID to every trade, preserving the
/// true chronological order of the tape.
[[nodiscard]] std::vector<std::int32_t> assign_trader_ids(const Tape& tape,
                                                          const MappingParams& params);

/// Algorithm 1 steps 4-7: group trades into metaorders. Reads only ts/price/
/// qty/sign/day - never Trade::true_metaorder.
[[nodiscard]] std::vector<Metaorder> reconstruct(const Tape& tape,
                                                 const std::vector<std::int32_t>& trader_ids,
                                                 const MappingParams& params);

/// Ground-truth metaorders from Trade::true_metaorder. The oracle arm of the
/// validation study.
[[nodiscard]] std::vector<Metaorder> oracle_metaorders(const Tape& tape);

}  // namespace impact
