#pragma once

#include "preprocessor.h"

namespace mslc {

// <metal_simdgroup_matrix>: when the source names simdgroup_matrix, simdgroup_float8x8, simdgroup_half8x8,
// simdgroup_bfloat8x8 or make_filled_simdgroup_matrix, puts the library's own MSL source in front of it and rewrites
// simdgroup_matrix<T, 8, 8> to the alias it names. A source that names none of them is left as it is.
void addSimdgroupMatrixLibrary(PreprocessedSource& source);

}
