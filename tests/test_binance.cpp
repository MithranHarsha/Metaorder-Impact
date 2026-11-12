// The real-data layer: URLs, schema sniffing, timestamp units and parsing.
//
// None of this needs the network. The parsing tests run against fixtures
// written to a temporary directory, including one taken verbatim from a real
// BTCUSDT archive, so a change in the exchange's format shows up as a failing
// test rather than as a silently wrong tape.

#include <impact/data/binance.hpp>

#include <gtest/gtest.h>

#include <algorithm>

#include <filesystem>
#include <fstream>
#include <string>

namespace {

std::filesystem::path write_fixture(const std::string& name, const std::string& contents) {
  const auto dir = std::filesystem::temp_directory_path() / "impact_binance_tests";
  std::filesystem::create_directories(dir);
  const auto path = dir / name;
  std::ofstream out(path);
  out << contents;
  out.close();
  return path;
}

TEST(BinanceUrl, BuildsTheDailyArchivePath) {
  impact::data::DownloadSpec spot;
  spot.market = impact::data::Market::Spot;
  spot.symbol = "BTCUSDT";
  spot.date = "2026-11-01";
  EXPECT_EQ(impact::data::archive_url(spot),
            "https://data.binance.vision/data/spot/daily/aggTrades/BTCUSDT/"
            "BTCUSDT-aggTrades-2026-11-01.zip");

  impact::data::DownloadSpec futures = spot;
  futures.market = impact::data::Market::UsdMFutures;
  futures.symbol = "ethusdt";  // case is normalised; the archive paths are upper case
  EXPECT_EQ(impact::data::archive_url(futures),
            "https://data.binance.vision/data/futures/um/daily/aggTrades/ETHUSDT/"
            "ETHUSDT-aggTrades-2026-11-01.zip");
}

TEST(BinanceUrl, RejectsAMalformedDate) {
  impact::data::DownloadSpec spec;
  spec.symbol = "BTCUSDT";
  for (const char* date : {"2026-11-1", "20261101", "2026/11/01", "", "not-a-date"}) {
    spec.date = date;
    EXPECT_THROW(static_cast<void>(impact::data::archive_url(spec)), std::invalid_argument)
        << "date '" << date << "' should not have produced a URL";
  }
}

TEST(BinanceTime, ReadsTheUnitOffTheMagnitude) {
  // Binance switched spot aggTrades from milliseconds to microseconds during
  // 2025, so the unit cannot be assumed from the market alone.
  EXPECT_EQ(impact::data::detect_time_unit(1700000000000LL),
            impact::data::TimeUnit::Milliseconds);
  EXPECT_EQ(impact::data::detect_time_unit(1793491200447286LL),
            impact::data::TimeUnit::Microseconds);
  EXPECT_EQ(impact::data::detect_time_unit(1793491200447286000LL),
            impact::data::TimeUnit::Nanoseconds);
}

TEST(BinanceTime, RejectsSomethingThatIsNotATimestamp) {
  EXPECT_THROW(static_cast<void>(impact::data::detect_time_unit(0)), std::invalid_argument);
  EXPECT_THROW(static_cast<void>(impact::data::detect_time_unit(-1)), std::invalid_argument);
  // A trade id in the timestamp column would otherwise be read as a date.
  EXPECT_THROW(static_cast<void>(impact::data::detect_time_unit(4103800764LL)),
               std::invalid_argument);
}

// Verbatim from BTCUSDT-aggTrades-2026-11-01.csv: headerless, microseconds,
// "True"/"False" booleans.
constexpr const char* kSpotRows =
    "4103800764,77582.02000000,0.00105000,6809266910,6809266910,1793491200447286,True,True\n"
    "4103800765,77582.02000000,0.00217000,6809266911,6809266911,1793491200452197,True,True\n"
    "4103800766,77582.03000000,0.01000000,6809266912,6809266912,1793491201000000,False,True\n";

TEST(BinanceSchema, SniffsAHeaderlessSpotFile) {
  const auto path = write_fixture("spot.csv", kSpotRows);
  const auto schema = impact::data::sniff_schema(path);
  EXPECT_FALSE(schema.has_header);
  EXPECT_EQ(schema.time_unit, impact::data::TimeUnit::Microseconds);
}

TEST(BinanceSchema, SniffsAHeaderedFuturesFile) {
  const auto path = write_fixture(
      "futures.csv",
      "agg_trade_id,price,quantity,first_trade_id,last_trade_id,transact_time,is_buyer_maker\n"
      "100,2500.10,1.5,1,1,1700000000000,true\n"
      "101,2500.20,2.0,2,2,1700000001000,false\n");
  const auto schema = impact::data::sniff_schema(path);
  EXPECT_TRUE(schema.has_header);
  EXPECT_EQ(schema.time_unit, impact::data::TimeUnit::Milliseconds);
}

TEST(BinanceParse, ReadsPricesSizesAndTheAggressorSide) {
  const auto path = write_fixture("parse.csv", kSpotRows);
  const auto schema = impact::data::sniff_schema(path);
  const auto tape = impact::data::load_agg_trades(path, schema, 3,
                                                  impact::data::AggTradeMerge::KeepRaw);

  ASSERT_EQ(tape.size(), 3u);
  EXPECT_DOUBLE_EQ(tape[0].price, 77582.02);
  EXPECT_DOUBLE_EQ(tape[0].qty, 0.00105);
  EXPECT_EQ(tape[0].day, 3);
  EXPECT_EQ(tape[0].true_metaorder, impact::kNoMetaorder)
      << "real data has no labels, which is the whole reason the method exists";
  // is_buyer_maker true means the buyer was passive, so the taker sold.
  EXPECT_EQ(tape[0].sign, -1);
  EXPECT_EQ(tape[2].sign, 1);
  // Microseconds in, nanoseconds out.
  EXPECT_EQ(tape[0].ts_ns, 1793491200447286LL * 1000);
}

TEST(BinanceParse, MergesOneTakerSweepingSeveralLevels) {
  // Two prints at one timestamp on one side are one market order that walked
  // the book; three separate timestamps are three orders.
  const auto path = write_fixture(
      "merge.csv",
      "1,100.0,1.0,1,1,1700000000000,False,True\n"
      "2,101.0,2.0,2,2,1700000000000,False,True\n"
      "3,100.5,4.0,3,3,1700000000000,True,True\n"
      "4,100.4,8.0,4,4,1700000001000,False,True\n");
  const auto schema = impact::data::sniff_schema(path);

  const auto raw =
      impact::data::load_agg_trades(path, schema, 0, impact::data::AggTradeMerge::KeepRaw);
  EXPECT_EQ(raw.size(), 4u);

  const auto merged = impact::data::load_agg_trades(
      path, schema, 0, impact::data::AggTradeMerge::MergeSameTimestampSameSide);
  ASSERT_EQ(merged.size(), 3u) << "the two same-side prints at one timestamp are one order";
  EXPECT_DOUBLE_EQ(merged[0].qty, 3.0);
  EXPECT_DOUBLE_EQ(merged[0].price, 101.0) << "the merged print sits where the book ended up";
  EXPECT_EQ(merged[0].sign, 1);
  // The opposite side at the same timestamp is a different order and is kept.
  EXPECT_EQ(merged[1].sign, -1);
  EXPECT_DOUBLE_EQ(merged[1].qty, 4.0);
  EXPECT_DOUBLE_EQ(merged[2].qty, 8.0);

  double raw_volume = 0.0;
  double merged_volume = 0.0;
  for (const auto& t : raw) {
    raw_volume += t.qty;
  }
  for (const auto& t : merged) {
    merged_volume += t.qty;
  }
  EXPECT_DOUBLE_EQ(raw_volume, merged_volume) << "merging must not create or destroy volume";
}

TEST(BinanceParse, SkipsJunkRowsRatherThanGuessing) {
  const auto path = write_fixture(
      "junk.csv",
      "1,100.0,1.0,1,1,1700000000000,False,True\n"
      "2,,2.0,2,2,1700000001000,False,True\n"
      "3,101.0,0,3,3,1700000002000,False,True\n"
      "4,-5.0,1.0,4,4,1700000003000,False,True\n"
      "5,102.0,1.0,5,5,1700000004000,False,True\n");
  impact::data::Schema schema;
  const auto tape =
      impact::data::load_agg_trades(path, schema, 0, impact::data::AggTradeMerge::KeepRaw);
  EXPECT_EQ(tape.size(), 2u) << "a blank price, a zero size and a negative price are all junk";
}

TEST(BinanceParse, RefusesAFileWithNothingUsableInIt) {
  const auto path = write_fixture("empty.csv", "1,,,1,1,,,\n");
  impact::data::Schema schema;
  EXPECT_THROW(static_cast<void>(impact::data::load_agg_trades(
                   path, schema, 0, impact::data::AggTradeMerge::KeepRaw)),
               std::runtime_error);
}

TEST(BinanceParse, SortsByTime) {
  const auto path = write_fixture(
      "unsorted.csv",
      "1,100.0,1.0,1,1,1700000002000,False,True\n"
      "2,101.0,1.0,2,2,1700000000000,False,True\n"
      "3,102.0,1.0,3,3,1700000001000,False,True\n");
  impact::data::Schema schema;
  const auto tape =
      impact::data::load_agg_trades(path, schema, 0, impact::data::AggTradeMerge::KeepRaw);
  ASSERT_EQ(tape.size(), 3u);
  EXPECT_TRUE(std::is_sorted(tape.begin(), tape.end(),
                             [](const impact::Trade& a, const impact::Trade& b) {
                               return a.ts_ns < b.ts_ns;
                             }));
}

}  // namespace
