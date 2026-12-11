#pragma once
#include "utils/str.h"
#include <Eigen/Core>
#include <iomanip>
#include <ostream>
#include <sstream>
#include <stdexcept>
namespace Eval::NNUE {
template <typename T> constexpr std::string_view scalar_type_name() {
    if constexpr (std::is_same_v<T, double>)
        return "DOUBLE";
    else if constexpr (std::is_same_v<T, float>)
        return "FLOAT";
    else if constexpr (std::is_same_v<T, int8_t>)
        return "INT8";
    else if constexpr (std::is_same_v<T, uint8_t>)
        return "UINT8";
    else if constexpr (std::is_same_v<T, int16_t>)
        return "INT16";
    else if constexpr (std::is_same_v<T, int32_t>)
        return "INT32";
    else if constexpr (std::is_same_v<T, int64_t>)
        return "INT64";
    else
        static_assert(sizeof(T) == 0, "Unsupported scalar type");
}
struct NetworkWriter {
    explicit NetworkWriter(std::ostream &stream);
    void header(std::string_view h) const;

    template <typename ValueType> void value(std::string_view name, ValueType v) const { stream << name << ' ' << v << '\n'; }

    template <typename Derived> void write_matrix(std::string_view name, const Eigen::MatrixBase<Derived> &matrix) const {
        using Scalar = typename Derived::Scalar;

        stream << name << ' ' << matrix.rows() << ' ' << matrix.cols() << ' ' << scalar_type_name<Scalar>() << "\n";

        if constexpr (!std::is_integral_v<Scalar>) {
            stream << std::setprecision(std::numeric_limits<Scalar>::max_digits10);
        }

        for (int row = 0; row < matrix.rows(); ++row) {
            for (int col = 0; col < matrix.cols(); ++col) {
                if constexpr (std::is_integral_v<Scalar>) {
                    stream << static_cast<int64_t>(matrix(row, col)) << '\n';
                } else {
                    stream << matrix(row, col) << '\n';
                }
            }
        }
    }

  private:
    std::ostream &stream;
};
struct NetworkReader {
    explicit NetworkReader(std::istream &stream);

    void expect(std::string_view s) const {
        std::string line = next_line();
        if (line != s) {
            throw std::runtime_error("Expected '" + std::string(s) + "' but got '" + line + "'");
        }
    }

    template <typename ValueType> void expect_value(std::string_view expected_header, ValueType expected_val) const {
        ValueType actual = read_value<ValueType>(expected_header);
        if (actual != expected_val) {
            std::ostringstream oss;
            oss << "Did not receive the expected value for " << expected_header << ", expected: " << expected_val << " but got: " << actual;
            throw std::runtime_error(oss.str());
        }
    }

    template <typename ValueType> std::optional<ValueType> try_read_value(std::string_view name) const {
        std::streampos pre = stream.tellg();
        std::string line = next_line();
        std::istringstream iss(line);

        std::string header;
        ValueType value;
        if (!(iss >> header >> value) || header != name) {
            stream.clear();
            stream.seekg(pre);
            return std::nullopt;
        }
        return std::make_optional(value);
    }
    template <typename ValueType> ValueType read_value(std::string_view name) const {
        std::string line = next_line();
        std::istringstream iss(line);

        std::string header;
        ValueType value;
        if (!(iss >> header >> value) || header != name) {
            throw std::runtime_error("Invalid value header for '" + std::string(name) + "' in line: '" + line + "'");
        }
        return value;
    }
    template <typename Derived> void read_matrix(std::string_view name, Eigen::MatrixBase<Derived> &matrix, double scale = 1.0) const {
        std::string header_line = next_line();
        std::istringstream hss(header_line);

        std::string header, scalarname;
        int rows, cols;
        using Scalar = typename Derived::Scalar;

        if (!(hss >> header >> rows >> cols >> scalarname) || header != name) {
            throw std::runtime_error("Unexpected matrix header: '" + header_line + "'");
        }
        constexpr bool dyn_rows = (Derived::RowsAtCompileTime == Eigen::Dynamic);
        constexpr bool dyn_cols = (Derived::ColsAtCompileTime == Eigen::Dynamic);
        constexpr bool is_plain = std::is_base_of_v<Eigen::PlainObjectBase<Derived>, Derived>;
        if constexpr (dyn_rows && dyn_cols && is_plain) {
            matrix.derived().resize(rows, cols);
        } else if constexpr (dyn_rows && !dyn_cols && is_plain) {
            if (cols != matrix.cols()) {
                throw std::runtime_error("Matrix column count does not match");
            }
            matrix.derived().resize(rows, Eigen::NoChange);
        } else if constexpr (!dyn_rows && dyn_cols && is_plain) {
            if (rows != matrix.rows()) {
                throw std::runtime_error("Matrix row count does not match");
            }
            matrix.derived().resize(Eigen::NoChange, cols);
        } else {
            if (rows != matrix.rows() || cols != matrix.cols()) {
                throw std::runtime_error("Matrix dimensions do not match");
            }
        }

        const bool file_is_float = (scalarname == "FLOAT" || scalarname == "DOUBLE");
        if (!file_is_float && scalarname != scalar_type_name<Scalar>()) {
            throw std::runtime_error("Incompatible pre-quantized matrix scalar type");
        }

        const double effective_scale = file_is_float ? scale : 1.0;
        constexpr double lo = std::is_integral_v<Scalar> ? static_cast<double>(std::numeric_limits<Scalar>::min()) : 0.0;
        constexpr double hi = std::is_integral_v<Scalar> ? static_cast<double>(std::numeric_limits<Scalar>::max()) : 0.0;

        for (int row = 0; row < rows; ++row) {
            for (int col = 0; col < cols; ++col) {
                double value;
                if (!(stream >> value)) {
                    throw std::runtime_error("Failed to read matrix data");
                }

                const double scaled = value * effective_scale;
                if constexpr (std::is_integral_v<Scalar>) {
                    if (!file_is_float && (scaled < lo || scaled > hi || std::trunc(scaled) != scaled)) {
                        throw std::runtime_error("Integer value out of range for target scalar");
                    }
                    matrix.derived().coeffRef(row, col) = static_cast<Scalar>(std::clamp(std::round(scaled), lo, hi));
                } else {
                    matrix.derived().coeffRef(row, col) = static_cast<Scalar>(scaled);
                }
            }
        }
        // Consume trailing whitespace/newline after the last number so next_line() doesn't read an empty line
        stream >> std::ws;
    }

  private:
    std::string next_line() const {
        std::string line;
        while (std::getline(stream, line)) {
            const auto first = line.find_first_not_of(" \t\r\n");
            if (first == std::string::npos || line[first] == '%') {
                continue; // Skip empty lines and '%' comment lines
            }
            const auto last = line.find_last_not_of(" \t\r\n");
            return line.substr(first, last - first + 1);
        }
        throw std::runtime_error("Unexpected end of file");
    }

    std::istream &stream;
};

} // namespace Eval::NNUE
