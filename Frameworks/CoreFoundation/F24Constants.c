/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * Public CFString constants that Apple's CoreFoundation exports but this
 * tree did not define yet. Values are host-probed (out/F24/sym/constants.host.txt
 * committed as evidence; not guessed).
 */

#include <CoreFoundation/CFBase.h>
#include <CoreFoundation/CFString.h>
#include <CoreFoundation/CFLocale.h>
#include <CoreFoundation/CFURL.h>

const CFStringRef kCFURLFileResourceTypeNamedPipe = CFSTR("NSURLFileResourceTypeNamedPipe");
const CFStringRef kCFURLFileResourceTypeCharacterSpecial = CFSTR("NSURLFileResourceTypeCharacterSpecial");
const CFStringRef kCFURLFileResourceTypeDirectory = CFSTR("NSURLFileResourceTypeDirectory");
const CFStringRef kCFURLFileResourceTypeBlockSpecial = CFSTR("NSURLFileResourceTypeBlockSpecial");
const CFStringRef kCFURLFileResourceTypeRegular = CFSTR("NSURLFileResourceTypeRegular");
const CFStringRef kCFURLFileResourceTypeSymbolicLink = CFSTR("NSURLFileResourceTypeSymbolicLink");
const CFStringRef kCFURLFileResourceTypeSocket = CFSTR("NSURLFileResourceTypeSocket");
const CFStringRef kCFURLFileResourceTypeUnknown = CFSTR("NSURLFileResourceTypeUnknown");

const CFStringRef kCFURLUbiquitousItemDownloadingStatusNotDownloaded = CFSTR("NSURLUbiquitousItemDownloadingStatusNotDownloaded");
const CFStringRef kCFURLUbiquitousItemDownloadingStatusDownloaded = CFSTR("NSURLUbiquitousItemDownloadingStatusDownloaded");
const CFStringRef kCFURLUbiquitousItemDownloadingStatusCurrent = CFSTR("NSURLUbiquitousItemDownloadingStatusCurrent");

const CFStringRef kCFErrorLocalizedFailureKey = CFSTR("NSLocalizedFailure");
const CFStringRef kCFNumberFormatterMinGroupingDigits = CFSTR("kCFNumberFormatterMinGroupingDigitsKey");

const CFCalendarIdentifier kCFBanglaCalendar = CFSTR("bangla");
const CFCalendarIdentifier kCFDangiCalendar = CFSTR("dangi");
const CFCalendarIdentifier kCFGujaratiCalendar = CFSTR("gujarati");
const CFCalendarIdentifier kCFKannadaCalendar = CFSTR("kannada");
const CFCalendarIdentifier kCFMalayalamCalendar = CFSTR("malayalam");
const CFCalendarIdentifier kCFMarathiCalendar = CFSTR("marathi");
const CFCalendarIdentifier kCFOdiaCalendar = CFSTR("odia");
const CFCalendarIdentifier kCFTamilCalendar = CFSTR("tamil");
const CFCalendarIdentifier kCFTeluguCalendar = CFSTR("telugu");
const CFCalendarIdentifier kCFVietnameseCalendar = CFSTR("vietnamese");
const CFCalendarIdentifier kCFVikramCalendar = CFSTR("vikram");
