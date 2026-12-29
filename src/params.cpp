// TekoEngine - params.cpp
//
// Copyright (C) 2026 sigmamarko
// SPDX-License-Identifier: GPL-3.0-or-later

#include "params.h"

namespace teko {

const ParamInfo ParamTable[] = {
#define TEKO_PARAM_INFO(name, n, g) {#name, P_##name, n, g},
    TEKO_EVAL_PARAMS(TEKO_PARAM_INFO)
#undef TEKO_PARAM_INFO
};

const int ParamTableSize = int(sizeof(ParamTable) / sizeof(ParamTable[0]));

// The values are kept in a separate file that tools/tune rewrites. The array
// is declared without a size here: if the file holds the wrong number of
// entries the definition conflicts with the declaration in params.h and the
// build fails.
Score Params[] = {
#include "params_values.inc"
};

}  // namespace teko
