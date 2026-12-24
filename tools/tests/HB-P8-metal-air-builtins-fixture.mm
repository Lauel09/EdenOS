// SPDX-License-Identifier: MPL-2.0
// Host tool: compiles a Metal source file with macOS's own compiler and writes the AIR of its functions as a
// .metallib, for a machine without Xcode's metal and metallib tools.
// usage: fixture <in.metal> <out.metallib>
#import <Foundation/Foundation.h>
#import <Metal/Metal.h>
#include <string>
#include <vector>

typedef std::vector<uint8_t> Bytes;

static void put(Bytes &out, uint64_t value, int size) {
    for (int i = 0; i < size; i++) out.push_back((uint8_t)(value >> (8 * i)));
}

static void tag(Bytes &out, const char *name, const Bytes &data) {
    out.insert(out.end(), name, name + 4);
    put(out, data.size(), 2);
    out.insert(out.end(), data.begin(), data.end());
}

int main(int argc, char **argv) {
    @autoreleasepool {
        if (argc != 3) { fprintf(stderr, "usage: %s in.metal out.metallib\n", argv[0]); return 2; }
        NSError *err = nil;
        NSString *source = [NSString stringWithContentsOfFile:@(argv[1]) encoding:NSUTF8StringEncoding error:&err];
        id<MTLDevice> device = MTLCreateSystemDefaultDevice();
        id<MTLLibrary> lib = source ? [device newLibraryWithSource:source options:nil error:&err] : nil;
        if (!lib) { fprintf(stderr, "FAIL: %s\n", device ? err.localizedDescription.UTF8String : "no Metal device"); return 1; }

        Bytes list, code;
        put(list, lib.functionNames.count, 4);
        for (NSString *name in [lib.functionNames sortedArrayUsingSelector:@selector(compare:)]) {
            id<MTLFunction> fn = [lib newFunctionWithName:name];
            if (!fn) fn = [lib newFunctionWithName:name constantValues:[MTLFunctionConstantValues new] error:&err];
            NSData *air = [(id)fn valueForKey:@"bitcodeData"];
            if (!air) { fprintf(stderr, "FAIL: no AIR for %s\n", name.UTF8String); return 1; }
            Bytes entry, field(name.UTF8String, name.UTF8String + strlen(name.UTF8String) + 1);
            tag(entry, "NAME", field);
            tag(entry, "TYPE", Bytes { (uint8_t)(fn.functionType == MTLFunctionTypeVertex ? 0 : fn.functionType == MTLFunctionTypeFragment ? 1 : 2) });
            field.clear(); put(field, air.length, 8); tag(entry, "MDSZ", field);
            field.clear(); put(field, 0, 16); put(field, code.size(), 8); tag(entry, "OFFT", field);
            entry.insert(entry.end(), { 'E', 'N', 'D', 'T' });
            put(list, entry.size() + 4, 4);
            list.insert(list.end(), entry.begin(), entry.end());
            const uint8_t *bytes = (const uint8_t *)air.bytes;
            code.insert(code.end(), bytes, bytes + air.length);
        }

        const size_t header = 88, body = header + list.size();
        Bytes file = { 'M', 'T', 'L', 'B' };
        put(file, 0x8001, 2); put(file, 2, 2); put(file, 8, 2); put(file, 0, 1); put(file, 0x81, 1); put(file, 26, 2); put(file, 0, 2);
        put(file, body + code.size(), 8);
        put(file, header, 8); put(file, list.size(), 8);
        put(file, body, 8); put(file, 0, 8);
        put(file, body, 8); put(file, 0, 8);
        put(file, body, 8); put(file, code.size(), 8);
        file.resize(header, 0);
        file.insert(file.end(), list.begin(), list.end());
        file.insert(file.end(), code.begin(), code.end());
        return [[NSData dataWithBytes:file.data() length:file.size()] writeToFile:@(argv[2]) atomically:YES] ? 0 : 1;
    }
}
