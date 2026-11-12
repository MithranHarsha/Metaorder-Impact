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

/// Turn a set of child trade indices into a Metaorder, applying the price,
/// duration and participation conventions that every arm of the study must
/// share.
///
/// Every grouping method in this project goes through here, including the
/// oracle. That is deliberate: a difference in where p_s is read, or in how
/// the participation rate is defined, would show up in a comparison as a bias
/// that is really a convention mismatch, and this is the one place such a
/// difference could hide.
///
/// Returns false, leaving `out` untouched, when the group is unusable: the
/// price just before the first child and the price standing after the last one
/// both have to exist on the tape, so a run that opens or closes the tape is
/// dropped. `children` must be ascending tape indices.
[[nodiscard]] bool finalise_metaorder(const Tape& tape, const Children& children,
                                      std::int64_t id, Metaorder* out);

/// Algorithm 1 steps 4-7: group trades into metaorders. Reads only ts/price/
/// qty/sign/day - never Trade::true_metaorder.
///
/// `children`, when given, is filled with each returned metaorder's own child
/// trade indices, which the execution-profile and decay measurements need and
/// cannot recover from the endpoints alone.
[[nodiscard]] std::vector<Metaorder> reconstruct(const Tape& tape,
                                                 const std::vector<std::int32_t>& trader_ids,
                                                 const MappingParams& params,
                                                 ChildIndices* children = nullptr);

/// Ground-truth metaorders from Trade::true_metaorder. The oracle arm of the
/// validation study.
[[nodiscard]] std::vector<Metaorder> oracle_metaorders(const Tape& tape,
                                                       ChildIndices* children = nullptr);

/// The identity shuffle of Maitrier, Loeper, Kanazawa & Bouchaud
/// (2502.16246 s4.2), adapted to a tape whose true owners are known.
///
/// Every trade already has an owner: a planted metaorder, or itself if it came
/// from a noise trader. Those owner labels are permuted within each session, so
/// the number of owners and the distribution of trades per owner are exactly
/// the ones the market really had - only who did what is destroyed. Feeding the
/// result to reconstruct() then groups runs of same-signed trades per shuffled
/// owner, which is what their test does.
///
/// The point of having it next to Algorithm 2 is that this has NO free N. If
/// the exponent survives the shuffle but not Algorithm 2, the damage comes from
/// inventing identities and from the number invented. If it fails here too, it
/// comes from grouping anonymous flow at all - and their paper reports, from a
/// plot and without a fitted exponent, that it survives.
///
/// `n_labels` receives the number of distinct owners, which is what
/// MappingParams::n_traders must be set to before calling reconstruct().
[[nodiscard]] std::vector<std::int32_t> shuffled_true_labels(const Tape& tape,
                                                             std::uint64_t seed,
                                                             std::int32_t* n_labels);

}  // namespace impact
