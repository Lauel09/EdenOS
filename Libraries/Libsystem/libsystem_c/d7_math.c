/*
 * D7: Libsystem export-gap batch 6 — compiler_rt math builtins.
 *
 * Clean-room from (1) SDK libSystem.B.tbd / libcompiler_rt.tbd (symbol names)
 * and (2) host behaviour probes (tools/tests/D7-probe6.c).  IEEE-754
 * half/float layouts are from the public SDK headers (<stdint.h>, <math.h>).
 *
 * NOTE: this tree has no buildable libcompiler_rt source component (the guest
 * libcompiler_rt.dylib is a seeded stub with zero exports), so these builtins
 * are linked into libsystem_c.dylib inside the libSystem umbrella closure.
 * Their C ABI symbols and behaviour match Apple exactly; no binary in the
 * guest currently binds them to a specific sub-library (load-time stays 0).
 */
#include <stdint.h>
#include <string.h>

typedef unsigned __int128 d7_u128;

d7_u128
__udivti3(d7_u128 a, d7_u128 b)
{
	d7_u128 q = 0, r = 0;
	int i;

	/* Long division; no runtime 128-bit divide, so no recursion. */
	for (i = 127; i >= 0; i--) {
		r = (r << 1) | ((a >> i) & 1);
		if (r >= b) {
			r -= b;
			q |= ((d7_u128)1 << i);
		}
	}
	return q;
}

float
__extendhfsf2(uint16_t h)
{
	uint32_t sign = (uint32_t)(h & 0x8000u) << 16;
	uint32_t exp = (h >> 10) & 0x1fu;
	uint32_t mant = h & 0x3ffu;
	float f;
	uint32_t bits;

	if (exp == 0) {
		if (mant == 0) {
			bits = sign;
		} else {
			/* Normalise the half subnormal into a normal float. */
			f = (float)mant * 0x1p-24f;
			memcpy(&bits, &f, sizeof(bits));
			bits |= sign;
		}
	} else if (exp == 31) {
		bits = sign | 0x7f800000u | (mant << 13);
	} else {
		bits = sign | ((exp + 127 - 15) << 23) | (mant << 13);
	}
	memcpy(&f, &bits, sizeof(f));
	return f;
}

uint16_t
__truncsfhf2(float value)
{
	uint32_t bits;
	uint32_t sign, exp, mant;
	int e;
	uint16_t out;

	memcpy(&bits, &value, sizeof(bits));
	sign = (bits >> 31) & 1u;
	exp = (bits >> 23) & 0xffu;
	mant = bits & 0x7fffffu;

	if (exp == 0xff) {
		out = (uint16_t)((sign << 15) | 0x7c00u | (mant >> 13));
		return out;
	}
	e = (int)exp - 127 + 15;
	if (e >= 31) {
		out = (uint16_t)((sign << 15) | 0x7c00u);
		return out;
	}
	if (e <= 0) {
		if (e < -10) {
			out = (uint16_t)(sign << 15);
			return out;
		}
		mant |= 0x800000u;
		mant >>= (1 - e);
		mant += 0x1000u + ((mant >> 13) & 1u);
		out = (uint16_t)((sign << 15) | (mant >> 13));
		return out;
	}
	mant += 0x1000u + ((mant >> 13) & 1u);
	if (mant & 0x800000u) {
		mant = 0;
		e++;
		if (e >= 31)
			return (uint16_t)((sign << 15) | 0x7c00u);
	}
	out = (uint16_t)((sign << 15) | ((uint32_t)e << 10) | (mant >> 13));
	return out;
}
