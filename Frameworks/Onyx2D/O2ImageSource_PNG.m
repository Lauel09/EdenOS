/* Copyright (c) 2007 Christopher J. W. Lloyd

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

/*  PNG decode is based on the public domain implementation by Sean Barrett  http://www.nothings.org/stb_image.c  V 1.00 */

#import <Onyx2D/O2ImageSource_PNG.h>
#import <Foundation/NSString.h>
#import <Foundation/NSData.h>
#import <Foundation/NSDictionary.h>
#import <Foundation/NSNumber.h>
#import <string.h>
#import <Onyx2D/O2zlib.h>
#import <Onyx2D/O2DataProvider.h>
#import <Onyx2D/O2ColorSpace.h>
#import <Onyx2D/O2Image.h>

#import "O2Defines_libpng.h"
#import <assert.h>

// clang-format off
typedef unsigned char uint8;
typedef unsigned short uint16;
typedef   signed short  int16;
typedef unsigned int   uint32;
typedef   signed int    int32;
typedef unsigned int   uint;

enum
{
   SCAN_load=0,
   SCAN_type,
   SCAN_header,
};

enum
{
   STBI_default = 0, // only used for req_comp

   STBI_grey       = 1,
   STBI_grey_alpha = 2,
   STBI_rgb        = 3,
   STBI_rgb_alpha  = 4,
};

#if LIBPNG_PRESENT
#include <png.h>

/* Apple's decoded PNG component layout: gray stays 1 component, gray+alpha
   2, 8-bit RGB becomes 4 with a skipped alpha, 16-bit RGB stays 3, RGBA is 4,
   palette stays 1 index component. */
static void png_layout(int depth, int colorType, int channels, int *model, int *alpha, int *components) {
    if (colorType == 3 && channels == 1) {
        *model = 5; *alpha = kO2ImageAlphaNone; *components = 1;
    } else if (channels == 1) {
        *model = 0; *alpha = kO2ImageAlphaNone; *components = 1;
    } else if (channels == 2) {
        *model = 0; *alpha = kO2ImageAlphaLast; *components = 2;
    } else if (channels == 3) {
        *model = 1;
        if (depth == 16) { *alpha = kO2ImageAlphaNone; *components = 3; }
        else { *alpha = kO2ImageAlphaNoneSkipLast; *components = 4; }
    } else {
        *model = 1; *alpha = kO2ImageAlphaLast; *components = 4;
    }
}

typedef struct png_data_t {
	const uint8_t *data;
	int len;
} png_data_t;

static void png_read_data(png_structp pngPtr, png_bytep data, png_size_t length) {
    //Here we get our IO pointer back from the read struct.
    //This is the parameter we passed to the png_set_read_fn() function.
    //Our std::istream pointer.
    png_data_t *a = (png_data_t *)png_get_io_ptr(pngPtr);
    //Cast the pointer to std::istream* and read 'length' bytes into 'data'
    memcpy(data, a->data, length);
	a->data += length;
}

static void png_silent_error(png_structp pngPtr, png_const_charp message) {
    png_longjmp(pngPtr, 1);
}

static void png_silent_warning(png_structp pngPtr, png_const_charp message) {
}

// Load a PNG into outData using the component layout Apple's decoder exposes:
// gray keeps 1 component, gray+alpha 2, RGB becomes 4 bytes with a skipped
// alpha, RGBA 4, and palette PNGs stay 8-bit indices with the palette kept.
// 16-bit samples stay 16-bit in host byte order.
bool load_png_image(const unsigned char *buffer, int length, int *outWidth, int *outHeight, int *outDepth, int *outComponents, int *outModel, int *outAlpha, unsigned char *outPalette, int *outPaletteCount, void **outData) {
    png_structp png_ptr;
    png_infop info_ptr;
	
    /* Create and initialize the png_struct
     * with the desired error handler
     * functions.  If you want to use the
     * default stderr and longjump method,
     * you can supply NULL for the last
     * three parameters.  We also supply the
     * the compiler header file version, so
     * that we know if the application
     * was compiled with a compatible version
     * of the library.  REQUIRED
     */
    png_ptr = png_create_read_struct(PNG_LIBPNG_VER_STRING,
									 NULL, png_silent_error, png_silent_warning);
	
    if (png_ptr == NULL) {
        return false;
    }
	
    /* Allocate/initialize the memory
     * for image information.  REQUIRED. */
    info_ptr = png_create_info_struct(png_ptr);
    if (info_ptr == NULL) {
        png_destroy_read_struct(&png_ptr, NULL, NULL);
        return false;
    }
	
    /* Set error handling if you are
     * using the setjmp/longjmp method
     * (this is the normal method of
     * doing things with libpng).
     * REQUIRED unless you  set up
     * your own error handlers in
     * the png_create_read_struct()
     * earlier.
     */
    if (setjmp(png_jmpbuf(png_ptr))) {
        /* Free all of the memory associated
         * with the png_ptr and info_ptr */
        png_destroy_read_struct(&png_ptr, &info_ptr, NULL);
        /* If we get here, we had a
         * problem reading the file */
        return false;
    }
	
    /* Set up the output control if
     * you are using standard C streams */
	png_data_t data = {
		.data = buffer,
		.len = length
	};
	png_set_read_fn(png_ptr,(png_voidp)&data, png_read_data);

    png_read_info(png_ptr, info_ptr);

    int width = (int)png_get_image_width(png_ptr, info_ptr);
    int height = (int)png_get_image_height(png_ptr, info_ptr);
    int colorType = png_get_color_type(png_ptr, info_ptr);
    int bitDepth = png_get_bit_depth(png_ptr, info_ptr);
    int hasTRNS = png_get_valid(png_ptr, info_ptr, PNG_INFO_tRNS) != 0;
    png_colorp plte = NULL;
    int nplte = 0;
    if (colorType == PNG_COLOR_TYPE_PALETTE)
        png_get_PLTE(png_ptr, info_ptr, &plte, &nplte);

    png_set_packing(png_ptr);
    if (bitDepth == 16)
        png_set_swap(png_ptr);
    if (hasTRNS) {
        png_set_expand(png_ptr);
        png_set_tRNS_to_alpha(png_ptr);
    }

    png_read_update_info(png_ptr, info_ptr);

    int depth = png_get_bit_depth(png_ptr, info_ptr);
    int channels = png_get_channels(png_ptr, info_ptr);
    int sample = depth / 8;

    int model, alpha, components;
    png_layout(depth, colorType, channels, &model, &alpha, &components);

    size_t stride = (size_t)width * components * sample;
    unsigned char *out = (unsigned char *)malloc(stride * height);
    if (out == NULL) {
        NSLog(@"Can't allocate %zu bytes for %dx%d bitmap", stride*height, width, height);
        png_destroy_read_struct(&png_ptr, &info_ptr, NULL);
        return false;
    }

    png_bytepp row_pointers = (png_bytepp)malloc(height * sizeof(png_bytep));
    if (row_pointers == NULL) {
        free(out);
        png_destroy_read_struct(&png_ptr, &info_ptr, NULL);
        return false;
    }
    size_t rowbytes = png_get_rowbytes(png_ptr, info_ptr);
    int rowsAllocated = 0;
    for (; rowsAllocated < height; rowsAllocated++) {
        row_pointers[rowsAllocated] = (png_bytep)malloc(rowbytes);
        if (row_pointers[rowsAllocated] == NULL)
            break;
    }
    if (rowsAllocated < height) {
        for (int i = 0; i < rowsAllocated; i++)
            free(row_pointers[i]);
        free(row_pointers);
        free(out);
        png_destroy_read_struct(&png_ptr, &info_ptr, NULL);
        return false;
    }
    png_read_image(png_ptr, row_pointers);
    png_read_end(png_ptr, NULL);

    for (int i = 0; i < height; i++) {
        const unsigned char *src = row_pointers[i];
        unsigned char *dest = out + stride * i;
        for (int j = 0; j < width; ++j, dest += components * sample) {
            if (channels <= 2) {
                memcpy(dest, src, channels * sample);
            } else if (channels == 3) {
                memcpy(dest, src, 3 * sample);
                if (components == 4) {
                    if (sample == 2) { dest[6] = 0xff; dest[7] = 0xff; } else dest[3] = 0xff;
                }
            } else {
                memcpy(dest, src, 4 * sample);
            }
            src += channels * sample;
        }
        free(row_pointers[i]);
    }
    free(row_pointers);

    if (colorType == PNG_COLOR_TYPE_PALETTE && plte != NULL) {
        int n = nplte > 256 ? 256 : nplte;
        for (int i = 0; i < n; i++) {
            outPalette[i * 3] = plte[i].red;
            outPalette[i * 3 + 1] = plte[i].green;
            outPalette[i * 3 + 2] = plte[i].blue;
        }
        *outPaletteCount = n;
    } else {
        *outPaletteCount = 0;
    }

    *outWidth = width;
    *outHeight = height;
    *outDepth = depth;
    *outComponents = components;
    *outModel = model;
    *outAlpha = alpha;
    *outData = out;

    /* Clean up after the read,
     * and free any memory allocated */
    png_destroy_read_struct(&png_ptr, &info_ptr, NULL);
	
    /* That's it */
    return true;
}

// Note: we ignore req_comp - the decoder returns the component layout Apple's
// CGImageSource exposes for the PNG (see load_png_image).
unsigned char *stbi_png_load_from_memory(const unsigned char *buffer, int len, int *x, int *y, int *comp, int req_comp, int *depth, int *model, int *alpha, unsigned char *palette, int *paletteCount)
{
	void* result = NULL;
	int d = 8;
	if (comp) {
		*comp = 4;
	}
	if (depth) {
		*depth = 8;
	}
	if (load_png_image(buffer, len, x, y, &d, comp, model, alpha, palette, paletteCount, &result) == NO) {
		result = NULL;
	}
	if (depth) {
		*depth = d;
	}
	return result;
}

#else

static uint32 img_x, img_y;
static int img_n, img_out_n;

static const uint8 *img_buffer, *img_buffer_end;

static char *failure_reason;
static int e(char *str)
{
   failure_reason = str;
   NSLog(@"PNG failure: %s",str);
   return 0;
}

   #define e(x,y)  e(x)
#define ep(x,y)   (e(x,y),NULL)   

static void start_mem(const uint8 *buffer, int len)
{
   img_buffer = buffer;
   img_buffer_end = buffer+len;
}

static int get8(void)
{
   if (img_buffer < img_buffer_end)
      return *img_buffer++;
   return 0;
}

static uint8 get8u(void)
{
   return (uint8) get8();
}

static int get16(void)
{
   int z = get8();
   return (z << 8) + get8();
}

static uint32 get32(void)
{
   uint32 z = get16();
   return (z << 16) + get16();
}

static void skip(int n)
{
      img_buffer += n;
}

static uint8 compute_y(int r, int g, int b)
{
	return (uint8) (((r*77) + (g*150) +  (29*b)) >> 8);
}

static unsigned char *convert_format(unsigned char *data, int img_n, int req_comp)
{
   uint i,j;
   unsigned char *good;

   if (req_comp == img_n) return data;
   assert(req_comp >= 1 && req_comp <= 4);

   good = (unsigned char *) NSZoneMalloc(NULL,req_comp * img_x * img_y);
   if (good == NULL) {
      NSZoneFree(NULL,data);
      return ep("outofmem", "Out of memory");
   }

   for (j=0; j < img_y; ++j) {
      unsigned char *src  = data + j * img_x * img_n   ;
      unsigned char *dest = good + j * img_x * req_comp;

      #define COMBO(a,b)  ((a)*8+(b))
      #define CASE(a,b)   case COMBO(a,b): for(i=0; i < img_x; ++i, src += a, dest += b)

      // convert source image with img_n components to one with req_comp components
      switch(COMBO(img_n, req_comp)) {
         CASE(1,2) dest[0]=src[0], dest[1]=255; break;
         CASE(1,3) dest[0]=dest[1]=dest[2]=src[0]; break;
         CASE(1,4) dest[0]=dest[1]=dest[2]=src[0], dest[3]=255; break;
         CASE(2,1) dest[0]=src[0]; break;
         CASE(2,3) dest[0]=dest[1]=dest[2]=src[0]; break;
         CASE(2,4) dest[0]=dest[1]=dest[2]=src[0], dest[3]=src[1]; break;
         CASE(3,4) dest[0]=src[0],dest[1]=src[1],dest[2]=src[2],dest[3]=255; break;
         CASE(3,1) dest[0]=compute_y(src[0],src[1],src[2]); break;
         CASE(3,2) dest[0]=compute_y(src[0],src[1],src[2]), dest[1] = 255; break;
         CASE(4,1) dest[0]=compute_y(src[0],src[1],src[2]); break;
         CASE(4,2) dest[0]=compute_y(src[0],src[1],src[2]), dest[1] = src[3]; break;
         CASE(4,3) dest[0]=src[0],dest[1]=src[1],dest[2]=src[2]; break;
         default: assert(0);
      }
      #undef CASE
   }

   NSZoneFree(NULL,data);
   img_out_n = req_comp;
   return good;
}

// public domain "baseline" PNG decoder   v0.10  Sean Barrett 2006-11-18
//    simple implementation
//      - only 8-bit samples
//      - no CRC checking
//      - allocates lots of intermediate memory
//        - avoids problem of streaming data between subsystems
//        - avoids explicit window management
//    performance
//      - uses stb_zlib, a PD zlib implementation with fast huffman decoding


typedef struct
{
   unsigned long length;
   unsigned long type;
} chunk;

#define PNG_TYPE(a,b,c,d)  (((a) << 24) + ((b) << 16) + ((c) << 8) + (d))

static chunk get_chunk_header(void)
{
   chunk c;
   c.length = get32();
   c.type   = get32();
   return c;
}

static int check_png_header(void)
{
   static uint8 png_sig[8] = { 137,80,78,71,13,10,26,10 };
   int i;
   for (i=0; i < 8; ++i)
      if (get8() != png_sig[i]) return e("bad png sig","Not a PNG");
   return 1;
}

static uint8 *idata, *expanded, *out;

enum {
   F_none=0, F_sub=1, F_up=2, F_avg=3, F_paeth=4,
   F_avg_first, F_paeth_first,
};

static uint8 first_row_filter[5] =
{
   F_none, F_sub, F_none, F_avg_first, F_paeth_first
};

static int paeth(int a, int b, int c)
{
   int p = a + b - c;
   int pa = abs(p-a);
   int pb = abs(p-b);
   int pc = abs(p-c);
   if (pa <= pb && pa <= pc) return a;
   if (pb <= pc) return b;
   return c;
}

// create the png data from post-deflated data
static int create_png_image(uint8 *raw, uint32 raw_len, int out_n)
{
   uint32 i,j,stride = img_x*out_n;
   int k;
   assert(out_n == img_n || out_n == img_n+1);
   out = (uint8 *) NSZoneMalloc(NULL,img_x * img_y * out_n);
   if (!out) return e("outofmem", "Out of memory");
   if (raw_len != (img_n * img_x + 1) * img_y) return e("not enough pixels","Corrupt PNG");
   for (j=0; j < img_y; ++j) {
      uint8 *cur = out + stride*j;
      uint8 *prior = cur - stride;
      int filter = *raw++;
      if (filter > 4) return e("invalid filter","Corrupt PNG");
      // if first row, use special filter that doesn't sample previous row
      if (j == 0) filter = first_row_filter[filter];
      // handle first pixel explicitly
      for (k=0; k < img_n; ++k) {
         switch(filter) {
            case F_none       : cur[k] = raw[k]; break;
            case F_sub        : cur[k] = raw[k]; break;
            case F_up         : cur[k] = raw[k] + prior[k]; break;
            case F_avg        : cur[k] = raw[k] + (prior[k]>>1); break;
            case F_paeth      : cur[k] = (uint8) (raw[k] + paeth(0,prior[k],0)); break;
            case F_avg_first  : cur[k] = raw[k]; break;
            case F_paeth_first: cur[k] = raw[k]; break;
         }
      }
      if (img_n != out_n) cur[img_n] = 255;
      raw += img_n;
      cur += out_n;
      prior += out_n;
      // this is a little gross, so that we don't switch per-pixel or per-component
      if (img_n == out_n) {
         #define CASE(f) \
             case f:     \
                for (i=1; i < img_x; ++i, raw+=img_n,cur+=img_n,prior+=img_n) \
                   for (k=0; k < img_n; ++k)
         switch(filter) {
            CASE(F_none)  cur[k] = raw[k]; break;
            CASE(F_sub)   cur[k] = raw[k] + cur[k-img_n]; break;
            CASE(F_up)    cur[k] = raw[k] + prior[k]; break;
            CASE(F_avg)   cur[k] = raw[k] + ((prior[k] + cur[k-img_n])>>1); break;
            CASE(F_paeth)  cur[k] = (uint8) (raw[k] + paeth(cur[k-img_n],prior[k],prior[k-img_n])); break;
            CASE(F_avg_first)    cur[k] = raw[k] + (cur[k-img_n] >> 1); break;
            CASE(F_paeth_first)  cur[k] = (uint8) (raw[k] + paeth(cur[k-img_n],0,0)); break;
         }
         #undef CASE
      } else {
         assert(img_n+1 == out_n);
         #define CASE(f) \
             case f:     \
                for (i=1; i < img_x; ++i, cur[img_n]=255,raw+=img_n,cur+=out_n,prior+=out_n) \
                   for (k=0; k < img_n; ++k)
         switch(filter) {
            CASE(F_none)  cur[k] = raw[k]; break;
            CASE(F_sub)   cur[k] = raw[k] + cur[k-out_n]; break;
            CASE(F_up)    cur[k] = raw[k] + prior[k]; break;
            CASE(F_avg)   cur[k] = raw[k] + ((prior[k] + cur[k-out_n])>>1); break;
            CASE(F_paeth)  cur[k] = (uint8) (raw[k] + paeth(cur[k-out_n],prior[k],prior[k-out_n])); break;
            CASE(F_avg_first)    cur[k] = raw[k] + (cur[k-out_n] >> 1); break;
            CASE(F_paeth_first)  cur[k] = (uint8) (raw[k] + paeth(cur[k-out_n],0,0)); break;
         }
         #undef CASE
      }
   }
   return 1;
}

static int compute_transparency(uint8 tc[3], int out_n)
{
   uint32 i, pixel_count = img_x * img_y;
   uint8 *p = out;

   // compute color-based transparency, assuming we've
   // already got 255 as the alpha value in the output
   assert(out_n == 2 || out_n == 4);

   p = out;
   if (out_n == 2) {
      for (i=0; i < pixel_count; ++i) {
         p[1] = (p[0] == tc[0] ? 0 : 255);
         p += 2;
      }
   } else {
      for (i=0; i < pixel_count; ++i) {
         if (p[0] == tc[0] && p[1] == tc[1] && p[2] == tc[2])
            p[3] = 0;
         p += 4;
      }
   }
   return 1;
}

static int expand_palette(uint8 *palette, int len, int pal_img_n)
{
   uint32 i, pixel_count = img_x * img_y;
   uint8 *p, *temp_out, *orig = out;

   p = (uint8 *) NSZoneMalloc(NULL,pixel_count * pal_img_n);
   if (p == NULL) return e("outofmem", "Out of memory");

   // between here and free(out) below, exitting would leak
   temp_out = p;

   if (pal_img_n == 3) {
      for (i=0; i < pixel_count; ++i) {
         int n = orig[i]*4;
         p[0] = palette[n  ];
         p[1] = palette[n+1];
         p[2] = palette[n+2];
         p += 3;
      }
   } else {
      for (i=0; i < pixel_count; ++i) {
         int n = orig[i]*4;
         p[0] = palette[n  ];
         p[1] = palette[n+1];
         p[2] = palette[n+2];
         p[3] = palette[n+3];
         p += 4;
      }
   }
   NSZoneFree(NULL,out);
   out = temp_out;
   return 1;
}

static int parse_png_file(int scan, int req_comp)
{
   uint8 palette[1024], pal_img_n=0;
   uint8 has_trans=0, tc[3];
   uint32 ioff=0, idata_limit=0, i, pal_len=0;
   int first=1,k;

   if (!check_png_header()) return 0;

   if (scan == SCAN_type) return 1;
   for(;;first=0) {
      chunk c = get_chunk_header();
      if (first && c.type != PNG_TYPE('I','H','D','R'))
         return e("first not IHDR","Corrupt PNG");
      switch (c.type) {
         case PNG_TYPE('I','H','D','R'): {
            int depth,color,interlace,comp,filter;
            if (!first) return e("multiple IHDR","Corrupt PNG");
            if (c.length != 13) return e("bad IHDR len","Corrupt PNG");
            img_x = get32(); if (img_x > (1 << 24)) return e("too large","Very large image (corrupt?)");
            img_y = get32(); if (img_y > (1 << 24)) return e("too large","Very large image (corrupt?)");

            depth = get8();  if (depth != 8)        return e("8bit only","PNG not supported: 8-bit only");
            color = get8();  if (color > 6)         return e("bad ctype","Corrupt PNG");
            if (color == 3) pal_img_n = 3; else if (color & 1) return e("bad ctype","Corrupt PNG");
            comp  = get8();  if (comp) return e("bad comp method","Corrupt PNG");
            filter= get8();  if (filter) return e("bad filter method","Corrupt PNG");
            interlace = get8(); if (interlace) return e("interlaced","PNG not supported: interlaced mode");
            if (!img_x || !img_y) return e("0-pixel image","Corrupt PNG");
            if (!pal_img_n) {
               img_n = (color & 2 ? 3 : 1) + (color & 4 ? 1 : 0);
               if ((1 << 30) / img_x / img_n < img_y) return e("too large", "Image too large to decode");
               if (scan == SCAN_header) return 1;
            } else {
               // if paletted, then pal_n is our final components, and
               // img_n is # components to decompress/filter.
               img_n = 1;
               if ((1 << 30) / img_x / 4 < img_y) return e("too large","Corrupt PNG");
               // if SCAN_header, have to scan to see if we have a tRNS
            }
            break;
         }

         case PNG_TYPE('P','L','T','E'):  {
            if (c.length > 256*3) return e("invalid PLTE","Corrupt PNG");
            pal_len = c.length / 3;
            if (pal_len * 3 != c.length) return e("invalid PLTE","Corrupt PNG");
            for (i=0; i < pal_len; ++i) {
               palette[i*4+0] = get8u();
               palette[i*4+1] = get8u();
               palette[i*4+2] = get8u();
               palette[i*4+3] = 255;
            }
            break;
         }

         case PNG_TYPE('t','R','N','S'): {
            if (idata) return e("tRNS after IDAT","Corrupt PNG");
            if (pal_img_n) {
               if (scan == SCAN_header) { img_n = 4; return 1; }
               if (pal_len == 0) return e("tRNS before PLTE","Corrupt PNG");
               if (c.length > pal_len) return e("bad tRNS len","Corrupt PNG");
               pal_img_n = 4;
               for (i=0; i < c.length; ++i)
                  palette[i*4+3] = get8u();
            } else {
               if (!(img_n & 1)) return e("tRNS with alpha","Corrupt PNG");
               if (c.length != (uint32) img_n*2) return e("bad tRNS len","Corrupt PNG");
               has_trans = 1;
               for (k=0; k < img_n; ++k)
                  tc[k] = (uint8) get16(); // non 8-bit images will be larger
            }
            break;
         }

         case PNG_TYPE('I','D','A','T'): {
            if (pal_img_n && !pal_len) return e("no PLTE","Corrupt PNG");
            if (scan == SCAN_header) { img_n = pal_img_n; return 1; }
            if (ioff + c.length > idata_limit) {
               uint8 *p;
               if (idata_limit == 0) idata_limit = c.length > 4096 ? c.length : 4096;
               while (ioff + c.length > idata_limit)
                  idata_limit *= 2;

               p = (uint8 *) NSZoneRealloc(NULL,idata, idata_limit); if (p == NULL) return e("outofmem", "Out of memory");
               idata = p;
            }
            {
               memcpy(idata+ioff, img_buffer, c.length);
               img_buffer += c.length;
            }
            ioff += c.length;
            break;
         }

         case PNG_TYPE('I','E','N','D'): {
            uint32 raw_len;
            if (scan != SCAN_load) return 1;
            if (idata == NULL) return e("no IDAT","Corrupt PNG");
            expanded = (uint8 *) stbi_zlib_decode_malloc((unsigned char *) idata, ioff, (int *) &raw_len);
            if (expanded == NULL) return 0; // zlib should set error
            NSZoneFree(NULL,idata); idata = NULL;
            if ((req_comp == img_n+1 && req_comp != 3 && !pal_img_n) || has_trans)
               img_out_n = img_n+1;
            else
               img_out_n = img_n;
            if (!create_png_image(expanded, raw_len, img_out_n)) return 0;
            if (has_trans)
               if (!compute_transparency(tc, img_out_n)) return 0;
           if (pal_img_n) {
               // pal_img_n == 3 or 4
               img_n = pal_img_n; // record the actual colors we had
               img_out_n = pal_img_n;
               if (req_comp >= 3) img_out_n = req_comp;
               if (!expand_palette(palette, pal_len, img_out_n))
                  return 0;
            }
            NSZoneFree(NULL,expanded); expanded = NULL;
            return 1;
         }

         default:
            // if critical, fail
            if ((c.type & (1 << 29)) == 0) {
               #ifndef STBI_NO_FAILURE_STRINGS
               static char invalid_chunk[] = "XXXX chunk not known";
               invalid_chunk[0] = (uint8) (c.type >> 24);
               invalid_chunk[1] = (uint8) (c.type >> 16);
               invalid_chunk[2] = (uint8) (c.type >>  8);
               invalid_chunk[3] = (uint8) (c.type >>  0);
               #endif
               return e(invalid_chunk, "PNG not supported: unknown chunk type");
            }
            skip(c.length);
            break;
      }
      // end of chunk, read and skip CRC
      get32();
   }
}

static unsigned char *do_png(int *x, int *y, int *n, int req_comp)
{
   unsigned char *result=NULL;
   if (req_comp < 0 || req_comp > 4) return ep("bad req_comp", "Internal error");
   if (parse_png_file(SCAN_load, req_comp)) {
      result = out;
      out = NULL;
      if (req_comp && req_comp != img_out_n) {
         result = convert_format(result, img_out_n, req_comp);
         if (result == NULL) return result;
      }
      *x = img_x;
      *y = img_y;
      if (n) *n = img_n;
   }
   NSZoneFree(NULL,out);      out      = NULL;
   NSZoneFree(NULL,expanded); expanded = NULL;
   NSZoneFree(NULL,idata);    idata    = NULL;

   return result;
}

unsigned char *stbi_png_load_from_memory(const unsigned char *buffer, int len, int *x, int *y, int *comp, int req_comp, int *depth, int *model, int *alpha, unsigned char *palette, int *paletteCount)
{
   if (depth) *depth = 8;
   if (model) *model = 1;
   if (alpha) *alpha = kO2ImageAlphaLast;
   if (paletteCount) *paletteCount = 0;
   start_mem(buffer,len);
   return do_png(x,y,comp,req_comp);
}
#endif

// clang-format on

@implementation O2ImageSource_PNG

+(BOOL)isPresentInDataProvider:(O2DataProvider *)provider {
   enum { signatureLength=8 };
   unsigned char signature[signatureLength] = { 137,80,78,71,13,10,26,10 };
   unsigned char check[signatureLength];
   NSInteger     i,size=[provider getBytes:check range:NSMakeRange(0,signatureLength)];

   if(size!=signatureLength)
    return NO;
    
   for(i=0;i<signatureLength;i++)
    if(signature[i]!=check[i])
     return NO;
     
   return YES;
}

-initWithDataProvider:(O2DataProvider *)provider options:(NSDictionary *)options {
   [super initWithDataProvider:provider options:options];
   _png=(NSData *)O2DataProviderCopyData(provider);
   return self;
}

-(void)dealloc {
   [_png release];
   [super dealloc];
}

- (CFStringRef)type
{
    return (CFStringRef)@"public.png";
}

-(unsigned)count {
   return 1;
}

static uint32_t png_be32(const unsigned char *p) {
   return ((uint32_t)p[0]<<24)|((uint32_t)p[1]<<16)|((uint32_t)p[2]<<8)|p[3];
}

static uint32_t png_exif_u16(const unsigned char *p, BOOL big) {
   return big ? ((uint32_t)p[0]<<8)|p[1] : ((uint32_t)p[1]<<8)|p[0];
}

static uint32_t png_exif_u32(const unsigned char *p, BOOL big) {
   return big ? ((uint32_t)p[0]<<24)|((uint32_t)p[1]<<16)|((uint32_t)p[2]<<8)|p[3]
              : ((uint32_t)p[3]<<24)|((uint32_t)p[2]<<16)|((uint32_t)p[1]<<8)|p[0];
}

static BOOL png_exif_dimensions(const unsigned char *p, uint32_t len, uint32_t *width, uint32_t *height) {
   BOOL big;
   uint32_t ifd, exifIfd = 0;
   int pass;

   if (len < 8)
    return NO;
   if (p[0]=='M' && p[1]=='M')
    big = YES;
   else if (p[0]=='I' && p[1]=='I')
    big = NO;
   else
    return NO;
   if (png_exif_u16(p+2, big) != 42)
    return NO;
   ifd = png_exif_u32(p+4, big);
   *width = *height = 0;
   for (pass = 0; pass < 2; pass++) {
    uint32_t count, i;

    if (ifd + 2 > len)
     break;
    count = png_exif_u16(p+ifd, big);
    for (i = 0; i < count; i++) {
     const unsigned char *e = p + ifd + 2 + i*12;
     uint32_t tag, type, value;

     if (e + 12 > p + len)
      break;
     tag = png_exif_u16(e, big);
     type = png_exif_u16(e+2, big);
     value = (type == 3) ? png_exif_u16(e+8, big) : png_exif_u32(e+8, big);
     if (tag == 0xa002)
      *width = value;
     else if (tag == 0xa003)
      *height = value;
     else if (tag == 0x8769 && pass == 0)
      exifIfd = value;
    }
    if (pass == 0) {
     if (exifIfd == 0)
      break;
     ifd = exifIfd;
    }
   }
   return (*width != 0 && *height != 0);
}

-(CFDictionaryRef)copyPropertiesAtIndex:(unsigned)index options:(CFDictionaryRef)options {
   const unsigned char *bytes=[_png bytes];
   NSUInteger length=[_png length];
   NSUInteger pos=8;
   unsigned width=0,height=0,depth=0,colorType=0,interlace=0;
   BOOL hasAlpha=NO;
   BOOL hasSRGB=NO;
   unsigned sRGBIntent=0;
   BOOL hasExif=NO;
   uint32_t exifWidth=0,exifHeight=0;
   NSString *profileName=nil;
   NSMutableDictionary *props;

   if(index!=0 || length<16)
    return NULL;
   while(pos+12<=length){
    uint32_t chunkLength=png_be32(bytes+pos);
    const unsigned char *type=bytes+pos+4;
    const unsigned char *data=bytes+pos+8;

    if(pos+12+(NSUInteger)chunkLength>length)
     break;
    if(memcmp(type,"IHDR",4)==0 && chunkLength>=13){
     width=png_be32(data);
     height=png_be32(data+4);
     depth=data[8];
     colorType=data[9];
     interlace=data[12];
    }
    else if(memcmp(type,"sRGB",4)==0){
     profileName=@"sRGB IEC61966-2.1";
     hasSRGB=YES;
     sRGBIntent=(chunkLength>0)?data[0]:0;
    }
    else if(memcmp(type,"eXIf",4)==0)
     hasExif=png_exif_dimensions(data,(uint32_t)chunkLength,&exifWidth,&exifHeight);
    else if(memcmp(type,"iCCP",4)==0 && chunkLength>1){
     char name[80];
     NSUInteger n=0;
     while(n<(NSUInteger)chunkLength && n<sizeof(name)-1 && data[n]!='\0')
      n++;
     memcpy(name,data,n);
     name[n]='\0';
     profileName=[NSString stringWithUTF8String:name];
    }
    else if(memcmp(type,"tRNS",4)==0)
     hasAlpha=YES;
    else if(memcmp(type,"IEND",4)==0)
     break;
    pos+=12+chunkLength;
   }
   if(width==0 || height==0)
    return NULL;
   if(colorType==4 || colorType==6)
    hasAlpha=YES;
   props=[NSMutableDictionary dictionary];
   [props setObject:[NSNumber numberWithUnsignedInt:width] forKey:kO2ImagePropertyPixelWidth];
   [props setObject:[NSNumber numberWithUnsignedInt:height] forKey:kO2ImagePropertyPixelHeight];
   [props setObject:[NSNumber numberWithUnsignedInt:depth] forKey:@"Depth"];
   [props setObject:((colorType==0 || colorType==4)?@"Gray":@"RGB") forKey:@"ColorModel"];
   [props setObject:[NSNumber numberWithBool:hasAlpha] forKey:@"HasAlpha"];
   {
    NSMutableDictionary *pngProps=[NSMutableDictionary dictionary];

    [pngProps setObject:[NSNumber numberWithUnsignedInt:interlace] forKey:@"InterlaceType"];
    if(hasSRGB){
     [pngProps setObject:[NSNumber numberWithInt:0] forKey:@"Gamma"];
     [pngProps setObject:[NSArray arrayWithObjects:
       [NSNumber numberWithDouble:0.3127],[NSNumber numberWithDouble:0.329],
       [NSNumber numberWithDouble:0.64],[NSNumber numberWithDouble:0.33],
       [NSNumber numberWithDouble:0.3],[NSNumber numberWithDouble:0.6],
       [NSNumber numberWithDouble:0.15],[NSNumber numberWithDouble:0.06],nil]
       forKey:@"Chromaticities"];
     [pngProps setObject:[NSNumber numberWithUnsignedInt:sRGBIntent] forKey:@"sRGBIntent"];
    }
    [props setObject:pngProps forKey:@"{PNG}"];
   }
   if(profileName!=nil)
    [props setObject:profileName forKey:@"ProfileName"];
   if(hasExif){
    NSMutableDictionary *exif=[NSMutableDictionary dictionary];

    [exif setObject:[NSNumber numberWithUnsignedInt:exifWidth] forKey:@"PixelXDimension"];
    [exif setObject:[NSNumber numberWithUnsignedInt:exifHeight] forKey:@"PixelYDimension"];
    [props setObject:exif forKey:@"{Exif}"];
   }
   return (CFDictionaryRef)[props copy];
}

-(O2Image *)createImageAtIndex:(unsigned)index options:(CFDictionaryRef)options {
   int            width,height;
   int            comp,depth=8,model=1,alpha=kO2ImageAlphaLast,paletteCount=0;
   unsigned char  palette[256*3];
   unsigned char *pixels=stbi_png_load_from_memory([_png bytes],[_png length],&width,&height,&comp,STBI_rgb_alpha,&depth,&model,&alpha,palette,&paletteCount);
   int            bitsPerPixel=comp*depth;
   int            bytesPerRow=(bitsPerPixel/(sizeof(char)*8))*width;
   NSData        *bitmap;
   
   if(pixels==NULL)
    return nil;
    
/* Apple: CGImageSourceCreateImageAtIndex on a PNG keeps the source layout -
   gray stays 1 component, gray+alpha 2, RGB becomes 32bpp with a skipped
   alpha (kCGImageAlphaNoneSkipLast), RGBA is kCGImageAlphaLast, palette PNGs
   stay 8-bit indices with their colour space, and 16-bit samples are in host
   order.  The samples are unassociated, so pass them through unchanged. */
   bitmap=[[NSData alloc] initWithBytesNoCopy:pixels length:bytesPerRow*height];

    O2DataProvider *provider=O2DataProviderCreateWithCFData((CFDataRef)bitmap);
   O2ColorSpaceRef colorSpace;
   if (model == 5) {
      O2ColorSpaceRef base = O2ColorSpaceCreateDeviceRGB();
      colorSpace = [[O2ColorSpace_indexed alloc] initWithColorSpace:base hival:(unsigned)(paletteCount > 0 ? paletteCount - 1 : 0) bytes:palette];
      O2ColorSpaceRelease(base);
   } else if (model == 0) {
      colorSpace = O2ColorSpaceCreateDeviceGray();
   } else {
      colorSpace = O2ColorSpaceCreateDeviceRGB();
   }
   O2BitmapInfo bitmapInfo = (O2BitmapInfo)alpha | (depth==16 ? kO2BitmapByteOrder16Host : kO2BitmapByteOrderDefault);
   O2Image *image=[[O2Image alloc] initWithWidth:width height:height bitsPerComponent:depth bitsPerPixel:bitsPerPixel bytesPerRow:bytesPerRow
      colorSpace:colorSpace bitmapInfo:bitmapInfo decoder:NULL provider:provider decode:NULL interpolate:NO renderingIntent:kO2RenderingIntentDefault];
   if (image == nil && depth == 16) {
      /* O2Image has no 16-bit read functions yet: keep the historical
         8-bit decode (high byte, as PNG_TRANSFORM_STRIP_16 did). */
      unsigned char *p8 = malloc((size_t)width * height * comp);
      if (p8) {
         const unsigned char *src = pixels;
         for (size_t i = 0; i < (size_t)width * height * comp; i++) {
            uint16_t v;
            memcpy(&v, src + i * 2, sizeof v);
            p8[i] = (unsigned char)(v >> 8);
         }
         [bitmap release];
         [provider release];
         bitmap = [[NSData alloc] initWithBytesNoCopy:p8 length:(size_t)width * height * comp];
         provider = O2DataProviderCreateWithCFData((CFDataRef)bitmap);
         image = [[O2Image alloc] initWithWidth:width height:height bitsPerComponent:8 bitsPerPixel:comp*8 bytesPerRow:(int)(width * comp)
            colorSpace:colorSpace bitmapInfo:(O2BitmapInfo)alpha decoder:NULL provider:provider decode:NULL interpolate:NO renderingIntent:kO2RenderingIntentDefault];
      }
   }
      
   [colorSpace release];
   [provider release];
   [bitmap release];
   
   return image;
}


@end
