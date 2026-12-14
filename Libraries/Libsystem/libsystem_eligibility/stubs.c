/* SPDX-License-Identifier: MPL-2.0 */
/* libsystem_eligibility: C60 semantics from host probes (tools/tests/C60-probe.c). */
#include <stddef.h>

int load_eligibility_answers(void) { return 22; }
int os_eligibility_domain_for_name(const char *name) { (void)name; return 0; }
int os_eligibility_dump_sysdiagnose_data_to_dir(const char *dir) { (void)dir; return 54; }
int os_eligibility_force_domain_answer(int domain, int question, int answer) { (void)domain; (void)question; (void)answer; return 54; }
int os_eligibility_force_domain_set_answers(int domain, void *answers) { (void)domain; (void)answers; return 54; }
int os_eligibility_get_all_domain_answers(int domain, void **out) { (void)domain; (void)out; return 54; }
int os_eligibility_get_domain_answer(int domain, int question, const void *input, int *answer) { (void)domain; (void)question; (void)input; (void)answer; return 54; }
const char *os_eligibility_get_domain_notification_name(int domain) { return domain == 1 ? "com.apple.os-eligibility-domain.change.lotx" : NULL; }
int os_eligibility_get_internal_state(int domain, void **out) { (void)out; return domain <= 0 ? 22 : 54; }
int os_eligibility_get_state_dump(int domain, void **out) { (void)out; return domain <= 0 ? 22 : 54; }
int os_eligibility_precise_locations(int domain) { (void)domain; return 0; }
int os_eligibility_reset_all_domains(void) { return 54; }
int os_eligibility_reset_domain(int domain) { (void)domain; return 54; }
int os_eligibility_set_input(int domain, int question, const char *input) { (void)domain; (void)question; (void)input; return 54; }
int os_eligibility_set_test_mode(int mode) { (void)mode; return 54; }
