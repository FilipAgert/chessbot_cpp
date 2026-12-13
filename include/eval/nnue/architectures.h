#pragma once
#include "eval/nnue/accumulator.h"
#include "eval/nnue/feature_transformer.h"
#include "eval/nnue/layer.h"
#include "eval/nnue/network.h"
#include "eval/nnue/nnueval.h"
namespace Eval::NNUE {
namespace ReadWriteTestWork {
constexpr size_t L1_size = 64;
constexpr size_t L2_size = 32;
constexpr size_t L3_size = 32;
constexpr size_t OUTSIZE = 1;
using AccumulatorScalar = float;
using Acc = APSAcc<AccumulatorScalar, L1_size>;
using FT = FeatureTransformer<Acc, AccumulatorScalar>;
using ActScalar = float;    // clipped re lu clips to this.
using WeightScalar = float; // weights can be negative.
using AccScalar = float;    // dot products. need 2^32 since \sum 2^8*2^8 does not fit in 2^16.
using OutScalar = float;
using Layer0 = TransformLayer<L1_size, ClippedReLU, AccumulatorScalar, ActScalar>;
// template <int Nin, int Nout, typename PostOp, typename ScalarIn, typename ScalarWeight, typename ScalarOut, ScalarAcc>
using Layer1 = DenseLayer<L1_size, L2_size, ClippedReLU, ActScalar, WeightScalar, ActScalar, AccScalar>;
using Layer2 = DenseLayer<L2_size, L3_size, ClippedReLU, ActScalar, WeightScalar, ActScalar, AccScalar>;
using Layer3 = DenseLayer<L3_size, OUTSIZE, Identity, ActScalar, WeightScalar, OutScalar, AccScalar>;
using Hidden = Network<Layer0, Layer1, Layer2, Layer3>;
constexpr int internal_units_to_centipawns = 32;
using Net = NNUE<FT, Hidden, internal_units_to_centipawns>;
constexpr size_t num_params = Net::num_params;
}; // namespace ReadWriteTestWork
namespace Network1 {
// A small network to test training and debugs the net.
constexpr size_t L1_size = 64;
constexpr size_t L2_size = 32;
constexpr size_t L3_size = 32;
constexpr size_t OUTSIZE = 1;
using AccumulatorScalar = int16_t;
using Acc = APSAcc<AccumulatorScalar, L1_size>;
using FT = FeatureTransformer<Acc, AccumulatorScalar>;
using ActScalar = uint8_t;   // clipped re lu clips to this.
using WeightScalar = int8_t; // weights can be negative.
using AccScalar = int32_t;   // dot products. need 2^32 since \sum 2^8*2^8 does not fit in 2^16.
using OutScalar = int;
using Layer0 = TransformLayer<L1_size, ClippedReLU, AccumulatorScalar, ActScalar>;
// template <int Nin, int Nout, typename PostOp, typename ScalarIn, typename ScalarWeight, typename ScalarOut, ScalarAcc>
using Layer1 = DenseLayer<L1_size, L2_size, ClippedReLU, ActScalar, WeightScalar, ActScalar, AccScalar>;
using Layer2 = DenseLayer<L2_size, L3_size, ClippedReLU, ActScalar, WeightScalar, ActScalar, AccScalar>;
using Layer3 = DenseLayer<L3_size, OUTSIZE, Identity, ActScalar, WeightScalar, OutScalar, AccScalar>;
using Hidden = Network<Layer0, Layer1, Layer2, Layer3>;
constexpr int internal_units_to_centipawns = 32;
using Net = NNUE<FT, Hidden, internal_units_to_centipawns>;
constexpr size_t num_params = Net::num_params;

} // namespace Network1
namespace Network_0B_16_1 {
// A small network to test training and debugs the net.
constexpr size_t L1_size = 16;
constexpr size_t OUTSIZE = 1;
using AccumulatorScalar = int16_t;
using Acc = APSAcc<AccumulatorScalar, L1_size>;
using FT = FeatureTransformer<Acc, AccumulatorScalar>;
using ActScalar = uint8_t;   // clipped re lu clips to this.
using WeightScalar = int8_t; // weights can be negative.
using AccScalar = int32_t;   // dot products. need 2^32 since \sum 2^8*2^8 does not fit in 2^16.
using OutScalar = int;
using OutWeightScalar = int16_t;
using Layer0 = TransformLayer<L1_size, ClippedReLU, AccumulatorScalar, ActScalar>;
// template <int Nin, int Nout, typename PostOp, typename ScalarIn, typename ScalarWeight, typename ScalarOut, ScalarAcc>
using Layer1 = DenseLayer<L1_size, OUTSIZE, Identity, ActScalar, OutWeightScalar, OutScalar, AccScalar, false>;
using Hidden = Network<Layer0, Layer1>;
constexpr int internal_units_to_centipawns = 400;
using Net = NNUE<FT, Hidden, internal_units_to_centipawns>;
constexpr size_t num_params = Net::num_params;
} // namespace Network_0B_16_1
namespace Network_0B_512_1 {
// A small network to test training and debugs the net.
constexpr size_t L1_size = 512;
constexpr size_t OUTSIZE = 1;
using AccumulatorScalar = int16_t;
using Acc = APSAcc<AccumulatorScalar, L1_size>;
using FT = FeatureTransformer<Acc, AccumulatorScalar>;
using ActScalar = uint8_t;   // clipped re lu clips to this.
using WeightScalar = int8_t; // weights can be negative.
using AccScalar = int32_t;   // dot products. need 2^32 since \sum 2^8*2^8 does not fit in 2^16.
using OutScalar = int;
using OutWeightScalar = int16_t;
using Layer0 = TransformLayer<L1_size, ClippedReLU, AccumulatorScalar, ActScalar>;
// template <int Nin, int Nout, typename PostOp, typename ScalarIn, typename ScalarWeight, typename ScalarOut, ScalarAcc>
using Layer1 = DenseLayer<L1_size, OUTSIZE, Identity, ActScalar, OutWeightScalar, OutScalar, AccScalar, false>;
using Hidden = Network<Layer0, Layer1>;
constexpr int internal_units_to_centipawns = 400;
using Net = NNUE<FT, Hidden, internal_units_to_centipawns>;
constexpr size_t num_params = Net::num_params;
} // namespace Network_0B_512_1
namespace Network_0B_32_1 {
// A small network to test training and debugs the net.
constexpr size_t L1_size = 32;
constexpr size_t OUTSIZE = 1;
using AccumulatorScalar = int16_t;
using Acc = APSAcc<AccumulatorScalar, L1_size>;
using FT = FeatureTransformer<Acc, AccumulatorScalar>;
using ActScalar = uint8_t;   // clipped re lu clips to this.
using WeightScalar = int8_t; // weights can be negative.
using AccScalar = int32_t;   // dot products. need 2^32 since \sum 2^8*2^8 does not fit in 2^16.
using OutScalar = int;
using OutWeightScalar = int16_t;
using Layer0 = TransformLayer<L1_size, ClippedReLU, AccumulatorScalar, ActScalar>;
// template <int Nin, int Nout, typename PostOp, typename ScalarIn, typename ScalarWeight, typename ScalarOut, ScalarAcc>
using Layer1 = DenseLayer<L1_size, OUTSIZE, Identity, ActScalar, OutWeightScalar, OutScalar, AccScalar, false>;
using Hidden = Network<Layer0, Layer1>;
constexpr int internal_units_to_centipawns = 400;
using Net = NNUE<FT, Hidden, internal_units_to_centipawns>;
constexpr size_t num_params = Net::num_params;
} // namespace Network_0B_32_1
} // namespace Eval::NNUE
