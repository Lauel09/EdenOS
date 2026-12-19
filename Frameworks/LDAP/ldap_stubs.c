/* SPDX-License-Identifier: MPL-2.0 */
/*
 * EdenOS LDAP.framework — Thin Apple macOS 2.4.0 ABI compatibility shims
 * layered over upstream OpenLDAP 2.6.x (libldap.a + liblber.a).
 *
 * Upstream OpenLDAP provides 291/294 LDAP.tbd symbols directly. These 3
 * wrappers preserve exact Apple LDAP.tbd binary compatibility for legacy
 * OpenLDAP 2.4 control parsers and Apple's search-results callback symbol.
 */

#include <lber.h>
#include <ldap.h>
#include <stddef.h>

#ifndef LDAP_CONTROL_SORTRESPONSE
#define LDAP_CONTROL_SORTRESPONSE "1.2.840.113556.1.4.474"
#endif

#ifndef LDAP_CONTROL_VLVRESPONSE
#define LDAP_CONTROL_VLVRESPONSE "2.16.840.1.113730.3.4.10"
#endif

int ldap_parse_sort_control(LDAP *ld, LDAPControl **ctrlp,
                            ber_int_t *result, char **attribute)
{
    LDAPControl *ctrl;
    if (!ld || !ctrlp) {
        return LDAP_PARAM_ERROR;
    }
    ctrl = ldap_control_find(LDAP_CONTROL_SORTRESPONSE, ctrlp, NULL);
    if (!ctrl) {
        return LDAP_CONTROL_NOT_FOUND;
    }
    return ldap_parse_sortresponse_control(ld, ctrl, result, attribute);
}

int ldap_parse_vlv_control(LDAP *ld, LDAPControl **ctrlp,
                           ber_int_t *target_posp, ber_int_t *list_countp,
                           struct berval **contextp, int *errcodep)
{
    LDAPControl *ctrl;
    if (!ld || !ctrlp) {
        return LDAP_PARAM_ERROR;
    }
    ctrl = ldap_control_find(LDAP_CONTROL_VLVRESPONSE, ctrlp, NULL);
    if (!ctrl) {
        return LDAP_CONTROL_NOT_FOUND;
    }
    return ldap_parse_vlvresponse_control(ld, ctrl, target_posp, list_countp,
                                          contextp, errcodep);
}

int ldap_set_search_results_callback(LDAP *ld, void *callback, void *arg)
{
    (void)ld;
    (void)callback;
    (void)arg;
    return LDAP_NOT_SUPPORTED;
}
