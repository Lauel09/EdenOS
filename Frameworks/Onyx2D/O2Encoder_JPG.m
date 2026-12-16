#import <Onyx2D/O2Encoder_JPG.h>
#import <Onyx2D/O2ImageDestination.h>

#ifdef LIBJPEG_PRESENT
#import <jpeglib.h>
#import <math.h>

static const unsigned int kAppleJPEGQuant0[64] = {
  2, 2, 2, 3, 5, 6, 8, 10,
  2, 2, 2, 3, 5, 6, 8, 10,
  2, 2, 3, 5, 6, 8, 10, 12,
  3, 3, 5, 6, 8, 10, 12, 14,
  5, 5, 6, 8, 10, 12, 14, 15,
  6, 6, 8, 10, 12, 14, 15, 15,
  8, 8, 10, 12, 14, 15, 15, 15,
  10, 10, 12, 14, 15, 15, 15, 15,
};
static const unsigned int kAppleJPEGQuant1[64] = {
  2, 2, 4, 7, 16, 16, 16, 16,
  2, 4, 4, 11, 16, 16, 16, 16,
  4, 4, 9, 16, 16, 16, 16, 16,
  7, 11, 16, 16, 16, 16, 16, 16,
  16, 16, 16, 16, 16, 16, 16, 16,
  16, 16, 16, 16, 16, 16, 16, 16,
  16, 16, 16, 16, 16, 16, 16, 16,
  16, 16, 16, 16, 16, 16, 16, 16,
};


/* Host quantisation model (Docs/compat/F153.md, fitq12): the default
   (and explicit 0.75) tables are the integer Apple tables above; other
   qualities scale fitted base tables by f(q) interpolated on the
   measured grid. q >= 0.999 uses all-ones tables. */
static const double kQuantB0[64] = {
    1.9485737535578487, 1.9485737535578487, 1.9485737535578487, 3.3436782350867498, 4.7264059859536891, 6.3973756836328937, 8.0754389291904403, 9.7334731769928169,
    1.9485737535578487, 1.9485737535578487, 1.9485737535578487, 3.3436782350867498, 4.7264059859536891, 6.3973756836328937, 8.0754389291904403, 9.7334731769928169,
    1.9485737535578487, 1.9485737535578487, 3.3436782350867498, 4.7264059859536891, 6.3973756836328937, 8.0754389291904403, 9.7334731769928169, 11.701354638711104,
    3.3436782350867498, 3.3436782350867498, 4.7264059859536891, 6.3973756836328937, 8.0754389291904403, 9.7334731769928169, 11.701354638711104, 13.653797209962582,
    4.7264059859536891, 4.7264059859536891, 6.3973756836328937, 8.0754389291904403, 9.7334731769928169, 11.701354638711104, 13.653797209962582, 15.322322364390612,
    6.3973756836328937, 6.3973756836328937, 8.0754389291904403, 9.7334731769928169, 11.701354638711104, 13.653797209962582, 15.322322364390612, 15.322322364390612,
    8.0754389291904403, 8.0754389291904403, 9.7334731769928169, 11.701354638711104, 13.653797209962582, 15.322322364390612, 15.322322364390612, 15.322322364390612,
    9.7334731769928169, 9.7334731769928169, 11.701354638711104, 13.653797209962582, 15.322322364390612, 15.322322364390612, 15.322322364390612, 15.322322364390612,
};
static const double kQuantB1[64] = {
    2.3716793454192544, 2.4967816596072567, 3.9032177670580128, 6.6871299100025299, 16.008469119825119, 16.008469119825119, 16.008469119825119, 16.008469119825119,
    2.4967816596072567, 3.6194641373852741, 3.6194641373852741, 10.864567802688541, 16.008469119825119, 16.008469119825119, 16.008469119825119, 16.008469119825119,
    3.9032177670580128, 3.6194641373852741, 8.9109879047869054, 16.008469119825119, 16.008469119825119, 16.008469119825119, 16.008469119825119, 16.008469119825119,
    6.6871299100025299, 10.864567802688541, 16.008469119825119, 16.008469119825119, 16.008469119825119, 16.008469119825119, 16.008469119825119, 16.008469119825119,
    16.008469119825119, 16.008469119825119, 16.008469119825119, 16.008469119825119, 16.008469119825119, 16.008469119825119, 16.008469119825119, 16.008469119825119,
    16.008469119825119, 16.008469119825119, 16.008469119825119, 16.008469119825119, 16.008469119825119, 16.008469119825119, 16.008469119825119, 16.008469119825119,
    16.008469119825119, 16.008469119825119, 16.008469119825119, 16.008469119825119, 16.008469119825119, 16.008469119825119, 16.008469119825119, 16.008469119825119,
    16.008469119825119, 16.008469119825119, 16.008469119825119, 16.008469119825119, 16.008469119825119, 16.008469119825119, 16.008469119825119, 16.008469119825119,
};
static const double kQuantFGrid[][2] = {{0.0, 14.368586055069164}, {0.05, 14.305829644656633}, {0.1, 13.928014334664741}, {0.15, 12.989877393070426}, {0.2, 11.429427029339548}, {0.25, 9.5652689708624106}, {0.3, 7.6891619346457816}, {0.35, 6.0641580022886821}, {0.4, 4.6906459930665756}, {0.45, 3.6798441572306073}, {0.5, 2.8736145721146489}, {0.55, 2.2596438955708438}, {0.6, 1.8192803824031281}, {0.65, 1.4413712649525676}, {0.7, 1.1903408585180031}, {0.75, 1}, {0.8, 0.82076769675692429}, {0.85, 0.69191851318356479}, {0.9, 0.57310768419386304}, {0.95, 0.50307304561859034}, {0.99, 0.4405717204043928}};

static double apple_quant_f(double q)
{
    int n = (int)(sizeof(kQuantFGrid) / sizeof(kQuantFGrid[0]));
    if (q <= kQuantFGrid[0][0]) return kQuantFGrid[0][1];
    for (int i = 1; i < n; i++) {
        if (q <= kQuantFGrid[i][0]) {
            double span = kQuantFGrid[i][0] - kQuantFGrid[i - 1][0];
            double t = span > 0 ? (q - kQuantFGrid[i - 1][0]) / span : 0;
            return kQuantFGrid[i - 1][1] + t * (kQuantFGrid[i][1] - kQuantFGrid[i - 1][1]);
        }
    }
    return kQuantFGrid[n - 1][1];
}

static void apple_quant_tables(BOOL hasQuality, double q, BOOL cmyk, unsigned int out0[64], unsigned int out1[64])
{
    if (hasQuality && q >= 0.999) {
        for (int i = 0; i < 64; i++) { out0[i] = 1; out1[i] = 1; }
        return;
    }
    if (!hasQuality || (q > 0.749999 && q < 0.750001)) {
        for (int i = 0; i < 64; i++) { out0[i] = kAppleJPEGQuant0[i]; out1[i] = kAppleJPEGQuant1[i]; }
        if (cmyk) { out1[1] = 3; out1[8] = 3; }
        return;
    }
    double f = apple_quant_f(q);
    for (int i = 0; i < 64; i++) {
        long v0 = lrint(kQuantB0[i] * f);
        long v1 = lrint(kQuantB1[i] * f);
        out0[i] = (unsigned int)(v0 < 1 ? 1 : (v0 > 255 ? 255 : v0));
        out1[i] = (unsigned int)(v1 < 1 ? 1 : (v1 > 255 ? 255 : v1));
    }
}

O2JPGEncoderRef O2JPGEncoderCreate(O2DataConsumerRef consumer) {
   O2JPGEncoderRef self=NSZoneCalloc(NULL,1,sizeof(struct O2JPGEncoder));
   self->_consumer=(id)CFRetain(consumer);
   return self;
}

void O2JPGEncoderDealloc(O2JPGEncoderRef self) {
   if(self->_consumer!=NULL)
    CFRelease(self->_consumer);
   NSZoneFree(NULL,self);
}

static void pack_argb8u_as_rgb8u(O2argb8u *imageRow,size_t width,uint8_t *rowbuffer)
{
	while (width--) {
		O2argb8u pixel=*imageRow++;
		*rowbuffer++=pixel.r;
		*rowbuffer++=pixel.g;
		*rowbuffer++=pixel.b;
	}
}

static void pack_argb8u_as_gray8u(O2argb8u *imageRow,size_t width,uint8_t *rowbuffer)
{
	while (width--) {
		O2argb8u pixel=*imageRow++;
		*rowbuffer++=pixel.r;
	}
}
void O2JPGEncoderWriteImage(O2JPGEncoderRef self,O2ImageRef image,CFDictionaryRef props) 
{
	NSDictionary *properties = (NSDictionary *)props;
	
	unsigned long length = 0;
	size_t width = O2ImageGetWidth(image);
	size_t height = O2ImageGetHeight(image);
	O2ColorSpaceRef colorSpace=O2ImageGetColorSpace(image);
	bool gray=(colorSpace!=NULL && O2ColorSpaceGetModel(colorSpace)==kO2ColorSpaceModelMonochrome);
	bool cmyk=(colorSpace!=NULL && O2ColorSpaceGetModel(colorSpace)==kO2ColorSpaceModelCMYK);
	
	uint8_t* outbuffer = NULL;
	
	struct jpeg_compress_struct cinfo = {0};
	struct jpeg_error_mgr jerr;
	
	cinfo.err = jpeg_std_error(&jerr);
	jpeg_create_compress(&cinfo);
	jpeg_mem_dest(&cinfo, &outbuffer, &length);
	
	cinfo.image_width = width;
	cinfo.image_height = height;
	cinfo.input_components = gray?1:(cmyk?4:3);
	cinfo.in_color_space = gray?JCS_GRAYSCALE:(cmyk?JCS_CMYK:JCS_RGB);

	jpeg_set_defaults(&cinfo);
	
    NSNumber *dpi = [properties objectForKey:(NSString *)kO2ImageDestinationDPI];
	if (dpi) {
        int dpiValue = 0;
        CFNumberGetValue((CFNumberRef)dpi, kCFNumberIntType, &dpiValue);
        cinfo.density_unit = 1;
        cinfo.X_density = dpiValue;
        cinfo.Y_density = dpiValue;
	}

	BOOL hasQuality = NO;
	double q = 0.75;
	NSNumber *compression = [properties objectForKey:(NSString *)kO2ImageDestinationLossyCompressionQuality];
	if (compression) {
		CFNumberGetValue((CFNumberRef)compression, kCFNumberDoubleType, &q);
		hasQuality = YES;
	}
	unsigned int quant0[64], quant1[64];
	apple_quant_tables(hasQuality, q, cmyk, quant0, quant1);
	jpeg_add_quant_table(&cinfo, 0, quant0, 100, TRUE);
	if (!gray) jpeg_add_quant_table(&cinfo, 1, quant1, 100, TRUE);
	if (cmyk || (hasQuality && q >= 0.999)) {
		int ci;
		for (ci = 0; ci < cinfo.num_components; ci++) {
			cinfo.comp_info[ci].h_samp_factor = 1;
			cinfo.comp_info[ci].v_samp_factor = 1;
		}
	}
	if (cmyk) {
		int ci;
		cinfo.write_JFIF_header = TRUE;
		cinfo.write_Adobe_marker = TRUE;
		/* Host SOF/SOS use component ids 1..4, not libjpeg's C,M,Y,K. */
		for (ci = 0; ci < cinfo.num_components; ci++)
			cinfo.comp_info[ci].component_id = ci + 1;
		for (ci = 0; ci < cinfo.num_components; ci++) {
			cinfo.comp_info[ci].quant_tbl_no = ci == 0 ? 0 : 1;
			cinfo.comp_info[ci].dc_tbl_no = ci == 0 ? 0 : 1;
			cinfo.comp_info[ci].ac_tbl_no = ci == 0 ? 0 : 1;
		}
	}
	cinfo.dct_method = JDCT_ISLOW;
	cinfo.restart_in_rows = 1;
	
	jpeg_start_compress(&cinfo, TRUE);
	
	O2argb8u imageRowBuffer[width];
	uint8_t rgbdata[width*cinfo.input_components];
	JSAMPROW row_pointer[1];
	row_pointer[0] = rgbdata;
	CFDataRef rawProvider = cmyk ? O2DataProviderCopyData(O2ImageGetDataProvider(image)) : NULL;
	while (cinfo.next_scanline < cinfo.image_height) {
		if (cmyk && rawProvider != NULL) {
			size_t y = cinfo.next_scanline;
			unsigned bpc = O2ImageGetBitsPerComponent(image);
			const uint8_t *rowp = CFDataGetBytePtr(rawProvider) + y * O2ImageGetBytesPerRow(image);
			if (bpc == 16) {
				BOOL little = (O2ImageGetBitmapInfo(image) & kO2BitmapByteOrderMask) == kO2BitmapByteOrder16Little;
				size_t x;
				for (x = 0; x < width; x++) {
					const uint8_t *sp = rowp + x * 8;
					for (int c = 0; c < 4; c++) {
						unsigned v = little ? (sp[c*2] | (sp[c*2+1] << 8)) : ((sp[c*2] << 8) | sp[c*2+1]);
						rgbdata[x*4+c] = (uint8_t)(v >> 8);
					}
				}
			} else {
				memcpy(rgbdata, rowp, width * 4);
			}
		} else {
			O2argb8u *imageRow=image->_read_argb8u(image,0,cinfo.next_scanline,imageRowBuffer,width);
			if(imageRow==NULL) {
				imageRow=imageRowBuffer;
			}
			if(gray)
				pack_argb8u_as_gray8u(imageRow, width, rgbdata);
			else if(cmyk) {
				size_t x;
				for (x = 0; x < width; x++) {
					O2argb8u px = imageRow[x];
					rgbdata[x*4+0] = (uint8_t)(255 - px.r);
					rgbdata[x*4+1] = (uint8_t)(255 - px.g);
					rgbdata[x*4+2] = (uint8_t)(255 - px.b);
					rgbdata[x*4+3] = (uint8_t)(255 - px.a);
				}
			}
			else
				pack_argb8u_as_rgb8u(imageRow, width, rgbdata);
		}
		
		jpeg_write_scanlines(&cinfo, row_pointer, 1);
	}
	if (rawProvider != NULL) CFRelease(rawProvider);
	
	jpeg_finish_compress(&cinfo);
	
	O2DataConsumerPutBytes(self->_consumer,outbuffer,length);
	
	jpeg_destroy_compress(&cinfo);
	
	free(outbuffer);
}

#endif
