#include <impact/data/binance.hpp>
#include <impact/estimate.hpp>
#include <impact/io.hpp>
#include <impact/measure.hpp>
#include <impact/reconstruct.hpp>
#include <impact/sim/propagator.hpp>
#include <impact/types.hpp>
#include <impact/version.hpp>

#include <gtest/gtest.h>

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <string>

namespace {

TEST(Smoke, VersionIsSet) { EXPECT_FALSE(impact::kVersion.empty()); }

// The sign convention is the one place a silent error would invert every
// result in the project, so it is pinned by a test from the start.
TEST(Types, ImpactIsMeasuredInTheDirectionOfTrading) {
  impact::Metaorder buy;
  buy.sign = 1;
  buy.log_p_start = 0.0;
  buy.log_p_end = 0.01;
  EXPECT_DOUBLE_EQ(buy.impact(), 0.01) << "a buy into a rising price has positive impact";

  impact::Metaorder sell;
  sell.sign = -1;
  sell.log_p_start = 0.0;
  sell.log_p_end = -0.01;
  EXPECT_DOUBLE_EQ(sell.impact(), 0.01) << "a sell into a falling price also has positive impact";

  impact::Metaorder adverse;
  adverse.sign = 1;
  adverse.log_p_start = 0.0;
  adverse.log_p_end = -0.01;
  EXPECT_DOUBLE_EQ(adverse.impact(), -0.01) << "a buy into a falling price has negative impact";
}

TEST(Types, TrueLabelDefaultsToAbsent) {
  const impact::Trade t;
  EXPECT_EQ(t.true_metaorder, impact::kNoMetaorder)
      << "a trade off a real tape must not look labelled";
}

TEST(Io, CsvWriterRoundTrip) {
  const std::filesystem::path path =
      std::filesystem::temp_directory_path() / "impact_csv_smoke.csv";
  {
    impact::CsvWriter w(path.string(), {"x", "y"});
    w.row({1.0, 2.0});
    w.row({3.5, -4.25});
    EXPECT_EQ(w.columns(), 2u);
    EXPECT_EQ(w.rows_written(), 2u);
    w.flush();
  }

  std::ifstream in(path);
  ASSERT_TRUE(in.good());
  std::string header;
  std::getline(in, header);
  EXPECT_EQ(header, "x,y");

  int lines = 0;
  for (std::string line; std::getline(in, line);) {
    ++lines;
  }
  EXPECT_EQ(lines, 2);
  in.close();
  std::filesystem::remove(path);
}

TEST(Io, CsvWriterRejectsWrongColumnCount) {
  const std::filesystem::path path =
      std::filesystem::temp_directory_path() / "impact_csv_badcols.csv";
  impact::CsvWriter w(path.string(), {"a", "b", "c"});
  EXPECT_THROW(w.row({1.0, 2.0}), std::invalid_argument);
  std::filesystem::remove(path);
}

TEST(Io, JsonEscape) {
  EXPECT_EQ(impact::json_escape(R"(a"b\c)"), R"(a\"b\\c)");
  EXPECT_EQ(impact::json_escape("line\nbreak"), "line\\nbreak");
}

// What is still stubbed fails loudly rather than returning plausible zeros.
// Entries come off this list as each piece lands.
TEST(Unimplemented, StubsThrow) {
  // static_cast<void> discards the [[nodiscard]] result; the throw is the point.
  EXPECT_THROW(static_cast<void>(impact::data::detect_time_unit(1700000000000)),
               std::logic_error);
}

// A profile measurement needs the child-index list that built the metaorders,
// and saying so is better than silently measuring nothing.
TEST(Profiles, RejectMismatchedChildren) {
  const impact::Tape tape;
  const std::vector<impact::Metaorder> one(1);
  const impact::ChildIndices none;
  const std::vector<impact::DayStats> days;
  EXPECT_THROW(static_cast<void>(impact::execution_profile(tape, one, none, days, {})),
               std::invalid_argument);
  EXPECT_THROW(static_cast<void>(impact::decay_profile(tape, one, none, days, {})),
               std::invalid_argument);
}

// Defaults are part of the method, not arbitrary: they come from the paper.
// See notes/method.md s4.
TEST(Defaults, MatchThePaper) {
  const impact::MappingParams m;
  EXPECT_EQ(m.n_traders, 20) << "paper's Figures 2-4 use N = 20";
  EXPECT_EQ(m.freq, impact::FreqDist::Homogeneous) << "most of the paper's figures";
  EXPECT_DOUBLE_EQ(m.alpha, 2.0) << "the only power-law exponent shown";

  const impact::MeasureFilters f;
  EXPECT_EQ(f.min_children, 2) << "Algorithm 1 returns metaorders with >1 child order";

  const impact::sim::PropagatorParams p;
  EXPECT_DOUBLE_EQ(p.psi, 0.0) << "the primary arm is sign-only impact; run_psi covers psi = 1";

  const impact::FitConfig fit;
  EXPECT_EQ(fit.estimator, impact::Estimator::BinnedLogLog)
      << "the default has to be the published recipe, so the comparison is against it";
}

}  // namespace
