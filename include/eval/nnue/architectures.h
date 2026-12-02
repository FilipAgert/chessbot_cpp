#pragma once
#include "eval/nnue/accumulator.h"
#include "eval/nnue/feature_transformer.h"
#include "eval/nnue/layer.h"
#include "eval/nnue/network.h"
#include "eval/nnue/nnueval.h"
namespace Eval::NNUE {
namespace Network1 {
constexpr size_t L1_size = 128;
constexpr size_t L2_size = 32;
constexpr size_t L3_size = 32;
constexpr size_t OUTSIZE = 1;
using AccumulatorScalar = int16_t;
using Acc = APSAcc<AccumulatorScalar, L1_size>;
using FT = FeatureTransformer<Acc, AccumulatorScalar>;
using WeightScalar = int8_t;
using AccScalar = int32_t; // dot products. need 2^32 since \sum 2^8*2^8 does not fit in 2^16.
using OutScalar = int;
using Layer0 = TransformLayer<L1_size, ClippedReLU, AccumulatorScalar, WeightScalar>;
// template <int Nin, int Nout, typename PostOp, typename ScalarIn, typename ScalarWeight, typename ScalarOut, ScalarAcc>
using Layer1 = DenseLayer<L1_size, L2_size, ClippedReLU, WeightScalar, WeightScalar, WeightScalar, AccScalar>;
using Layer2 = DenseLayer<L2_size, L3_size, ClippedReLU, WeightScalar, WeightScalar, WeightScalar, AccScalar>;
using Layer3 = DenseLayer<L3_size, OUTSIZE, Identity, WeightScalar, WeightScalar, OutScalar, AccScalar>;
using Hidden = Network<Layer0, Layer1, Layer2, Layer3>;
using Net = NNUE<FT, Hidden>;
constexpr size_t num_params = Net::num_params;

} // namespace Network1
} // namespace Eval::NNUE