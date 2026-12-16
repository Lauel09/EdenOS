# Foundation (rolling subsystem compat doc)

- Status: warm BULKTEST PASS 2026-12-16 11:55 (F155-gate; F152+F150 regression diffs=0); Foundation promoted d565639a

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
