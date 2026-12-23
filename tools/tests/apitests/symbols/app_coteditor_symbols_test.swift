// SPDX-License-Identifier: MPL-2.0
// app_coteditor_symbols_test.swift — macOS-clean differential parity probe for
// Symbols.framework (APP-COTEDITOR-SYMBOLS-1).

import Foundation
import Symbols

private var totalChecks = 0
private var totalFails = 0

private func check(_ key: String, _ ok: Bool, _ detail: String) {
    totalChecks += 1
    if ok {
        print("CHECK \(key): PASS \(detail)")
    } else {
        totalFails += 1
        print("CHECK \(key): FAIL \(detail)")
    }
}

private func configurationViaProtocol<E: SymbolEffect>(_ effect: E) -> SymbolEffectConfiguration {
    return effect.configuration
}

private func isSymbolEffect<E: SymbolEffect>(_ effect: E) -> Bool {
    return true
}

private func isTransitionEffect<E: TransitionSymbolEffect>(_ effect: E) -> Bool {
    return true
}

@main
struct AppCoteditorSymbolsTest {
    static func main() {
        // 1. DisappearSymbolEffect static .disappear, protocol conformance & dispatch thunk
        let disappear: DisappearSymbolEffect = .disappear
        let disappearUp = disappear.up
        let disappearDown = disappear.down
        let disappearLayer = disappear.byLayer
        let disappearWhole = disappear.wholeSymbol

        let cfgBase = configurationViaProtocol(disappear)
        let cfgUp = configurationViaProtocol(disappearUp)
        let cfgDown = configurationViaProtocol(disappearDown)
        let cfgLayer = configurationViaProtocol(disappearLayer)
        let cfgWhole = configurationViaProtocol(disappearWhole)

        let disappearOk = isSymbolEffect(disappear)
            && isTransitionEffect(disappear)
            && disappear == .disappear
            && cfgBase == configurationViaProtocol(.disappear as DisappearSymbolEffect)
            && cfgUp != cfgDown
            && cfgLayer != cfgWhole
        check("disappear_symbol_effect", disappearOk, "conforms=true variants_distinct=true")

        // 2. AppearSymbolEffect, BounceSymbolEffect, PulseSymbolEffect conformances & distinct configs
        let appear: AppearSymbolEffect = .appear
        let bounce: BounceSymbolEffect = .bounce
        let pulse: PulseSymbolEffect = .pulse
        let othersOk = isSymbolEffect(appear)
            && isTransitionEffect(appear)
            && isSymbolEffect(bounce)
            && isSymbolEffect(pulse)
            && configurationViaProtocol(appear) != cfgBase
            && configurationViaProtocol(bounce) != cfgBase
            && configurationViaProtocol(pulse) != cfgBase
        check("other_symbol_effects", othersOk, "appear_bounce_pulse=true")

        // 3. SymbolEffectOptions.default, speed, repeating, nonRepeating, Hashable/Equatable
        let defOpt = SymbolEffectOptions.default
        let defOpt2 = SymbolEffectOptions.default
        let fastOpt = SymbolEffectOptions.speed(2.0)
        let slowOpt = defOpt.speed(0.5)
        let nonRepOpt = SymbolEffectOptions.nonRepeating
        let repOpt = SymbolEffectOptions.repeating
        let countedOpt = SymbolEffectOptions.repeat(3)
        let chainedOpt = defOpt.speed(1.5).nonRepeating

        let optionsOk = (defOpt == defOpt2)
            && (fastOpt != slowOpt)
            && (nonRepOpt != repOpt)
            && (countedOpt != nonRepOpt)
            && (chainedOpt != defOpt)
            && Set([defOpt, fastOpt, slowOpt, nonRepOpt, repOpt, countedOpt, chainedOpt]).count == 7
        check("symbol_effect_options", optionsOk, "hashable_equatable=true unique=7")

        // 4. SymbolEffectConfiguration Hashable/Equatable across effects
        let cfgSet: Set<SymbolEffectConfiguration> = [
            cfgBase,
            cfgUp,
            cfgDown,
            configurationViaProtocol(appear),
            configurationViaProtocol(bounce),
            configurationViaProtocol(pulse),
        ]
        check("symbol_effect_configuration_hashable", cfgSet.count == 6, "unique_configs=6")

        print("CHECKS=\(totalChecks)")
        print("FAILS=\(totalFails)")
        print("HB-APP-COTEDITOR-SYMBOLS-PROBE-DONE")
        exit(totalFails == 0 ? 0 : 1)
    }
}
