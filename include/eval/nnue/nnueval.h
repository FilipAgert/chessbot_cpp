#pragma once

#include "eval/eval.h"
#include "eval/nnue/accumulator_stack.h"
#include "eval/nnue/feature.h"
#include "eval/nnue/feature_transformer.h"
#include "eval/nnue/network_io.h"
#include "eval/nnue/nnue.h"
#include "move.h"
#include "piece.h"
#include <memory>
#include <stdexcept>

namespace Eval::NNUE {
class NNUEval : public Eval {
    /**
     * @brief We use type erasure to encapsualte a template NNUE into this class.
     *
     */
  public:
    template <typename NNUEType> static NNUEval create(NetworkReader &reader) {
        auto model = std::make_unique<Model<NNUEType>>();
        model->nnue.read(reader);
        return NNUEval(std::move(model));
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
            HashDelta delta;
        };
        struct StackEntry {
            Accumulator accumulator;
            bool computed; // later do 2 colors.
            FeatureDelta feature_delta;
        };
        NNUEType nnue;
        AccumulatorStack<StackEntry> acc_stack;

        void extract_features(const Move move, const HashDelta &delta, bool mover_is_white, FeatureDelta &fd) {
            uint8_t kingloc = 0, otherkingloc = 0; // FIXME: When its used.

            if (move.is_valid() && move.flag() != Move::MOVEFLAG_null_move) [[likely]] {
                fd.sub[fd.nsub++] = Feature{kingloc, delta.moved_piece.type(), mover_is_white, move.from()};
                if (delta.captured_piece != Piece::NONE)
                    fd.sub[fd.nsub++] = Feature{otherkingloc, delta.captured_piece.type(), !mover_is_white, delta.capture_sq};
                fd.add[fd.nadd++] = Feature{kingloc, delta.placed_piece.type(), mover_is_white, move.to()};
                if (delta.rook_piece != Piece::NONE) {
                    fd.sub[fd.nsub++] = Feature{kingloc, delta.rook_piece.type(), mover_is_white, delta.rook_from};
                    fd.add[fd.nadd++] = Feature{kingloc, delta.rook_piece.type(), mover_is_white, delta.rook_to};
                }
            }
        }

        int evaluate(const Board &board) override {
            // part 1: Update accumulator.
            int p = acc_stack.top_idx;
            const bool is_white_og = board.get_turn_color() == Color::WHITE;
            bool is_white = is_white_og;
            while (!acc_stack[p].computed && p > 0) {
                is_white = !is_white;
                p--;
            }
            if (p == 0 && !acc_stack[p].computed) [[unlikely]]
                throw std::runtime_error("root must be computed");

            // now we know acc_stack[p] is computed and we start from here.
            // start at p + 1 since ply p is comptued.
            for (p++; p <= acc_stack.top_idx; p++, is_white = !is_white) {
                // copy weights from last acc
                acc_stack[p].accumulator = acc_stack[p - 1].accumulator;
                nnue.feature_transformer.update(acc_stack[p - 1].accumulator, acc_stack[p].accumulator, acc_stack[p].feature_delta);
                acc_stack[p].computed = true;
            }
#ifndef NDEBUG
            Accumulator v;
            nnue.feature_transformer.refresh(v, board);
            assert(acc_stack.top().accumulator == v);
#endif
            // part 2: all accumulators updated. evaluate.
            auto out = nnue.evaluate(acc_stack.top().accumulator, is_white_og);
            if constexpr (NNUEType::WHITE_RELATIVE) {
                return is_white_og ? static_cast<int>(out) : -static_cast<int>(out);
            } else {
                return static_cast<int>(out);
            }
        }

        void push_move(const HashDelta &delta, Move move, const Board &board) override {
            auto &entry = acc_stack.push(); // uninitiialized.
            entry.computed = false;
            // == Black since searcher already did do_move on the board. so color was flipped.
            entry.feature_delta.nsub = entry.feature_delta.nadd = 0;
            extract_features(std::move(move), delta, board.get_turn_color() == Color::BLACK, entry.feature_delta);

            // prefetch features!
        }

        void pop_move(Move move, const Board &board) override { acc_stack.pop(); }
        void init(Board &board) override {
            acc_stack.reset();
            auto &top = acc_stack.push();
            nnue.feature_transformer.refresh(top.accumulator, board);
            top.computed = true;
        }

        void reset() override { acc_stack.reset(); }
    };

    explicit NNUEval(std::unique_ptr<Concept> &&impl) : impl(std::move(impl)) {}
    std::unique_ptr<Concept> impl;
};
} // namespace Eval::NNUE
