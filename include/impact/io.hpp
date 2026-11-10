#pragma once

#include <fstream>
#include <string>
#include <string_view>
#include <vector>

namespace impact {

/// Minimal streaming CSV writer. Every figure in this project is produced by a
/// script reading one of these files: the C++ side writes numbers, the Python
/// side only draws them.
class CsvWriter {
 public:
  CsvWriter(const std::string& path, const std::vector<std::string>& header);

  /// Write one record. Throws std::invalid_argument on a column-count mismatch.
  void row(const std::vector<double>& values);

  void flush();
  [[nodiscard]] std::size_t columns() const { return n_cols_; }
  [[nodiscard]] std::size_t rows_written() const { return n_rows_; }

 private:
  std::ofstream out_;
  std::size_t n_cols_ = 0;
  std::size_t n_rows_ = 0;
};

/// Escape a string for a JSON scalar. Results tables are written as JSON so
/// that parameters travel with the numbers.
[[nodiscard]] std::string json_escape(std::string_view s);

}  // namespace impact
