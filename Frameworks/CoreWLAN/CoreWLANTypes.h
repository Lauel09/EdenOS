/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * CoreWLANTypes.h -- Apple CoreWLAN compatible types and error codes.
 */

#ifndef _COREWLAN_TYPES_H
#define _COREWLAN_TYPES_H

#import <Foundation/NSObjCRuntime.h>
#import <Foundation/NSObject.h>
#import <Foundation/NSString.h>
#import <Foundation/NSError.h>

#ifndef NS_ENUM
#define NS_ENUM(_type, _name) enum _name : _type _name; enum _name : _type
#endif

extern NSString * const CWErrorDomain;

typedef NS_ENUM(NSInteger, CWErr) {
    kCWNoErr                          = 0,
    kCWEAPOLErr                       = 1,
    kCWInvalidParameterErr            = -3900,
    kCWNoMemoryErr                    = -3901,
    kCWUnknownErr                     = -3902,
    kCWNotSupportedErr                = -3903,
    kCWInvalidFormatErr               = -3904,
    kCWTimeoutErr                     = -3905,
    kCWUnspecifiedFailureErr          = -3906,
    kCWUnsupportedCapabilitiesErr     = -3907,
    kCWReassociationDeniedErr         = -3908,
    kCWAssociationDeniedErr           = -3909,
    kCWAuthenticationAlgorithmUnsupportedErr = -3910,
    kCWInvalidAuthenticationSequenceNumberErr = -3911,
    kCWChallengeFailureErr            = -3912,
    kCWAPFullErr                      = -3913,
    kCWUnsupportedRateSetErr          = -3914,
    kCWShortSlotUnsupportedErr        = -3915,
    kCWDSSSOFDMUnsupportedErr         = -3916,
    kCWInvalidInformationElementErr   = -3917,
    kCWInvalidGroupCipherErr          = -3918,
    kCWInvalidPairwiseCipherErr       = -3919,
    kCWInvalidAKMPErr                 = -3920,
    kCWUnsupportedRSNVersionErr       = -3921,
    kCWInvalidRSNCapabilitiesErr      = -3922,
    kCWCipherSuiteRejectedErr         = -3923,
    kCWInvalidPMKErr                  = -3924,
    kCWSupplicantTimeoutErr           = -3925,
    kCWHTFeaturesNotSupportedErr      = -3926,
    kCWPCOTransitionTimeNotSupportedErr = -3927,
    kCWReferenceNotBoundErr           = -3928,
    kCWIPCFailureErr                  = -3929,
    kCWOperationNotPermittedErr       = -3930,
    kCWErrnoErr                       = -3931
};

typedef NS_ENUM(NSInteger, CWSecurity) {
    kCWSecurityNone                 = 0,
    kCWSecurityWEP                  = 1,
    kCWSecurityWPAPersonal          = 2,
    kCWSecurityWPAPersonalMixed     = 3,
    kCWSecurityWPA2Personal         = 4,
    kCWSecurityPersonal             = 5,
    kCWSecurityDynamicWEP           = 6,
    kCWSecurityWPAEnterprise        = 7,
    kCWSecurityWPAEnterpriseMixed   = 8,
    kCWSecurityWPA2Enterprise       = 9,
    kCWSecurityEnterprise           = 10,
    kCWSecurityWPA3Personal         = 11,
    kCWSecurityWPA3Enterprise       = 12,
    kCWSecurityWPA3Transition       = 13,
    kCWSecurityUnknown              = NSIntegerMax
};

typedef NS_ENUM(NSInteger, CWChannelBand) {
    kCWChannelBandUnknown = 0,
    kCWChannelBand2GHz    = 1,
    kCWChannelBand5GHz    = 2,
    kCWChannelBand6GHz    = 3
};

typedef NS_ENUM(NSInteger, CWChannelWidth) {
    kCWChannelWidthUnknown = 0,
    kCWChannelWidth20MHz   = 1,
    kCWChannelWidth40MHz   = 2,
    kCWChannelWidth80MHz   = 3,
    kCWChannelWidth160MHz  = 4
};

#endif /* _COREWLAN_TYPES_H */
