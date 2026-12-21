#import "O2Context_builtin_FT.h"
#import <Onyx2D/O2GraphicsState.h>
#import "O2Font_FT.h"
#import <Onyx2D/O2Font_freetype.h>
#import <Onyx2D/O2Paint_color.h>

@implementation O2Context_builtin_FT

+(BOOL)canInitBackingWithContext:(O2Context *)context deviceDictionary:(NSDictionary *)deviceDictionary {
   return YES;
}

-initWithSurface:(O2Surface *)surface flipped:(BOOL)flipped {
   if([super initWithSurface:surface flipped:flipped]==nil)
    return nil;

   return self;
}

-(void)establishFontStateInDeviceIfDirty {
   O2GState *gState=O2ContextCurrentGState(self);
   
   if(gState->_fontIsDirty){
    O2GStateClearFontIsDirty(gState);
   }
}

static O2Paint *paintFromColor(O2ColorRef color) {
   size_t count = O2ColorGetNumberOfComponents(color);
   const float *components = O2ColorGetComponents(color);

   if(count==2)
       return [[O2Paint_color alloc] initWithGray:components[0] alpha:components[1] surfaceToPaintTransform:O2AffineTransformIdentity];
   if(count==4)
       return [[O2Paint_color alloc] initWithRed:components[0] green:components[1] blue:components[2] alpha:components[3] surfaceToPaintTransform:O2AffineTransformIdentity];
    
   return [[O2Paint_color alloc] initWithGray:0 alpha:1 surfaceToPaintTransform:O2AffineTransformIdentity];
}

static void applyCoverageToSpan_lRGBA8888_PRE(O2argb8u *dst,unsigned char *coverageSpan,O2argb8u *src,int length){
   int i;
   
   for(i=0;i<length;i++,src++,dst++){
    int coverage=coverageSpan[i];
    int oneMinusCoverage=inverseCoverage(coverage);
    O2argb8u r=*src;
    O2argb8u d=*dst;
    
    *dst=O2argb8uAdd(O2argb8uMultiplyByCoverage(r , coverage) , O2argb8uMultiplyByCoverage(d , oneMinusCoverage));
   }
}


static void drawFreeTypeBitmap(O2Context_builtin_FT *self,O2Surface *surface,FT_Bitmap *bitmap,int x,int y,O2Paint *paint){
   int            width=bitmap->width;
   int            height=bitmap->rows;
   int            pitch=bitmap->pitch;
   int            surfW=(int)O2ImageGetWidth(surface);
   int            surfH=(int)O2ImageGetHeight(surface);

   if(width<=0 || height<=0 || bitmap->buffer==NULL || surfW<=0 || surfH<=0)
    return;

   int startX = x < 0 ? -x : 0;
   int endX = (x + width > surfW) ? (surfW - x) : width;
   int startY = y < 0 ? -y : 0;
   int endY = (y + height > surfH) ? (surfH - y) : height;
   int clippedW = endX - startX;

   if(clippedW <= 0 || startY >= endY)
    return;

   O2argb8u      *dstBuffer=__builtin_alloca(clippedW*sizeof(O2argb8u));
   O2argb8u      *srcBuffer=__builtin_alloca(clippedW*sizeof(O2argb8u));

   for(int row=startY;row<endY;row++){
    int        dstY=y+row;
    int        dstX=x+startX;
    int        length=clippedW;
    O2argb8u  *dst=dstBuffer;
    O2argb8u  *src=srcBuffer;
    unsigned char *coverage = (pitch >= 0)
        ? (bitmap->buffer + row * pitch + startX)
        : (bitmap->buffer + (height - 1 - row) * (-pitch) + startX);

    O2argb8u *direct=surface->_read_argb8u(surface,dstX,dstY,dst,length);

    if(direct!=NULL)
     dst=direct;

    int curX=dstX;
    while(length>0){
     int chunk=O2PaintReadSpan_argb8u_PRE(paint,curX,dstY,src,length);
      
     if(chunk<0)
      chunk=-chunk;
     else {
      if(self->_blend_argb8u_PRE!=NULL)
       self->_blend_argb8u_PRE(src,dst,chunk);
      
      applyCoverageToSpan_lRGBA8888_PRE(dst,coverage,src,chunk);

      if(direct==NULL)
       O2SurfaceWriteSpan_argb8u_PRE(surface,curX,dstY,dst,chunk);
     }
     coverage+=chunk;
     length-=chunk;     
     curX+=chunk;
     src+=chunk;
     dst+=chunk;
    }
   }
}

-(void)showGlyphs:(const O2Glyph *)glyphs advances:(const O2Size *)advances count:(unsigned)count {
// FIXME: use advances if not NULL
   if(count==0 || glyphs==NULL)
    return;

   O2GState         *gState=O2ContextCurrentGState(self);
   O2Font           *font=gState->_font;
   if(font!=nil && O2FontGetPlatformType(font)==O2FontPlatformTypeFreeType){
    [self establishFontStateInDeviceIfDirty];
    [super showGlyphs:glyphs advances:advances count:count];
    return;
   }

   O2AffineTransform transform=O2ContextGetUserSpaceToDeviceSpaceTransform(self);
   O2Paint          *paint=paintFromColor(gState->_fillColor);
   // FIXME: _textTransform no longer exists--is this line still needed?
   //transform = O2AffineTransformConcat(gState->_textTransform, transform);
   O2Point           point=O2PointApplyAffineTransform(
   	NSMakePoint(_textMatrix.tx,_textMatrix.ty),transform);

   [self establishFontStateInDeviceIfDirty];

   FT_Face    face=NULL;
   if([font isKindOfClass:[O2Font_freetype class]])
    face=O2FontFreeTypeFace((O2Font_freetype *)font);
   else if([font respondsToSelector:@selector(face)])
    face=[(O2Font_FT *)font face];

   unsigned   i;
   FT_Error   ftError;
   
   if(face==NULL){
    O2PaintRelease(paint);
    NSLog(@"face is NULL");
    return;
   }

   FT_GlyphSlot slot=face->glyph;

   if ((ftError = FT_Set_Char_Size(face,0,gState->_pointSize*64,72.0,72.0))) {
    O2PaintRelease(paint);
    NSLog(@"FT_Set_Char_Size returned %d",ftError);
    return;
   }
    
   for(i=0;i<count;i++){

    ftError=FT_Load_Glyph(face,glyphs[i],FT_LOAD_DEFAULT);
    if(ftError)
     continue; 
      
    ftError=FT_Render_Glyph(face->glyph,FT_RENDER_MODE_NORMAL);
    if(ftError)
     continue;
      
    drawFreeTypeBitmap(self,_surface,&slot->bitmap,(int)(point.x+slot->bitmap_left),(int)(point.y-slot->bitmap_top),paint);

    point.x += slot->advance.x >> 6;
   }
   
   O2PaintRelease(paint);
   
   int     glyphAdvances[count];
   O2Float unitsPerEm=O2FontGetUnitsPerEm(font);
   
   O2FontGetGlyphAdvances(font,glyphs,count,glyphAdvances);
   
   O2Float total=0;
   
   for(i=0;i<count;i++)
    total+=glyphAdvances[i];
    
   if(unitsPerEm>0)
    total=(total/unitsPerEm)*gState->_pointSize;
   else
    total=0;
   
   //FIXME: _textTransform no longer exists--are these lines still needed?
   //O2ContextCurrentGState(self)->_textTransform.tx+=total;
   //O2ContextCurrentGState(self)->_textTransform.ty+=0;
   _textMatrix.tx += total;
}

@end
