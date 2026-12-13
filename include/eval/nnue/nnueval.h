#pragma once

#include "eval/eval.h"
#include "eval/nnue/accumulator_stack.h"
#include "eval/nnue/feature.h"
#include "eval/nnue/network_io.h"
#include "eval/nnue/nnue.h"
#include "move.h"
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
            MoveDelta delta;
        };
        NNUEType nnue;
        AccumulatorStack<StackEntry> acc_stack;

        void update(Accumulator &acc_old, Accumulator &acc_new, const MoveDelta delta, bool mover_is_white) {
            // extract features from move.
            // from-piece is always removed
            uint8_t kingloc = 0; // TODO: add it when we need.
            uint8_t otherkingloc = 0;
            std::array<std::pair<Feature, int8_t>, 4> feats;
            int num_feats = 0;
            // supports nullmove.
            if (delta.move.is_valid() && delta.move.flag != moveflag::MOVEFLAG_null_move) {
                feats[num_feats++] = {Feature{kingloc, Piece::get_type(delta.delta.moved_piece), mover_is_white, static_cast<uint8_t>(delta.move.source)}, -1};
                if (delta.delta.captured_piece) {
                    feats[num_feats++] = {Feature{otherkingloc, Piece::get_type(delta.delta.captured_piece), !mover_is_white, delta.delta.capture_sq}, -1};
                    // this covers EP capture.
                }
                feats[num_feats++] = {Feature{kingloc, Piece::get_type(delta.delta.placed_piece), mover_is_white, static_cast<uint8_t>(delta.move.target)}, 1};

                // handle castling:
                if (delta.delta.rook_piece) { // castle activated
                    feats[num_feats++] = {Feature{kingloc, Piece::get_type(delta.delta.rook_piece), mover_is_white, delta.delta.rook_from}, -1};
                    feats[num_feats++] = {Feature{kingloc, Piece::get_type(delta.delta.rook_piece), mover_is_white, delta.delta.rook_to}, 1};
                }
            }
            nnue.feature_transformer.update(acc_old, acc_new, std::span(feats).first(num_feats));
        }

        int evaluate(const Board &board) override {
            // part 1: Update accumulator.
            int p = acc_stack.top_idx;
            const bool is_white_og = board.get_turn_color() == pieces::white;
            bool is_white = is_white_og;
            while (!acc_stack[p].computed && p > 0) {
                is_white = !is_white;
                p--;
            }
            if (p == 0 && !acc_stack[p].computed)
                throw std::runtime_error("root must be computed");

            // now we know acc_stack[p] is computed and we start from here.
            // start at p + 1 since ply p is comptued.
            for (p++, is_white; p <= acc_stack.top_idx; p++, is_white = !is_white) {
                // copy weights from last acc
                acc_stack[p].accumulator = acc_stack[p - 1].accumulator;
                update(acc_stack[p - 1].accumulator, acc_stack[p].accumulator, acc_stack[p].delta, is_white);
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
            MoveDelta d{move, delta};
            entry.delta = d;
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
