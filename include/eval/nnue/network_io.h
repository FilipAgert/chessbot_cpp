#pragma once
#include <Eigen/Core>
namespace Eval::NNUE {

struct NetworkWriter {
    void header(std::string_view h) const;

    template <typename ValueType> void value(std::string_view name, ValueType v) const;

    template <typename Derived> void write_matrix(Eigen::MatrixBase<Derived> &x) const;
};

struct NetworkReader {
    void expect(std::string_view s) const;
    template <typename ValueType> void expect_value(std::string_view s, ValueType v) const;
    template <typename Derived> void read_matrix(Eigen::MatrixBase<Derived> &x) const;

    template <typename ValueType> ValueType read_value(std::string_view name) const;
};

} // namespace Eval::NNUE
