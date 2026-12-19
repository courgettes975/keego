// KEEGO Apple Watch: shows the one-time codes of your database on your wrist.

import SwiftUI

@main
struct KEEGOWatchApp: App {
    @StateObject private var store = CodeStore()

    var body: some Scene {
        WindowGroup {
            ContentView()
                .environmentObject(store)
        }
    }
}
