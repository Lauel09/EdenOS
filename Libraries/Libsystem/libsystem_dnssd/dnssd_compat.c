/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * Newer libsystem_dnssd exports that the mDNSResponder 1096 import does not
 * implement. Attribute objects live only in this process; the Ex and
 * *WithAttribute entry points forward to the classic calls, which is the
 * host-observed behavior when no attribute is supplied. Private entry points
 * whose signatures are not published log [EDEN-UNIMPL] instead of guessing
 * (Docs/compat/B23.md).
 */
#include "dns_sd.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct DNSServiceAttribute_s DNSServiceAttribute;
typedef DNSServiceAttribute *DNSServiceAttributeRef;

struct DNSServiceAttribute_s {
    uint32_t magic;
    int aaaa_policy;
    uint32_t timestamp;
    uint32_t hostkeyhash;
    const void *resolver_override;
    int failover;
    int validation_required;
};

#define ATTR_MAGIC 0x42323341u

const DNSServiceAttribute kDNSServiceAttributeAAAAFallback = { ATTR_MAGIC, 1, 0, 0, NULL, 0, 0 };
const DNSServiceAttribute kDNSServiceAttrAllowFailover = { ATTR_MAGIC, 0, 0, 0, NULL, 1, 0 };
const DNSServiceAttribute kDNSServiceAttrValidationRequired = { ATTR_MAGIC, 0, 0, 0, NULL, 0, 1 };

static void unimplemented(const char *sym)
{
    static const char *logged[16];
    static int nlogged;
    int i;

    for (i = 0; i < nlogged; i++)
        if (logged[i] == sym)
            return;
    if (nlogged < 16)
        logged[nlogged++] = sym;
    fprintf(stderr, "[EDEN-UNIMPL] libsystem_dnssd: %s\n", sym);
}

DNSServiceAttributeRef DNSServiceAttributeCreate(void)
{
    DNSServiceAttributeRef a = calloc(1, sizeof(*a));

    if (a)
        a->magic = ATTR_MAGIC;
    return a;
}

void DNSServiceAttributeDeallocate(DNSServiceAttributeRef attr)
{
    free(attr);
}

DNSServiceErrorType DNSServiceAttributeSetAAAAPolicy(DNSServiceAttributeRef attr, int policy)
{
    if (!attr || attr->magic != ATTR_MAGIC)
        return kDNSServiceErr_BadParam;
    attr->aaaa_policy = policy;
    return kDNSServiceErr_NoError;
}

DNSServiceErrorType DNSServiceAttributeSetTimestamp(DNSServiceAttributeRef attr, uint32_t timestamp)
{
    if (!attr || attr->magic != ATTR_MAGIC)
        return kDNSServiceErr_BadParam;
    attr->timestamp = timestamp;
    return kDNSServiceErr_NoError;
}

DNSServiceErrorType DNSServiceAttributeSetHostKeyHash(DNSServiceAttributeRef attr, uint32_t hostkeyhash)
{
    if (!attr || attr->magic != ATTR_MAGIC)
        return kDNSServiceErr_BadParam;
    attr->hostkeyhash = hostkeyhash;
    return kDNSServiceErr_NoError;
}

DNSServiceErrorType DNSServiceQueryRecordWithAttribute(DNSServiceRef *sdRef, DNSServiceFlags flags,
    uint32_t ifindex, const char *name, uint16_t rrtype, uint16_t rrclass,
    const DNSServiceAttribute *attr, DNSServiceQueryRecordReply callback, void *context)
{
    if (attr && attr->magic == ATTR_MAGIC && (attr->timestamp || attr->hostkeyhash))
        unimplemented("DNSServiceQueryRecordWithAttribute(dnssec attribute)");
    return DNSServiceQueryRecord(sdRef, flags, ifindex, name, rrtype, rrclass, callback, context);
}

DNSServiceErrorType DNSServiceRegisterWithAttribute(DNSServiceRef *sdRef, DNSServiceFlags flags,
    uint32_t interfaceIndex, const char *name, const char *regtype, const char *domain,
    const char *host, uint16_t portInNetworkByteOrder, uint16_t txtLen, const void *txtRecord,
    const DNSServiceAttributeRef attr, DNSServiceRegisterReply callBack, void *context)
{
    (void)attr;
    return DNSServiceRegister(sdRef, flags, interfaceIndex, name, regtype, domain, host,
                              portInNetworkByteOrder, txtLen, txtRecord, callBack, context);
}

DNSServiceErrorType DNSServiceRegisterRecordWithAttribute(DNSServiceRef sdRef,
    DNSRecordRef *recordRef, DNSServiceFlags flags, uint32_t interfaceIndex, const char *fullname,
    uint16_t rrtype, uint16_t rrclass, uint16_t rdlen, const void *rdata, uint32_t ttl,
    const DNSServiceAttributeRef attr, DNSServiceRegisterRecordReply callBack, void *context)
{
    (void)attr;
    return DNSServiceRegisterRecord(sdRef, recordRef, flags, interfaceIndex, fullname, rrtype,
                                    rrclass, rdlen, rdata, ttl, callBack, context);
}

DNSServiceErrorType DNSServiceUpdateRecordWithAttribute(DNSServiceRef sdRef,
    DNSRecordRef recordRef, DNSServiceFlags flags, uint16_t rdlen, const void *rdata,
    uint32_t ttl, const DNSServiceAttributeRef attr)
{
    (void)attr;
    return DNSServiceUpdateRecord(sdRef, recordRef, flags, rdlen, rdata, ttl);
}

DNSServiceErrorType DNSServiceBrowseEx(DNSServiceRef *sdRef, DNSServiceFlags flags,
    uint32_t interfaceIndex, const char *regtype, const char *domain,
    const DNSServiceAttributeRef attr, DNSServiceBrowseReply callBack, void *context)
{
    (void)attr;
    return DNSServiceBrowse(sdRef, flags, interfaceIndex, regtype, domain, callBack, context);
}

DNSServiceErrorType DNSServiceResolveEx(DNSServiceRef *sdRef, DNSServiceFlags flags,
    uint32_t interfaceIndex, const char *name, const char *regtype, const char *domain,
    const DNSServiceAttributeRef attr, DNSServiceResolveReply callBack, void *context)
{
    (void)attr;
    return DNSServiceResolve(sdRef, flags, interfaceIndex, name, regtype, domain, callBack, context);
}

DNSServiceErrorType DNSServiceQueryRecordEx(DNSServiceRef *sdRef, DNSServiceFlags flags,
    uint32_t ifindex, const char *name, uint16_t rrtype, uint16_t rrclass,
    const DNSServiceAttributeRef attr, DNSServiceQueryRecordReply callback, void *context)
{
    (void)attr;
    return DNSServiceQueryRecord(sdRef, flags, ifindex, name, rrtype, rrclass, callback, context);
}

DNSServiceErrorType DNSServiceGetAddrInfoEx(DNSServiceRef *sdRef, DNSServiceFlags flags,
    uint32_t interfaceIndex, uint32_t protocol, const char *hostname,
    const DNSServiceAttributeRef attr, DNSServiceGetAddrInfoReply callBack, void *context)
{
    (void)attr;
    return DNSServiceGetAddrInfo(sdRef, flags, interfaceIndex, protocol, hostname, callBack, context);
}

const char *DNSServiceErrorCodeToString(DNSServiceErrorType errorCode)
{
    switch (errorCode) {
    case kDNSServiceErr_NoError: return "NoError";
    case kDNSServiceErr_Unknown: return "Unknown";
    case kDNSServiceErr_NoSuchName: return "NoSuchName";
    case kDNSServiceErr_NoMemory: return "NoMemory";
    case kDNSServiceErr_BadParam: return "BadParam";
    case kDNSServiceErr_BadReference: return "BadReference";
    case kDNSServiceErr_BadState: return "BadState";
    case kDNSServiceErr_BadFlags: return "BadFlags";
    case kDNSServiceErr_Unsupported: return "Unsupported";
    case kDNSServiceErr_NotInitialized: return "NotInitialized";
    case kDNSServiceErr_AlreadyRegistered: return "AlreadyRegistered";
    case kDNSServiceErr_NameConflict: return "NameConflict";
    case kDNSServiceErr_Invalid: return "Invalid";
    case kDNSServiceErr_Firewall: return "Firewall";
    case kDNSServiceErr_Incompatible: return "Incompatible";
    case kDNSServiceErr_BadInterfaceIndex: return "BadInterfaceIndex";
    case kDNSServiceErr_Refused: return "Refused";
    case kDNSServiceErr_NoSuchRecord: return "NoSuchRecord";
    case kDNSServiceErr_NoAuth: return "NoAuth";
    case kDNSServiceErr_NoSuchKey: return "NoSuchKey";
    case kDNSServiceErr_NATTraversal: return "NATTraversal";
    case kDNSServiceErr_DoubleNAT: return "DoubleNAT";
    case kDNSServiceErr_BadTime: return "BadTime";
    case kDNSServiceErr_BadSig: return "BadSig";
    case kDNSServiceErr_BadKey: return "BadKey";
    case kDNSServiceErr_Transient: return "Transient";
    case kDNSServiceErr_ServiceNotRunning: return "ServiceNotRunning";
    case kDNSServiceErr_NATPortMappingUnsupported: return "NATPortMappingUnsupported";
    case kDNSServiceErr_NATPortMappingDisabled: return "NATPortMappingDisabled";
    case kDNSServiceErr_NoRouter: return "NoRouter";
    case kDNSServiceErr_PollingMode: return "PollingMode";
    case kDNSServiceErr_Timeout: return "Timeout";
    case kDNSServiceErr_DefunctConnection: return "DefunctConnection";
    default: return "<INVALID ERROR CODE>";
    }
}

DNSServiceErrorType DNSServiceSendQueuedRequests(DNSServiceRef sdRef)
{
    if (!sdRef)
        return kDNSServiceErr_BadParam;
    return kDNSServiceErr_Invalid;
}

DNSServiceErrorType PeerConnectionRelease(DNSServiceFlags flags, const char *name,
    const char *regtype, const char *domain)
{
    (void)flags; (void)regtype; (void)domain;
    if (!name)
        return kDNSServiceErr_BadParam;
    return kDNSServiceErr_NoError;
}

/*
 * Private DNSSEC/P2P plumbing: names are in the host .tbd, signatures are not
 * in any SDK header or Apple OSS drop. Exported so binaries link; each call
 * logs once and reports the documented "nothing to do" result.
 */
DNSServiceAttributeRef DNSServiceAttrCreate(void)
{
    return DNSServiceAttributeCreate();
}

void DNSServiceAttrFree(DNSServiceAttributeRef attr)
{
    DNSServiceAttributeDeallocate(attr);
}

DNSServiceErrorType DNSServiceAttrSetFailoverPolicy(DNSServiceAttributeRef attr)
{
    (void)attr;
    unimplemented("DNSServiceAttrSetFailoverPolicy");
    return kDNSServiceErr_NoError;
}

DNSServiceErrorType DNSServiceAttrSetValidationData(DNSServiceAttributeRef attr)
{
    (void)attr;
    unimplemented("DNSServiceAttrSetValidationData");
    return kDNSServiceErr_NoError;
}

DNSServiceErrorType DNSServiceAttrSetValidationPolicy(DNSServiceAttributeRef attr)
{
    (void)attr;
    unimplemented("DNSServiceAttrSetValidationPolicy");
    return kDNSServiceErr_NoError;
}

DNSServiceErrorType DNSServiceAttributeSetResolverOverride(DNSServiceAttributeRef attr)
{
    (void)attr;
    unimplemented("DNSServiceAttributeSetResolverOverride");
    return kDNSServiceErr_NoError;
}

DNSServiceErrorType DNSServiceSetResolverDefaults(DNSServiceRef sdRef)
{
    if (!sdRef)
        return kDNSServiceErr_NoError;
    unimplemented("DNSServiceSetResolverDefaults");
    return kDNSServiceErr_NoError;
}

DNSServiceErrorType DNSServiceGetValidationData(DNSServiceRef sdRef)
{
    if (!sdRef)
        return kDNSServiceErr_NoError;
    unimplemented("DNSServiceGetValidationData");
    return kDNSServiceErr_NoError;
}
