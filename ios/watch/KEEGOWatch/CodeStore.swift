// KEEGO Apple Watch: where the accounts live on the watch.
//
// What it holds: only the one-time code accounts (title, user name, secret key). Never a password, never the
// database. The iPhone sends them only when you turn on "Send codes to Apple Watch" in KEEGO. They are kept in
// the watch Keychain, available after the first unlock, on this watch only (not backed up, not synced).

import Foundation
import Security
import SwiftUI
import WatchConnectivity

@MainActor
final class CodeStore: NSObject, ObservableObject {
    @Published private(set) var accounts: [CodeAccount] = []
    @Published private(set) var updated: Date?

    private struct Saved: Codable {
        var accounts: [CodeAccount]
        var updated: Date?
    }

    private static let service = "com.richardlavallee.keego.watch"
    private static let item = "codes"
    private static let ignoreKey = "ignoreSentUpTo"

    override init() {
        super.init()
        load()
        #if KEEGO_WATCH_DEMO
        // test builds only: sample accounts, to look at the screens in the simulator
        accounts = [
            CodeAccount(id: "1", issuer: "GitHub", name: "alice@example.com", key: "JBSWY3DPEHPK3PXP", digits: 6, step: 30, algorithm: .sha1, steam: false),
            CodeAccount(id: "2", issuer: "Proton", name: "alice", key: "GEZDGNBVGY3TQOJQGEZDGNBVGY3TQOJQ", digits: 6, step: 30, algorithm: .sha1, steam: false),
            CodeAccount(id: "3", issuer: "Amazon", name: "alice@example.com", key: "JBSWY3DPEHPK3PXPJBSWY3DPEHPK3PXP", digits: 8, step: 60, algorithm: .sha256, steam: false),
            CodeAccount(id: "4", issuer: "Steam", name: "alice", key: "JBSWY3DPEHPK3PXP", digits: 5, step: 30, algorithm: .sha1, steam: true),
        ]
        updated = Date()
        #endif
        if WCSession.isSupported() {
            let session = WCSession.default
            session.delegate = self
            session.activate()
        }
    }

    /// Removes every code from this watch. What the iPhone sent before is not applied again.
    func erase() {
        UserDefaults.standard.set(updated?.timeIntervalSince1970 ?? Date().timeIntervalSince1970,
                                  forKey: Self.ignoreKey)
        accounts = []
        updated = nil
        Self.keychainDelete()
    }

    fileprivate func apply(_ list: [CodeAccount], sent: Date) {
        if sent.timeIntervalSince1970 <= UserDefaults.standard.double(forKey: Self.ignoreKey) {
            return // erased on this watch after that was sent
        }
        let sorted = list.sorted { $0.issuer.localizedCaseInsensitiveCompare($1.issuer) == .orderedAscending }
        if sorted == accounts, updated == sent {
            return
        }
        accounts = sorted
        updated = sent
        if sorted.isEmpty {
            Self.keychainDelete()
        } else if let data = try? JSONEncoder().encode(Saved(accounts: sorted, updated: sent)) {
            Self.keychainSave(data)
        }
    }

    private func load() {
        guard let data = Self.keychainLoad(), let saved = try? JSONDecoder().decode(Saved.self, from: data) else {
            return
        }
        accounts = saved.accounts
        updated = saved.updated
    }

    // MARK: Keychain

    private static func query() -> [String: Any] {
        [kSecClass as String: kSecClassGenericPassword,
         kSecAttrService as String: service,
         kSecAttrAccount as String: item]
    }

    private static func keychainSave(_ data: Data) {
        SecItemDelete(query() as CFDictionary)
        var add = query()
        add[kSecValueData as String] = data
        add[kSecAttrAccessible as String] = kSecAttrAccessibleAfterFirstUnlockThisDeviceOnly
        SecItemAdd(add as CFDictionary, nil)
    }

    private static func keychainLoad() -> Data? {
        var request = query()
        request[kSecReturnData as String] = true
        request[kSecMatchLimit as String] = kSecMatchLimitOne
        var result: CFTypeRef?
        guard SecItemCopyMatching(request as CFDictionary, &result) == errSecSuccess else {
            return nil
        }
        return result as? Data
    }

    private static func keychainDelete() {
        SecItemDelete(query() as CFDictionary)
    }
}

// MARK: iPhone link

extension CodeStore: WCSessionDelegate {
    nonisolated func session(_ session: WCSession, activationDidCompleteWith activationState: WCSessionActivationState,
                             error: Error?) {
        if activationState == .activated {
            handle(session.receivedApplicationContext)
        }
    }

    nonisolated func session(_ session: WCSession, didReceiveApplicationContext applicationContext: [String: Any]) {
        handle(applicationContext)
    }

    /// The iPhone sends the whole list each time: {"payload": JSON of [CodeAccount], "sent": seconds since 1970}.
    private nonisolated func handle(_ context: [String: Any]) {
        guard let payload = context["payload"] as? Data,
              let list = try? JSONDecoder().decode([CodeAccount].self, from: payload)
        else {
            return
        }
        let sent = Date(timeIntervalSince1970: (context["sent"] as? Double) ?? Date().timeIntervalSince1970)
        Task { @MainActor in
            self.apply(list, sent: sent)
        }
    }
}
