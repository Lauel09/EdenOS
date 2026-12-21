#import <Onyx2D/O2argb8u.h>
#import <Onyx2D/O2BlendSIMD.h>
#import <Onyx2D/O2Context.h>

void O2ApplyCoverageAndMaskToSpan_largb8u_PRE(O2argb8u *dst,uint32_t icoverage,uint8_t *mask,O2argb8u *src,int length){
   int i;
   
   for(i=0;i<length;i++){
    O2argb8u r=src[i];
    O2argb8u d=dst[i];
    uint32_t cov=O2Image_16u_mul_8u_div_255(icoverage,mask[i]);
    uint32_t oneMinusCov=inverseCoverage(cov);
     
    dst[i]=O2argb8uAdd(O2argb8uMultiplyByCoverage(r , cov) , O2argb8uMultiplyByCoverage(d , oneMinusCov));
   }
}

void O2ApplyCoverageToSpan_largb8u_PRE(O2argb8u *dst,int coverage,O2argb8u *src,int length){
   int i;
   
   if(coverage==256){   
    for(i=0;i<length;i++,src++,dst++){    
     *dst=*src;
    }
   }
   else {
    int oneMinusCoverage=inverseCoverage(coverage);
   
    for(i=0;i<length;i++,src++,dst++){
     O2argb8u r=*src;
     O2argb8u d=*dst;
    
     *dst=O2argb8uAdd(O2argb8uMultiplyByCoverageNoBypass(r , coverage) , O2argb8uMultiplyByCoverageNoBypass(d , oneMinusCoverage));
    }
   }
}

void O2argb8u_sover_by_coverage(O2argb8u *src,O2argb8u *dst,unsigned coverage,int length){
   O2BlendSIMD_SoverByCoverage_8888(src,dst,coverage,length);
}

void O2argb8u_copy_by_coverage(O2argb8u *src,O2argb8u *dst,unsigned coverage,int length){
   O2BlendSIMD_CopyByCoverage_8888(src,dst,coverage,length);
}

void O2BlendSpanNormal_8888(O2argb8u *src,O2argb8u *dst,int length){
   O2BlendSIMD_Span_8888(kO2BlendModeNormal,src,dst,length);
}

void O2BlendSpanClear_8888(O2argb8u *src,O2argb8u *dst,int length){
   O2BlendSIMD_Span_8888(kO2BlendModeClear,src,dst,length);
}

void O2BlendSpanCopy_8888(O2argb8u *src,O2argb8u *dst,int length){
   (void)src; (void)dst; (void)length;
}

void O2BlendSpanSourceIn_8888(O2argb8u *src,O2argb8u *dst,int length){
   O2BlendSIMD_Span_8888(kO2BlendModeSourceIn,src,dst,length);
}

void O2BlendSpanSourceOut_8888(O2argb8u *src,O2argb8u *dst,int length){
   O2BlendSIMD_Span_8888(kO2BlendModeSourceOut,src,dst,length);
}

void O2BlendSpanSourceAtop_8888(O2argb8u *src,O2argb8u *dst,int length){
   O2BlendSIMD_Span_8888(kO2BlendModeSourceAtop,src,dst,length);
}

void O2BlendSpanDestinationOver_8888(O2argb8u *src,O2argb8u *dst,int length){
   O2BlendSIMD_Span_8888(kO2BlendModeDestinationOver,src,dst,length);
}

void O2BlendSpanDestinationIn_8888(O2argb8u *src,O2argb8u *dst,int length){
   O2BlendSIMD_Span_8888(kO2BlendModeDestinationIn,src,dst,length);
}

void O2BlendSpanDestinationOut_8888(O2argb8u *src,O2argb8u *dst,int length){
   O2BlendSIMD_Span_8888(kO2BlendModeDestinationOut,src,dst,length);
}

void O2BlendSpanDestinationAtop_8888(O2argb8u *src,O2argb8u *dst,int length){
   O2BlendSIMD_Span_8888(kO2BlendModeDestinationAtop,src,dst,length);
}

void O2BlendSpanXOR_8888(O2argb8u *src,O2argb8u *dst,int length){
   O2BlendSIMD_Span_8888(kO2BlendModeXOR,src,dst,length);
}

void O2BlendSpanPlusDarker_8888(O2argb8u *src,O2argb8u *dst,int length){
   O2BlendSIMD_Span_8888(kO2BlendModePlusDarker,src,dst,length);
}

void O2BlendSpanPlusLighter_8888(O2argb8u *src,O2argb8u *dst,int length){
   O2BlendSIMD_Span_8888(kO2BlendModePlusLighter,src,dst,length);
}

void O2BlendSpanMultiply_8888(O2argb8u *src,O2argb8u *dst,int length){
   O2BlendSIMD_Span_8888(kO2BlendModeMultiply,src,dst,length);
}

void O2BlendSpanScreen_8888(O2argb8u *src,O2argb8u *dst,int length){
   O2BlendSIMD_Span_8888(kO2BlendModeScreen,src,dst,length);
}

void O2BlendSpanDarken_8888(O2argb8u *src,O2argb8u *dst,int length){
   O2BlendSIMD_Span_8888(kO2BlendModeDarken,src,dst,length);
}

void O2BlendSpanLighten_8888(O2argb8u *src,O2argb8u *dst,int length){
   O2BlendSIMD_Span_8888(kO2BlendModeLighten,src,dst,length);
}
