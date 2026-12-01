#pragma once

#include "eval/eval.h"
#include "eval/nnue/accumulator_stack.h"
#include "eval/nnue/network_io.h"
#include "eval/nnue/nnue.h"

namespace Eval::NNUE {
class NNUEval : public Eval {
  public:
    // Factory or constructor selecting the concrete NNUE type at runtime
    template <typename NNUEType> static std::unique_ptr<NNUEval> create(NetworkReader &reader) {
        auto model = std::make_unique<Model<NNUEType>>();
        model->nnue.read(reader);
        return std::unique_ptr<NNUEval>(new NNUEval(std::move(model)));
    }

    int evaluate(const Board &board) override { return impl->evaluate(board); }
    void push_move(const HashDelta &delta, Move move, const Board &board) override { impl->push_move(delta, move, board); }
    void pop_move(Move move, const Board &board) override { impl->pop_move(move, board); }
    void init(Board &board) override { impl->init(board); }
    void reset() override { impl->reset(); }

  private:
    struct Concept {
        virtual ~Concept() = default;
        virtual int evaluate(const Board &board) = 0;
        virtual void push_move(const HashDelta &delta, Move move, const Board &board) = 0;
        virtual void pop_move(Move move, const Board &board) = 0;
        virtual void init(Board &board) = 0;
        virtual void reset() = 0;
    };

    template <typename NNUEType> struct Model final : Concept {
        using Accumulator = typename NNUEType::FeatureTransformer::Accumulator;

        NNUEType nnue;
        AccumulatorStack<Accumulator> acc_stack;

        int evaluate(const Board &board) override {
            // 1. Ensure acc_stack.back() is computed/refreshed if using lazy updates
            // 2. Call nnue.evaluate(acc_stack.back()) and convert to centipawns
            auto out = nnue.evaluate(acc_stack.back());
            return static_cast<int>(out(0));
        }

        void push_move(const HashDelta &delta, Move move, const Board &board) override {
            // Push new Accumulator onto acc_stack and update/refresh from previous top
        }

        void pop_move(Move move, const Board &board) override { acc_stack.pop_back(); }

        void init(Board &board) override { nnue.feature_transformer.refresh(acc_stack.stack[0], board); }

        void reset() override { acc_stack.clear(); }
    };

    explicit NNUEval(std::unique_ptr<Concept> impl) : impl(std::move(impl)) {}
    std::unique_ptr<Concept> impl;
};
} // namespace Eval::NNUE