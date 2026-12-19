// KEEGO Apple Watch: one-time codes (RFC 6238), computed on the watch.
//
// The iPhone app sends the secret keys; this file turns them into codes. It matches the code of the KEEGO
// core (src/core/Totp.cpp): same truncation, same "Steam" alphabet, same digits and periods.

import CryptoKit
import Foundation

enum TotpAlgorithm: String, Codable {
    case sha1 = "SHA1"
    case sha256 = "SHA256"
    case sha512 = "SHA512"
}

/// One account as the iPhone sends it.
struct CodeAccount: Codable, Identifiable, Hashable {
    var id: String
    var issuer: String
    var name: String
    var key: String // secret key, Base32 text
    var digits: Int
    var step: Int // period in seconds
    var algorithm: TotpAlgorithm
    var steam: Bool
}

enum Base32 {
    private static let lookup: [Character: UInt8] = {
        var table = [Character: UInt8]()
        for (index, ch) in "ABCDEFGHIJKLMNOPQRSTUVWXYZ234567".enumerated() {
            table[ch] = UInt8(index)
        }
        return table
    }()

    /// RFC 4648 Base32 (case ignored, padding and separators ignored). nil when a character is not valid.
    static func decode(_ text: String) -> Data? {
        var buffer: UInt32 = 0
        var bits: UInt32 = 0
        var out = Data()
        for ch in text.uppercased() {
            if ch == "=" || ch == " " || ch == "-" {
                continue
            }
            guard let value = lookup[ch] else {
                return nil
            }
            buffer = (buffer << 5) | UInt32(value)
            bits += 5
            if bits >= 8 {
                bits -= 8
                out.append(UInt8((buffer >> bits) & 0xFF))
                buffer &= (UInt32(1) << bits) - 1
            }
        }
        return out.isEmpty ? nil : out
    }
}

enum Totp {
    private static let steamAlphabet = Array("23456789BCDFGHJKMNPQRTVWXY")

    /// The code valid at `date`, or nil when the secret key is not usable.
    static func code(for account: CodeAccount, at date: Date) -> String? {
        guard account.step > 0, let secret = Base32.decode(account.key) else {
            return nil
        }
        let seconds = UInt64(max(0, date.timeIntervalSince1970.rounded(.down)))
        var counter = (seconds / UInt64(account.step)).bigEndian
        let message = withUnsafeBytes(of: &counter) { Data($0) }
        let key = SymmetricKey(data: secret)
        let mac: [UInt8]
        switch account.algorithm {
        case .sha1:
            mac = Array(HMAC<Insecure.SHA1>.authenticationCode(for: message, using: key))
        case .sha256:
            mac = Array(HMAC<SHA256>.authenticationCode(for: message, using: key))
        case .sha512:
            mac = Array(HMAC<SHA512>.authenticationCode(for: message, using: key))
        }
        let offset = Int(mac[mac.count - 1] & 0x0F)
        let binary = (UInt64(mac[offset] & 0x7F) << 24)
            | (UInt64(mac[offset + 1]) << 16)
            | (UInt64(mac[offset + 2]) << 8)
            | UInt64(mac[offset + 3])

        if account.steam {
            // Steam Guard letters, least significant first, as many as `digits` (5 for a real Steam account)
            let count = min(max(account.digits, 1), 10)
            var modulus: UInt64 = 1
            for _ in 0..<count {
                modulus *= 26
            }
            var value = binary % modulus
            var text = ""
            for _ in 0..<count {
                text.append(steamAlphabet[Int(value % 26)])
                value /= 26
            }
            return text
        }
        let digits = min(max(account.digits, 1), 10)
        var modulus: UInt64 = 1
        for _ in 0..<digits {
            modulus *= 10
        }
        let number = String(binary % modulus)
        return String(repeating: "0", count: max(0, digits - number.count)) + number
    }

    /// Seconds left before the code of `account` changes.
    static func remaining(for account: CodeAccount, at date: Date) -> Int {
        let step = max(1, account.step)
        let seconds = Int(date.timeIntervalSince1970.rounded(.down))
        return step - (seconds % step)
    }

    /// "123 456": groups the digits so a code is easier to read at a glance.
    static func grouped(_ code: String) -> String {
        if code.count == 6 {
            return String(code.prefix(3)) + " " + String(code.suffix(3))
        }
        if code.count == 8 {
            return String(code.prefix(4)) + " " + String(code.suffix(4))
        }
        return code
    }
}

/// A stable color per title, the same one the iPhone app uses for the same entry.
func accountColorComponents(_ title: String) -> (hue: Double, saturation: Double, brightness: Double) {
    var h: UInt32 = 7
    for unit in title.lowercased().utf16 {
        h = h &* 31 &+ UInt32(unit)
    }
    // the iPhone paints HSL(hue, 150/255, 118/255); this is the same color in HSB
    return (Double(h % 360) / 360.0, 0.741, 0.735)
}
