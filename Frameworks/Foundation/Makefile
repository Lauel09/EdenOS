MK_WERROR = no
MK_OBJC_RUNTIME = no
CXXSTD = gnu++14

FRAMEWORK = Foundation
FMWK_VERSION = C
INFO_PLIST = Info.plist
RESOURCES_DIRS = English.lproj
RESOURCES_FILES != cd ${.CURDIR}; echo NSCharacterSet/*.bitmap NSTimeZone/NSTimeZoneAbbreviations.plist
HEADERS != cd ${.CURDIR}; echo Headers/Foundation/* Headers/*.h \
	platform_posix/NSSocket_bsd.h NSUserNotification.h
SLF = /System/Library/Frameworks
INSTALL_NAME_DIR = ${SLF}/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}

# NSobjc_msgSendv marshaller is per-arch assembly (lane A12, D12 arm64):
# the x86_64 file cannot assemble for AArch64, so select by TARGET_ARCH.
# AAPCS64 mirror: NSObject/msgSendv-Darwin_arm64.s (Docs/arm64/A12.md).
.if ${TARGET_ARCH} == "arm64" || ${TARGET_ARCH} == "aarch64"
MSGSENDV_SRC = NSObject/msgSendv-Darwin_arm64.s
FORWARDING_ASM_SRC = NSObject/forwarding-Darwin_arm64.s
.else
MSGSENDV_SRC = NSObject/msgSendv-Darwin_x86_64.s
FORWARDING_ASM_SRC = NSObject/forwarding-Darwin_x86_64.s
.endif

SRCS = 	NSFormatter.m \
	NSUserNotification.m \
	${MSGSENDV_SRC} \
	${FORWARDING_ASM_SRC} \
	NSDictionary/NSEnumerator_dictionaryObjects.m \
	NSDictionary/NSMutableDictionary.m \
	NSDictionary/NSEnumerator_dictionaryKeys.m \
	NSDictionary/NSDictionary.m \
	NSDictionary/NSMutableDictionary_mapTable.m \
	NSDictionary/NSDictionary_mapTable.m \
	NSArchiver.m \
	NSAssertionHandler.m \
	NSCFTypeClasses.m \
	NSBlocks.m \
	NSTimeZone/NSTimeZone.m \
	NSTimeZone/NSTimeZone_absolute.m \
	NSTimeZone/NSTimeZoneTransition.m \
	NSTimeZone/NSTimeZoneType.m \
	NSStream/NSOutputStream_socket.m \
	NSStream/NSSelectInputSourceSet.m \
	NSStream/NSFileHandle_stream.m \
	NSStream/NSFileHandle.m \
	NSStream/NSSocket.m \
	NSStream/CFSSLHandler.m \
	NSStream/NSInputStream.m \
	NSStream/NSOutputStream_buffer.m \
	NSStream/NSOutputStream_data.m \
	NSStream/NSOutputStream_file.m \
	NSStream/NSSelectSet.m \
	NSStream/NSOutputStream.m \
	NSStream/NSStream.m \
	NSStream/NSInputStream_socket.m \
	NSStream/NSInputStream_file.m \
	NSStream/NSSelectInputSource.m \
	NSStream/NSInputStream_data.m \
	NSGarbageCollector.m \
	NSScanner/NSScanner.m \
	NSScanner/NSScanner_concrete.m \
	NSNotificationCenter/NSNotificationCenter.m \
	NSNotificationCenter/NSObjectToObservers.m \
	NSNotificationCenter/NSNotificationObserver.m \
	NSInvocation.m \
	NSIndexPath.m \
	NSJSONSerialization.m \
	NSRegularExpression.m \
	NSDataDetector.m \
	NSXPCConnection.m \
	NSXPCListener.m \
	NSAppleScript.m \
	NSScriptCommand.m \
	NSExtensionMain.m \
	NSScript/NSScriptWhoseTests.m \
	NSEnumerator.m \
	NSException/debugHelpers.m \
	NSException/NSException.m \
	NSException/NSRaise.m \
	NSStringsFileFormat/NSStringsFileParser.m \
	NSNetService/bonjour.m \
	NSNetService/NSNetServices.m \
	NSDebug.m \
	NSSortDescriptor.m \
	NSRange.m \
	NSConcreteDirectoryEnumerator.m \
	NSPointerArray.m \
	NSUndoManager/NSUndoManager.m \
	NSUndoManager/NSUndoGroup.m \
	NSError.m \
	NSKeyedArchiving/NSKeyedUnarchiver.m \
	NSKeyedArchiving/NSKeyedArchiver.m \
	NSSpellServer.m \
	NSPipe.m \
	NSByteOrder.m \
	NSNumberFormatter.m \
	NSHashTable.m \
	NSUnit.m \
	NSDirectoryEnumerator.m \
	NSProcessInfo.m \
	NSUUID.m \
	NSOrderedSet.m \
	NSCache.m \
	NSConstantKeys.m \
	NSAppCompatFoundation.m \
	NSByteCountFormatter.m \
	NSQuantityFormatters.m \
	NSListFormatter.m \
	NSRelativeDateTimeFormatter.m \
	NSMeasurementFormatter.m \
	NSPersonNameComponents.m \
	NSPersonNameComponentsFormatter.m \
	NSOrderedCollectionChange.m \
	NSOrderedCollectionDifference.m \
	NSMorphology.m \
	NSInflectionRule.m \
	NSISO8601DateFormatter.m \
	NSProgress.m \
	NSUserActivity.m \
	NSDateComponentsFormatter.m \
	NSDateInterval.m \
	NSDateIntervalFormatter.m \
	NSFileWrapper.m \
	NSURLComponents.m \
	NSNumber/NSConstantIntegerNumber.m \
	NSNumber/NSConstantDoubleNumber.m \
	NSNumber/NSConstantFloatNumber.m \
	NSArray/NSConstantArray.m \
	NSDictionary/NSConstantDictionary.m \
	NSData/NSData.m \
	NSData/NSData_mapped.m \
	NSData/NSData_concrete.m \
	NSData/NSMutableData.m \
	NSData/NSMutableData_concrete.m \
	NSUnarchiver.m \
	NSURL/NSURLCredential.m \
	NSURL/NSHTTPURLResponse.m \
	NSURL/NSURLAuthenticationChallenge.m \
	NSURL/NSMutableURLRequest.m \
	NSURL/NSURLCredentialStorage.m \
	NSURL/NSURLDownload.m \
	NSURL/NSURLError.m \
	NSURL/NSURL.m \
	NSURL/NSURLRequest.m \
	NSURL/NSURLHandle.m \
	NSURL/NSURLProtectionSpace.m \
	NSURL/NSURLFileTypeMappings.m \
	NSURL/NSURLConnectionState.m \
	NSURL/NSURLConnection.m \
	NSURL/NSURLResponse.m \
	NSURL/NSURLCache.m \
	NSURL/NSURLProtocol_http.m \
	NSURL/NSCachedURLResponse.m \
	NSURL/NSURLProtocol.m \
	xml/NSXMLDocument.m \
	xml/NSXMLParser.m \
	xml/NSXMLNode.m \
	xml/NSXMLDTD.m \
	xml/NSXMLDTDNode.m \
	xml/NSXMLElement.m \
	NSKeyValueCoding/NSDictionary+KVC.m \
	NSKeyValueCoding/NSKVCMutableArray.m \
	NSKeyValueCoding/NSKVOInfoPerObject.m \
	NSKeyValueCoding/NSString+KVCAdditions.m \
	NSKeyValueCoding/NSKeyValueCoding.m \
	NSKeyValueCoding/NSKeyValueObserving.m \
	NSKeyValueCoding/NSKeyObserver.m \
	NSKeyValueCoding/NSArray+KVC.m \
	NSKeyValueCoding/NSSet+KVC.m \
	NSKeyValueCoding/NSKeyPathObserver.m \
	NSPointerFunctions.m \
	NSOrthography.m \
	NSString/NSCFString.m \
	NSString/NSDarwinString.m \
	NSString/NSStringUTF8.m \
	NSString/NSString_placeholder.m \
	NSString/NSMutableString.m \
	NSString/NSString_unicode.m \
	NSString/NSPathUtilities.m \
	NSString/NSString_nextstep.m \
	NSString/unibuffer.m \
	NSString/NSString_win1252.m \
	NSString/NSString_nextstepCString.m \
	NSString/NSUnicodeCaseMapping.m \
	NSString/NSString.m \
	NSString/NSStringSymbol.m \
	NSString/NSStringFormatter.m \
	NSString/NSConstantString-Impl.m \
	NSString/NSConstantString_tiny-Impl.m \
	NSString/NSMutableString_unicodePtr.m \
	NSString/NSString_isoLatin1.m \
	NSString/NSString_macOSRoman.m \
	NSString/NSString_unicodePtr.m \
	NSString/NSString_cString.m \
	NSString/NSStringFileIO.m \
	NSString/NSStringEncoder.m \
	NSString/NSString_isoLatin2.m \
	NSSpellEngine.m \
	NSConnection/NSConnection.m \
	NSConnection/NSDistantObject.m \
	NSConnection/NSSocketPort.m \
	NSConnection/NSPortCoder.m \
	NSConnection/NSProtocolChecker.m \
	NSConnection/NSPortMessage.m \
	NSConnection/NSMessagePort.m \
	NSConnection/NSPort.m \
	NSConnection/NSMachPort.m \
	NSNull.m \
	NSHTTPCookie/NSHTTPCookieStorage.m \
	NSHTTPCookie/NSHTTPCookie.m \
	NSLocale.m \
	NSNotificationQueue/NSNotificationQueue.m \
	NSNotificationQueue/NSNotificationAndModes.m \
	NSMapTable.m \
	NSAppleEventDescriptor.m \
	NSAppleEventManager.m \
	NSItemProvider.m \
	NSURLSession.m \
	NSURLSessionMetrics.m \
	NSAutoreleasePool/NSAutoreleasePool.m \
	NSValueTransformer/NSValueTransformer_IsNotNil.m \
	NSValueTransformer/NSValueTransformer.m \
	NSValueTransformer/NSValueTransformer_IsNil.m \
	NSValueTransformer/NSValueTransformer_KeyedUnarchiveFromData.m \
	NSValueTransformer/NSValueTransformer_UnarchiveFromData.m \
	NSValueTransformer/NSValueTransformer_NegateBoolean.m \
	NSArray/NSArray_placeholder.m \
	NSArray/NSEnumerator_array.m \
	NSArray/NSMutableArray_concrete.m \
	NSArray/NSArray_concrete.m \
	NSArray/NSMutableArray.m \
	NSArray/NSEnumerator_arrayReverse.m \
	NSArray/NSArray.m \
	NSThread/NSThread.m \
	NSOperation/NSOperationQueue.m \
	NSOperation/NSAtomicList.m \
	NSOperation/NSOperation.m \
	NSOperation/NSBlockOperation.m \
	NSObjCRuntime.m \
	NSDistributedNotificationCenter.m \
	NSMethodSignature.m \
	NSPredicate/NSExpression_variable.m \
	NSPredicate/NSCompoundPredicate.m \
	NSPredicate/NSExpression_operator.m \
	NSPredicate/NSExpression_constant.m \
	NSPredicate/NSExpression_array.m \
	NSPredicate/NSPredicate_BOOL.m \
	NSPredicate/NSExpression_keypath.m \
	NSPredicate/NSExpression_assignment.m \
	NSPredicate/NSExpression_function.m \
	NSPredicate/NSPredicate.m \
	NSPredicate/NSComparisonPredicate.m \
	NSPredicate/NSExpression.m \
	NSPredicate/NSExpression_self.m \
	NSPredicate/NSExpression_subquery.m \
	NSCoder.m \
	NSUserDefaults/NSUserDefaults.m \
	NSUserDefaults/NSPersistantDomain.m \
	NSIndexSet/NSMutableIndexSet.m \
	NSIndexSet/NSIndexSet.m \
	NSCharacterSet/NSMutableCharacterSet_bitmap.m \
	NSCharacterSet/NSCharacterSet_range.m \
	NSCharacterSet/NSCharacterSet_string.m \
	NSCharacterSet/NSCharacterSet_bitmap.m \
	NSCharacterSet/NSCharacterSet_rangeInverted.m \
	NSCharacterSet/NSCharacterSet.m \
	NSCharacterSet/NSMutableCharacterSet.m \
	NSProxy.m \
	NSGeometry.m \
	NSLock/NSRecursiveLock.m \
	NSLock/NSConditionLock.m \
	NSLock/NSCondition.m \
	NSLock/NSLock.m \
	NSLock/NSSynchronization.m \
	NSTextCheckingResult.m \
	NSValue/NSValue.m \
	NSValue/NSValue_placeholder.m \
	NSValue/NSValue_nonRetainedObject.m \
	NSValue/NSValue_concrete.m \
	NSValue/NSValue_pointer.m \
	NSPortNameServer/NSMessagePortNameServer.m \
	NSPortNameServer/NSMachBootstrapServer.m \
	NSPortNameServer/NSPortNameServer.m \
	NSPortNameServer/NSSocketPortNameServer.m \
	NSDecimal/NSDecimal.m \
	NSDecimal/NSDecimalNumber.m \
	NSDecimal/NSDecimalNumberPlaceholder.m \
	NSNumber/NSNumber_unsignedInt.m \
	NSNumber/NSNumber_unsignedShort.m \
	NSNumber/NSNumber_unsignedLong.m \
	NSNumber/NSNumber_char.m \
	NSNumber/NSNumber_longLong.m \
	NSNumber/NSNumber_int.m \
	NSNumber/NSNumber_BOOL_const.m \
	NSNumber/NSNumber_CF.m \
	NSNumber/NSNumber.m \
	NSNumber/NSNumber_float.m \
	NSNumber/NSNumber_short.m \
	NSNumber/NSNumber_unsignedLongLong.m \
	NSNumber/NSNumber_placeholder.m \
	NSNumber/NSNumber_BOOL.m \
	NSNumber/NSNumber_double.m \
	NSNumber/NSNumber_unsignedChar.m \
	NSNumber/NSNumber_long.m \
	NSTimer/NSTimer_targetAction.m \
	NSTimer/NSTimer_concrete.m \
	NSTimer/NSTimer_invocation.m \
	NSTimer/NSTimer.m \
	NSClassDescription.m \
	NSTask.m \
	NSSet/NSSet_placeholder.m \
	NSSet/NSMutableSet_concrete.m \
	NSSet/NSSet_concrete.m \
	NSSet/NSEnumerator_set.m \
	NSSet/NSCountedSet.m \
	NSSet/NSInlineSetTable.m \
	NSSet/NSMutableSet.m \
	NSSet/NSSet.m \
	NSAttributedString/NSRangeEntries.m \
	NSAttributedString/NSAttributedString_manyAttributes.m \
	NSAttributedString/NSMutableAttributedString_concrete.m \
	NSAttributedString/NSAttributedString_nilAttributes.m \
	NSAttributedString/NSAttributedString.m \
	NSAttributedString/NSAttributedString_placeholder.m \
	NSAttributedString/NSAttributedString_oneAttribute.m \
	NSAttributedString/NSMutableString_proxyToMutableAttributedString.m \
	NSAttributedString/NSMutableAttributedString.m \
	NSObject/NSObject.m \
	NSObject/objc_size_alignment.m \
	NSObject/NSZombieObject.m \
	NSDistributedLock.m \
	NSMetadata/NSMetadataQuery.m \
	NSMetadata/NSMetadataQueryResultGroup.m \
	NSMetadata/NSMetadataItem.m \
	NSMetadata/NSMetadataQueryAttributeValueTuple.m \
	NSPlatform.m \
	NSPropertyList/NSOldXMLAttribute.m \
	NSPropertyList/NSOldXMLElement.m \
	NSPropertyList/NSPropertyListReader_binary1.m \
	NSPropertyList/NSOldXMLReader.m \
	NSPropertyList/CFUID.m \
	NSPropertyList/NSPropertyListWriter_xml1.m \
	NSPropertyList/NSPropertyList.m \
	NSPropertyList/NSPropertyListWriter_vintage.m \
	NSPropertyList/NSOldXMLDocument.m \
	NSPropertyList/NSPropertyListReader.m \
	NSPropertyList/NSPropertyListReader_xml1.m \
	NSPropertyList/NSPropertyListReader_vintage.m \
	NSHost.m \
	NSBundle.m \
	NSRunLoop/NSRunLoop.m \
	NSRunLoop/NSInputSource.m \
	NSRunLoop/NSRunLoopState.m \
	NSRunLoop/NSOrderedPerform.m \
	NSRunLoop/NSInputSourceSet.m \
	NSRunLoop/NSDelayedPerform.m \
	NSFileManager.m \
	NSFileCoordinator.m \
	NSAffineTransform.m \
	NSNotification/NSNotification_concrete.m \
	NSNotification/NSNotification.m \
	NSZone/NSVirtualMemory.m \
	NSZone/NSZone.m \
	NSDate/NSCalendar.m \
	NSDate/NSDate_timeInterval.m \
	NSDate/NSCalendarDate.m \
	NSDate/NSDate.m \
	NSDate/NSDateComponents.m \
	NSDate/NSDateFormatter.m \
	platform_darwin/DarwinMemoryFunctions.m \
	platform_darwin/NSPlatform_darwin.m \
	platform_darwin/NSString_defaultEncoding_darwin.m \
	platform_darwin/libmain.m \
	platform_posix/NSCancelInputSource_posix.m \
	platform_posix/NSCondition_posix.m \
	platform_posix/NSConditionLock_posix.m \
	platform_posix/NSConstantString.m \
	platform_posix/NSFileHandle_posix.m \
	platform_posix/NSFileManager_posix.m \
	platform_posix/NSLocale_posix.m \
	platform_posix/NSLock_posix.m \
	platform_posix/NSMemoryFunctions_posix.m \
	platform_posix/NSPersistantDomain_posix.m \
	platform_posix/NSPipe_posix.m \
	platform_posix/NSPlatform_posix.m \
	platform_posix/NSRecursiveLock_posix.m \
	platform_posix/NSRunLoopState_posix.m \
	platform_posix/NSSelectSet_bsd.m \
	platform_posix/NSSocket_bsd.m \
	platform_posix/NSSocketPort_posix.m \
	platform_posix/NSTask_posix.m \
	platform_posix/NSTimeZone_posix.m \
	NSObject/forwarding.m

# FIXME: we should build with HAVE_FFI=1
CFLAGS = -fblocks -DAPPLE_RUNTIME_4 -DDARWIN -DNULL=0 -DTARGET_OS_IOSMAC=0 \
	-DPLATFORM_IS_POSIX -DPLATFORM_USES_BSD_SOCKETS -DNSBUILDINGFOUNDATION \
        -DTOLL_FREE_BRIDGING \
	--sysroot=${EDEN_SDKROOT} -Wno-implicit-function-declaration \
	-Wno-nullability-completeness -Wno-incompatible-function-pointer-types \
	-I${EDEN_SDKROOT}/usr/local/include/kernel -I${.CURDIR}/Headers \
	-I${.CURDIR:H} -I${ROOT_SOURCE_DIR}/Libraries/objc4 \
	-I${ROOT_SOURCE_DIR}/Libraries/Libsystem/libsystem_info/lookup.subproj \
        -I${ROOT_SOURCE_DIR}/Libraries/Libsystem/liblaunch \
	-I${EDEN_SDKROOT}/usr/include/libxml2 \
	-I${ROOT_SOURCE_DIR}/Libraries/libxml2/include \
	-F${SYSROOT_DIR}/System/Library/Frameworks
.if ${TARGET_ARCH} == "x86_64" || ${TARGET_ARCH} == "amd64"
CFLAGS += -mno-avx -mno-avx2
.endif

CXXFLAGS = -DTARGET_OS_BRIDGE=0 ${CFLAGS:N*-std=*}
ACFLAGS = -mmacos-version-min=${MACOS_VERSION_MIN}

# We need to link this manually to avoid chicken & egg issue with ld wanting
# to link against Foundation and libobjc :)  Like macOS's Foundation, this
# re-exports libobjc and CoreFoundation (clients of @"" need CF's
# __CFConstantStringClassReference through -framework Foundation alone).
LDFLAGS = --sysroot=${EDEN_SDKROOT} -Wl,-ignore_auto_link -Wl,-current_version,1677.104.0 \
	-Wl,-compatibility_version,300.0.0 -Xlinker -reexport-lobjc \
	-F${SYSROOT_DIR}/System/Library/Frameworks \
	-F${SYSROOT_DIR}/System/Library/Frameworks/CoreServices.framework/Versions/A/Frameworks \
	-F${EDEN_SDKROOT}/System/Library/Frameworks \
	-L${SYSROOT_DIR}/usr/lib \
	-Wl,-reexport_framework,CoreFoundation -Wl,-framework,Security \
	-Wl,-framework,Network -Wl,-framework,CFNetwork \
	-lcurl -lsqlite3 -lssl -lcrypto -lcompression -lSystem -licucore -lxml2
_COREAUTOLAYOUT_BIN = ${SYSROOT_DIR}/System/Library/PrivateFrameworks/CoreAutoLayout.framework/Versions/A/CoreAutoLayout
.if make(foundation-reexports)
REQUIRE_COREAUTOLAYOUT_REEXPORT = yes
.endif
.if exists(${_COREAUTOLAYOUT_BIN})
LDFLAGS += -F${SYSROOT_DIR}/System/Library/PrivateFrameworks \
	-Wl,-reexport_framework,CoreAutoLayout
.elif defined(REQUIRE_COREAUTOLAYOUT_REEXPORT) && ${REQUIRE_COREAUTOLAYOUT_REEXPORT} != "no"
.error Foundation requires CoreAutoLayout.framework in ${_COREAUTOLAYOUT_BIN}
.endif

# Embed Swift Foundation payload directly into Foundation.framework (matching macOS 13+/15+
# ABI where Swift binaries bind _$s10Foundation* against Foundation.framework with zero
# circular dependency; /usr/lib/swift/libswiftFoundation.dylib re-exports Foundation.framework).
SWIFT_FDN_ARCH = ${TARGET_ARCH:S/aarch64/arm64/:S/x86_64/amd64/}
.if !defined(ROOT_SOURCE_DIR) || empty(ROOT_SOURCE_DIR)
ROOT_SOURCE_DIR := ${.CURDIR:H:H:tA}
.endif
.if !defined(ROOT_BINARY_DIR) || empty(ROOT_BINARY_DIR)
.if defined(SYSROOT_DIR) && !empty(SYSROOT_DIR)
ROOT_BINARY_DIR := ${SYSROOT_DIR:H:tA}
.else
_SWIFT_FDN_BUILD_FALLBACK = ${ROOT_SOURCE_DIR}/../build
ROOT_BINARY_DIR := ${_SWIFT_FDN_BUILD_FALLBACK:tA}
.endif
.endif
.if defined(SYSROOT_DIR) && !empty(SYSROOT_DIR)
_SWIFT_FDN_SYSROOT_PARENT := ${SYSROOT_DIR:H:tA}
.else
_SWIFT_FDN_SYSROOT_PARENT = ${ROOT_BINARY_DIR}
.endif
.if !defined(SWIFT_FDN_PAYLOAD) || empty(SWIFT_FDN_PAYLOAD)
.if defined(EDEN_SDKROOT) && !empty(EDEN_SDKROOT) && exists(${EDEN_SDKROOT}/usr/lib/swift/libswiftFoundationPayload.a)
SWIFT_FDN_PAYLOAD = ${EDEN_SDKROOT}/usr/lib/swift/libswiftFoundationPayload.a
.elif exists(${ROOT_BINARY_DIR}/obj-${SWIFT_FDN_ARCH}/swift-foundation/libswiftFoundationPayload.a)
SWIFT_FDN_PAYLOAD = ${ROOT_BINARY_DIR}/obj-${SWIFT_FDN_ARCH}/swift-foundation/libswiftFoundationPayload.a
.elif exists(${_SWIFT_FDN_SYSROOT_PARENT}/obj-${SWIFT_FDN_ARCH}/swift-foundation/libswiftFoundationPayload.a)
SWIFT_FDN_PAYLOAD = ${_SWIFT_FDN_SYSROOT_PARENT}/obj-${SWIFT_FDN_ARCH}/swift-foundation/libswiftFoundationPayload.a
.elif exists(${ROOT_BINARY_DIR}/obj-swift-foundation-${SWIFT_FDN_ARCH}/libswiftFoundationPayload.a)
SWIFT_FDN_PAYLOAD = ${ROOT_BINARY_DIR}/obj-swift-foundation-${SWIFT_FDN_ARCH}/libswiftFoundationPayload.a
.elif exists(${_SWIFT_FDN_SYSROOT_PARENT}/obj-swift-foundation-${SWIFT_FDN_ARCH}/libswiftFoundationPayload.a)
SWIFT_FDN_PAYLOAD = ${_SWIFT_FDN_SYSROOT_PARENT}/obj-swift-foundation-${SWIFT_FDN_ARCH}/libswiftFoundationPayload.a
.elif exists(${ROOT_BINARY_DIR}/obj-swift-overlays-${SWIFT_FDN_ARCH}/libswiftFoundationPayload.a)
SWIFT_FDN_PAYLOAD = ${ROOT_BINARY_DIR}/obj-swift-overlays-${SWIFT_FDN_ARCH}/libswiftFoundationPayload.a
.elif exists(${_SWIFT_FDN_SYSROOT_PARENT}/obj-swift-overlays-${SWIFT_FDN_ARCH}/libswiftFoundationPayload.a)
SWIFT_FDN_PAYLOAD = ${_SWIFT_FDN_SYSROOT_PARENT}/obj-swift-overlays-${SWIFT_FDN_ARCH}/libswiftFoundationPayload.a
.else
# In a git worktree whose ../build/ was cloned without obj-*/swift-foundation,
# fall back to the main checkout's ../build/ before failing.
_SWIFT_FDN_COMMON_BUILD != _gd=$$(git -C "${ROOT_SOURCE_DIR}" rev-parse --git-common-dir 2>/dev/null); if [ -n "$$_gd" ]; then _p=$$(cd "${ROOT_SOURCE_DIR}" && cd "$$_gd/../.." 2>/dev/null && pwd -P); [ -n "$$_p" ] && printf '%s/build' "$$_p"; fi || true
.if !empty(_SWIFT_FDN_COMMON_BUILD) && exists(${_SWIFT_FDN_COMMON_BUILD}/EdenOS-${SWIFT_FDN_ARCH}.sdk/usr/lib/swift/libswiftFoundationPayload.a)
SWIFT_FDN_PAYLOAD = ${_SWIFT_FDN_COMMON_BUILD}/EdenOS-${SWIFT_FDN_ARCH}.sdk/usr/lib/swift/libswiftFoundationPayload.a
.elif !empty(_SWIFT_FDN_COMMON_BUILD) && exists(${_SWIFT_FDN_COMMON_BUILD}/obj-${SWIFT_FDN_ARCH}/swift-foundation/libswiftFoundationPayload.a)
SWIFT_FDN_PAYLOAD = ${_SWIFT_FDN_COMMON_BUILD}/obj-${SWIFT_FDN_ARCH}/swift-foundation/libswiftFoundationPayload.a
.else
SWIFT_FDN_PAYLOAD = ${_SWIFT_FDN_SYSROOT_PARENT}/obj-swift-overlays-${SWIFT_FDN_ARCH}/libswiftFoundationPayload.a
.endif
.endif
.endif
SWIFT_FDN_ALIAS_LIST ?= ${ROOT_SOURCE_DIR}/Libraries/SwiftOverlays/Foundation/swift-foundation-aliases.txt
_SWIFT_FDN_REQ_DYLIBS = \
	${SYSROOT_DIR}/usr/lib/swift/libswiftCore.dylib \
	${SYSROOT_DIR}/usr/lib/swift/libswiftDarwin.dylib \
	${SYSROOT_DIR}/usr/lib/swift/libswift_errno.dylib \
	${SYSROOT_DIR}/usr/lib/swift/libswiftos.dylib \
	${SYSROOT_DIR}/usr/lib/swift/libswift_StringProcessing.dylib \
	${SYSROOT_DIR}/usr/lib/swift/libswiftObjectiveC.dylib
_SWIFT_FDN_HAS_ALL_DYLIBS = yes
.for _d in ${_SWIFT_FDN_REQ_DYLIBS}
.if !exists(${_d})
_SWIFT_FDN_HAS_ALL_DYLIBS = no
.endif
.endfor
.if exists(${SWIFT_FDN_PAYLOAD}) && ${_SWIFT_FDN_HAS_ALL_DYLIBS} == "yes"
LDFLAGS += -Wl,-force_load,${SWIFT_FDN_PAYLOAD} \
	${_SWIFT_FDN_REQ_DYLIBS}
.if exists(${SYSROOT_DIR}/usr/lib/swift/libswift_Concurrency.dylib)
LDFLAGS += ${SYSROOT_DIR}/usr/lib/swift/libswift_Concurrency.dylib
.endif
.if exists(${SYSROOT_DIR}/usr/lib/swift/libswiftCoreFoundation.dylib)
LDFLAGS += ${SYSROOT_DIR}/usr/lib/swift/libswiftCoreFoundation.dylib
.endif
.if exists(${SYSROOT_DIR}/System/Library/Frameworks/Combine.framework/Versions/A/Combine)
LDFLAGS += ${SYSROOT_DIR}/System/Library/Frameworks/Combine.framework/Versions/A/Combine
.endif
.if exists(${SWIFT_FDN_ALIAS_LIST})
LDFLAGS += -Wl,-alias_list,${SWIFT_FDN_ALIAS_LIST}
.endif
.elif exists(${SYSROOT_DIR}/usr/lib/swift/libswiftFoundation.dylib) && !defined(ALLOW_NO_SWIFT_FDN_PAYLOAD)
.error Foundation.framework cannot drop Swift payload while ${SYSROOT_DIR}/usr/lib/swift/libswiftFoundation.dylib exists (SWIFT_FDN_PAYLOAD=${SWIFT_FDN_PAYLOAD}, HAS_ALL_DYLIBS=${_SWIFT_FDN_HAS_ALL_DYLIBS}); stage Swift runtime/payload first or pass ALLOW_NO_SWIFT_FDN_PAYLOAD=1
.endif

.for file in NSProcessInfo NSStringsFileParser NSData NSNumberFormatter
CFLAGS.${file}.o = -I${.CURDIR}/NSString
.endfor
CFLAGS.NSData.o += -I${SYSROOT_DIR}/usr/include
CFLAGS.NSURLSession.o = -I${SYSROOT_DIR}/usr/include
CFLAGS.NSHTTPCookieStorage.o = -I${SYSROOT_DIR}/usr/include
CFLAGS.NSAutoreleasePool.o = -I${ROOT_SOURCE_DIR}/Libraries/objc4
CFLAGS.NSBlocks.o = -I${ROOT_SOURCE_DIR}/Libraries/Libsystem/libsystem_blocks
CFLAGS.forwarding.o = -I${ROOT_SOURCE_DIR}/Libraries/objc4 \
	-I${EDEN_SDKROOT}${SLF}/System.framework/Versions/B/PrivateHeaders \
	-I/nest/ravynos/Libraries/Libsystem/private \
        -include${.CURDIR:H}/CoreFoundation/ForFoundationOnly.h
SUBDIR =

# NSGeometry.h imports <CoreGraphics/CGGeometry.h>, as Apple's does.  The
# CoreGraphics library needs Onyx2D/OpenGL (D13); until it builds, the SDK
# carries just the headers Foundation's public API includes.
CG_SDK_HEADERS = CGGeometry.h CoreGraphicsExport.h
CG_SDK_DIR = ${EDEN_SDKROOT}/System/Library/Frameworks/CoreGraphics.framework/Headers

# Guard against cross-arch object reuse in a shared .OBJDIR (which causes ld64
# to silently ignore wrong-arch members of libFoundation.a and emit a hollow
# dylib with only the Swift payload) and against stray in-tree objects poisoning
# an out-of-tree MAKEOBJDIRPREFIX build.  The same single .BEGIN recipe also
# bootstraps compression/curl into a fresh sysroot before compilation.
_FDN_CANON_ARCH = ${TARGET_ARCH:S/aarch64/arm64/:S/amd64/x86_64/}
_FDN_DEPS_ARCH = ${TARGET_ARCH:S/aarch64/arm64/:S/x86_64/amd64/}
_FDN_DEPS_ENV = env -i PATH="$${PATH}" HOME="$${HOME}" TMPDIR="$${TMPDIR:-/tmp}" BUILD_ROOT=${ROOT_BINARY_DIR} EDEN_BUILD_DIR=${ROOT_BINARY_DIR} EDEN_SYSROOT=${SYSROOT_DIR} EDEN_PREBUILT_DIR="$${EDEN_PREBUILT_DIR:-}"

.BEGIN:
	@if [ "${.OBJDIR}" != "${.CURDIR}" ] && [ -f "${.CURDIR}/libFoundation.a" ]; then \
		echo "ERROR: stray in-tree ${.CURDIR}/libFoundation.a can poison out-of-tree ${.OBJDIR} builds; clean ${.CURDIR} first" >&2; \
		exit 1; \
	fi
	@_stamp="${.OBJDIR}/.target_arch"; \
	_prev=""; \
	[ -f "$$_stamp" ] && _prev=$$(cat "$$_stamp" 2>/dev/null || true); \
	if [ "$$_prev" != "${_FDN_CANON_ARCH}" ]; then \
		if [ -n "$$_prev" ] || [ -f "${.OBJDIR}/libFoundation.a" ] || [ -f "${.OBJDIR}/NSException/NSException.o" ]; then \
			echo "Foundation: cleaning stale objects in ${.OBJDIR} (was '$${_prev:-unknown}', now '${_FDN_CANON_ARCH}')"; \
			find "${.OBJDIR}" -maxdepth 2 \( -name '*.o' -o -name '.depend.*' -o -name 'libFoundation.a' \) -delete; \
			rm -rf "${.OBJDIR}/${FRAMEWORK}.framework"; \
		fi; \
		printf '%s\n' "${_FDN_CANON_ARCH}" > "$$_stamp"; \
	fi
	@set -e; \
	if [ ! -f "${SYSROOT_DIR}/usr/lib/libcompression.dylib" ] || [ ! -f "${SYSROOT_DIR}/usr/lib/libcurl.dylib" ]; then \
		${_FDN_DEPS_ENV} bash ${ROOT_SOURCE_DIR}/tools/build-compression-deps.sh --arch ${_FDN_DEPS_ARCH}; \
		${_FDN_DEPS_ENV} gmake -C ${ROOT_SOURCE_DIR}/Libraries/libcompression ARCH=${_FDN_DEPS_ARCH} \
		    EDEN_SDKROOT=${EDEN_SDKROOT} install; \
		${_FDN_DEPS_ENV} bash ${ROOT_SOURCE_DIR}/tools/build-sysroot-pcre-curl.sh --arch ${_FDN_DEPS_ARCH}; \
	fi

fmwk-install-hook:
	@_fdn_bin="${.OBJDIR}/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}/${FRAMEWORK}"; \
	_nm_out=$$(${NM} -gU "$$_fdn_bin" 2>/dev/null); \
	for _req in ___NSPushExceptionFrame ___NSPopExceptionFrame _OBJC_CLASS_\$$_NSException _OBJC_CLASS_\$$_NSString _OBJC_CLASS_\$$_NSArray; do \
		if ! printf '%s\n' "$$_nm_out" | awk -v s="$$_req" '$$3 == s {found=1; exit} END {exit !found}'; then \
			echo "ERROR: Foundation (${_FDN_CANON_ARCH}) missing required exported symbol $$_req" >&2; \
			exit 1; \
		fi; \
	done; \
	_cls_cnt=$$(printf '%s\n' "$$_nm_out" | awk 'index($$3, "_OBJC_CLASS_$$_") == 1 {c++} END {print c+0}'); \
	if [ "$$_cls_cnt" -lt 100 ]; then \
		echo "ERROR: Foundation (${_FDN_CANON_ARCH}) exported only $$_cls_cnt ObjC classes (expected >= 100)" >&2; \
		exit 1; \
	fi; \
	if command -v otool >/dev/null 2>&1 && \
	   otool -L "$$_fdn_bin" | sed '1,2d' | grep -Fq '/Foundation.framework/Versions/C/Foundation '; then \
		echo "ERROR: Foundation (${_FDN_CANON_ARCH}) has self-referential LC_LOAD_DYLIB" >&2; \
		exit 1; \
	fi; \
	if [ "${REQUIRE_COREAUTOLAYOUT_REEXPORT:Uno}" != "no" ] || [ -f "${_COREAUTOLAYOUT_BIN}" ]; then \
		if ! command -v otool >/dev/null 2>&1 || \
		   ! otool -l "$$_fdn_bin" | awk '/cmd LC_REEXPORT_DYLIB/{f=1; next} /cmd /{f=0} f && /name \/System\/Library\/PrivateFrameworks\/CoreAutoLayout\.framework\/Versions\/A\/CoreAutoLayout/{found=1; exit} END{exit !found}'; then \
			echo "ERROR: Foundation (${_FDN_CANON_ARCH}) missing LC_REEXPORT_DYLIB for CoreAutoLayout.framework" >&2; \
			exit 1; \
		fi; \
	fi
.for dir in ${EDEN_SDKROOT}/System/Library/Frameworks/ ${SYSROOT_DIR}/System/Library/Frameworks/
	mkdir -p ${dir}
	rm -rf ${dir}${FRAMEWORK}.framework
	cp -Rf ${.OBJDIR}/${FRAMEWORK}.framework ${dir}
	cp -f ${.CURDIR}/Info.plist ${dir}${FRAMEWORK}.framework/Versions/${FMWK_VERSION}/Resources/Info.plist
.endfor
	mkdir -p ${CG_SDK_DIR}
.for h in ${CG_SDK_HEADERS}
	[ -f ${CG_SDK_DIR}/${h} ] || cp -f ${.CURDIR:H}/CoreGraphics/${h} ${CG_SDK_DIR}/
.endfor
	@if [ -f "${SYSROOT_DIR}/System/Library/Frameworks/CFNetwork.framework/Versions/A/CFNetwork" ] && \
	    ! ${NM} -m "${SYSROOT_DIR}/System/Library/Frameworks/CFNetwork.framework/Versions/A/CFNetwork" 2>/dev/null | grep -q 'indirect.*_OBJC_CLASS_\$$_NSMutableURLRequest'; then \
	    ${MAKE} -C ${.CURDIR:H}/CFNetwork cfnetwork-reexports; \
	fi
.if defined(FMWK_SUBDIR) && !empty(FMWK_SUBDIR)
	${MAKE} -C ${.CURDIR:H}/CoreFoundation CF_CLASS_REEXPORTS=yes cf-class-reexports
	${MAKE} -C ${.CURDIR:H}/CoreServices CS_CLASS_REEXPORTS=yes cs-class-reexports
.endif

.include <rvn.framework.mk>
LDFLAGS += --sysroot=${SYSROOT_DIR}

# Post-CoreAutoLayout relink: CoreAutoLayout links against Foundation, so a
# clean build produces an initial Foundation without CoreAutoLayout re-exported.
# Relink from libFoundation.a once CoreAutoLayout exists, verify the re-export,
# and atomically replace the installed binary without deleting the bundle dir.
foundation-reexports: .PHONY ${FRAMEWORK_DIR} lib${LIB}.a
	${CC} -shared -dylib \
	  -o ${FRAMEWORK_DIR}/Versions/${FMWK_VERSION}/${FRAMEWORK}.reexport \
	  -Wl,-force_load,${.OBJDIR}/lib${LIB}.a ${LDFLAGS}
	@_fdn_bin="${FRAMEWORK_DIR}/Versions/${FMWK_VERSION}/${FRAMEWORK}.reexport"; \
	if ! command -v otool >/dev/null 2>&1 || \
	   ! otool -l "$$_fdn_bin" | awk '/cmd LC_REEXPORT_DYLIB/{f=1; next} /cmd /{f=0} f && /name \/System\/Library\/PrivateFrameworks\/CoreAutoLayout\.framework\/Versions\/A\/CoreAutoLayout/{found=1; exit} END{exit !found}'; then \
		rm -f "$$_fdn_bin"; \
		echo "ERROR: Foundation (${_FDN_CANON_ARCH}) missing LC_REEXPORT_DYLIB for CoreAutoLayout.framework" >&2; \
		exit 1; \
	fi
	mv -f ${FRAMEWORK_DIR}/Versions/${FMWK_VERSION}/${FRAMEWORK}.reexport \
	  ${FRAMEWORK_DIR}/Versions/${FMWK_VERSION}/${FRAMEWORK}
.for dir in ${EDEN_SDKROOT}/System/Library/Frameworks/ ${SYSROOT_DIR}/System/Library/Frameworks/
	@if [ -d "${dir}${FRAMEWORK}.framework/Versions/${FMWK_VERSION}" ]; then \
		cp -f "${FRAMEWORK_DIR}/Versions/${FMWK_VERSION}/${FRAMEWORK}" \
		  "${dir}${FRAMEWORK}.framework/Versions/${FMWK_VERSION}/${FRAMEWORK}.tmp" && \
		mv -f "${dir}${FRAMEWORK}.framework/Versions/${FMWK_VERSION}/${FRAMEWORK}.tmp" \
		  "${dir}${FRAMEWORK}.framework/Versions/${FMWK_VERSION}/${FRAMEWORK}"; \
	else \
		mkdir -p "${dir}" && \
		cp -Rf "${.OBJDIR}/${FRAMEWORK}.framework" "${dir}" && \
		cp -f "${.CURDIR}/Info.plist" "${dir}${FRAMEWORK}.framework/Versions/${FMWK_VERSION}/Resources/Info.plist"; \
	fi
.endfor
