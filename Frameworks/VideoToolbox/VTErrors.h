/* SPDX-License-Identifier: MPL-2.0 */
#ifndef EDEN_VIDEOTOOLBOX_VTERRORS_H
#define EDEN_VIDEOTOOLBOX_VTERRORS_H

#include <VideoToolbox/VTBase.h>

#ifdef __cplusplus
extern "C" {
#endif

enum {
    kVTPropertyNotSupportedErr                  = -12900,
    kVTPropertyReadOnlyErr                      = -12901,
    kVTParameterErr                             = -12902,
    kVTInvalidSessionErr                        = -12903,
    kVTAllocationFailedErr                      = -12904,
    kVTPixelTransferNotSupportedErr             = -12905,
    kVTCouldNotFindVideoDecoderErr              = -12906,
    kVTCouldNotCreateInstanceErr                = -12907,
    kVTCouldNotFindVideoEncoderErr              = -12908,
    kVTVideoDecoderBadDataErr                   = -12909,
    kVTVideoDecoderUnsupportedDataFormatErr     = -12910,
    kVTVideoDecoderMalfunctionErr               = -12911,
    kVTVideoEncoderMalfunctionErr               = -12912,
    kVTVideoDecoderNotAvailableNowErr           = -12913,
    kVTImageRotationNotSupportedErr             = -12914,
    kVTPixelRotationNotSupportedErr             = -12914,
    kVTVideoEncoderNotAvailableNowErr           = -12915,
    kVTFormatDescriptionChangeNotSupportedErr   = -12916,
    kVTInsufficientSourceColorDataErr           = -12917,
    kVTCouldNotCreateColorCorrectionDataErr     = -12918,
    kVTColorSyncTransformConvertFailedErr       = -12919,
    kVTVideoDecoderAuthorizationErr             = -12210,
    kVTVideoEncoderAuthorizationErr             = -12211,
    kVTColorCorrectionPixelTransferFailedErr    = -12212,
    kVTMultiPassStorageIdentifierMismatchErr    = -12213,
    kVTMultiPassStorageInvalidErr               = -12214,
    kVTFrameSiloInvalidTimeStampErr             = -12215,
    kVTFrameSiloInvalidTimeRangeErr             = -12216,
    kVTCouldNotFindTemporalFilterErr            = -12217,
    kVTPixelTransferNotPermittedErr             = -12218,
    kVTColorCorrectionImageRotationFailedErr    = -12219,
    kVTVideoDecoderRemovedErr                   = -17690,
    kVTSessionMalfunctionErr                    = -17691,
    kVTVideoDecoderNeedsRosettaErr              = -17692,
    kVTVideoEncoderNeedsRosettaErr              = -17693,
    kVTVideoDecoderReferenceMissingErr          = -17694,
    kVTVideoDecoderCallbackMessagingErr         = -17695,
    kVTVideoDecoderUnknownErr                   = -17696
};

typedef CF_OPTIONS(uint32_t, VTDecodeFrameFlags) {
    kVTDecodeFrame_EnableAsynchronousDecompression = 1u << 0,
    kVTDecodeFrame_DoNotOutputFrame                = 1u << 1,
    kVTDecodeFrame_1xRealTimePlayback              = 1u << 2,
    kVTDecodeFrame_EnableTemporalProcessing        = 1u << 3
};

typedef CF_OPTIONS(uint32_t, VTDecodeInfoFlags) {
    kVTDecodeInfo_Asynchronous       = 1u << 0,
    kVTDecodeInfo_FrameDropped       = 1u << 1,
    kVTDecodeInfo_ImageBufferModifiable = 1u << 2,
    kVTDecodeInfo_SkippedLeadingFrameDropped = 1u << 3
};

typedef CF_OPTIONS(uint32_t, VTEncodeInfoFlags) {
    kVTEncodeInfo_Asynchronous = 1u << 0,
    kVTEncodeInfo_FrameDropped = 1u << 1
};

#ifdef __cplusplus
}
#endif

#endif /* EDEN_VIDEOTOOLBOX_VTERRORS_H */
