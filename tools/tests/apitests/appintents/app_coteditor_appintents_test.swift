// SPDX-License-Identifier: MPL-2.0
// Differential parity probe for APP-COTEDITOR-APPINTENTS-1
// (AppIntents.framework Swift ABI parity for CotEditor 7.2.1).

import AppIntents
import Foundation

private var gChecks = 0
private var gFails = 0

private func check(_ name: String, _ cond: Bool) {
    gChecks += 1
    if cond {
        print("CHECK \(name): PASS")
    } else {
        gFails += 1
        print("CHECK \(name): FAIL")
    }
}

private struct CreateDocumentIntent: AppIntent {
    static var title: LocalizedStringResource { "Create Document" }
    static var openAppWhenRun: Bool { true }

    @Parameter(
        title: "Content",
        description: "Initial document text",
        default: "Hello Eden",
        inputOptions: String.IntentInputOptions(
            keyboardType: .asciiCapable,
            capitalizationType: .sentences,
            multiline: true,
            autocorrect: false,
            smartQuotes: false,
            smartDashes: false
        ),
        requestValueDialog: IntentDialog("Enter text"),
        inputConnectionBehavior: .default
    )
    var content: String

    init() {}

    func perform() async throws -> some IntentResult {
        return .result()
    }
}

private struct SampleShortcuts: AppShortcutsProvider {
    static var shortcutTileColor: ShortcutTileColor { .lime }

    static var appShortcuts: [AppShortcut] {
        AppShortcut(
            intent: CreateDocumentIntent(),
            phrases: [
                "Create document in \(.applicationName)",
            ],
            shortTitle: "New Document",
            systemImageName: "doc"
        )
    }
}

@main
struct AppIntentsProbe {
    static func main() async {
        // 1. AppIntent defaults, PersistentlyIdentifiable, _SupportsAppDependencies
        let pid = CreateDocumentIntent.persistentIdentifier
        let _ = CreateDocumentIntent.parameterSummary
        check(
            "appintent_defaults",
            CreateDocumentIntent.openAppWhenRun == true
                && CreateDocumentIntent.isDiscoverable == true
                && CreateDocumentIntent.authenticationPolicy == .alwaysAllowed
                && CreateDocumentIntent.description == nil
                && !pid.isEmpty
        )

        // 2. AppIntent.perform() async throws -> IntentResultContainer<Never, Never, Never, Never>
        var performOk = false
        do {
            let intent = CreateDocumentIntent()
            let res = try await intent.perform()
            performOk = (res is IntentResultContainer<Never, Never, Never, Never>)
        } catch {
            performOk = false
        }
        check("appintent_perform", performOk)

        // 3. IntentParameter<String> default & wrappedValue getter/setter
        let intent = CreateDocumentIntent()
        let initialContent = intent.content
        intent.content = "Updated Text"
        check(
            "intent_parameter_string",
            initialContent == "Hello Eden" && intent.content == "Updated Text"
        )

        // 4. String.IntentInputOptions + KeyboardType + CapitalizationType
        let opts = String.IntentInputOptions(
            keyboardType: .asciiCapable,
            capitalizationType: .sentences,
            multiline: false,
            autocorrect: true,
            smartQuotes: false,
            smartDashes: true
        )
        check(
            "string_intent_input_options",
            opts.keyboardType == .asciiCapable
                && opts.capitalizationType == .sentences
                && opts.multiline == false
                && opts.autocorrect == true
                && opts.smartQuotes == false
                && opts.smartDashes == true
        )

        // 5. InputConnectionBehavior cases
        check(
            "input_connection_behavior",
            InputConnectionBehavior.default != .never
                && InputConnectionBehavior.never != .connectToPreviousIntentResult
        )

        // 6. AppShortcutsProvider + AppShortcutsBuilder + AppShortcut + AppShortcutPhrase
        let shortcuts = SampleShortcuts.appShortcuts
        check(
            "app_shortcuts_provider_and_builder",
            shortcuts.count == 1 && SampleShortcuts.shortcutTileColor == .lime
        )

        // 7. AppShortcutPhraseToken & ShortcutTileColor
        check(
            "shortcut_token_and_color",
            AppShortcutPhraseToken.applicationName == .applicationName
                && ShortcutTileColor.lime != .blue
                && ShortcutTileColor.red != .lime
        )

        // 8. Type metadata distinctness
        let metaOk =
            ObjectIdentifier(AppShortcut.self) != ObjectIdentifier(IntentDialog.self)
            && ObjectIdentifier(IntentResultContainer<Never, Never, Never, Never>.self)
                != ObjectIdentifier(AppShortcut.self)
            && ObjectIdentifier(ShortcutTileColor.self)
                != ObjectIdentifier(InputConnectionBehavior.self)
            && ObjectIdentifier(AppShortcutPhraseToken.self)
                != ObjectIdentifier(String.IntentInputOptions.self)
        check("appintents_type_metadata", metaOk)

        print("CHECKS=\(gChecks)")
        print("FAILS=\(gFails)")
        print("HB-APP-COTEDITOR-APPINTENTS-PROBE-DONE")
        exit(gFails == 0 ? 0 : 1)
    }
}
