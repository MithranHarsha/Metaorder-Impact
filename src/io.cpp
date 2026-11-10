#include <impact/io.hpp>

#include <ios>
#include <sstream>
#include <stdexcept>

namespace impact {

CsvWriter::CsvWriter(const std::string& path, const std::vector<std::string>& header)
    : out_(path), n_cols_(header.size()) {
  if (!out_) {
    throw std::runtime_error("CsvWriter: cannot open " + path);
  }
  if (n_cols_ == 0) {
    throw std::invalid_argument("CsvWriter: empty header");
  }
  out_.setf(std::ios::scientific);
  out_.precision(12);
  for (std::size_t i = 0; i < header.size(); ++i) {
    if (i != 0) {
      out_ << ',';
    }
    out_ << header[i];
  }
  out_ << '\n';
}

void CsvWriter::row(const std::vector<double>& values) {
  if (values.size() != n_cols_) {
    throw std::invalid_argument("CsvWriter: row has " + std::to_string(values.size()) +
                                " values, header has " + std::to_string(n_cols_));
  }
  for (std::size_t i = 0; i < values.size(); ++i) {
    if (i != 0) {
      out_ << ',';
    }
    out_ << values[i];
  }
  out_ << '\n';
  ++n_rows_;
}

void CsvWriter::flush() { out_.flush(); }

std::string json_escape(std::string_view s) {
  std::ostringstream os;
  for (const char c : s) {
    switch (c) {
      case '"': os << "\\\""; break;
      case '\\': os << "\\\\"; break;
      case '\n': os << "\\n"; break;
      case '\r': os << "\\r"; break;
      case '\t': os << "\\t"; break;
      default: os << c; break;
    }
  }
  return os.str();
}

}  // namespace impact
