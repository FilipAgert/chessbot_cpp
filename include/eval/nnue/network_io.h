#pragma once
#include <Eigen/Core>
#include <ostream>
#include <stdexcept>
namespace Eval::NNUE {

template <typename S> struct ScalarType {};

template <> struct ScalarType<double> {
    constexpr static std::string_view name = "DOUBLE";
    static bool convertable(std::string_view from) { return true; }
};
template <> struct ScalarType<float> {
    constexpr static std::string_view name = "FLOAT";
    static bool convertible(std::string_view from) {
        if (from == "DOUBLE")
            return false;
        return true;
    }
};

template <typename T> T convert(double value) {}

struct NetworkWriter {
    explicit NetworkWriter(std::ostream &stream);
    void header(std::string_view h) const;

    template <typename ValueType> void value(std::string_view name, ValueType v) const { stream << "% " << name << ' ' << '\n'; }

    template <typename Derived> void write_matrix(std::string_view name, Eigen::MatrixBase<Derived> &matrix) const {
        using Scalar = typename Derived::Scalar;

        stream << "% " << name << ' ' << matrix.rows() << ' ' << matrix.cols() << ' ' << ScalarType<Scalar>::name << "\n";
        for (int row = 0; row < matrix.rows(); ++row) {
            for (int col = 0; col < matrix.cols(); ++col) {
                stream << matrix(row, col) << '\n';
            }
        }
    }

  private:
    std::ostream &stream;
};

struct NetworkReader {

    explicit NetworkReader(std::istream &stream);
    void expect(std::string_view s) const;
    template <typename ValueType> void expect_value(std::string_view s, ValueType v) const;
    template <typename Derived> void read_matrix(std::string_view name, Eigen::MatrixBase<Derived> &matrix) const {
        std::string header, scalarname;

        int rows, cols;
        using Scalar = typename Derived::Scalar;

        if (!(stream >> header >> rows >> cols >> scalarname) || header != "%" + std::string(name)) {
            throw std::runtime_error("Unexpected matrix header");
        }
        if (!ScalarType<Scalar>::convertible(scalarname))
            throw std::runtime_error("Incompatible value types!");

        if (rows != matrix.rows() || cols != matrix.cols()) {
            throw std::runtime_error("Matrix dimensions do not match");
        }

        for (int row = 0; row < rows; ++row) {
            for (int col = 0; col < cols; ++col) {
                double value;
                if (!(stream >> value))
                    throw std::runtime_error("Failed to read matrix data");

                matrix.derived().coeffRef(row, col) = convert<Scalar>(scalarname, value);
            }
        }
    }

    template <typename ValueType> ValueType read_value(std::string_view name) const {
        std::string line;

        if (!std::getline(stream, line))
            throw std::runtime_error("Unexpected end of file");

        std::istringstream iss(line);

        std::string marker;
        std::string header;
        ValueType value;

        if (!(iss >> marker >> header >> value) || marker != "%" || header != name) {
            throw std::runtime_error("Invalid value header: " + std::string(name));
        }

        return value;
    }

  private:
    std::istream &stream;
};

} // namespace Eval::NNUE
