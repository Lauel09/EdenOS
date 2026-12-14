# libsystem_m: FreeBSD msun (BSD/lib/msun) plus macOS entry points
# (apple_libm.c).  The previous math.c defined each function as
# __builtin_<name>(), which clang lowers to a call to <name> itself: 126
# functions recursed until the stack overflowed (pow() in Foundation, D12).
SUBDIR =
MK_WERROR = no
LIB = system_m
MSUN = ${.CURDIR}/../../../BSD/lib/msun
.if "${TARGET_ARCH}" == "arm64" || "${TARGET_ARCH}" == "aarch64"
MSUN_INCS = -I${MSUN}/src -I${MSUN}/aarch64
MSUN_PATHS = ${MSUN}/src ${MSUN}/aarch64 ${MSUN}/bsdsrc
.else
MSUN_INCS = -I${MSUN}/src -I${MSUN}/ld80 -I${MSUN}/x86 -I${MSUN}/amd64
MSUN_PATHS = ${MSUN}/src ${MSUN}/ld80 ${MSUN}/x86 ${MSUN}/amd64 ${MSUN}/bsdsrc
.endif
.PATH: ${MSUN_PATHS}

SRCS = b_tgamma.c \
	e_acos.c \
	e_acosf.c \
	e_acosh.c \
	e_acoshf.c \
	e_asin.c \
	e_asinf.c \
	e_atan2.c \
	e_atan2f.c \
	e_atanh.c \
	e_atanhf.c \
	e_cosh.c \
	e_coshf.c \
	e_exp.c \
	e_expf.c \
	e_fmod.c \
	e_fmodf.c \
	e_gamma.c \
	e_gamma_r.c \
	e_gammaf.c \
	e_gammaf_r.c \
	e_hypot.c \
	e_hypotf.c \
	e_j0.c \
	e_j0f.c \
	e_j1.c \
	e_j1f.c \
	e_jn.c \
	e_jnf.c \
	e_lgamma.c \
	e_lgamma_r.c \
	e_lgammaf.c \
	e_lgammaf_r.c \
	e_log.c \
	e_log10.c \
	e_log10f.c \
	e_log2.c \
	e_log2f.c \
	e_logf.c \
	e_pow.c \
	e_powf.c \
	e_rem_pio2.c \
	e_rem_pio2f.c \
	e_remainder.c \
	e_remainderf.c \
	e_scalb.c \
	e_scalbf.c \
	e_sinh.c \
	e_sinhf.c \
	e_sqrt.c \
	e_sqrtf.c \
	fenv.c \
	k_cos.c \
	k_cosf.c \
	k_exp.c \
	k_expf.c \
	k_rem_pio2.c \
	k_sin.c \
	k_sinf.c \
	k_tan.c \
	k_tanf.c \
	s_asinh.c \
	s_asinhf.c \
	s_atan.c \
	s_atanf.c \
	s_carg.c \
	s_cargf.c \
	s_cargl.c \
	s_cbrt.c \
	s_cbrtf.c \
	s_ceil.c \
	s_ceilf.c \
	s_clog.c \
	s_clogf.c \
	s_copysign.c \
	s_copysignf.c \
	s_cos.c \
	s_cosf.c \
	s_csqrt.c \
	s_csqrtf.c \
	s_erf.c \
	s_erff.c \
	s_exp2.c \
	s_exp2f.c \
	s_expm1.c \
	s_expm1f.c \
	s_fabsf.c \
	s_fdim.c \
	s_finite.c \
	s_finitef.c \
	s_floor.c \
	s_floorf.c \
	s_fma.c \
	s_fmaf.c \
	s_fmax.c \
	s_fmaxf.c \
	s_fmin.c \
	s_fminf.c \
	s_frexp.c \
	s_frexpf.c \
	s_ilogb.c \
	s_ilogbf.c \
	s_ilogbl.c \
	s_isfinite.c \
	s_isnan.c \
	s_isnormal.c \
	s_llrint.c \
	s_llrintf.c \
	s_llround.c \
	s_llroundf.c \
	s_llroundl.c \
	s_log1p.c \
	s_log1pf.c \
	s_logb.c \
	s_logbf.c \
	s_lrint.c \
	s_lrintf.c \
	s_lround.c \
	s_lroundf.c \
	s_lroundl.c \
	s_modff.c \
	s_nan.c \
	s_nearbyint.c \
	s_nextafter.c \
	s_nextafterf.c \
	s_nexttowardf.c \
	s_remquo.c \
	s_remquof.c \
	s_rint.c \
	s_rintf.c \
	s_round.c \
	s_roundf.c \
	s_scalbln.c \
	s_scalbn.c \
	s_scalbnf.c \
	s_signbit.c \
	s_signgam.c \
	s_significand.c \
	s_significandf.c \
	s_sin.c \
	s_sincos.c \
	s_sincosf.c \
	s_sinf.c \
	s_tan.c \
	s_tanf.c \
	s_tanh.c \
	s_tanhf.c \
	s_tgammaf.c \
	s_trunc.c \
	s_truncf.c \
	w_cabs.c \
	w_cabsf.c \
	w_drem.c \
	w_dremf.c \
	s_cospi.c \
	s_cospif.c \
	s_sinpi.c \
	s_sinpif.c \
	s_tanpi.c \
	s_tanpif.c \
	s_copysignl.c \
	s_fabsl.c \
	s_llrintl.c \
	s_lrintl.c \
	s_modfl.c \
	b_tgammal.c \
	catrigl.c \
	e_acoshl.c \
	e_acosl.c \
	e_asinl.c \
	e_atan2l.c \
	e_atanhl.c \
	e_coshl.c \
	e_fmodl.c \
	e_hypotl.c \
	e_lgammal.c \
	e_lgammal_r.c \
	e_powl.c \
	e_remainderl.c \
	e_sinhl.c \
	e_sqrtl.c \
	invtrig.c \
	k_cosl.c \
	k_sinl.c \
	k_tanl.c \
	s_asinhl.c \
	s_atanl.c \
	s_cbrtl.c \
	s_ceill.c \
	s_cexpl.c \
	s_clogl.c \
	s_cosl.c \
	s_cospil.c \
	s_cprojl.c \
	s_csqrtl.c \
	s_erfl.c \
	s_exp2l.c \
	s_expl.c \
	s_floorl.c \
	s_fmal.c \
	s_fmaxl.c \
	s_fminl.c \
	s_frexpl.c \
	s_logbl.c \
	s_logl.c \
	s_nanl.c \
	s_nextafterl.c \
	s_nexttoward.c \
	s_remquol.c \
	s_rintl.c \
	s_roundl.c \
	s_scalbnl.c \
	s_sinl.c \
	s_sincosl.c \
	s_sinpil.c \
	s_tanhl.c \
	s_tanl.c \
	s_tanpil.c \
	s_truncl.c \
	w_cabsl.c \
	catrig.c \
	catrigf.c \
	s_ccosh.c \
	s_ccoshf.c \
	s_cexp.c \
	s_cexpf.c \
	s_cimag.c \
	s_cimagf.c \
	s_cimagl.c \
	s_conj.c \
	s_conjf.c \
	s_conjl.c \
	s_cpow.c \
	s_cpowf.c \
	s_cpowl.c \
	s_cproj.c \
	s_cprojf.c \
	s_creal.c \
	s_crealf.c \
	s_creall.c \
	s_csinh.c \
	s_csinhf.c \
	s_ctanh.c \
	s_ctanhf.c \
	s_modf.c apple_libm.c apple_fenv.c c53_libm.c c61_libm.c c85_libm.c

.if "${TARGET_ARCH}" == "arm64" || "${TARGET_ARCH}" == "aarch64"
# Darwin arm64 long double is double: drop ld80/ld128 *l sources and the
# classification sources with quad bit unions; apple_ld_alias.c provides
# the *l symbols as aliases of the double functions (macOS arm64 ABI).
SRCS := ${SRCS:Ncatrigl.c:Ne_acoshl.c:Ne_acosl.c:Ne_asinl.c:Ne_atan2l.c:Ne_atanhl.c:Ne_coshl.c:Ne_fmodl.c:Ne_hypotl.c:Ne_lgammal.c:Ne_lgammal_r.c:Ne_powl.c:Ne_remainderl.c:Ne_sinhl.c:Ne_sqrtl.c:Ninvtrig.c:Nk_cosl.c:Nk_sinl.c:Nk_tanl.c:Ns_asinhl.c:Ns_atanl.c:Ns_cargl.c:Ns_cbrtl.c:Ns_ceill.c:Ns_cexpl.c:Ns_cimagl.c:Ns_clogl.c:Ns_conjl.c:Ns_copysignl.c:Ns_cosl.c:Ns_cospil.c:Ns_cprojl.c:Ns_cpowl.c:Ns_creall.c:Ns_csqrtl.c:Ns_erfl.c:Ns_exp2l.c:Ns_expl.c:Ns_fabsl.c:Ns_floorl.c:Ns_fmal.c:Ns_fmaxl.c:Ns_fminl.c:Ns_frexpl.c:Ns_ilogbl.c:Ns_llrintl.c:Ns_logbl.c:Ns_logl.c:Ns_lrintl.c:Ns_modfl.c:Ns_nanl.c:Ns_nextafterl.c:Ns_nexttoward.c:Ns_nexttowardf.c:Ns_remquol.c:Ns_rintl.c:Ns_roundl.c:Ns_scalbnl.c:Ns_lroundl.c:Ns_llroundl.c:Ns_sinl.c:Ns_sincosl.c:Ns_sinpil.c:Ns_tanhl.c:Ns_tanl.c:Ns_tanpil.c:Ns_truncl.c:Nw_cabsl.c:Nb_tgammal.c:Ns_isfinite.c:Ns_isnan.c:Ns_isnormal.c:Ns_signbit.c}
SRCS := ${SRCS:Ne_sqrt.c:Ns_ceil.c:Ns_floor.c:Ns_trunc.c:Ns_round.c:Ns_ceilf.c:Ns_floorf.c:Ns_truncf.c:Ns_roundf.c:Ns_fmax.c:Ns_fmin.c:Ns_fmaxf.c:Ns_fminf.c:Ns_nearbyint.c:Ns_nearbyintf.c}
SRCS += apple_ld_alias.c
CFLAGS.e_fmod.c = -Dfmod=___c61_fmod_impl -DC61_NO_ALIASES
CFLAGS.e_fmodf.c = -Dfmodf=___c61_fmodf_impl -DC61_NO_ALIASES
CFLAGS.e_lgamma.c = -Dlgamma=___c61_lgamma_impl -DC61_NO_ALIASES
CFLAGS.e_lgamma_r.c = -Dlgamma_r=___c61_lgamma_r_impl -DC61_NO_ALIASES
CFLAGS.e_lgammaf.c = -Dlgammaf=___c61_lgammaf_impl -DC61_NO_ALIASES
CFLAGS.e_lgammaf_r.c = -Dlgammaf_r=___c61_lgammaf_r_impl -DC61_NO_ALIASES
CFLAGS.s_exp2.c = -Dexp2=___c61_exp2_impl -DC61_NO_ALIASES
CFLAGS.e_hypot.c = -Dhypot=___c61_hypot_impl -DC61_NO_ALIASES
CFLAGS.e_hypotf.c = -Dhypotf=___c61_hypotf_impl -DC61_NO_ALIASES
CFLAGS.s_tan.c = -Dtan=___c61_tan_impl -DC61_NO_ALIASES
CFLAGS.e_cosh.c = -Dcosh=___c61_cosh_impl -DC61_NO_ALIASES
CFLAGS.e_coshf.c = -Dcoshf=___c61_coshf_impl -DC61_NO_ALIASES
CFLAGS.s_ilogb.c = -Dilogb=___c61_ilogb_impl -DC61_NO_ALIASES
CFLAGS.s_ilogbf.c = -Dilogbf=___c61_ilogbf_impl -DC61_NO_ALIASES
CFLAGS.s_remquo.c = -Dremquo=___c61_remquo_impl -DC61_NO_ALIASES
CFLAGS.s_remquof.c = -Dremquof=___c61_remquof_impl -DC61_NO_ALIASES
CFLAGS.e_pow.c = -Dpow=___c61_pow_impl -DC61_NO_ALIASES
CFLAGS.e_powf.c = -Dpowf=___c61_powf_impl -DC61_NO_ALIASES
CFLAGS.s_cbrt.c = -Dcbrt=___c61_cbrt_impl -DC61_NO_ALIASES
CFLAGS.s_cbrtf.c = -Dcbrtf=___c61_cbrtf_impl -DC61_NO_ALIASES
CFLAGS.s_sinpi.c = -Dsinpi=___c61_sinpi_impl -DC61_NO_ALIASES
CFLAGS.s_cospi.c = -Dcospi=___c61_cospi_impl -DC61_NO_ALIASES
CFLAGS.s_tanpi.c = -Dtanpi=___c61_tanpi_impl -DC61_NO_ALIASES
CFLAGS.s_sinpif.c = -Dsinpif=___c61_sinpif_impl -DC61_NO_ALIASES
CFLAGS.s_cospif.c = -Dcospif=___c61_cospif_impl -DC61_NO_ALIASES
CFLAGS.s_tanpif.c = -Dtanpif=___c61_tanpif_impl -DC61_NO_ALIASES
CFLAGS.s_modf.c = -Dmodf=___c61_modf_impl -DC61_NO_ALIASES
CFLAGS.s_modff.c = -Dmodff=___c61_modff_impl -DC61_NO_ALIASES
CFLAGS.s_atanf.c = -Datanf=___c61_atanf_impl -DC61_NO_ALIASES
CFLAGS.e_atan2f.c = -Datan2f=___c61_atan2f_impl -DC61_NO_ALIASES
CFLAGS.s_expm1.c = -Dexpm1=___c61_expm1_impl -DC61_NO_ALIASES
CFLAGS.s_expm1f.c = -Dexpm1f=___c61_expm1f_impl -DC61_NO_ALIASES
CFLAGS.s_fdim.c = -Dfdim=___c61_fdim_impl -Dfdimf=___c61_fdimf_impl -Dfdiml=___c85_fdiml_impl -DC61_NO_ALIASES
CFLAGS.e_remainderf.c = -Dremainderf=___c61_remainderf_impl -DC61_NO_ALIASES
CFLAGS.s_tgammaf.c = -Dtgammaf=___c61_tgammaf_impl -DC61_NO_ALIASES
CFLAGS.e_scalb.c = -Dscalb=___c85_scalb_impl -DC85_NO_ALIASES
CFLAGS.e_j0.c = -Dy0=___c85_y0_impl -DC85_NO_ALIASES
CFLAGS.e_j1.c = -Dy1=___c85_y1_impl -DC85_NO_ALIASES
CFLAGS.e_jn.c = -Dyn=___c85_yn_impl -DC85_NO_ALIASES
CFLAGS.b_tgamma.c = -Dtgamma=___c85_tgamma_impl -DC85_NO_ALIASES
CFLAGS.s_llrint.c = -Dllrint=___c85_llrint_impl -DC85_NO_ALIASES
CFLAGS.s_lrint.c = -Dlrint=___c85_lrint_impl -DC85_NO_ALIASES
CFLAGS.s_llround.c = -Dllround=___c85_llround_impl -DC85_NO_ALIASES
CFLAGS.s_lround.c = -Dlround=___c85_lround_impl -DC85_NO_ALIASES
CFLAGS.s_llrintf.c = -Dllrintf=___c85_llrintf_impl -DC85_NO_ALIASES
CFLAGS.s_lrintf.c = -Dlrintf=___c85_lrintf_impl -DC85_NO_ALIASES
CFLAGS.s_llroundf.c = -Dllroundf=___c85_llroundf_impl -DC85_NO_ALIASES
CFLAGS.s_lroundf.c = -Dlroundf=___c85_lroundf_impl -DC85_NO_ALIASES
CFLAGS.s_csqrt.c = -Dcsqrt=___c85_csqrt_impl -DC85_NO_ALIASES
CFLAGS.s_nextafter.c = -Dnextafter=___c85_nextafter_impl -DC85_NO_ALIASES
CFLAGS.s_nextafterf.c = -Dnextafterf=___c85_nextafterf_impl -DC85_NO_ALIASES
CFLAGS.catrig.c = -Dcatan=___c85_catan_impl -Dcatanh=___c85_catanh_impl -DC85_NO_ALIASES
CFLAGS.catrigf.c = -Dcatanf=___c85_catanf_impl -Dcatanhf=___c85_catanhf_impl -DC85_NO_ALIASES
CFLAGS.s_ccosh.c = -Dccosh=___c85_ccosh_impl -Dccos=___c85_ccos_impl -DC85_NO_ALIASES
CFLAGS.s_csinh.c = -Dcsinh=___c85_csinh_impl -Dcsin=___c85_csin_impl -DC85_NO_ALIASES
CFLAGS.s_csinhf.c = -Dcsinhf=___c85_csinhf_impl -DC85_NO_ALIASES
CFLAGS.s_ctanh.c = -Dctanh=___c85_ctanh_impl -Dctan=___c85_ctan_impl -DC85_NO_ALIASES
CFLAGS.s_ctanhf.c = -Dctanf=___c85_ctanf_impl -DC85_NO_ALIASES
CFLAGS.s_cexp.c = -Dcexp=___c85_cexp_impl -DC85_NO_ALIASES
CFLAGS.s_cpow.c = -Dcpow=___c85_cpow_impl -DC85_NO_ALIASES
CFLAGS.s_cpowf.c = -Dcpowf=___c85_cpowf_impl -DC85_NO_ALIASES
CFLAGS.s_fma.c = -Dfma=___c85_fma_impl -DC85_NO_ALIASES
CFLAGS.s_fmaf.c = -Dfmaf=___c85_fmaf_impl -DC85_NO_ALIASES
.endif

CFLAGS = -mmacos-version-min=${MACOS_VERSION_MIN} --sysroot=${RAVYN_SDKROOT} \
	-Wno-nullability-completeness -fno-math-errno -fno-builtin -w \
	-I${.CURDIR}/compat ${MSUN_INCS} \
	-include ${.CURDIR}/compat/msun_compat.h
CFLAGS.apple_fenv.c = -DAPPLE_FENV_IMPL
CXXFLAGS = ${CFLAGS}
LDFLAGS = -mmacos-version-min=${MACOS_VERSION_MIN} --sysroot=${RAVYN_SDKROOT} \
	-Wl,-install_name,/usr/lib/system/libsystem_m.dylib \
	-Wl,-current_version,3307.0.1 -Wl,-compatibility_version,1 \
	-Wl,-all_load -umbrella System -Wl,-unexported_symbol,___msun_* -Wl,-unexported_symbol,____c61_* -Wl,-unexported_symbol,____c85_*

all: ${.OBJDIR}/lib${LIB}.dylib

${.OBJDIR}/lib${LIB}.dylib: lib${LIB}.a
	${CC} -fuse-ld=${LD} -shared -dylib -o ${.TARGET} \
	  -Wl,-force_load,${.OBJDIR}/lib${LIB}.a ${LDFLAGS}
	cp -f ${.TARGET} ${RAVYN_SDKROOT}/usr/lib/system/
	rm -f ${RAVYN_SDKROOT}/usr/lib/system/libsystem_m.tbd
	cp -f ${.CURDIR}/fenv.h ${RAVYN_SDKROOT}/usr/include/fenv.h
	cp -f ${.TARGET} ${SYSROOT_DIR}/usr/lib/system/

.include <bsd.lib.mk>
