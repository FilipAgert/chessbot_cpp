#pragma once
#include <Eigen/Core>
#include <string>
namespace Eval::NNUE {

struct NetworkWriter {
    void header(std::string h) const;

    template <typename ValueType> void value(std::string name, ValueType v) const;

    template <typename Derived> void write_matrix(Eigen::MatrixBase<Derived> &x) const;
};

struct NetworkReader {
    void expect(std::string s) const;
    template <typename Derived> void read_matrix(Eigen::MatrixBase<Derived> &x) const;

    template <typename ValueType> ValueType read_value(std::string name) const;
};

} // namespace Eval::NNUE
