/* SPDX-License-Identifier: MPL-2.0 */
/* libsystem_trial: SDK tbd exports the three _os_trial_*_impl symbols
 * (current 474); host dyld also exports MAX_FACTOR_STRING_LENGTH=2048 and
 * the version pair (double 474.0, @(#) string). Host-probe behavior with
 * no configured Trial daemon (tools/tests/C69-probe.c): has() is 0, the
 * getters return their default verbatim, except _os_trial_factor_get_long_impl
 * returns 0 when strlen(search_prefix) >= MAX_FACTOR_STRING_LENGTH.
 * NULL arguments abort with the host-observed assertion text below.
 * Configured-daemon factor values are INFO_NEEDED (Docs/compat/C69.md). */
#include <stddef.h>
#include <string.h>

#include "../eden_unimpl.h"

extern void __assert_rtn(const char *, const char *, int, const char *);

double libsystem_trialVersionNumber = 474.0;
char libsystem_trialVersionString[] =
    "@(#)PROGRAM:libsystem_trial  PROJECT:trial-474\n";
int MAX_FACTOR_STRING_LENGTH = 2048;

int _os_trial_factor_has_impl(const char *search_string)
{
	if (search_string == NULL)
		__assert_rtn("_os_trial_factor_has_impl",
		    "trial_factor_private.c", 128, "search_string");
	EDEN_UNIMPL_LOG("libsystem_trial", _os_trial_factor_has_impl);
	return 0;
}

int _os_trial_factor_get_bool_impl(const char *search_true,
    const char *search_false, int default_value)
{
	if (search_true == NULL)
		__assert_rtn("_os_trial_factor_get_bool_impl",
		    "trial_factor_private.c", 23, "search_true");
	if (search_false == NULL)
		__assert_rtn("_os_trial_factor_get_bool_impl",
		    "trial_factor_private.c", 24, "search_false");
	EDEN_UNIMPL_LOG("libsystem_trial", _os_trial_factor_get_bool_impl);
	return default_value;
}

long _os_trial_factor_get_long_impl(const char *search_prefix,
    long default_value)
{
	if (search_prefix == NULL)
		__assert_rtn("_os_trial_factor_get_long_impl",
		    "trial_factor_private.c", 77, "search_prefix");
	EDEN_UNIMPL_LOG("libsystem_trial", _os_trial_factor_get_long_impl);
	if (strlen(search_prefix) >= (size_t)MAX_FACTOR_STRING_LENGTH)
		return 0;
	return default_value;
}
