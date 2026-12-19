/* SPDX-License-Identifier: MPL-2.0 */
#ifndef _EDEN_COM_ERR_H_
#define _EDEN_COM_ERR_H_

#include <stdarg.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef long errcode_t;

const char *error_message(errcode_t code);
void com_err(const char *whoami, errcode_t code, const char *fmt, ...);
void com_err_va(const char *whoami, errcode_t code, const char *fmt, va_list ap);

#ifdef __cplusplus
}
#endif

#endif /* _EDEN_COM_ERR_H_ */
