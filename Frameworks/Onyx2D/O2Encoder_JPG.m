#import <Onyx2D/O2Encoder_JPG.h>
#import <Onyx2D/O2ImageDestination.h>

#ifdef LIBJPEG_PRESENT
#import <jpeglib.h>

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
	
	uint8_t* outbuffer = NULL;
	
	struct jpeg_compress_struct cinfo = {0};
	struct jpeg_error_mgr jerr;
	
	cinfo.err = jpeg_std_error(&jerr);
	jpeg_create_compress(&cinfo);
	jpeg_mem_dest(&cinfo, &outbuffer, &length);
	
	cinfo.image_width = width;
	cinfo.image_height = height;
	cinfo.input_components = gray?1:3;
	cinfo.in_color_space = gray?JCS_GRAYSCALE:JCS_RGB;

	jpeg_set_defaults(&cinfo);

    NSNumber *dpi = [properties objectForKey:(NSString *)kO2ImageDestinationDPI];
	if (dpi) {
        int dpiValue = 0;
        CFNumberGetValue((CFNumberRef)dpi, kCFNumberIntType, &dpiValue);
        cinfo.density_unit = 1;		/* DPI */
        cinfo.X_density = dpiValue;		/* Horizontal pixel density */
        cinfo.Y_density = dpiValue;		/* Vertical pixel density */
	}

	NSNumber *compression = [properties objectForKey:(NSString *)kO2ImageDestinationLossyCompressionQuality];
	if (compression) {
		double q = 0.0;
		CFNumberGetValue((CFNumberRef)compression, kCFNumberDoubleType, &q);
		jpeg_set_quality(&cinfo, (int)(100*q), TRUE);
		if (q >= 1.0) {
			int ci;
			for (ci = 0; ci < cinfo.num_components; ci++) {
				cinfo.comp_info[ci].h_samp_factor = 1;
				cinfo.comp_info[ci].v_samp_factor = 1;
			}
		}
	}
	else {
		jpeg_add_quant_table(&cinfo, 0, kAppleJPEGQuant0, 100, TRUE);
		jpeg_add_quant_table(&cinfo, 1, kAppleJPEGQuant1, 100, TRUE);
	}
	cinfo.dct_method = JDCT_ISLOW;
	
	jpeg_start_compress(&cinfo, TRUE);
	
	O2argb8u imageRowBuffer[width];						 // a ARGB pixel row
	uint8_t rgbdata[width*cinfo.input_components];       // a RGB pixel row
	JSAMPROW row_pointer[1];							 // Array of a single row
	row_pointer[0] = rgbdata;
	while (cinfo.next_scanline < cinfo.image_height) {
		// Read a single row in argb u8 format
		O2argb8u *imageRow=image->_read_argb8u(image,0,cinfo.next_scanline,imageRowBuffer,width);
		if(imageRow==NULL) {
			imageRow=imageRowBuffer;
		}
		if(gray)
			pack_argb8u_as_gray8u(imageRow, width, rgbdata);
		else
			pack_argb8u_as_rgb8u(imageRow, width, rgbdata);
		
		jpeg_write_scanlines(&cinfo, row_pointer, 1);
	}
	
	jpeg_finish_compress(&cinfo);
	
	O2DataConsumerPutBytes(self->_consumer,outbuffer,length);
	
	jpeg_destroy_compress(&cinfo);
	
	free(outbuffer);
}

#endif
