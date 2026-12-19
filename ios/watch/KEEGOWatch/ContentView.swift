// KEEGO Apple Watch: the list of codes and the big view of one code.

import SwiftUI

private func accountTint(for title: String) -> Color {
    let c = accountColorComponents(title)
    return Color(hue: c.hue, saturation: c.saturation, brightness: c.brightness)
}

/// Seconds left, as a ring that empties.
private struct CountdownRing: View {
    let remaining: Int
    let step: Int
    let color: Color
    var lineWidth: CGFloat = 3
    var fontSize: CGFloat = 11

    var body: some View {
        ZStack {
            Circle().stroke(Color.gray.opacity(0.3), lineWidth: lineWidth)
            Circle()
                .trim(from: 0, to: CGFloat(remaining) / CGFloat(max(1, step)))
                .stroke(color, style: StrokeStyle(lineWidth: lineWidth, lineCap: .round))
                .rotationEffect(.degrees(-90))
            Text("\(remaining)")
                .font(.system(size: fontSize, weight: .semibold, design: .rounded))
                .monospacedDigit()
        }
    }
}

struct ContentView: View {
    @EnvironmentObject private var store: CodeStore
    @Environment(\.isLuminanceReduced) private var dimmed
    @State private var confirmErase = false
    @State private var path: [CodeAccount] = []

    var body: some View {
        NavigationStack(path: $path) {
            if store.accounts.isEmpty {
                emptyState
            } else {
                list
            }
        }
        #if KEEGO_WATCH_DEMO_DETAIL
        .onAppear {
            // test builds only: open the first code, to look at that screen in the simulator
            if let first = store.accounts.first {
                path = [first]
            }
        }
        #endif
    }

    private var emptyState: some View {
        VStack(spacing: 6) {
            Image(systemName: "key.fill")
                .font(.title2)
                .foregroundStyle(Color.blue)
            Text("No codes yet")
                .font(.headline)
            Text("On your iPhone, open KEEGO, then Settings, then Apple Watch.")
                .font(.footnote)
                .multilineTextAlignment(.center)
                .foregroundStyle(.secondary)
        }
        .padding(.horizontal, 6)
    }

    private var list: some View {
        TimelineView(.periodic(from: .now, by: 1)) { timeline in
            List {
                ForEach(store.accounts) { account in
                    NavigationLink(value: account) {
                        row(account, at: timeline.date)
                    }
                }
                Section {
                    if let updated = store.updated {
                        Text("Updated \(updated.formatted(date: .abbreviated, time: .shortened))")
                            .font(.caption2)
                            .foregroundStyle(.secondary)
                    }
                    Button("Erase from this watch", role: .destructive) {
                        confirmErase = true
                    }
                    .font(.footnote)
                }
            }
        }
        .navigationTitle("KEEGO")
        .navigationDestination(for: CodeAccount.self) { account in
            DetailView(account: account)
        }
        .confirmationDialog("Erase all codes from this watch?", isPresented: $confirmErase, titleVisibility: .visible) {
            Button("Erase", role: .destructive) {
                store.erase()
            }
        }
    }

    private func row(_ account: CodeAccount, at date: Date) -> some View {
        let color = accountTint(for: account.issuer)
        let remaining = Totp.remaining(for: account, at: date)
        let code = Totp.code(for: account, at: date)
        let text = dimmed ? "••• •••" : (code.map(Totp.grouped) ?? "Invalid key")
        return HStack(spacing: 8) {
            ZStack {
                Circle().fill(color)
                Text(String(account.issuer.prefix(1)).uppercased())
                    .font(.system(size: 14, weight: .bold))
                    .foregroundStyle(Color.white)
            }
            .frame(width: 30, height: 30)
            VStack(alignment: .leading, spacing: 1) {
                Text(account.issuer)
                    .font(.footnote)
                    .lineLimit(1)
                Text(text)
                    .font(.system(.title3, design: .monospaced))
                    .fontWeight(.semibold)
                    .minimumScaleFactor(0.7)
                    .lineLimit(1)
                    .foregroundStyle(remaining <= 5 ? Color.red : color)
            }
            Spacer(minLength: 0)
            CountdownRing(remaining: remaining, step: account.step, color: remaining <= 5 ? .red : color)
                .frame(width: 26, height: 26)
        }
    }
}

struct DetailView: View {
    let account: CodeAccount
    @Environment(\.isLuminanceReduced) private var dimmed

    var body: some View {
        TimelineView(.periodic(from: .now, by: 1)) { timeline in
            let color = accountTint(for: account.issuer)
            let remaining = Totp.remaining(for: account, at: timeline.date)
            let code = Totp.code(for: account, at: timeline.date)
            VStack(spacing: 4) {
                Text(account.issuer)
                    .font(.headline)
                    .lineLimit(1)
                if !account.name.isEmpty {
                    Text(account.name)
                        .font(.caption2)
                        .foregroundStyle(.secondary)
                        .lineLimit(1)
                }
                Spacer(minLength: 2)
                Text(dimmed ? "••• •••" : (code.map(Totp.grouped) ?? "Invalid key"))
                    .font(.system(size: 34, weight: .semibold, design: .monospaced))
                    .minimumScaleFactor(0.5)
                    .lineLimit(1)
                    .foregroundStyle(remaining <= 5 ? Color.red : color)
                Spacer(minLength: 2)
                CountdownRing(remaining: remaining, step: account.step, color: remaining <= 5 ? .red : color,
                              lineWidth: 4, fontSize: 14)
                    .frame(width: 40, height: 40)
            }
            .padding(.horizontal, 4)
        }
        .navigationTitle(account.issuer)
        .navigationBarTitleDisplayMode(.inline)
    }
}
