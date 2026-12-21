/* SPDX-License-Identifier: MPL-2.0 */
#ifndef __LA_OBJECT_HEADER__
#define __LA_OBJECT_HEADER__

#include <vecLib/LinearAlgebra/base.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct la_s *la_object_t;

la_object_t la_retain(la_object_t object);
void        la_release(la_object_t object);
void        la_add_attributes(la_object_t object, la_attribute_t attributes);
void        la_remove_attributes(la_object_t object, la_attribute_t attributes);
la_status_t la_status(la_object_t object);

#ifdef __cplusplus
}
#endif

#endif /* __LA_OBJECT_HEADER__ */
