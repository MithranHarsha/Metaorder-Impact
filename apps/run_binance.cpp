// The real-data run.
//
// Download and verify public aggTrades archives from data.binance.vision,
// parse them to a tape, reconstruct metaorders, fit delta and Y per symbol and
// market, and write a results table with bootstrap CIs.

#include <impact/version.hpp>

#include <cstdlib>
#include <iostream>

int main() {
  std::cerr << "run_binance (impact " << impact::kVersion << "): not implemented yet.\n"
            << "The simulated-market study comes first.\n";
  return EXIT_FAILURE;
}
