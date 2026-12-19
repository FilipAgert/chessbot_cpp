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
            KeyDelta key_delta;
        };
        NNUEType nnue;
        AccumulatorStack<StackEntry> acc_stack;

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
            for (int q = p + 1; q <= acc_stack.top_idx; ++q)
                acc_stack[q].accumulator.template prefetch_write</*lines=*/2>();

            // now we know acc_stack[p] is computed and we start from here.
            // start at p + 1 since ply p is comptued.
            for (p++; p <= acc_stack.top_idx; p++, is_white = !is_white) {
                // copy weights from last acc
                acc_stack[p].accumulator = acc_stack[p - 1].accumulator;
                nnue.feature_transformer.update(acc_stack[p].accumulator, acc_stack[p].key_delta);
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
        KeyDelta extract_keys(const Move move, const HashDelta &delta, bool mover_is_white) {
            constexpr uint8_t kingloc = 0, otherkingloc = 0; // FIXME: when king buckets are used
            KeyDelta kd{};                                   // zero-init nsub/nadd
            if (!move.is_valid() || move.flag() == Move::MOVEFLAG_null_move) [[unlikely]]
                return kd;

            auto sub = [&](uint8_t king, auto type, bool white, auto sq) { kd.sub[kd.nsub++] = Accumulator::key(Feature{king, type, white, sq}); };
            auto add = [&](uint8_t king, auto type, bool white, auto sq) { kd.add[kd.nadd++] = Accumulator::key(Feature{king, type, white, sq}); };

            sub(kingloc, delta.moved_piece.type(), mover_is_white, move.from());
            if (delta.captured_piece != Piece::NONE)
                sub(otherkingloc, delta.captured_piece.type(), !mover_is_white, delta.capture_sq);
            add(kingloc, delta.placed_piece.type(), mover_is_white, move.to());
            if (delta.rook_piece != Piece::NONE) {
                sub(kingloc, delta.rook_piece.type(), mover_is_white, delta.rook_from);
                add(kingloc, delta.rook_piece.type(), mover_is_white, delta.rook_to);
            }
            return kd;
        }

        void push_move(const HashDelta &delta, Move move, const Board &board) override {
            auto &entry = acc_stack.push();
            entry.computed = false;
            // push_move runs after do_move, so the turn color is already flipped
            entry.key_delta = extract_keys(move, delta, board.get_turn_color() == Color::BLACK);
            nnue.feature_transformer.prefetch(entry.key_delta);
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
