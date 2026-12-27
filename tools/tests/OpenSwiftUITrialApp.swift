// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2026
//
// Minimal SwiftUI trial app: Text, Button mutating @State, and a scrollable List.
// NOTE: This is a build-trial fixture only; it has NOT been verified to link or run on EdenOS.

import SwiftUI

struct OpenSwiftUITrialView: View {
    @State private var count: Int = 0
    private let items: [Int] = Array(1...50)

    var body: some View {
        VStack(spacing: 12) {
            Text("Count: \(count)")
                .font(.headline)

            Button("Increment") {
                count += 1
            }

            List(items, id: \.self) { item in
                Text("Row \(item) (count = \(count))")
            }
        }
        .padding()
        .frame(minWidth: 320, minHeight: 400)
    }
}

@main
struct OpenSwiftUITrialApp: App {
    var body: some Scene {
        WindowGroup {
            OpenSwiftUITrialView()
        }
    }
}
