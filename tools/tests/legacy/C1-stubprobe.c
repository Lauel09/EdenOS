#include <stdio.h>
long os_map_32_count(void);
long os_set_32_ptr_count(void);
long nwi_state_get_generation(void);
long os_eligibility_get_domain_answer(void);
long libsecinit_fileoperation_save(void);
long symptom_send(void);
long _container_init(void);
long NEHelperGetPid(void);
int main(void) {
    long r = 0;
    r += os_map_32_count();
    r += os_set_32_ptr_count();
    r += nwi_state_get_generation();
    r += os_eligibility_get_domain_answer();
    r += libsecinit_fileoperation_save();
    r += symptom_send();
    r += _container_init();
    r += NEHelperGetPid();
    printf("C1STUB sum=%ld (expect 0 all-stub)\n", r);
    printf(r == 0 ? "C1STUB-PASS\n" : "C1STUB-FAIL\n");
    return r == 0 ? 0 : 1;
}
