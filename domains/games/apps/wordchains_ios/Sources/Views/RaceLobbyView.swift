import SwiftUI
#if canImport(UIKit)
import UIKit
#elseif canImport(AppKit)
import AppKit
#endif

/// The friends room and its race share one screen. Quick races use the
/// separate matchmaking flow.
struct RaceLobbyView: View {
    @State private var session = RaceSession(transport: Self.makeTransport())
    @State private var code = ""
    /// The race's letters; nil for any.
    @State private var letters: Int?
    @State private var backgrounded = false
    @State private var confirmingLeave = false
    @Environment(\.dismiss) private var dismiss
    @Environment(\.scenePhase) private var scenePhase

    var body: some View {
        ZStack {
            if let table = session.state.table {
                race(table)
            } else if session.state.inQuickRace {
                ProgressView("Finding a player…")
            } else {
                lobby
            }
        }
        .disabled(session.exitState != .active)
        .overlay {
            if session.exitState == .leaving {
                ProgressView("Returning to menu…")
                    .padding()
                    .background(.regularMaterial, in: RoundedRectangle(cornerRadius: 12))
            }
        }
        .background(Theme.secondaryBackground.ignoresSafeArea())
        .navigationBarBackButtonHidden(true)
        .inlineTitle()
        .toolbar {
            ToolbarItem(placement: backPlacement) {
                Button(action: backToMenu) {
                    Image(systemName: "chevron.backward")
                }
                .accessibilityLabel("Back to menu")
                .accessibilityIdentifier("race-back")
                .disabled(session.exitState != .active)
            }
        }
        .confirmationDialog("Leave the race?", isPresented: $confirmingLeave, titleVisibility: .visible) {
            Button("Leave the race", role: .destructive) { session.leaveForMenu() }
            Button("Stay", role: .cancel) {}
        }
        .onChange(of: session.exitState) { _, exitState in
            if exitState == .finished { dismiss() }
        }
        .onAppear { session.connect() }
        .onDisappear { session.disconnect() }
        // A backgrounded app's socket may be dead without having said so;
        // back in the foreground, dial afresh and the resume token takes the
        // seat again. A glance at Control Center only goes inactive.
        .onChange(of: scenePhase) { _, phase in
            if phase == .background { backgrounded = true }
            if phase == .active, backgrounded, session.exitState == .active {
                backgrounded = false
                session.resume()
            }
        }
        .onChange(of: session.state.notice) { _, notice in
            #if os(iOS)
            if let notice, session.state.table == nil { AccessibilityNotification.Announcement(notice).post() }
            #endif
        }
    }

    private var backPlacement: ToolbarItemPlacement {
        #if os(iOS)
        .topBarLeading
        #else
        .navigation
        #endif
    }

    private func backToMenu() {
        if let table = session.state.table,
           RaceTable(view: table, viewer: session.state.playerId ?? "").asksBeforeLeaving {
            confirmingLeave = true
        } else {
            session.leaveForMenu()
        }
    }

    private func race(_ table: WordchainView) -> some View {
        TimelineView(.periodic(from: .now, by: 0.25)) { context in
            let now = Int64(context.date.timeIntervalSince1970 * 1000)
            let waiting = session.state.inQuickRace || table.invite != nil || table.phase == .racing
            if waiting, QuickRace(view: table, viewer: session.state.playerId ?? "").waits(nowMs: now) {
                QuickRaceView(session: session, table: table, nowMs: now,
                              roomCode: session.state.room?.roomId)
            } else {
                RaceTableView(session: session, table: table, onBack: backToMenu)
            }
        }
    }

    private var lobby: some View {
        ScrollView {
            VStack(spacing: Theme.sectionSpacing) {
                status
                if session.connection == .outdated {
                    updateCard
                } else if let room = session.state.room {
                    roomCard(room)
                } else {
                    noRoomCard
                }
                if let notice = session.state.notice {
                    Text(notice)
                        .font(Theme.captionFont)
                        .foregroundStyle(Theme.errorRed)
                        .accessibilityAddTraits(.updatesFrequently)
                }
            }
            .padding(.horizontal, Theme.cardPadding)
            .padding(.vertical, 20)
        }
    }

    @ViewBuilder
    private var status: some View {
        switch session.connection {
        case .idle, .connecting:
            HStack(spacing: 8) {
                ProgressView()
                Text("Connecting…").font(Theme.captionFont).foregroundStyle(.secondary)
            }
        case .connected:
            if let playerId = session.state.playerId {
                Text("Playing as \(playerId)").font(Theme.captionFont).foregroundStyle(.secondary)
            }
        case let .lost(reason):
            VStack(spacing: 8) {
                Text(reason).font(Theme.captionFont).foregroundStyle(Theme.errorRed)
                Button("Try again") { session.connect() }
            }
        case .outdated:
            EmptyView()
        }
    }

    private var connected: Bool { session.connection == .connected }
    private var busy: Bool { session.state.roomRequest != nil || session.state.opening }

    private static func makeTransport() -> any HubTransport {
        #if targetEnvironment(simulator)
        if ProcessInfo.processInfo.arguments.contains("-raceRoomUITest") {
            return RaceRoomUITestTransport()
        }
        if ProcessInfo.processInfo.arguments.contains("-raceOutdatedUITest") {
            return RaceRoomUITestTransport(outdated: true)
        }
        #endif
        return HubSocket()
    }

    private var updateCard: some View {
        VStack(spacing: 14) {
            Text("Update Word Chains to race")
                .font(Theme.headlineFont)
                .accessibilityAddTraits(.isHeader)
                .accessibilityIdentifier("race-update")
            Text("Races need a newer version of the app. Everything else still works.")
                .font(Theme.bodyFont)
                .foregroundStyle(.secondary)
                .multilineTextAlignment(.center)
            Link(destination: AppStore.page) {
                Text("Update in the App Store").frame(maxWidth: .infinity)
            }
            .buttonStyle(PrimaryActionStyle())
            .accessibilityIdentifier("race-update-link")
        }
        .frame(maxWidth: .infinity)
        .cardStyle()
    }

    private var noRoomCard: some View {
        VStack(alignment: .leading, spacing: 14) {
            Picker("Letters", selection: $letters) {
                Text("Any").tag(Int?.none)
                Text("3").tag(Int?.some(3))
                Text("4").tag(Int?.some(4))
                Text("5").tag(Int?.some(5))
            }
            .pickerStyle(.segmented)
            .accessibilityLabel("Letters")
            Text("Race a player found through matchmaking.")
                .font(Theme.bodyFont)
            Button {
                session.seek(letters: letters)
            } label: {
                Text("Quick race").frame(maxWidth: .infinity)
            }
            .buttonStyle(PrimaryActionStyle())
            .disabled(!connected || busy)

            Divider()
            Text("Create an invite code to race a friend, or enter a code to join.")
                .font(Theme.bodyFont)
            Button {
                session.createRoom(letters: letters)
            } label: {
                Text(session.state.roomRequest == .create ? "Creating code…" : "Create invite code")
                    .frame(maxWidth: .infinity)
            }
            .buttonStyle(.bordered)
            .disabled(!connected || busy)

            HStack {
                TextField("Invite code", text: $code)
                    .typedAs(.characters)
                    .textFieldStyle(.roundedBorder)
                    .onSubmit { if connected && !busy { session.joinRoom(code) } }
                Button("Join") { session.joinRoom(code) }
                    .buttonStyle(.bordered)
                    .disabled(!connected || busy || code.trimmingCharacters(in: .whitespacesAndNewlines).isEmpty)
            }
        }
        .cardStyle()
    }

    private func roomCard(_ room: HubRoom) -> some View {
        VStack(alignment: .leading, spacing: 14) {
            if session.state.opening || session.state.roomSeat?.game == "wordchain" {
                ProgressView("Getting the race ready…")
            } else if session.state.roomSeat != nil {
                Text("Leave your current game before joining the race.")
                    .font(Theme.bodyFont)
                    .foregroundStyle(.secondary)
            } else {
                RaceRoomInvite(roomCode: room.roomId)
                if session.state.raceEntryBlocked {
                    Text("No race is open to join right now.")
                        .font(Theme.bodyFont)
                        .foregroundStyle(.secondary)
                } else {
                    Button(session.state.raceTables.isEmpty ? "Set up race" : "Join race") {
                        session.prepareRace()
                    }
                    .buttonStyle(PrimaryActionStyle())
                    .disabled(!connected)
                }
            }
        }
        .frame(maxWidth: .infinity, alignment: .leading)
        .cardStyle()
    }
}

struct RaceRoomInvite: View {
    let roomCode: String
    @State private var copyExpiresAt: ContinuousClock.Instant?

    private var copied: Bool { copyExpiresAt != nil }

    var body: some View {
        HStack {
            VStack(alignment: .leading, spacing: 4) {
                Text("Invite code").font(Theme.captionFont).foregroundStyle(.secondary)
                Text(roomCode)
                    .font(.system(.title2, design: .monospaced).weight(.bold))
                    .lineLimit(1)
                    .minimumScaleFactor(0.6)
                    .accessibilityIdentifier("race-room-code")
            }
            Spacer()
            Button {
                #if canImport(UIKit)
                UIPasteboard.general.string = roomCode
                #elseif canImport(AppKit)
                NSPasteboard.general.clearContents()
                NSPasteboard.general.setString(roomCode, forType: .string)
                #endif
                copyExpiresAt = ContinuousClock.now.advanced(by: .seconds(3))
                #if os(iOS)
                AccessibilityNotification.Announcement("Invite code copied").post()
                #endif
            } label: {
                Label {
                    Text("Copy invite code")
                } icon: {
                    Image(systemName: "doc.on.doc")
                        .opacity(copied ? 0 : 1)
                        .overlay {
                            if copied { Image(systemName: "checkmark") }
                        }
                }
            }
            .buttonStyle(.bordered)
            .accessibilityValue(copied ? "Copied" : "")
        }
        .onChange(of: roomCode) { _, _ in copyExpiresAt = nil }
        .task(id: copyExpiresAt) {
            guard let expiresAt = copyExpiresAt else { return }
            try? await ContinuousClock().sleep(until: expiresAt, tolerance: nil)
            if !Task.isCancelled, copyExpiresAt == expiresAt { copyExpiresAt = nil }
        }
    }
}

// iOS-only input and title modifiers, so `swift test` still builds the
// views for macOS.
/// How a race screen's text field types: room codes in capitals, words in lowercase.
enum RaceTyping { case characters, lowercase }

extension View {
    func typedAs(_ typing: RaceTyping) -> some View {
        #if os(iOS)
        return self
            .textInputAutocapitalization(typing == .characters ? .characters : .never)
            .autocorrectionDisabled()
        #else
        return self.autocorrectionDisabled()
        #endif
    }

    func inlineTitle() -> some View {
        #if os(iOS)
        return self.navigationBarTitleDisplayMode(.inline)
        #else
        return self
        #endif
    }
}
