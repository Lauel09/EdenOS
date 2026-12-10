/* D7 batch-6 host/guest parity probe (compiler_rt math builtins). */
#include <stdio.h>
#include <stdint.h>
#include <string.h>

typedef unsigned __int128 d7_u128;
extern d7_u128 __udivti3(d7_u128, d7_u128);
extern float __extendhfsf2(uint16_t);
extern uint16_t __truncsfhf2(float);

int
main(void)
{
	d7_u128 q;
	float f;
	uint32_t bits;
	uint16_t hs[] = { 0x3c00, 0x0000, 0x8000, 0x7c00, 0x3555 };
	float fs[] = { 1.0f, 0.0f, -2.5f, 65504.0f };
	int i;

	setbuf(stdout, NULL);

	q = __udivti3(100, 7);
	printf("D7:udiv100_7=%llu rem=%llu\n", (unsigned long long)q,
	    (unsigned long long)(100 - q * 7));
	q = __udivti3((d7_u128)1 << 100, 3);
	printf("D7:udiv2p100_3=%llu\n", (unsigned long long)q);

	for (i = 0; i < 5; i++) {
		f = __extendhfsf2(hs[i]);
		memcpy(&bits, &f, sizeof(bits));
		printf("D7:extendh_%04x=%08x\n", hs[i], bits);
	}
	for (i = 0; i < 4; i++)
		printf("D7:truncf_%g=%04x\n", fs[i], __truncsfhf2(fs[i]));

	printf("D7:PROBE6-DONE\n");
	return 0;
}
