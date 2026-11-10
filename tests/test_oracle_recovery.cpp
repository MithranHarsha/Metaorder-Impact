#include <impact/estimate.hpp>
#include <impact/measure.hpp>
#include <impact/reconstruct.hpp>
#include <impact/sim/propagator.hpp>

#include <gtest/gtest.h>

#include <cstdint>
#include <vector>

namespace {

using impact::bootstrap_by_day;
using impact::day_stats;
using impact::Fit;
using impact::FitConfig;
using impact::MeasureFilters;
using impact::measure;
using impact::Observation;
using impact::oracle_metaorders;
using impact::Tape;

struct OracleFit {
  double by_volume = 0.0;  ///< x = Q / V_D, the square-root law's own variable
  double by_count = 0.0;   ///< x = n / trades_D
  std::int64_t n_obs = 0;
};

OracleFit fit_oracle(const double beta, const double vol_log_sd) {
  impact::sim::PropagatorParams p;
  p.beta = beta;
  p.psi = 0.0;
  p.vol_log_sd = vol_log_sd;
  p.n_days = 6;
  p.seconds_per_day = 86400.0;
  p.seed = 7;

  const Tape tape = impact::sim::simulate(p);
  const auto days = day_stats(tape);
  const auto obs = measure(oracle_metaorders(tape), days, MeasureFilters{});

  std::vector<Observation> by_count = obs;
  for (auto& o : by_count) {
    o.x = static_cast<double>(o.n_children) /
          static_cast<double>(days[static_cast<std::size_t>(o.day)].n_trades);
  }

  FitConfig cfg;
  cfg.n_bins = 20;
  cfg.n_boot = 0;  // point estimates only: these assertions are about bias, not width
  const Fit vol = bootstrap_by_day(obs, cfg);
  const Fit cnt = bootstrap_by_day(by_count, cfg);
  return {vol.delta, cnt.delta, vol.n_obs};
}

// The premise of the whole validation study is that the true exponent can be
// moved. If a full tape's oracle exponent sat near one value whatever the
// kernel did - which is a real possibility, since superposed correlated
// metaorders can generate square-root impact on their own - then there would be
// no ground truth to recover and no study. It moves, monotonically, over better
// than a factor of two.
TEST(OracleRecovery, TrueExponentIsTunableByTheKernel) {
  const auto low = fit_oracle(0.3, 0.0);
  const auto mid = fit_oracle(0.5, 0.0);
  const auto high = fit_oracle(0.7, 0.0);

  ASSERT_GT(low.n_obs, 5000);
  EXPECT_GT(low.by_count, mid.by_count);
  EXPECT_GT(mid.by_count, high.by_count);
  EXPECT_GT(low.by_count - high.by_count, 0.25) << "the range has to be wide enough to resolve";

  // Each sits below 1 - beta, by a margin that shrinks as beta grows. The
  // closed form is the asymptote in n, and the Pareto child count puts most
  // metaorders at small n where the local slope is still shallower than that.
  for (const auto& [beta, got] : {std::pair{0.3, low.by_count}, std::pair{0.5, mid.by_count},
                                  std::pair{0.7, high.by_count}}) {
    const double asymptote = 1.0 - beta;
    EXPECT_LT(got, asymptote) << "beta = " << beta;
    EXPECT_GT(got, asymptote - 0.12) << "beta = " << beta << ": drifted too far below 1-beta";
  }
}

// With equal volumes, Q is exactly proportional to the child count, so the two
// size variables are the same variable and the fits must coincide.
TEST(OracleRecovery, WithEqualVolumesSizeAndCountAgree) {
  const auto f = fit_oracle(0.5, 0.0);
  EXPECT_NEAR(f.by_volume, f.by_count, 0.01);
}

// Sign-only impact (psi = 0) depends on how many child orders went through, not
// on how big they were. Dispersing the volumes therefore scatters a metaorder
// along the Q/V axis without moving its impact at all - textbook errors in
// variables - and the fitted exponent is attenuated towards zero. Roughly
// halved here, which is large enough to swamp the difference between a
// square-root law and anything else.
//
// Consequence for the study: the oracle exponent has to be MEASURED on each
// tape under the same size variable and the same fit range as the
// reconstruction, never assumed to be 1 - beta. See notes/findings.md.
TEST(OracleRecovery, VolumeDispersionAttenuatesTheFittedExponent) {
  const auto equal = fit_oracle(0.5, 0.0);
  const auto dispersed = fit_oracle(0.5, 1.0);

  // The count-based fit is untouched by volume dispersion: same impacts, same
  // child counts.
  EXPECT_NEAR(dispersed.by_count, equal.by_count, 0.02);

  // The volume-based fit is not.
  EXPECT_LT(dispersed.by_volume, 0.75 * dispersed.by_count)
      << "expected strong attenuation: got " << dispersed.by_volume << " against "
      << dispersed.by_count;
  EXPECT_GT(dispersed.by_volume, 0.0);
}

}  // namespace
