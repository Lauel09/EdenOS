/*------------------------------------------------------------------------
 *
 * Derivative of the OpenVG 1.0.1 Reference Implementation
 * -------------------------------------
 *
 * Copyright (c) 2007 The Khronos Group Inc.
 *
 * Permission is hereby granted, free of charge, to any person obtaining a
 * copy of this software and /or associated documentation files
 * (the "Materials "), to deal in the Materials without restriction,
 * including without limitation the rights to use, copy, modify, merge,
 * publish, distribute, sublicense, and/or sell copies of the Materials,
 * and to permit persons to whom the Materials are furnished to do so,
 * subject to the following conditions: 
 *
 * The above copyright notice and this permission notice shall be included 
 * in all copies or substantial portions of the Materials. 
 *
 * THE MATERIALS ARE PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND,
 * EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF
 * MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT.
 * IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM,
 * DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR
 * OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE MATERIALS OR
 * THE USE OR OTHER DEALINGS IN THE MATERIALS.
 *
 *-------------------------------------------------------------------*/

#import <Onyx2D/O2argb32f.h>
#import <math.h>

/*-------------------------------------------------------------------*//*!
* \brief	Applies paint, image drawing, masking and blending at pixel (x,y).
* \param	
* \return	
* \note		premultiplied blending formulas
			//src
			a = asrc
			r = rsrc
			//src over
			a = asrc + adst * (1-asrc)
			r = rsrc + rdst * (1-asrc)
			//dst over
			a = asrc * (1-adst) + adst
			r = rsrc * (1-adst) + adst
			//src in
			a = asrc * adst
			r = rsrc * adst
			//dst in
			a = adst * asrc
			r = rdst * asrc
			//multiply
			a = asrc + adst * (1-asrc)
			r = rsrc * (1-adst) + rdst * (1-asrc) + rsrc * rdst
			//screen
			a = asrc + adst * (1-asrc)
			r = rsrc + rdst - rsrc * rdst
			//darken
			a = asrc + adst * (1-asrc)
			r = MIN(rsrc + rdst * (1-asrc), rdst + rsrc * (1-adst))
			//lighten
			a = asrc + adst * (1-asrc)
			r = MAX(rsrc + rdst * (1-asrc), rdst + rsrc * (1-adst))
			//additive
			a = MIN(asrc+adst,1)
			r = rsrc + rdst
*//*-------------------------------------------------------------------*/




static inline float colorFromTemp(float c,float q,float p){
    if(6.0*c<1)
     c=p+(q-p)*6.0*c;
    else if(2.0*c<1)
     c=q;
    else if(3.0*c<2)
     c=p+(q-p)*((2.0/3.0)-c)*6.0;
    else
     c=p;
    return c;
}

static inline void HSLToRGB(float hue,float saturation,float luminance,float *redp,float *greenp,float *bluep) {
   float red=luminance,green=luminance,blue=luminance;

   if(saturation!=0){
    float p,q;

    if(luminance<0.5)
     q=luminance*(1+saturation);
    else
     q=luminance+saturation-(luminance*saturation);
    p=2*luminance-q;
    
    red=hue+1.0/3.0;
    if(red<0)
     red+=1.0;
    green=hue;
    if(green<0)
     green+=1.0;
    blue=hue-1.0/3.0;
    if(blue<0)
     blue+=1.0;
    
    red=colorFromTemp(red,q,p);
    green=colorFromTemp(green,q,p);
    blue=colorFromTemp(blue,q,p);
   }

   *redp=red;
   *greenp=green;
   *bluep=blue;
}

static inline void RGBToHSL(float r,float g,float b,float *huep,float *saturationp,float *luminancep) {
   float hue=0,saturation=0,luminance,min,max;

   max=MAX(r,MAX(g,b));
   min=MIN(r,MIN(g,b));
   if(max==min)
    hue=0;
   else if(max==r && g>=b)
    hue=60*((g-b)/(max-min));
   else if(max==r && g<b)
    hue=60*((g-b)/(max-min))+360;
   else if(max==g)
    hue=60*((b-r)/(max-min))+120;
   else if(max==b)
    hue=60*((r-g)/(max-min))+240;
    
   luminance=(max+min)/2.0;
   if(max==min)
    saturation=0;
   else if(luminance<=0.5)
    saturation=(max-min)/(max+min);
   else
    saturation=(max-min)/(2-(max+min));
    
   if(huep!=NULL)
    *huep=fmod(hue,360)/360.0;
   if(saturationp!=NULL)
    *saturationp=saturation;
   if(luminancep!=NULL)
    *luminancep=luminance;
}

void O2BlendSpanNormal_ffff(O2argb32f *src,O2argb32f *dst,int length){
// Passes Visual Test
   int i;
   
   for(i=0;i<length;i++){
    O2argb32f s=src[i];
    O2argb32f d=dst[i];
    O2argb32f r;
    
    r.r = s.r + d.r * (1.0f - s.a);
    r.g = s.g + d.g * (1.0f - s.a);
    r.b = s.b + d.b * (1.0f - s.a);
    r.a = s.a + d.a * (1.0f - s.a);
    
    src[i]=r;
   }
}

void O2BlendSpanMultiply_ffff(O2argb32f *src,O2argb32f *dst,int length){
// Passes Visual Test
   int i;
   
   for(i=0;i<length;i++){
    O2argb32f s=src[i];
    O2argb32f d=dst[i];
    O2argb32f r;

    r.r = s.r * (1.0f - d.a + d.r) + d.r * (1.0f - s.a);
    r.g = s.g * (1.0f - d.a + d.g) + d.g * (1.0f - s.a);
    r.b = s.b * (1.0f - d.a + d.b) + d.b * (1.0f - s.a);
    r.a = s.a + d.a * (1.0f - s.a);
    
    src[i]=r;
   }
}

void O2BlendSpanScreen_ffff(O2argb32f *src,O2argb32f *dst,int length){
// Passes Visual Test
   int i;
   
   for(i=0;i<length;i++){
    O2argb32f s=src[i];
    O2argb32f d=dst[i];
    O2argb32f r;
    
    r.r = s.r + d.r - s.r*d.r;
    r.g = s.g + d.g - s.g*d.g;
    r.b = s.b + d.b - s.b*d.b;
    r.a = s.a + d.a * (1.0f - s.a);

    src[i]=r;
   }
}


static inline O2Float O2BlendUnpremult(O2Float component,O2Float alpha) {
   return (alpha>0.0f)?component/alpha:0.0f;
}

static inline O2Float O2BlendComposite(O2Float sa,O2Float da,O2Float sc,O2Float dc,O2Float blend) {
   return (1.0f-sa)*dc + (1.0f-da)*sc + sa*da*blend;
}

static inline O2Float O2BlendLum(O2Float r,O2Float g,O2Float b) {
   return 0.3f*r + 0.59f*g + 0.11f*b;
}

static inline O2Float O2BlendSat(O2Float r,O2Float g,O2Float b) {
   O2Float mx=RI_MAX(r,RI_MAX(g,b));
   O2Float mn=RI_MIN(r,RI_MIN(g,b));
   return mx-mn;
}

static void O2BlendSetSat(O2Float c[3],O2Float saturation) {
   O2Float mn=RI_MIN(c[0],RI_MIN(c[1],c[2]));
   O2Float mx=RI_MAX(c[0],RI_MAX(c[1],c[2]));
   int i;

   if(mx>mn){
    O2Float mid=0.0f;
    for(i=0;i<3;i++)
     if(c[i]!=mn && c[i]!=mx)
      mid=c[i];
    mid=((mid-mn)*saturation)/(mx-mn);
    for(i=0;i<3;i++){
     if(c[i]==mx)
      c[i]=saturation;
     else if(c[i]==mn)
      c[i]=0.0f;
     else
      c[i]=mid;
    }
   } else {
    c[0]=c[1]=c[2]=0.0f;
   }
}

static void O2BlendSetLum(O2Float c[3],O2Float lum) {
   O2Float delta=lum-O2BlendLum(c[0],c[1],c[2]);
   O2Float mn,mx,l,cur;
   int i;

   for(i=0;i<3;i++)
    c[i]+=delta;

   mn=RI_MIN(c[0],RI_MIN(c[1],c[2]));
   mx=RI_MAX(c[0],RI_MAX(c[1],c[2]));
   l=O2BlendLum(c[0],c[1],c[2]);
   if(mn<0.0f){
    for(i=0;i<3;i++)
     c[i]=l+((c[i]-l)*l)/(l-mn);
   }
   cur=O2BlendLum(c[0],c[1],c[2]);
   mx=RI_MAX(c[0],RI_MAX(c[1],c[2]));
   if(mx>1.0f){
    for(i=0;i<3;i++)
     c[i]=cur+((c[i]-cur)*(1.0f-cur))/(mx-cur);
   }
}

void O2BlendSpanOverlay_ffff(O2argb32f *src,O2argb32f *dst,int length){
   int i;

   for(i=0;i<length;i++){
    O2argb32f s=src[i];
    O2argb32f d=dst[i];
    O2argb32f r;
    O2Float sc[3]={O2BlendUnpremult(s.r,s.a),O2BlendUnpremult(s.g,s.a),O2BlendUnpremult(s.b,s.a)};
    O2Float dc[3]={O2BlendUnpremult(d.r,d.a),O2BlendUnpremult(d.g,d.a),O2BlendUnpremult(d.b,d.a)};
    O2Float bc[3];

    bc[0]=(dc[0]<=0.5f)?2.0f*dc[0]*sc[0]:1.0f-2.0f*(1.0f-dc[0])*(1.0f-sc[0]); bc[1]=(dc[1]<=0.5f)?2.0f*dc[1]*sc[1]:1.0f-2.0f*(1.0f-dc[1])*(1.0f-sc[1]); bc[2]=(dc[2]<=0.5f)?2.0f*dc[2]*sc[2]:1.0f-2.0f*(1.0f-dc[2])*(1.0f-sc[2]);
    r.r=O2BlendComposite(s.a,d.a,s.r,d.r,bc[0]);
    r.g=O2BlendComposite(s.a,d.a,s.g,d.g,bc[1]);
    r.b=O2BlendComposite(s.a,d.a,s.b,d.b,bc[2]);
    r.a=s.a+d.a*(1.0f-s.a);
    src[i]=r;
   }
}
void O2BlendSpanDarken_ffff(O2argb32f *src,O2argb32f *dst,int length){
// Passes Visual Test
   int i;
   
   for(i=0;i<length;i++){
    O2argb32f s=src[i];
    O2argb32f d=dst[i];
    O2argb32f r;
    
    r.r = RI_MIN(s.r + d.r * (1.0f - s.a), d.r + s.r * (1.0f - d.a));
    r.g = RI_MIN(s.g + d.g * (1.0f - s.a), d.g + s.g * (1.0f - d.a));
    r.b = RI_MIN(s.b + d.b * (1.0f - s.a), d.b + s.b * (1.0f - d.a));
    r.a = s.a + d.a * (1.0f - s.a);
    src[i]=r;
   }
}
void O2BlendSpanLighten_ffff(O2argb32f *src,O2argb32f *dst,int length){
// Passes Visual Test
   int i;
   
   for(i=0;i<length;i++){
    O2argb32f s=src[i];
    O2argb32f d=dst[i];
    O2argb32f r;
    
    r.r = RI_MAX(s.r + d.r * (1.0f - s.a), d.r + s.r * (1.0f - d.a));
    r.g = RI_MAX(s.g + d.g * (1.0f - s.a), d.g + s.g * (1.0f - d.a));
    r.b = RI_MAX(s.b + d.b * (1.0f - s.a), d.b + s.b * (1.0f - d.a));
    //although the statement below is equivalent to r.a = s.a + d.a * (1.0f - s.a)
    //in practice there can be a very slight difference because
    //of the max operation in the blending formula that may cause color to exceed alpha.
    //Because of this, we compute the result both ways and return the maximum.
    r.a = RI_MAX(s.a + d.a * (1.0f - s.a), d.a + s.a * (1.0f - d.a));
    src[i]=r;
   }
}
void O2BlendSpanColorDodge_ffff(O2argb32f *src,O2argb32f *dst,int length){
   int i;

   for(i=0;i<length;i++){
    O2argb32f s=src[i];
    O2argb32f d=dst[i];
    O2argb32f r;
    O2Float sc[3]={O2BlendUnpremult(s.r,s.a),O2BlendUnpremult(s.g,s.a),O2BlendUnpremult(s.b,s.a)};
    O2Float dc[3]={O2BlendUnpremult(d.r,d.a),O2BlendUnpremult(d.g,d.a),O2BlendUnpremult(d.b,d.a)};
    O2Float bc[3];

    bc[0]=(dc[0]<=0.0f)?0.0f:(sc[0]>=1.0f)?1.0f:RI_MIN(1.0f,dc[0]/(1.0f-sc[0])); bc[1]=(dc[1]<=0.0f)?0.0f:(sc[1]>=1.0f)?1.0f:RI_MIN(1.0f,dc[1]/(1.0f-sc[1])); bc[2]=(dc[2]<=0.0f)?0.0f:(sc[2]>=1.0f)?1.0f:RI_MIN(1.0f,dc[2]/(1.0f-sc[2]));
    r.r=O2BlendComposite(s.a,d.a,s.r,d.r,bc[0]);
    r.g=O2BlendComposite(s.a,d.a,s.g,d.g,bc[1]);
    r.b=O2BlendComposite(s.a,d.a,s.b,d.b,bc[2]);
    r.a=s.a+d.a*(1.0f-s.a);
    src[i]=r;
   }
}
void O2BlendSpanColorBurn_ffff(O2argb32f *src,O2argb32f *dst,int length){
   int i;

   for(i=0;i<length;i++){
    O2argb32f s=src[i];
    O2argb32f d=dst[i];
    O2argb32f r;
    O2Float sc[3]={O2BlendUnpremult(s.r,s.a),O2BlendUnpremult(s.g,s.a),O2BlendUnpremult(s.b,s.a)};
    O2Float dc[3]={O2BlendUnpremult(d.r,d.a),O2BlendUnpremult(d.g,d.a),O2BlendUnpremult(d.b,d.a)};
    O2Float bc[3];

    bc[0]=(dc[0]>=1.0f)?1.0f:(sc[0]<=0.0f)?0.0f:1.0f-RI_MIN(1.0f,(1.0f-dc[0])/sc[0]); bc[1]=(dc[1]>=1.0f)?1.0f:(sc[1]<=0.0f)?0.0f:1.0f-RI_MIN(1.0f,(1.0f-dc[1])/sc[1]); bc[2]=(dc[2]>=1.0f)?1.0f:(sc[2]<=0.0f)?0.0f:1.0f-RI_MIN(1.0f,(1.0f-dc[2])/sc[2]);
    r.r=O2BlendComposite(s.a,d.a,s.r,d.r,bc[0]);
    r.g=O2BlendComposite(s.a,d.a,s.g,d.g,bc[1]);
    r.b=O2BlendComposite(s.a,d.a,s.b,d.b,bc[2]);
    r.a=s.a+d.a*(1.0f-s.a);
    src[i]=r;
   }
}
void O2BlendSpanHardLight_ffff(O2argb32f *src,O2argb32f *dst,int length){
   int i;

   for(i=0;i<length;i++){
    O2argb32f s=src[i];
    O2argb32f d=dst[i];
    O2argb32f r;
    O2Float sc[3]={O2BlendUnpremult(s.r,s.a),O2BlendUnpremult(s.g,s.a),O2BlendUnpremult(s.b,s.a)};
    O2Float dc[3]={O2BlendUnpremult(d.r,d.a),O2BlendUnpremult(d.g,d.a),O2BlendUnpremult(d.b,d.a)};
    O2Float bc[3];

    bc[0]=(sc[0]<=0.5f)?2.0f*dc[0]*sc[0]:1.0f-2.0f*(1.0f-dc[0])*(1.0f-sc[0]); bc[1]=(sc[1]<=0.5f)?2.0f*dc[1]*sc[1]:1.0f-2.0f*(1.0f-dc[1])*(1.0f-sc[1]); bc[2]=(sc[2]<=0.5f)?2.0f*dc[2]*sc[2]:1.0f-2.0f*(1.0f-dc[2])*(1.0f-sc[2]);
    r.r=O2BlendComposite(s.a,d.a,s.r,d.r,bc[0]);
    r.g=O2BlendComposite(s.a,d.a,s.g,d.g,bc[1]);
    r.b=O2BlendComposite(s.a,d.a,s.b,d.b,bc[2]);
    r.a=s.a+d.a*(1.0f-s.a);
    src[i]=r;
   }
}
void O2BlendSpanSoftLight_ffff(O2argb32f *src,O2argb32f *dst,int length){
   int i;

   for(i=0;i<length;i++){
    O2argb32f s=src[i];
    O2argb32f d=dst[i];
    O2argb32f r;
    O2Float sc[3]={O2BlendUnpremult(s.r,s.a),O2BlendUnpremult(s.g,s.a),O2BlendUnpremult(s.b,s.a)};
    O2Float dc[3]={O2BlendUnpremult(d.r,d.a),O2BlendUnpremult(d.g,d.a),O2BlendUnpremult(d.b,d.a)};
    O2Float bc[3];

    bc[0]=(1.0f-2.0f*sc[0])*dc[0]*dc[0]+2.0f*sc[0]*dc[0]; bc[1]=(1.0f-2.0f*sc[1])*dc[1]*dc[1]+2.0f*sc[1]*dc[1]; bc[2]=(1.0f-2.0f*sc[2])*dc[2]*dc[2]+2.0f*sc[2]*dc[2];
    r.r=O2BlendComposite(s.a,d.a,s.r,d.r,bc[0]);
    r.g=O2BlendComposite(s.a,d.a,s.g,d.g,bc[1]);
    r.b=O2BlendComposite(s.a,d.a,s.b,d.b,bc[2]);
    r.a=s.a+d.a*(1.0f-s.a);
    src[i]=r;
   }
}
void O2BlendSpanDifference_ffff(O2argb32f *src,O2argb32f *dst,int length){
// Passes Visual Test
   int i;
   
   for(i=0;i<length;i++){
    O2argb32f s=src[i];
    O2argb32f d=dst[i];
    O2argb32f r;
    
    r.r=s.r+d.r-2*(RI_MIN(s.r*d.a,d.r*s.a));
    r.g=s.g+d.g-2*(RI_MIN(s.g*d.a,d.g*s.a));
    r.b=s.b+d.b-2*(RI_MIN(s.b*d.a,d.b*s.a));
    r.a = s.a + d.a * (1.0f - s.a);
    src[i]=r;
   }
}
void O2BlendSpanExclusion_ffff(O2argb32f *src,O2argb32f *dst,int length){
// Passes Visual Test
   int i;
   
   for(i=0;i<length;i++){
    O2argb32f s=src[i];
    O2argb32f d=dst[i];
    O2argb32f r;
    
    r.r = (s.r * d.a + d.r * s.a - 2 * s.r * d.r) + s.r * (1 - d.a) + d.r * (1 - s.a);
    r.g = (s.g * d.a + d.g * s.a - 2 * s.g * d.g) + s.g * (1 - d.a) + d.g * (1 - s.a);
    r.b = (s.b * d.a + d.b * s.a - 2 * s.b * d.b) + s.b * (1 - d.a) + d.b * (1 - s.a);
    r.a = s.a + d.a * (1.0f - s.a);
    src[i]=r;
   }
}
void O2BlendSpanHue_ffff(O2argb32f *src,O2argb32f *dst,int length){

   int i;

   for(i=0;i<length;i++){
    O2argb32f s=src[i];
    O2argb32f d=dst[i];
    O2argb32f r;
    O2Float sc[3]={O2BlendUnpremult(s.r,s.a),O2BlendUnpremult(s.g,s.a),O2BlendUnpremult(s.b,s.a)};
    O2Float dc[3]={O2BlendUnpremult(d.r,d.a),O2BlendUnpremult(d.g,d.a),O2BlendUnpremult(d.b,d.a)};
    O2Float bc[3]={sc[0],sc[1],sc[2]};

    O2BlendSetSat(bc,O2BlendSat(dc[0],dc[1],dc[2]));
    O2BlendSetLum(bc,O2BlendLum(dc[0],dc[1],dc[2]));
    r.r=O2BlendComposite(s.a,d.a,s.r,d.r,bc[0]);
    r.g=O2BlendComposite(s.a,d.a,s.g,d.g,bc[1]);
    r.b=O2BlendComposite(s.a,d.a,s.b,d.b,bc[2]);
    r.a=s.a+d.a*(1.0f-s.a);
    src[i]=r;
   }

}
void O2BlendSpanSaturation_ffff(O2argb32f *src,O2argb32f *dst,int length){

   int i;

   for(i=0;i<length;i++){
    O2argb32f s=src[i];
    O2argb32f d=dst[i];
    O2argb32f r;
    O2Float sc[3]={O2BlendUnpremult(s.r,s.a),O2BlendUnpremult(s.g,s.a),O2BlendUnpremult(s.b,s.a)};
    O2Float dc[3]={O2BlendUnpremult(d.r,d.a),O2BlendUnpremult(d.g,d.a),O2BlendUnpremult(d.b,d.a)};
    O2Float bc[3]={sc[0],sc[1],sc[2]};

    bc[0]=dc[0]; bc[1]=dc[1]; bc[2]=dc[2];
    O2BlendSetSat(bc,O2BlendSat(sc[0],sc[1],sc[2]));
    O2BlendSetLum(bc,O2BlendLum(dc[0],dc[1],dc[2]));
    r.r=O2BlendComposite(s.a,d.a,s.r,d.r,bc[0]);
    r.g=O2BlendComposite(s.a,d.a,s.g,d.g,bc[1]);
    r.b=O2BlendComposite(s.a,d.a,s.b,d.b,bc[2]);
    r.a=s.a+d.a*(1.0f-s.a);
    src[i]=r;
   }

}
void O2BlendSpanColor_ffff(O2argb32f *src,O2argb32f *dst,int length){

   int i;

   for(i=0;i<length;i++){
    O2argb32f s=src[i];
    O2argb32f d=dst[i];
    O2argb32f r;
    O2Float sc[3]={O2BlendUnpremult(s.r,s.a),O2BlendUnpremult(s.g,s.a),O2BlendUnpremult(s.b,s.a)};
    O2Float dc[3]={O2BlendUnpremult(d.r,d.a),O2BlendUnpremult(d.g,d.a),O2BlendUnpremult(d.b,d.a)};
    O2Float bc[3]={sc[0],sc[1],sc[2]};

    O2BlendSetLum(bc,O2BlendLum(dc[0],dc[1],dc[2]));
    r.r=O2BlendComposite(s.a,d.a,s.r,d.r,bc[0]);
    r.g=O2BlendComposite(s.a,d.a,s.g,d.g,bc[1]);
    r.b=O2BlendComposite(s.a,d.a,s.b,d.b,bc[2]);
    r.a=s.a+d.a*(1.0f-s.a);
    src[i]=r;
   }

}
void O2BlendSpanLuminosity_ffff(O2argb32f *src,O2argb32f *dst,int length){

   int i;

   for(i=0;i<length;i++){
    O2argb32f s=src[i];
    O2argb32f d=dst[i];
    O2argb32f r;
    O2Float sc[3]={O2BlendUnpremult(s.r,s.a),O2BlendUnpremult(s.g,s.a),O2BlendUnpremult(s.b,s.a)};
    O2Float dc[3]={O2BlendUnpremult(d.r,d.a),O2BlendUnpremult(d.g,d.a),O2BlendUnpremult(d.b,d.a)};
    O2Float bc[3]={sc[0],sc[1],sc[2]};

    bc[0]=dc[0]; bc[1]=dc[1]; bc[2]=dc[2];
    O2BlendSetLum(bc,O2BlendLum(sc[0],sc[1],sc[2]));
    r.r=O2BlendComposite(s.a,d.a,s.r,d.r,bc[0]);
    r.g=O2BlendComposite(s.a,d.a,s.g,d.g,bc[1]);
    r.b=O2BlendComposite(s.a,d.a,s.b,d.b,bc[2]);
    r.a=s.a+d.a*(1.0f-s.a);
    src[i]=r;
   }

}

void O2BlendSpanClear_ffff(O2argb32f *src,O2argb32f *dst,int length){
// Passes Visual Test
   int i;
   
   for(i=0;i<length;i++){
    O2argb32f r;
    
    r.r=0;
    r.g=0;
    r.b=0;
    r.a=0;

    src[i]=r;
   }
}

void O2BlendSpanCopy_ffff(O2argb32f *src,O2argb32f *dst,int length){
// Passes Visual Test
   // do nothing src already contains values
}


void O2BlendSpanSourceIn_ffff(O2argb32f *src,O2argb32f *dst,int length){
// Passes Visual Test
   int i;
   
   for(i=0;i<length;i++){
    O2argb32f s=src[i];
    O2argb32f d=dst[i];
    O2argb32f r;
    
    r.r = s.r * d.a;
    r.g = s.g * d.a;
    r.b = s.b * d.a;
    r.a = s.a * d.a;
    src[i]=r;
   }
}
void O2BlendSpanSourceOut_ffff(O2argb32f *src,O2argb32f *dst,int length){
// Passes Visual Test
   int i;
   
   for(i=0;i<length;i++){
    O2argb32f s=src[i];
    O2argb32f d=dst[i];
    O2argb32f r;
    
    r.r = s.r *(1.0- d.a);
    r.g = s.g * (1.0- d.a);
    r.b = s.b * (1.0- d.a);
    r.a = s.a * (1.0- d.a);
    src[i]=r;
   }
}
void O2BlendSpanSourceAtop_ffff(O2argb32f *src,O2argb32f *dst,int length){
// Passes Visual Test
   int i;
   
   for(i=0;i<length;i++){
    O2argb32f s=src[i];
    O2argb32f d=dst[i];
    O2argb32f r;
    
    r.r = s.r*d.a+d.r*(1.0-s.a);
    r.g = s.g*d.a+d.g*(1.0-s.a);
    r.b = s.b*d.a+d.b*(1.0-s.a);
    r.a = s.a*d.a+d.a*(1.0-s.a);
    src[i]=r;
   }
}
void O2BlendSpanDestinationOver_ffff(O2argb32f *src,O2argb32f *dst,int length){
// Passes Visual Test
   int i;
   
   for(i=0;i<length;i++){
    O2argb32f s=src[i];
    O2argb32f d=dst[i];
    O2argb32f r;
    
    r.r = s.r * (1.0f - d.a) + d.r;
    r.g = s.g * (1.0f - d.a) + d.g;
    r.b = s.b * (1.0f - d.a) + d.b;
    r.a = s.a * (1.0f - d.a) + d.a;

    src[i]=r;
   }
}
void O2BlendSpanDestinationIn_ffff(O2argb32f *src,O2argb32f *dst,int length){
// Passes Visual Test
   int i;
   
   for(i=0;i<length;i++){
    O2argb32f s=src[i];
    O2argb32f d=dst[i];
    O2argb32f r;
    
    r.r = d.r * s.a;
    r.g = d.g * s.a;
    r.b = d.b * s.a;
    r.a = d.a * s.a;
    
    src[i]=r;
   }
}
void O2BlendSpanDestinationOut_ffff(O2argb32f *src,O2argb32f *dst,int length){
// Passes Visual Test
   int i;
   
   for(i=0;i<length;i++){
    O2argb32f s=src[i];
    O2argb32f d=dst[i];
    O2argb32f r;
    
    r.r = d.r *(1.0- s.a);
    r.g = d.g * (1.0- s.a);
    r.b = d.b * (1.0- s.a);
    r.a = d.a * (1.0- s.a);

    src[i]=r;
   }
}

void O2BlendSpanDestinationAtop_ffff(O2argb32f *src,O2argb32f *dst,int length){
// Passes Visual Test
   int i;
   
   for(i=0;i<length;i++){
    O2argb32f s=src[i];
    O2argb32f d=dst[i];
    O2argb32f r;
    
    r.r=s.r*(1.0-d.a)+d.r*s.a;
    r.g=s.g*(1.0-d.a)+d.g*s.a;
    r.b=s.b*(1.0-d.a)+d.b*s.a;
    r.a=s.a*(1.0-d.a)+d.a*s.a;
    
    src[i]=r;
   }
}


void O2BlendSpanXOR_ffff(O2argb32f *src,O2argb32f *dst,int length){
// Passes Visual Test
   int i;
   
   for(i=0;i<length;i++){
    O2argb32f s=src[i];
    O2argb32f d=dst[i];
    O2argb32f r;
    
    r.r=s.r*(1.0-d.a)+d.r*(1.0-s.a);
    r.g=s.g*(1.0-d.a)+d.g*(1.0-s.a);
    r.b=s.b*(1.0-d.a)+d.b*(1.0-s.a);
    r.a=s.a*(1.0-d.a)+d.a*(1.0-s.a);
    
    src[i]=r;
   }
}

void O2BlendSpanPlusDarker_ffff(O2argb32f *src,O2argb32f *dst,int length){
   int i;

   for(i=0;i<length;i++){
    O2argb32f s=src[i];
    O2argb32f d=dst[i];
    O2argb32f r;
    O2Float sc[3]={O2BlendUnpremult(s.r,s.a),O2BlendUnpremult(s.g,s.a),O2BlendUnpremult(s.b,s.a)};
    O2Float dc[3]={O2BlendUnpremult(d.r,d.a),O2BlendUnpremult(d.g,d.a),O2BlendUnpremult(d.b,d.a)};
    O2Float bc[3];

    bc[0]=RI_MAX(0.0f,dc[0]+sc[0]-1.0f); bc[1]=RI_MAX(0.0f,dc[1]+sc[1]-1.0f); bc[2]=RI_MAX(0.0f,dc[2]+sc[2]-1.0f);
    r.r=O2BlendComposite(s.a,d.a,s.r,d.r,bc[0]);
    r.g=O2BlendComposite(s.a,d.a,s.g,d.g,bc[1]);
    r.b=O2BlendComposite(s.a,d.a,s.b,d.b,bc[2]);
    r.a=s.a+d.a*(1.0f-s.a);
    src[i]=r;
   }
}

void O2BlendSpanPlusLighter_ffff(O2argb32f *src,O2argb32f *dst,int length){
// Passes Visual Test
// Doc.s say: R = MIN(1, S + D). That works
   int i;
   
   for(i=0;i<length;i++){
    O2argb32f s=src[i];
    O2argb32f d=dst[i];
    O2argb32f r;
    
    r.r = RI_MIN(s.r + d.r, 1.0f);
    r.g = RI_MIN(s.g + d.g, 1.0f);
    r.b = RI_MIN(s.b + d.b, 1.0f);
    r.a = RI_MIN(s.a + d.a, 1.0f);

    src[i]=r;
   }
}
