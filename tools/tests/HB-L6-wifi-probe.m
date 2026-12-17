/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * HB-L6-wifi-probe.m -- Unmodified macOS CoreWLAN Objective-C client gate.
 * Linked with: -framework CoreWLAN -framework Foundation
 */

#import <Foundation/NSObject.h>
#import <Foundation/NSString.h>
#import <Foundation/NSSet.h>
#import <Foundation/NSError.h>
#import <CoreWLAN/CoreWLAN.h>
#include <stdio.h>

static int fail(const char *msg)
{
    fprintf(stderr, "HB-L6-WIFI-PROBE-FAIL: %s\n", msg);
    return 1;
}

int main(void)
{
    @autoreleasepool {
        CWWiFiClient *client = [CWWiFiClient sharedWiFiClient];
        if (!client) return fail("sharedWiFiClient returned nil");

        CWInterface *iface = [client interface];
        if (!iface || !iface.interfaceName || iface.interfaceName.length == 0)
            return fail("no Wi-Fi interface discovered");

        printf("WIFI-IFACE: name=%s mac=%s country=%s power=%d\n",
               iface.interfaceName.UTF8String,
               iface.hardwareAddress.UTF8String ?: "?",
               iface.countryCode.UTF8String ?: "?",
               (int)iface.powerOn);

        if (!iface.powerOn)
            return fail("initial powerOn is NO");

        /* 1. Scan all visible networks */
        NSError *err = nil;
        NSSet *nets = [iface scanForNetworksWithName:nil error:&err];
        if (!nets || nets.count < 3 || err != nil)
            return fail("scanForNetworksWithName:nil failed or <3 networks");

        CWNetwork *wpa2Net = nil;
        CWNetwork *wpa3Net = nil;
        CWNetwork *openNet = nil;
        for (CWNetwork *n in nets) {
            printf("SCAN-BSS: ssid=%s bssid=%s ch=%ld rssi=%ld noise=%ld\n",
                   n.ssid.UTF8String ?: "",
                   n.bssid.UTF8String ?: "",
                   (long)n.wlanChannel.channelNumber,
                   (long)n.rssiValue,
                   (long)n.noiseMeasurement);
            if ([n.ssid isEqualToString:@"EdenOS-Lab-WPA2"]) wpa2Net = n;
            if ([n.ssid isEqualToString:@"EdenOS-Lab-WPA3"]) wpa3Net = n;
            if ([n.ssid isEqualToString:@"EdenOS-Guest-Open"]) openNet = n;
        }
        if (!wpa2Net || !wpa3Net || !openNet)
            return fail("missing expected simulated APs in scan results");
        if (![wpa2Net supportsSecurity:kCWSecurityWPA2Personal])
            return fail("EdenOS-Lab-WPA2 missing WPA2Personal capability");
        if (![wpa3Net supportsSecurity:kCWSecurityWPA3Personal])
            return fail("EdenOS-Lab-WPA3 missing WPA3Personal capability");

        /* 2. Negative test: wrong WPA2 passphrase must fail 4-way handshake MIC check */
        err = nil;
        BOOL badOk = [iface associateToNetwork:wpa2Net password:@"WrongPassword999!" error:&err];
        if (badOk || err == nil)
            return fail("wrong WPA2 passphrase unexpectedly succeeded");
        printf("WPA2-NEG-PASS: rejected wrong passphrase (%s)\n",
               err.localizedDescription.UTF8String ?: "err");

        /* 3. Positive test: real WPA2-PSK 4-way EAPOL handshake + AES-CCMP */
        err = nil;
        BOOL ok = [iface associateToNetwork:wpa2Net password:@"EdenWiFi2026!" error:&err];
        if (!ok || err != nil) {
            fprintf(stderr, "WPA2-ERR: %s (code=%ld)\n",
                    err.localizedDescription.UTF8String ?: "none", (long)err.code);
            return fail("WPA2-PSK association failed");
        }

        if (![iface.ssid isEqualToString:@"EdenOS-Lab-WPA2"])
            return fail("associated ssid mismatch");
        if (![iface.bssid isEqualToString:@"02:ed:e0:80:21:11"])
            return fail("associated bssid mismatch");
        if (iface.rssiValue > -10 || iface.rssiValue < -90)
            return fail("associated rssi out of range");
        if (iface.security != kCWSecurityWPA2Personal)
            return fail("associated security != kCWSecurityWPA2Personal");
        if (iface.transmitRate <= 0.0 || !iface.serviceActive)
            return fail("associated transmitRate or serviceActive invalid");

        printf("WPA2-ASSOC-PASS: ssid=%s bssid=%s rssi=%ld sec=%ld rate=%.0f\n",
               iface.ssid.UTF8String, iface.bssid.UTF8String,
               (long)iface.rssiValue, (long)iface.security, iface.transmitRate);

        /* 4. Disassociate cleanly */
        [iface disassociate];
        if (iface.ssid != nil || iface.security != kCWSecurityNone)
            return fail("disassociate did not clear ssid/security");
        printf("DISASSOC-PASS\n");

        /* 5. WPA3-SAE association + disassociate */
        err = nil;
        ok = [iface associateToNetwork:wpa3Net password:@"EdenSAE2026!" error:&err];
        if (!ok || err != nil || iface.security != kCWSecurityWPA3Personal)
            return fail("WPA3-SAE association failed");
        printf("WPA3-ASSOC-PASS: ssid=%s sec=%ld\n", iface.ssid.UTF8String, (long)iface.security);
        [iface disassociate];

        /* 6. Power toggle */
        err = nil;
        if (![iface setPower:NO error:&err] || iface.powerOn)
            return fail("setPower:NO failed");
        if (![iface setPower:YES error:&err] || !iface.powerOn)
            return fail("setPower:YES failed");
        printf("POWER-TOGGLE-PASS\n");

        printf("HB-L6-WIFI-PROBE-PASS\n");
    }
    return 0;
}
