#include <stdio.h>
#include <math.h>
#include <fenv.h>
int main(void){
 double ip; double fr = modf(3.75, &ip);
 fenv_t e; fegetenv(&e); int r = fegetround(); fesetround(FE_UPWARD); double up = nearbyint(2.1); fesetenv(&e);
 printf("pow=%.6f exp=%.6f sin=%.6f log=%.6f cbrt=%.6f modf=%.2f/%.2f round=%d up=%.1f restored=%d\n",
  pow(2.0,10.5), exp(1.0), sin(1.0), log(10.0), cbrt(27.0), fr, ip, r, up, fegetround());
 return 0; }
