/* SPDX-License-Identifier: MPL-2.0 */
#ifndef __LA_LINEAR_SYSTEMS_HEADER__
#define __LA_LINEAR_SYSTEMS_HEADER__

#include <vecLib/LinearAlgebra/object.h>

#ifdef __cplusplus
extern "C" {
#endif

la_object_t la_solve(la_object_t matrix_system, la_object_t obj_rhs);

#ifdef __cplusplus
}
#endif

#endif /* __LA_LINEAR_SYSTEMS_HEADER__ */
