// SPDX-License-Identifier: MPL-2.0
// Differential host-vs-EdenOS parity test for APP-SHARED-SWIFTCORE-1:
// Exercises Swift stdlib CommandLine (argc, unsafeArgv, arguments) and
// SIMD vector types (SIMD2<Double>, SIMD4<Float>, SIMD4<Int32>, SIMD.description).
// Strictly macOS-clean: compiles and runs identically on host macOS and EdenOS.

import Foundation

private var totalChecks = 0
private var totalFails = 0

private func check(_ name: String, _ cond: Bool, _ detail: String) {
    totalChecks += 1
    if cond {
        print("CHECK \(name): PASS \(detail)")
    } else {
        totalFails += 1
        print("CHECK \(name): FAIL \(detail)")
    }
}

@inline(never)
private func genericSIMDDescription<V: SIMD>(_ v: V) -> String {
    return v.description
}

@inline(never)
private func genericSIMDScalarCount<V: SIMD>(_ v: V) -> Int {
    return v.scalarCount
}

@inline(never)
private func genericSIMDSumDouble<V: SIMD>(_ v: V) -> Double where V.Scalar == Double {
    var acc = 0.0
    for i in v.indices {
        acc += v[i]
    }
    return acc
}

@inline(never)
private func genericSIMDSumFloat<V: SIMD>(_ v: V) -> Float where V.Scalar == Float {
    var acc: Float = 0.0
    for i in v.indices {
        acc += v[i]
    }
    return acc
}

@main
struct AppSharedSwiftCoreTest {
    static func main() {
        // 1. CommandLine.argc & CommandLine.unsafeArgv
        let argc = CommandLine.argc
        let argv = CommandLine.unsafeArgv
        let args = CommandLine.arguments

        check("cmdline_argc_value", argc == 4, "argc=\(argc)")
        check("cmdline_args_count", args.count == Int(argc), "count=\(args.count)")

        let argv0NonEmpty: Bool
        if let p0 = argv[0] {
            argv0NonEmpty = !String(cString: p0).isEmpty
        } else {
            argv0NonEmpty = false
        }
        check("cmdline_argv0_nonempty", argv0NonEmpty, "nonempty=\(argv0NonEmpty)")

        let argv1 = argv[1].map { String(cString: $0) } ?? "<nil>"
        let argv2 = argv[2].map { String(cString: $0) } ?? "<nil>"
        let argv3 = argv[3].map { String(cString: $0) } ?? "<nil>"
        let argvNullTerminated = (argv[Int(argc)] == nil)

        check("cmdline_unsafe_argv_1", argv1 == "--alpha", "v=\(argv1)")
        check("cmdline_unsafe_argv_2", argv2 == "beta=42", "v=\(argv2)")
        check("cmdline_unsafe_argv_3", argv3 == "gamma", "v=\(argv3)")
        check("cmdline_argv_null_term", argvNullTerminated, "null=\(argvNullTerminated)")
        check("cmdline_arguments_slice",
              args.count == 4 && args[1] == "--alpha" && args[2] == "beta=42" && args[3] == "gamma",
              "tail=\(Array(args.dropFirst()).joined(separator: ","))")

        // 2. SIMD2<Double>
        let d1 = SIMD2<Double>(1.5, -2.25)
        let d2 = SIMD2<Double>(3.5, 4.25)
        let dSum = d1 + d2
        let dDiff = d2 - d1
        let dProd = d1 * d2
        let dScale = d1 * 2.0

        check("simd2_double_count", genericSIMDScalarCount(d1) == 2, "count=\(genericSIMDScalarCount(d1))")
        check("simd2_double_add", dSum == SIMD2<Double>(5.0, 2.0), "sum=\(dSum.x),\(dSum.y)")
        check("simd2_double_sub", dDiff == SIMD2<Double>(2.0, 6.5), "diff=\(dDiff.x),\(dDiff.y)")
        check("simd2_double_mul", dProd == SIMD2<Double>(5.25, -9.5625), "prod=\(dProd.x),\(dProd.y)")
        check("simd2_double_scale", dScale == SIMD2<Double>(3.0, -4.5), "scale=\(dScale.x),\(dScale.y)")
        check("simd2_double_generic_sum", genericSIMDSumDouble(dSum) == 7.0, "acc=\(genericSIMDSumDouble(dSum))")
        let d1Desc = genericSIMDDescription(d1)
        check("simd2_double_description", d1Desc == "SIMD2<Double>(1.5, -2.25)", "desc=\(d1Desc)")

        // 3. SIMD4<Float>
        let f1 = SIMD4<Float>(1.0, 2.0, 3.0, 4.0)
        let f2 = SIMD4<Float>(0.5, 1.5, 2.5, 3.5)
        let fAdd = f1 + f2
        let fMul = f1 * f2
        let fMin = pointwiseMin(f1, f2)
        let fMax = pointwiseMax(f1, f2)
        let fClamped = f1.clamped(lowerBound: SIMD4<Float>(repeating: 1.5),
                                  upperBound: SIMD4<Float>(repeating: 3.5))

        check("simd4_float_count", genericSIMDScalarCount(f1) == 4, "count=\(genericSIMDScalarCount(f1))")
        check("simd4_float_add", fAdd == SIMD4<Float>(1.5, 3.5, 5.5, 7.5),
              "add=\(fAdd.x),\(fAdd.y),\(fAdd.z),\(fAdd.w)")
        check("simd4_float_mul", fMul == SIMD4<Float>(0.5, 3.0, 7.5, 14.0),
              "mul=\(fMul.x),\(fMul.y),\(fMul.z),\(fMul.w)")
        check("simd4_float_minmax",
              fMin == SIMD4<Float>(0.5, 1.5, 2.5, 3.5) && fMax == SIMD4<Float>(1.0, 2.0, 3.0, 4.0),
              "min=\(fMin.x),\(fMin.w) max=\(fMax.x),\(fMax.w)")
        check("simd4_float_clamped", fClamped == SIMD4<Float>(1.5, 2.0, 3.0, 3.5),
              "clamped=\(fClamped.x),\(fClamped.y),\(fClamped.z),\(fClamped.w)")
        check("simd4_float_generic_sum", genericSIMDSumFloat(fAdd) == 18.0, "acc=\(genericSIMDSumFloat(fAdd))")
        let f1Desc = genericSIMDDescription(f1)
        check("simd4_float_description", f1Desc == "SIMD4<Float>(1.0, 2.0, 3.0, 4.0)", "desc=\(f1Desc)")

        // 4. SIMD4<Int32> & SIMDMask operations
        let i1 = SIMD4<Int32>(10, 20, 30, 40)
        let i2 = SIMD4<Int32>(15, 20, 25, 45)
        let mask = i1 .< i2
        let replaced = i1.replacing(with: i2, where: mask)
        check("simd4_int32_mask_replace",
              replaced == SIMD4<Int32>(15, 20, 30, 45),
              "replaced=\(replaced.x),\(replaced.y),\(replaced.z),\(replaced.w)")
        check("simd4_int32_wrapped_sum",
              i1.wrappedSum() == 100,
              "sum=\(i1.wrappedSum())")
        let i1Desc = genericSIMDDescription(i1)
        check("simd4_int32_description", i1Desc == "SIMD4<Int32>(10, 20, 30, 40)", "desc=\(i1Desc)")

        // 5. SIMD8<UInt8>
        let b1 = SIMD8<UInt8>(1, 2, 3, 4, 5, 6, 7, 8)
        let bDesc = genericSIMDDescription(b1)
        check("simd8_uint8_description",
              bDesc == "SIMD8<UInt8>(1, 2, 3, 4, 5, 6, 7, 8)",
              "desc=\(bDesc)")

        print("CHECKS=\(totalChecks)")
        print("FAILS=\(totalFails)")
        print("HB-APP-SHARED-SWIFTCORE-PROBE-DONE")
    }
}
