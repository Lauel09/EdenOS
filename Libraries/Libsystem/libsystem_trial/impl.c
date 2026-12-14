/* SPDX-License-Identifier: MPL-2.0 */
/* libsystem_trial: SDK tbd exports the three _os_trial_*_impl symbols
 * (current 474); host dyld also exports MAX_FACTOR_STRING_LENGTH=2048 and
 * the version pair (double 474.0, @(#) string), all from host probe.
 * No Trial daemon is configured on either system, so has() is 0 and the
 * getters return their default verbatim (host probe arities: has 1-arg,
 * get_bool 3-arg, get_long 2-arg). */
double libsystem_trialVersionNumber = 474.0;
char libsystem_trialVersionString[] =
    "@(#)PROGRAM:libsystem_trial  PROJECT:trial-474\n";
int MAX_FACTOR_STRING_LENGTH = 2048;

int _os_trial_factor_has_impl(const char *search_string)
{
	(void)search_string;
	return 0;
}

int _os_trial_factor_get_bool_impl(const char *ns, const char *factor,
    int default_value)
{
	(void)ns;
	(void)factor;
	return default_value;
}

long _os_trial_factor_get_long_impl(const char *factor, long default_value)
{
	(void)factor;
	return default_value;
}
