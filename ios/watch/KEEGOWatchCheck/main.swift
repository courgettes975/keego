import Foundation

var fails = 0
func check(_ name: String, _ got: String?, _ want: String) {
    if got != want { print("FAIL \(name): got \(got ?? "nil") want \(want)"); fails += 1 } else { print("ok   \(name) \(want)") }
}

check("sha1 t=59", Totp.code(for: CodeAccount(id: "t", issuer: "t", name: "", key: "GEZDGNBVGY3TQOJQGEZDGNBVGY3TQOJQ", digits: 8, step: 30, algorithm: .sha1, steam: false), at: Date(timeIntervalSince1970: 59)), "94287082")
check("sha1 t=1111111109", Totp.code(for: CodeAccount(id: "t", issuer: "t", name: "", key: "GEZDGNBVGY3TQOJQGEZDGNBVGY3TQOJQ", digits: 8, step: 30, algorithm: .sha1, steam: false), at: Date(timeIntervalSince1970: 1111111109)), "07081804")
check("sha1 t=1111111111", Totp.code(for: CodeAccount(id: "t", issuer: "t", name: "", key: "GEZDGNBVGY3TQOJQGEZDGNBVGY3TQOJQ", digits: 8, step: 30, algorithm: .sha1, steam: false), at: Date(timeIntervalSince1970: 1111111111)), "14050471")
check("sha1 t=1234567890", Totp.code(for: CodeAccount(id: "t", issuer: "t", name: "", key: "GEZDGNBVGY3TQOJQGEZDGNBVGY3TQOJQ", digits: 8, step: 30, algorithm: .sha1, steam: false), at: Date(timeIntervalSince1970: 1234567890)), "89005924")
check("sha1 t=2000000000", Totp.code(for: CodeAccount(id: "t", issuer: "t", name: "", key: "GEZDGNBVGY3TQOJQGEZDGNBVGY3TQOJQ", digits: 8, step: 30, algorithm: .sha1, steam: false), at: Date(timeIntervalSince1970: 2000000000)), "69279037")
check("sha1 t=20000000000", Totp.code(for: CodeAccount(id: "t", issuer: "t", name: "", key: "GEZDGNBVGY3TQOJQGEZDGNBVGY3TQOJQ", digits: 8, step: 30, algorithm: .sha1, steam: false), at: Date(timeIntervalSince1970: 20000000000)), "65353130")
check("sha256 t=59", Totp.code(for: CodeAccount(id: "t", issuer: "t", name: "", key: "GEZDGNBVGY3TQOJQGEZDGNBVGY3TQOJQGEZDGNBVGY3TQOJQGEZA====", digits: 8, step: 30, algorithm: .sha256, steam: false), at: Date(timeIntervalSince1970: 59)), "46119246")
check("sha256 t=1111111109", Totp.code(for: CodeAccount(id: "t", issuer: "t", name: "", key: "GEZDGNBVGY3TQOJQGEZDGNBVGY3TQOJQGEZDGNBVGY3TQOJQGEZA====", digits: 8, step: 30, algorithm: .sha256, steam: false), at: Date(timeIntervalSince1970: 1111111109)), "68084774")
check("sha256 t=1111111111", Totp.code(for: CodeAccount(id: "t", issuer: "t", name: "", key: "GEZDGNBVGY3TQOJQGEZDGNBVGY3TQOJQGEZDGNBVGY3TQOJQGEZA====", digits: 8, step: 30, algorithm: .sha256, steam: false), at: Date(timeIntervalSince1970: 1111111111)), "67062674")
check("sha256 t=1234567890", Totp.code(for: CodeAccount(id: "t", issuer: "t", name: "", key: "GEZDGNBVGY3TQOJQGEZDGNBVGY3TQOJQGEZDGNBVGY3TQOJQGEZA====", digits: 8, step: 30, algorithm: .sha256, steam: false), at: Date(timeIntervalSince1970: 1234567890)), "91819424")
check("sha256 t=2000000000", Totp.code(for: CodeAccount(id: "t", issuer: "t", name: "", key: "GEZDGNBVGY3TQOJQGEZDGNBVGY3TQOJQGEZDGNBVGY3TQOJQGEZA====", digits: 8, step: 30, algorithm: .sha256, steam: false), at: Date(timeIntervalSince1970: 2000000000)), "90698825")
check("sha256 t=20000000000", Totp.code(for: CodeAccount(id: "t", issuer: "t", name: "", key: "GEZDGNBVGY3TQOJQGEZDGNBVGY3TQOJQGEZDGNBVGY3TQOJQGEZA====", digits: 8, step: 30, algorithm: .sha256, steam: false), at: Date(timeIntervalSince1970: 20000000000)), "77737706")
check("sha512 t=59", Totp.code(for: CodeAccount(id: "t", issuer: "t", name: "", key: "GEZDGNBVGY3TQOJQGEZDGNBVGY3TQOJQGEZDGNBVGY3TQOJQGEZDGNBVGY3TQOJQGEZDGNBVGY3TQOJQGEZDGNBVGY3TQOJQGEZDGNA=", digits: 8, step: 30, algorithm: .sha512, steam: false), at: Date(timeIntervalSince1970: 59)), "90693936")
check("sha512 t=1111111109", Totp.code(for: CodeAccount(id: "t", issuer: "t", name: "", key: "GEZDGNBVGY3TQOJQGEZDGNBVGY3TQOJQGEZDGNBVGY3TQOJQGEZDGNBVGY3TQOJQGEZDGNBVGY3TQOJQGEZDGNBVGY3TQOJQGEZDGNA=", digits: 8, step: 30, algorithm: .sha512, steam: false), at: Date(timeIntervalSince1970: 1111111109)), "25091201")
check("sha512 t=1111111111", Totp.code(for: CodeAccount(id: "t", issuer: "t", name: "", key: "GEZDGNBVGY3TQOJQGEZDGNBVGY3TQOJQGEZDGNBVGY3TQOJQGEZDGNBVGY3TQOJQGEZDGNBVGY3TQOJQGEZDGNBVGY3TQOJQGEZDGNA=", digits: 8, step: 30, algorithm: .sha512, steam: false), at: Date(timeIntervalSince1970: 1111111111)), "99943326")
check("sha512 t=1234567890", Totp.code(for: CodeAccount(id: "t", issuer: "t", name: "", key: "GEZDGNBVGY3TQOJQGEZDGNBVGY3TQOJQGEZDGNBVGY3TQOJQGEZDGNBVGY3TQOJQGEZDGNBVGY3TQOJQGEZDGNBVGY3TQOJQGEZDGNA=", digits: 8, step: 30, algorithm: .sha512, steam: false), at: Date(timeIntervalSince1970: 1234567890)), "93441116")
check("sha512 t=2000000000", Totp.code(for: CodeAccount(id: "t", issuer: "t", name: "", key: "GEZDGNBVGY3TQOJQGEZDGNBVGY3TQOJQGEZDGNBVGY3TQOJQGEZDGNBVGY3TQOJQGEZDGNBVGY3TQOJQGEZDGNBVGY3TQOJQGEZDGNA=", digits: 8, step: 30, algorithm: .sha512, steam: false), at: Date(timeIntervalSince1970: 2000000000)), "38618901")
check("sha512 t=20000000000", Totp.code(for: CodeAccount(id: "t", issuer: "t", name: "", key: "GEZDGNBVGY3TQOJQGEZDGNBVGY3TQOJQGEZDGNBVGY3TQOJQGEZDGNBVGY3TQOJQGEZDGNBVGY3TQOJQGEZDGNBVGY3TQOJQGEZDGNA=", digits: 8, step: 30, algorithm: .sha512, steam: false), at: Date(timeIntervalSince1970: 20000000000)), "47863826")

// the same account, 6 digits and a lower case key with spaces: same as the 8 digit code cut to 6
check("6 digits", Totp.code(for: CodeAccount(id: "t", issuer: "t", name: "", key: "gezdgnbv gy3tqojqgezdgnbvgy3tqojq", digits: 6, step: 30, algorithm: .sha1, steam: false), at: Date(timeIntervalSince1970: 59)), "287082")
check("steam 6 letters (core: 2KM2PT)", Totp.code(for: CodeAccount(id: "t", issuer: "t", name: "", key: "JBSWY3DPEHPK3PXP", digits: 6, step: 30, algorithm: .sha1, steam: true), at: Date(timeIntervalSince1970: 1700000000)), "2KM2PT")
check("steam 5 letters", Totp.code(for: CodeAccount(id: "t", issuer: "t", name: "", key: "JBSWY3DPEHPK3PXP", digits: 5, step: 30, algorithm: .sha1, steam: true), at: Date(timeIntervalSince1970: 1700000000)), "2KM2P")
check("grouped", Totp.grouped("287082"), "287 082")
check("remaining", String(Totp.remaining(for: CodeAccount(id: "t", issuer: "t", name: "", key: "AAAA", digits: 6, step: 30, algorithm: .sha1, steam: false), at: Date(timeIntervalSince1970: 59))), "1")
check("bad key", Totp.code(for: CodeAccount(id: "t", issuer: "t", name: "", key: "not base32 !", digits: 6, step: 30, algorithm: .sha1, steam: false), at: Date()) ?? "nil", "nil")

// accounts sent by the iPhone (JSON file given as argument): print the code at the same fixed time as the core
if CommandLine.arguments.count > 1 {
    let data = try! Data(contentsOf: URL(fileURLWithPath: CommandLine.arguments[1]))
    let list = try! JSONDecoder().decode([CodeAccount].self, from: data)
    for a in list { print("swift \(a.id)=\(Totp.code(for: a, at: Date(timeIntervalSince1970: 1700000000)) ?? "nil")") }
}
exit(fails == 0 ? 0 : 1)
