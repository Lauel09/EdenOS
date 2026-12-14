/* SPDX-License-Identifier: MPL-2.0 */
/* libsystem_symptoms: C60 semantics from host probes (tools/tests/C60-probe.c). No symptomsd: objects are NULL. */
#include <stddef.h>

int _symptoms_daemon_fallback_initial_disposition(const char *name) { (void)name; return 0; }
int _symptoms_daemon_fallback_subseq_disposition(const char *name) { (void)name; return 0; }
int _symptoms_is_daemon_fallback_blacklisted(const char *name) { (void)name; return 0; }
int symptom_framework_init(const char *name) { (void)name; return 0; }
int symptom_framework_set_version(int version) { (void)version; return 0; }
void *symptom_new(void) { return NULL; }
int symptom_send(void *symptom) { (void)symptom; return -1; }
int symptom_send_immediate(void *symptom) { (void)symptom; return -1; }
int symptom_set_additional_qualifier(void *symptom, const char *qualifier) { (void)symptom; (void)qualifier; return -1; }
int symptom_set_qualifier(void *symptom, const char *qualifier) { (void)symptom; (void)qualifier; return -1; }
