#pragma once

#include "eval/eval.h"
#include "eval/nnue/accumulator_stack.h"
#include "eval/nnue/feature.h"
#include "eval/nnue/network_io.h"
#include "eval/nnue/nnue.h"
#include <stdexcept>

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
        struct MoveDelta {
            Move move;
            const HashDelta delta;
        };
        struct StackEntry {
            Accumulator accumulator;
            bool computed; // later do 2 colors.
            MoveDelta delta;
        };
        NNUEType nnue;
        AccumulatorStack<StackEntry> acc_stack;

        void update(Accumulator &acc_old, Accumulator &acc_new, const MoveDelta delta, Board &board, bool mover_is_white) {
            // extract features from move.
            // from-piece is always removed
            uint8_t kingloc = 0; // TODO: add it when we need.
            uint8_t otherkingloc = 0;
            std::array<std::pair<Feature, int8_t>, 4> feats;
            int num_feats = 0;
            // supports nullmove.
            if (delta.move.is_valid()) {
                feats[num_feats++] = {Feature{kingloc, delta.delta.moved_piece, mover_is_white, delta.move.source}, -1};
                if (delta.delta.captured_piece) {
                    feats[num_feats++] = {Feature{otherkingloc, delta.delta.captured_piece, !mover_is_white, delta.delta.capture_sq}, -1};
                    // this covers EP capture.
                }
                feats[num_feats++] = {Feature{kingloc, delta.delta.placed_piece, mover_is_white, delta.move.target}, 1};

                // handle castling:
                if (delta.delta.rook_piece) { // castle activated
                    feats[num_feats++] = {Feature{kingloc, delta.delta.rook_piece, mover_is_white, delta.delta.rook_from}, -1};
                    feats[num_feats++] = {Feature{kingloc, delta.delta.rook_piece, mover_is_white, delta.delta.rook_to}, 1};
                }
            }
            nnue.feature_transformer.update(acc_old, acc_new, std::span(feats).first(num_feats));
        }

        int evaluate(const Board &board) override {
            int p = acc_stack.top_idx;
            bool is_white = board.get_turn_color();
            while (!acc_stack[p].computed && p > 0) {
                p--;
            }
            if (p == 0 && !acc_stack[p].computed)
                throw std::runtime_error("root must be computed");

            // now we know acc_stack[p] is computed and we start from here.
            // start at p + 1 since ply p is comptued.
            is_white = acc_stack.top_idx - p % 2 ? is_white : !is_white;
            for (p++; p <= acc_stack.top_idx; p++) {
                // copy weights from last acc
                is_white = !is_white;
                acc_stack[p].accumulator.output = acc_stack[p - 1].accumulator.output;
                update(acc_stack[p - 1].accumulator, acc_stack[p].accumulator, acc_stack[p].delta, is_white);
                acc_stack[p].computed = true;
            }
            // all accumulators updated. evaluate.
            auto out = nnue.evaluate(acc_stack.top());
            return static_cast<int>(out(0));
        }

        void push_move(const HashDelta &delta, Move move, const Board &board) override {
            auto &entry = acc_stack.push(); // uninitiialized.
            entry.computed = false;
            entry.move = move;
        }

        void pop_move(Move move, const Board &board) override { acc_stack.pop_back(); }

        void init(Board &board) override {
            acc_stack.reset();
            auto &top = acc_stack.push();
            nnue.feature_transformer.refresh(top.accumulator, board);
            top.computed[0] = true;
            top.computed[1] = true;
            top.needs_refresh[0] = false;
            top.needs_refresh[1] = false;
        }

        void reset() override { acc_stack.reset(); }
    };

    explicit NNUEval(std::unique_ptr<Concept> impl) : impl(std::move(impl)) {}
    std::unique_ptr<Concept> impl;
};
} // namespace Eval::NNUE