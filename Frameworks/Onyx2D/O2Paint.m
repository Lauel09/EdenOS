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
#import <Onyx2D/O2Paint.h>

@implementation O2Paint

O2PaintRef O2PaintInitWithTransform(O2PaintRef self,O2AffineTransform transform) {
   self->m_surfaceToPaintMatrix = transform;
   self->isOpaque=FALSE;
   return self;
}

O2PaintRef O2PaintRetain(O2PaintRef self) {
   return (self!=NULL)?(O2PaintRef)CFRetain(self):NULL;
}

void O2PaintRelease(O2PaintRef self) {
   if(self!=NULL)
    CFRelease(self);
}

@end

static int O2PaintAlphaReadSpan_largb8u_PRE(O2Paint *selfX,int x,int y,O2argb8u *span,int length){
   O2Paint_alpha *self=(O2Paint_alpha *)selfX;
   int result=self->_base->_paint_largb8u_PRE(self->_base,x,y,span,length);

   if(result>0){
    int i;
    for(i=0;i<result;i++){
     span[i].r=(uint8_t)(span[i].r*self->_alpha+0.5f);
     span[i].g=(uint8_t)(span[i].g*self->_alpha+0.5f);
     span[i].b=(uint8_t)(span[i].b*self->_alpha+0.5f);
     span[i].a=(uint8_t)(span[i].a*self->_alpha+0.5f);
    }
   }
   return result;
}

static int O2PaintAlphaReadSpan_largb32f_PRE(O2Paint *selfX,int x,int y,O2argb32f *span,int length){
   O2Paint_alpha *self=(O2Paint_alpha *)selfX;
   int result=self->_base->_paint_largb32f_PRE(self->_base,x,y,span,length);

   if(result>0){
    int i;
    for(i=0;i<result;i++){
     span[i].r*=self->_alpha;
     span[i].g*=self->_alpha;
     span[i].b*=self->_alpha;
     span[i].a*=self->_alpha;
    }
   }
   return result;
}

@implementation O2Paint_alpha

- initWithPaint:(O2Paint *)paint alpha:(O2Float)alpha {
   _base=O2PaintRetain(paint);
   _alpha=alpha;
   isOpaque=false;
   _paint_largb8u_PRE=O2PaintAlphaReadSpan_largb8u_PRE;
   _paint_largb32f_PRE=O2PaintAlphaReadSpan_largb32f_PRE;
   return self;
}

- (void)dealloc {
   O2PaintRelease(_base);
   [super dealloc];
}

@end

