/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * CoreWLAN.m -- EdenOS CoreWLAN.framework implementation backed live by airportd / IO80211Family.
 */

#import "CoreWLAN.h"
#import <Foundation/NSDictionary.h>
#include "CoreWLANIPC.h"
#include "airportd_proto.h"

_Static_assert(AIRPORTD_OP_SCAN == CW_IPC_OP_SCAN_NUM,
               "CW_IPC_OP_SCAN_NUM must match AIRPORTD_OP_SCAN");
_Static_assert(AIRPORTD_OP_ASSOCIATE == CW_IPC_OP_ASSOCIATE_NUM,
               "CW_IPC_OP_ASSOCIATE_NUM must match AIRPORTD_OP_ASSOCIATE");

#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

NSString * const CWErrorDomain = @"com.apple.wifi.apple80211API.error";

typedef struct os_log_s *eden_os_log_t;
extern eden_os_log_t os_log_create(const char *subsystem, const char *category);
extern void _os_log_info(void *dso, eden_os_log_t log, const char *fmt, ...);
extern void _os_log_error(void *dso, eden_os_log_t log, const char *fmt, ...);

static eden_os_log_t cw_log(void)
{
    static eden_os_log_t s_log = NULL;
    if (!s_log)
        s_log = os_log_create("com.apple.CoreWLAN", "client");
    return s_log;
}

/* --- IPC client to /var/run/airportd.sock --- */

static int cw_rpc(uint32_t op, const char *ifname,
                  const void *req_buf, uint32_t req_len,
                  void *resp_buf, uint32_t resp_cap, uint32_t *resp_len_out)
{
    int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0)
        return errno ? errno : EIO;

    uint32_t send_ms = 0;
    uint32_t recv_ms = 0;
    cw_timeout_ms_for_op(op, &send_ms, &recv_ms);
    if (cw_socket_set_timeouts(fd, send_ms, recv_ms) != 0) {
        int err = errno ? errno : EIO;
        close(fd);
        return err;
    }

    struct sockaddr_un sun;
    memset(&sun, 0, sizeof(sun));
    sun.sun_family = AF_UNIX;
    strlcpy(sun.sun_path, AIRPORTD_SOCK_PATH, sizeof(sun.sun_path));

    if (connect(fd, (struct sockaddr *)&sun, sizeof(sun)) != 0) {
        int err = errno ? errno : ECONNREFUSED;
        close(fd);
        if (err == EAGAIN || err == EWOULDBLOCK || err == ETIMEDOUT)
            return ETIMEDOUT;
        return err;
    }

    struct airportd_req_hdr hdr;
    memset(&hdr, 0, sizeof(hdr));
    hdr.magic = AIRPORTD_PROTO_MAGIC;
    hdr.op = op;
    if (ifname && ifname[0])
        strlcpy(hdr.ifname, ifname, sizeof(hdr.ifname));
    hdr.payload_len = req_buf ? req_len : 0;

    int io_err = EIO;
    if (cw_write_exact_fd(fd, &hdr, sizeof(hdr), &io_err) != 0 ||
        (hdr.payload_len > 0 &&
         cw_write_exact_fd(fd, req_buf, hdr.payload_len, &io_err) != 0)) {
        close(fd);
        return io_err;
    }

    struct airportd_resp_hdr rhdr;
    if (cw_read_exact_fd(fd, &rhdr, sizeof(rhdr), &io_err) != 0) {
        close(fd);
        return io_err;
    }
    if (rhdr.magic != AIRPORTD_PROTO_MAGIC) {
        close(fd);
        return EIO;
    }

    if (rhdr.payload_len > 0) {
        if (!resp_buf || rhdr.payload_len > resp_cap) {
            close(fd);
            return EMSGSIZE;
        }
        if (cw_read_exact_fd(fd, resp_buf, rhdr.payload_len, &io_err) != 0) {
            close(fd);
            return io_err;
        }
    }
    if (resp_len_out)
        *resp_len_out = rhdr.payload_len;
    close(fd);
    return rhdr.status;
}

static NSError *cw_make_error(int status)
{
    NSInteger code = kCWUnspecifiedFailureErr;
    NSString *desc = @"Wi-Fi operation failed";
    if (status == EACCES) {
        code = kCWInvalidPMKErr;
        desc = @"Authentication failed (invalid password or 4-way handshake MIC failure)";
    } else if (status == ENOENT) {
        code = kCWAssociationDeniedErr;
        desc = @"Target network not found";
    } else if (status == ETIMEDOUT) {
        code = kCWTimeoutErr;
        desc = @"Operation timed out";
    } else if (status == ENETDOWN) {
        code = kCWOperationNotPermittedErr;
        desc = @"Wi-Fi interface power is off";
    } else if (status == ECONNREFUSED || status == ENODEV) {
        code = kCWIPCFailureErr;
        desc = @"Unable to communicate with airportd";
    }
    return [NSError errorWithDomain:CWErrorDomain
                               code:code
                           userInfo:@{ NSLocalizedDescriptionKey: desc }];
}

static NSString *cw_format_mac(const uint8_t mac[6])
{
    return [NSString stringWithFormat:@"%02x:%02x:%02x:%02x:%02x:%02x",
            mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]];
}

static CWSecurity cw_map_security(uint32_t sec)
{
    switch (sec) {
    case IO80211_SEC_NONE:          return kCWSecurityNone;
    case IO80211_SEC_WEP:           return kCWSecurityWEP;
    case IO80211_SEC_WPA_PERSONAL:  return kCWSecurityWPAPersonal;
    case IO80211_SEC_WPA2_PERSONAL: return kCWSecurityWPA2Personal;
    case IO80211_SEC_WPA3_PERSONAL: return kCWSecurityWPA3Personal;
    default:                        return kCWSecurityUnknown;
    }
}

/* ============================================================================
 * CWChannel
 * ============================================================================ */

@interface CWChannel ()
@property (readwrite) NSInteger channelNumber;
@property (readwrite) CWChannelWidth channelWidth;
@property (readwrite) CWChannelBand channelBand;
@end

@implementation CWChannel

- (instancetype)initWithNumber:(NSInteger)num band:(CWChannelBand)band width:(CWChannelWidth)width
{
    self = [super init];
    if (self) {
        _channelNumber = num;
        _channelBand = band;
        _channelWidth = width;
    }
    return self;
}

- (id)copyWithZone:(NSZone *)zone
{
    return [[CWChannel allocWithZone:zone] initWithNumber:_channelNumber
                                                     band:_channelBand
                                                    width:_channelWidth];
}

- (BOOL)isEqualToChannel:(CWChannel *)channel
{
    if (!channel) return NO;
    return _channelNumber == channel.channelNumber &&
           _channelBand == channel.channelBand &&
           _channelWidth == channel.channelWidth;
}

- (BOOL)isEqual:(id)object
{
    if (self == object) return YES;
    if (![object isKindOfClass:[CWChannel class]]) return NO;
    return [self isEqualToChannel:(CWChannel *)object];
}

- (NSUInteger)hash
{
    return (NSUInteger)(_channelNumber * 31 + _channelBand * 7 + _channelWidth);
}

@end

/* ============================================================================
 * CWNetwork
 * ============================================================================ */

@interface CWNetwork ()
@property (readwrite, copy) NSString *ssid;
@property (readwrite, copy) NSData *ssidData;
@property (readwrite, copy) NSString *bssid;
@property (readwrite, strong) CWChannel *wlanChannel;
@property (readwrite) NSInteger rssiValue;
@property (readwrite) NSInteger noiseMeasurement;
@property (readwrite) NSInteger beaconInterval;
@property (readwrite) BOOL ibss;
@property (readwrite, copy) NSData *informationElementData;
@property (readwrite) CWSecurity securityType;
- (const uint8_t *)rawBssidBytes;
@end

@implementation CWNetwork {
    uint8_t _rawBssid[6];
}

- (instancetype)initWithBssInfo:(const struct io80211_bss_info *)bss
{
    self = [super init];
    if (self && bss) {
        memcpy(_rawBssid, bss->bssid, 6);
        _ssidData = [NSData dataWithBytes:bss->ssid length:bss->ssid_len];
        _ssid = [[NSString alloc] initWithBytes:bss->ssid
                                         length:bss->ssid_len
                                       encoding:NSUTF8StringEncoding];
        _bssid = cw_format_mac(bss->bssid);
        _wlanChannel = [[CWChannel alloc] initWithNumber:(NSInteger)bss->channel
                                                    band:(CWChannelBand)bss->band
                                                   width:(CWChannelWidth)bss->chan_width];
        _rssiValue = (NSInteger)bss->rssi;
        _noiseMeasurement = (NSInteger)bss->noise;
        _beaconInterval = (NSInteger)bss->beacon_interval;
        _ibss = NO;
        _securityType = cw_map_security(bss->security);
        if (bss->rsn_ie_len > 0) {
            _informationElementData = [NSData dataWithBytes:bss->rsn_ie length:bss->rsn_ie_len];
        }
    }
    return self;
}

- (const uint8_t *)rawBssidBytes
{
    return _rawBssid;
}

- (BOOL)supportsSecurity:(CWSecurity)security
{
    if (_securityType == security)
        return YES;
    if (security == kCWSecurityPersonal &&
        (_securityType == kCWSecurityWPAPersonal ||
         _securityType == kCWSecurityWPA2Personal ||
         _securityType == kCWSecurityWPA3Personal))
        return YES;
    return NO;
}

- (id)copyWithZone:(NSZone *)zone
{
    CWNetwork *c = [[CWNetwork allocWithZone:zone] init];
    if (c) {
        memcpy(c->_rawBssid, _rawBssid, 6);
        c.ssid = _ssid;
        c.ssidData = _ssidData;
        c.bssid = _bssid;
        c.wlanChannel = [_wlanChannel copy];
        c.rssiValue = _rssiValue;
        c.noiseMeasurement = _noiseMeasurement;
        c.beaconInterval = _beaconInterval;
        c.ibss = _ibss;
        c.informationElementData = _informationElementData;
        c.securityType = _securityType;
    }
    return c;
}

- (BOOL)isEqualToNetwork:(CWNetwork *)network
{
    if (!network) return NO;
    return [_bssid isEqualToString:network.bssid] &&
           ((_ssid == nil && network.ssid == nil) || [_ssid isEqualToString:network.ssid]);
}

- (BOOL)isEqual:(id)object
{
    if (self == object) return YES;
    if (![object isKindOfClass:[CWNetwork class]]) return NO;
    return [self isEqualToNetwork:(CWNetwork *)object];
}

- (NSUInteger)hash
{
    return [_bssid hash] ^ [_ssid hash];
}

@end

/* ============================================================================
 * CWInterface
 * ============================================================================ */

@implementation CWInterface {
    NSString *_interfaceName;
}

- (instancetype)initWithInterfaceName:(NSString *)name
{
    self = [super init];
    if (self) {
        if (name && name.length > 0) {
            _interfaceName = [name copy];
        } else {
            NSArray *names = [CWWiFiClient interfaceNames];
            _interfaceName = names.count > 0 ? [names[0] copy] : nil;
        }
    }
    return self;
}

+ (instancetype)interface
{
    return [[self alloc] initWithInterfaceName:nil];
}

+ (instancetype)interfaceWithName:(NSString *)name
{
    return [[self alloc] initWithInterfaceName:name];
}

- (NSString *)interfaceName
{
    return _interfaceName;
}

- (BOOL)_queryState:(struct io80211_state_info *)outState
{
    if (!outState) return NO;
    memset(outState, 0, sizeof(*outState));
    uint32_t rlen = 0;
    int rc = cw_rpc(AIRPORTD_OP_GET_STATE, _interfaceName.UTF8String,
                    NULL, 0, outState, (uint32_t)sizeof(*outState), &rlen);
    return (rc == 0 && rlen >= sizeof(*outState));
}

- (BOOL)powerOn
{
    struct airportd_power_msg msg;
    memset(&msg, 0, sizeof(msg));
    uint32_t rlen = 0;
    int rc = cw_rpc(AIRPORTD_OP_GET_POWER, _interfaceName.UTF8String,
                    NULL, 0, &msg, (uint32_t)sizeof(msg), &rlen);
    return (rc == 0 && rlen >= sizeof(msg) && msg.power_on != 0);
}

- (BOOL)setPower:(BOOL)power error:(NSError **)error
{
    struct airportd_power_msg msg;
    msg.power_on = power ? 1u : 0u;
    int rc = cw_rpc(AIRPORTD_OP_SET_POWER, _interfaceName.UTF8String,
                    &msg, (uint32_t)sizeof(msg), NULL, 0, NULL);
    if (rc != 0) {
        if (error) *error = cw_make_error(rc);
        return NO;
    }
    return YES;
}

- (NSSet *)scanForNetworksWithName:(NSString *)networkName error:(NSError **)error
{
    NSData *ssidData = networkName ? [networkName dataUsingEncoding:NSUTF8StringEncoding] : nil;
    return [self scanForNetworksWithSSID:ssidData error:error];
}

- (NSSet *)scanForNetworksWithSSID:(NSData *)ssid error:(NSError **)error
{
    struct airportd_scan_req_msg req;
    memset(&req, 0, sizeof(req));
    if (ssid && ssid.length > 0 && ssid.length <= IEEE80211_NWID_LEN) {
        req.ssid_len = (uint32_t)ssid.length;
        memcpy(req.ssid, ssid.bytes, ssid.length);
    }

    struct io80211_scan_results *res = calloc(1, sizeof(*res));
    if (!res) {
        if (error) *error = cw_make_error(ENOMEM);
        return nil;
    }

    uint32_t rlen = 0;
    int rc = cw_rpc(AIRPORTD_OP_SCAN, _interfaceName.UTF8String,
                    &req, (uint32_t)sizeof(req), res, (uint32_t)sizeof(*res), &rlen);
    if (rc != 0) {
        free(res);
        if (error) *error = cw_make_error(rc);
        return nil;
    }

    NSMutableSet *set = [NSMutableSet setWithCapacity:res->count];
    uint32_t n = res->count <= IEEE80211_SCAN_MAX_BSS ? res->count : IEEE80211_SCAN_MAX_BSS;
    for (uint32_t i = 0; i < n; i++) {
        CWNetwork *net = [[CWNetwork alloc] initWithBssInfo:&res->bss[i]];
        if (net)
            [set addObject:net];
    }
    free(res);
    _os_log_info(NULL, cw_log(), "CoreWLAN: scan on %s returned %lu networks",
                 _interfaceName.UTF8String ?: "(default)", (unsigned long)set.count);
    return [set copy];
}

- (BOOL)associateToNetwork:(CWNetwork *)network password:(NSString *)password error:(NSError **)error
{
    if (!network || !network.ssidData || network.ssidData.length == 0 ||
        network.ssidData.length > IEEE80211_NWID_LEN) {
        if (error) *error = cw_make_error(EINVAL);
        return NO;
    }

    struct airportd_assoc_req_msg req;
    memset(&req, 0, sizeof(req));
    req.ssid_len = (uint32_t)network.ssidData.length;
    memcpy(req.ssid, network.ssidData.bytes, req.ssid_len);
    memcpy(req.bssid, [network rawBssidBytes], 6);
    req.has_bssid = 1;
    req.channel = (uint32_t)network.wlanChannel.channelNumber;
    req.security = (uint32_t)network.securityType;

    if (password && password.length > 0) {
        const char *pw = password.UTF8String;
        size_t plen = pw ? strlen(pw) : 0;
        if (plen >= AIRPORTD_MAX_PASS_LEN)
            plen = AIRPORTD_MAX_PASS_LEN - 1;
        req.pass_len = (uint32_t)plen;
        memcpy(req.passphrase, pw, plen);
    }

    int rc = cw_rpc(AIRPORTD_OP_ASSOCIATE, _interfaceName.UTF8String,
                    &req, (uint32_t)sizeof(req), NULL, 0, NULL);
    cw_secure_zero(&req, sizeof(req));
    if (rc != 0) {
        _os_log_error(NULL, cw_log(), "CoreWLAN: associate(%s) failed rc=%d",
                      network.ssid.UTF8String ?: "", rc);
        if (error) *error = cw_make_error(rc);
        return NO;
    }
    return YES;
}

- (void)disassociate
{
    (void)cw_rpc(AIRPORTD_OP_DISASSOCIATE, _interfaceName.UTF8String, NULL, 0, NULL, 0, NULL);
}

- (NSString *)ssid
{
    struct io80211_state_info st;
    if (![self _queryState:&st] || !st.associated || !st.port_authorized || st.ssid_len == 0)
        return nil;
    return [[NSString alloc] initWithBytes:st.ssid length:st.ssid_len encoding:NSUTF8StringEncoding];
}

- (NSData *)ssidData
{
    struct io80211_state_info st;
    if (![self _queryState:&st] || !st.associated || !st.port_authorized || st.ssid_len == 0)
        return nil;
    return [NSData dataWithBytes:st.ssid length:st.ssid_len];
}

- (NSString *)bssid
{
    struct io80211_state_info st;
    if (![self _queryState:&st] || !st.associated || !st.port_authorized)
        return nil;
    return cw_format_mac(st.bssid);
}

- (NSInteger)rssiValue
{
    struct io80211_state_info st;
    if (![self _queryState:&st] || !st.associated)
        return 0;
    return (NSInteger)st.rssi;
}

- (NSInteger)noiseMeasurement
{
    struct io80211_state_info st;
    if (![self _queryState:&st] || !st.associated)
        return 0;
    return (NSInteger)st.noise;
}

- (CWSecurity)security
{
    struct io80211_state_info st;
    if (![self _queryState:&st] || !st.associated || !st.port_authorized)
        return kCWSecurityNone;
    return cw_map_security(st.security);
}

- (double)transmitRate
{
    struct io80211_state_info st;
    if (![self _queryState:&st] || !st.associated || !st.port_authorized)
        return 0.0;
    return (double)st.tx_rate_mbps;
}

- (CWChannel *)wlanChannel
{
    struct io80211_state_info st;
    if (![self _queryState:&st] || !st.associated)
        return nil;
    return [[CWChannel alloc] initWithNumber:(NSInteger)st.channel
                                        band:(CWChannelBand)st.band
                                       width:(CWChannelWidth)st.chan_width];
}

- (BOOL)serviceActive
{
    struct io80211_state_info st;
    return [self _queryState:&st] && st.power_on != 0 && st.port_authorized != 0;
}

- (NSString *)hardwareAddress
{
    struct io80211_state_info st;
    if (![self _queryState:&st])
        return nil;
    return cw_format_mac(st.mac_addr);
}

- (NSString *)countryCode
{
    struct io80211_caps caps;
    memset(&caps, 0, sizeof(caps));
    uint32_t rlen = 0;
    if (cw_rpc(AIRPORTD_OP_GET_CAPS, _interfaceName.UTF8String,
               NULL, 0, &caps, (uint32_t)sizeof(caps), &rlen) != 0)
        return nil;
    return [NSString stringWithUTF8String:caps.country_code];
}

@end

/* ============================================================================
 * CWWiFiClient
 * ============================================================================ */

@implementation CWWiFiClient

+ (instancetype)sharedWiFiClient
{
    static CWWiFiClient *s_shared = nil;
    if (!s_shared)
        s_shared = [[CWWiFiClient alloc] init];
    return s_shared;
}

+ (NSArray *)interfaceNames
{
    struct airportd_iface_list list;
    memset(&list, 0, sizeof(list));
    uint32_t rlen = 0;
    if (cw_rpc(AIRPORTD_OP_LIST_IFACES, NULL, NULL, 0, &list, (uint32_t)sizeof(list), &rlen) != 0)
        return @[];
    NSMutableArray *arr = [NSMutableArray arrayWithCapacity:list.count];
    uint32_t n = list.count <= AIRPORTD_MAX_IFACES ? list.count : AIRPORTD_MAX_IFACES;
    for (uint32_t i = 0; i < n; i++) {
        NSString *s = [NSString stringWithUTF8String:list.names[i]];
        if (s) [arr addObject:s];
    }
    return [arr copy];
}

- (CWInterface *)interface
{
    NSArray *names = [CWWiFiClient interfaceNames];
    if (names.count == 0)
        return nil;
    return [[CWInterface alloc] initWithInterfaceName:names[0]];
}

- (CWInterface *)interfaceWithName:(NSString *)interfaceName
{
    if (!interfaceName || interfaceName.length == 0)
        return [self interface];
    return [[CWInterface alloc] initWithInterfaceName:interfaceName];
}

- (NSArray *)interfaces
{
    NSArray *names = [CWWiFiClient interfaceNames];
    NSMutableArray *arr = [NSMutableArray arrayWithCapacity:names.count];
    for (NSString *n in names) {
        [arr addObject:[[CWInterface alloc] initWithInterfaceName:n]];
    }
    return [arr copy];
}

@end
