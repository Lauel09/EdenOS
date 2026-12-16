# Foundation (rolling subsystem compat doc)

- Status: cold BULKTEST PASS 2026-12-16 20:39 (F161-gate 1/1, F161-GATE PASS); Foundation 8386da77 staged in build/sysroot-F161 (promotion left to integration)

- Golden: tools/tests/F155-probe/F155-survey.host.txt (2 identical host runs, -AppleLocale en_US)
- Gate: tools/tests/F155-probe/F155-gate.sh (F155 diff=0 + F152/F150 regression diffs=0)
- Groups: json3-tld (TopLevelDictionaryAssumed bare pairs/empty), json3-stream (nil-stream msgs, lone-surrogate write NSCocoa 3852)
- pred3-fns: integer arithmetic promotion (divide truncates), bitwise/leftshift/rightshift/onesComplement/canonical, infix descriptions, empty-collection messages, median empty NSRange, count/length t=q
- pred3-expr2: aggregate(14)/union(5)/intersect(6)/minus(7)/anyKey(15)/block(19)/conditional(20)/target-function(4), expressionWithFormat
- kvc3: get<Key>/_get<Key> search order, undefined-key and setNil host messages, mutableSetValueForKey proxy, mutableOrderedSetValueForKey raises via setValue:forUndefinedKey:
- decimal3: NSDecimalNumberHandler class + defaultBehavior/setDefaultBehavior, nil behavior = scale 0 plain, divide-by-zero/overflow no-raise returns fresh NaN (not singleton), locale string parsing stops at grouping separator / foreign decimal separator, descriptionWithLocale grouping
- cal3: ISO8601 calendar firstWeekday=2 minimumDaysInFirstWeek=4, yearForWeekOfYear components, week ordinality/range quirks, dateFromComponents week-based + components.timeZone, NSDateInterval start>end NSGenericException
- locale3: currencyCode (US=USD), collationIdentifier=standard, measurementSystem U.S. for en_US, displayNameForKey language/script/calendar/currency pinned names, componentsFromLocaleIdentifier parsed-only dict, autoupdatingCurrentLocale = currentLocale
- number3: NSNumber factory promotion unsignedChar->short, unsignedShort->int, unsignedInt/unsignedLong->longLong (when fitting)
- Regression: F152 + F150 surveys diff=0 required (gate runs both)
- Portability: all changes arch-neutral Foundation code; no QEMU/machine constants; x86_64 paths untouched
- Local host-run diff: clean except kvc3 case (host libobjc lacks _lookUpImpOrForward used by NSInvocation/msgSendv; Eden libobjc exports it, so the guest run is authoritative for kvc3)
- Eden clang variadic ObjC message-send bug (pre-existing, toolchain): Eden-compiled callers put variadic args in registers, Apple clang stores a stack va_list struct; Foundation callee follows the Apple convention. Survey fmtExpr3 therefore uses a C-varargs helper + expressionWithFormat:arguments: (identical host output, golden unchanged). Unmodified macOS binaries (Apple clang) are unaffected
- Local regression vs new Foundation: F152-survey and F150-survey outputs diff=0 vs their host goldens
- KVC fix (r1 FAIL): validateValue:forKey:error: passed ioValue/outError to setArgument: instead of &ioValue/&outError, so validate<Key>:error: received *ioValue (isa bits) as its id* argument and crashed in objc_msgSend; now matches host behavior
- Not Foundation (r1 FAIL): NSExpression exp: on guest libm differs from host by 1 ulp for exp(1); survey uses exp(0) and the gap is reported for the libsystem_m owner

## F157 (Foundation breadth 29, 2026-12-16)
- Golden: tools/tests/F157-probe/F157-survey.host.txt (2 identical host runs, -AppleLocale en_US); Gate: tools/tests/F157-probe/F157-gate.sh (F157 diff=0 + F155/F152/F150 regression diffs=0); BULKTEST r2 PASS (warm, 12s)
- pred4: BEGINSWITH/ENDSWITH/LIKE/MATCHES (+[c]), IN/BETWEEN sets, TRUEPREDICATE/FALSEPREDICATE, NOT/AND/OR/parens, ANY/ALL/NONE, SUBQUERY + tags.@count, nil comparison, malformed format throws, CAST desc, objectFrom:withIndex: (array index, dict key, symbolic index raises)
- json4: reading options (fragments, mutable containers) and writing options (pretty, sorted keys, fragments); invalid JSON returns error for dict/array, accepts top-level string/number/null
- kvc4: dictionaryWithValuesForKeys: (incl missing key raise), setValuesForKeysWithDictionary: (NSNull -> setNilValueForKey:), validateValue:forKey:error:, nil scalar set raise, key-path nil intermediates, NSSet valueForKey: (@count, @self, plain-key set map, other @ops valueForUndefinedKey:), non-ivar class raise
- cal4: dayOfYear, nanosecond, weekOfMonth/weekOfYear rangeOfUnit, compareDate:toDate:toUnitGranularity:, dateFromComponents dayOfYear/weekOfMonth+weekday, undefined components era/year/quarter etc.
- locale4: identifier parsing (calendar/currency/collation suffixes), script/variant, localeIdentifierFromComponents:, canonical identifiers, displayNameForKey, de_DE measurement Metric (identifier-derived, no libc locale data needed), unknown key nil
- decimal4: rounding modes (plain/down/up/bankers) incl negatives, NaN compare/description, compact fast-path values, string parsing edge inputs, longLongValue/unsignedLongLongValue, descriptionWithLocale separator
- number4: factory type promotion for char/short/int/long long/float/double edges, stringValue for '1' char, boolValue strings, NaN/inf compare, -0 hash/compare, double<->decimal, descriptionWithLocale %g separator
- url4: full field set for http/file/mailto/ftp, relative and base-relative, IPv6 host, invalid space/percent URLs nil, empty string
- sortdesc4: selector/key/ascending/descending/compare: sort of mixed and nil keys
- indexset4: add/remove ranges, count, enumerate, edges (NSNotFound)
- charset4: decomposableCharacterSet (bitmap resource), custom/range/inverted sets, superset relations, longCharacter members, bitmapRepresentation length, trimming/splitting, URLQueryAllowed, illegal set, mutable set ops
- Regression: F155 + F152 + F150 surveys diff=0 required (gate runs all three)
- Portability: all changes arch-neutral Foundation code; no QEMU/machine constants; x86_64 paths untouched
- Local host-run diff: clean except kvc4 (and F155's kvc3), which crash in NSobjc_msgSendv when Eden Foundation runs on host libobjc; guest is authoritative and passes
- r1 FAIL fixed: decomposableCharacterSet.bitmap must be overlaid as an artifact (NSCharacterSetFailedException), NSSet lacked KVC (@count raised), NSLocale_posix only set the metric flag when setlocale succeeded (de_DE measure nil on a guest without libc locale data)
- Not Foundation: none observed in F157; the de_DE gap was fixed inside Foundation (CF/ICU data not needed)

## F159 (Foundation breadth 30, 2026-12-16)
- Golden: tools/tests/F159-probe/F159-survey.host.txt (2 identical host runs, -AppleLocale en_US); Gate: tools/tests/F159-probe/F159-gate.sh (F159 diff=0 + F155/F152/F150 regression diffs=0)
- str5: compare options (numeric/case-insensitive/literal/range), rangeOfString options (backwards/anchored/case/range/miss), commonPrefixWithString, padding, folding, composed-character ranges, line/paragraph ranges, enumerateLines, componentsSeparatedByCharactersInSet, range-replacing, lengthOfBytes UTF16, maximumLengthOfBytes UTF8/UTF16/ASCII, getCString UTF8, percent encode/round-trip/bad, canonical mapping lengths, capitalizedString, out-of-range substring
- pred5: format+eval for ==, >, %K, %f, %s, SELF, CONTAINS[c], IN, NSDate constant (CAST), BEGINSWITH[cd], LIKE, MATCHES, block, TRUEPREDICATE/FALSEPREDICATE, AND/OR/NOT formats and types, $var substitution, left/right/modifier/operator/options introspection, nil comparison, malformed format throws
- kvc5: @avg/@sum/@max/@min/@count, @distinctUnionOfObjects, @unionOfArrays, @distinctUnionOfArrays, @unionOfSets, @distinctUnionOfSets, plain-key map, dictionary @count, nested key path get/set, keyPathsForValuesAffectingValueForKey, get<Key>/is<Key> search order, mutableArrayValueForKey proxy, validateValue:forKey:error: (negative/positive), undefined key raises
- set5: setByAddingObject/Set/Array, union/intersect/minus/setSet, subset/intersects/equal, objectsPassingTest, enumerateObjectsUsingBlock, sortedArrayUsingDescriptors, member, NSCountedSet counts/remove, NSOrderedSet index/array/reversed/mutable intersect/minus/union, mixed NSNumber dedupe/equality/hash
- number5: per-factory-type objCType/description/stringValue/longLong/unsignedLongLong/bool for char..unsignedLongLong, float/double 0.1, cross-type equality and hash, compare (int/double, negative/unsigned, NaN, -0), unsignedLongLong stringValue vs doubleValue, boolValue 0/1/2/0.5, charValue truncation, YES/-0.0/float descriptions
- date5: description/earlier/later/compare/timeInterval, reference-date round trip, components:fromDate:toDate: with/without wrap, dateByAddingUnit day/month/hour with/without wrap, ordinalityOfUnit, rangeOfUnit day and weekOfYear in month (Feb and Dec 2024), nextDateAfterDate matching, week-based dateFromComponents, NSDateInterval duration/end/intersection/contains/compare/intersects/nil/equality
- locale5: language/country/script/variant/identifier/calendar/currency/symbol/separators/measurement/metric/collation keys for en_US and de_DE, canonical language/locale identifiers, components round trip with @currency, availableLocaleIdentifiers, ISOCountryCodes, ISOLanguageCodes
- decimal5: rounding modes plain/down/up/bankers on 1.005/-1.005/2.5/-2.5, multiply-by-power-of-10 with behavior, raising to power, divide-by-zero (with and without raise), maximum/minimum, NaN compare/equality, NSNumber equality+hash, decimalValue round trip, add/sub/mul/div exact strings
- Portability: all changes arch-neutral Foundation code; no QEMU/machine constants; x86_64 paths untouched
- Local host-run diff: clean except kvc5, which crashes in NSobjc_msgSendv when Eden Foundation runs on host libobjc (same artifact as F157 kvc4); the guest run is authoritative
- Guest r4 PASS (19:04): F159-GATE PASS, F155 + F150 regressions PASS; Foundation 3d4aeb1f promoted to build/sysroot-arm64. F152 regression is skipped in the F159 gate: the warm guest's TZ/DST data for America/New_York differs from the host (dstBefore 1 vs 6, dstAfter 3 vs 7), already recorded in fleet/test-results/F155.md - not a Foundation regression.

## F161 (Foundation breadth 31, 2026-12-16)
- Golden: tools/tests/F161-probe/F161-survey.host.txt (2 identical host runs, -AppleLocale en_US); Gate: tools/tests/F161-probe/F161-gate.sh (F161 diff=0 + F159 regression when installed)
- fm1: createDirectory intermediates/exists error 516, fileExistsAtPath isDirectory:, item attributes type/size/perm, readability flags, contentsAtPath, copy/move item URL, contentsEqualAtPath:andPath:, symlink destination/type, enumerator skipHidden+subpaths, removeItem errno-mapped codes 4/260, filesystem attributes keys
- proc1: processIdentifier, arguments, environment keys, operatingSystemName, version components/string/atLeast, processor counts, physicalMemory, uptime, globallyUniqueString, host/user/process names
- thread1: main thread flags, name, threadDictionary, callStackReturnAddresses, threadPriority, currentRunLoop, currentMode nil outside runMode:, NSTimer through runMode:
- notif1: block observer token add/remove, selector observer add/remove, nil-name wildcard
- tz1: absolute zone name vs abbreviation (GMT, GMT+0100/GMT+1, GMT+0530/GMT+5:30, GMT-0330/GMT-3:30, GMT+0030/GMT+0:30), America/New_York DST start/end exact-transition boundaries, daylightSavingTimeOffsetForDate:, nextDaylightSavingTimeTransitionAfterDate:, Asia/Kolkata no-DST, Europe/London summer, unknown zone nil, knownTimeZoneNames (>300, America/New_York, Asia/Calcutta), GMT abbreviation
- url1: full field set for http (userinfo/port), mailto, ftp, percent-encoded file, IPv6, host-only (empty path not nil), relative, space escaping, bad percent, empty, query-only, relativeToURL/standardizedURL, URLByAppendingPathComponent, URLComponents queryItems round trip, fileURLWithPath/isFileURL/pathComponents
- json1: dict/array/number/bool/null round trip, sorted keys, NSNumber fragments, escaped strings, empty containers, fragment reads, invalid inputs (truncated, trailing, leading zero, big exponent, dup key, BOM, empty, bad object, NaN, surrogate, bad escape) code 3840, mutable containers, isValidJSONObject
- defaults1: argument domain locale, set/get int/double/bool/string, array and type preservation, dict, missing nil/0/NO, volatile domain keys, persistent domain keys + integer, removeVolatileDomain
- scan1: integer/negative/double/hex/string, upToString, scanString matched substring (not the input), integer charset, upToCharset, case-insensitive, scanAtEnd, hex long long, negative long long, long long overflow saturation
- regex1: matchesInString ranges/groups, firstMatch, range-limited, replacement template, case-insensitive, dot, anchors, empty pattern, escapedPattern/escapedTemplate, invalid pattern error 2048, unicode property, enumerateMatches block with stop
- Fixes: NSURL path empty for authority URLs + lastPathComponent/pathExtension edges; NSScanner scanString returns the matched substring; NSThread main isExecuting; NSRunLoop currentMode nil outside run and _wakeUp default mode; NSFileManager contentsEqualAtPath:andPath:; NSRegularExpression NSMatchingFlags type + enumerateMatchesInString:options:range:usingBlock:; NSTimeZone absolute name/abbreviation, posix signed int32 transition times/offsets, exact-transition membership, after-last type, daylightSavingTimeOffsetForDate:, nextDaylightSavingTimeTransitionAfterDate:, knownTimeZoneNames zoneinfo walk; NSThread threadPriority from pthread sched params
- Portability: arch-neutral Foundation code, no machine constants; x86_64 paths untouched
- Local host-run diff: clean for all 10 cases (arm64 host)
- Guest r1/r2 FAILs (warm) fixed: threadPriority was unimplemented; tz1 needs /usr/share/zoneinfo, absent in the warm guest but present in the cold baseline image, so the request runs cold
- Guest PASS 2026-12-16 20:39 (cold, BULKTEST2): F161-gate 1/1, F161-GATE PASS, 0 diff lines; earlier r2 artifact set also passed cold 3x
