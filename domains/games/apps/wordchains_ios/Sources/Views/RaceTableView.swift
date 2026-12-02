import SwiftUI

/// A word ladder race at a hub table: everyone climbs the same puzzle on
/// one clock. The hub checks every word and says why it refuses one, so
/// this only draws the view: the viewer's own ladder while racing, everyone
/// else's as a step count until the race is over. It reads the same as the
/// web table (muchq.github.io WordchainTable).
struct RaceTableView: View {
    let session: RaceSession
    let table: WordchainView

    @State private var draft = ""
    @State private var letters = 4
    @State private var confirmingLeave = false
    /// The race whose shortest ladder the viewer asked to see.
    @State private var solvedRace: String?
    @FocusState private var typing: Bool
    @Environment(\.gameFeedback) private var feedback
    @Environment(\.scenePhase) private var scenePhase

    private var friendRoom: HubRoom? { session.state.inQuickRace ? nil : session.state.room }
    private var viewer: String { session.state.playerId ?? "" }
    /// Every decision this screen makes; tested in RaceTableTests.
    private var model: RaceTable { RaceTable(view: table, viewer: viewer) }
    private var me: WordchainRunner? { model.me }
    private var ladder: [String] { model.ladder }
    private var racing: Bool { model.racing }
    private var climbing: Bool { model.climbing }
    private var able: Bool { session.connection == .connected && !session.state.sending }

    var body: some View {
        ScrollView {
            VStack(alignment: .leading, spacing: 18) {
                if let friendRoom, !racing {
                    RaceRoomInvite(roomCode: friendRoom.roomId, canInvite: table.phase != .closed)
                        .cardStyle()
                }
                if let hint = model.hint {
                    Text(hint).font(Theme.bodyFont).foregroundStyle(.secondary)
                }
                if let result = table.result {
                    Text(model.said(result))
                        .font(Theme.headlineFont)
                        .foregroundStyle(Theme.warningOrange)
                }
                puzzle
                if let solution = model.solution { shortestLadder(solution) }
                if racing, me != nil { myLadder }
                if let notice = session.state.notice {
                    Text(notice).font(Theme.captionFont).foregroundStyle(Theme.errorRed)
                }
                runnersCard
                actions
            }
            .padding(.horizontal, Theme.cardPadding)
            .padding(.vertical, 16)
        }
        .navigationTitle(friendRoom == nil ? model.title : "Race room")
        .toolbar {
            if table.phase != .closed || friendRoom != nil {
                ToolbarItem(placement: .primaryAction) {
                    Button("Leave") {
                        if model.asksBeforeLeaving { confirmingLeave = true } else { session.leaveRoom() }
                    }
                    .disabled(session.connection != .connected || session.state.roomRequest != nil)
                }
            }
        }
        .confirmationDialog("Leave the race?", isPresented: $confirmingLeave, titleVisibility: .visible) {
            Button("Leave the race", role: .destructive) { session.leaveRoom() }
            Button("Stay", role: .cancel) {}
        }
        .onChange(of: model.noticeKey) { _, _ in
            session.dismissNotice()
        }
        .onChange(of: model.lastLetters, initial: true) { _, last in
            if let last { letters = last }
        }
        .onChange(of: climbing, initial: true) { _, now in typing = now }
        .onChange(of: draft) { _, typed in
            let capped = model.capped(typed)
            if capped != typed { draft = capped }
        }
        .onChange(of: table) { previous, _ in
            let before = RaceTable(view: previous, viewer: viewer)
            if model.raceKey != before.raceKey || ladder.count < before.ladder.count { draft = "" }
            if scenePhase == .active { feedback.playSounds(model.sounds(since: previous)) }
        }
        .onChange(of: session.state.wordRefusals) { _, _ in
            if scenePhase == .active { feedback.playSounds([.refusal]) }
        }
        // What a sighted player reads in passing, VoiceOver says: why a
        // word was refused, and how the race ended.
        .onChange(of: session.state.notice) { _, notice in announce(notice) }
        .onChange(of: table.result) { _, result in
            announce(result.map(model.said))
        }
    }

    @ViewBuilder
    private var puzzle: some View {
        if let start = table.start, let target = table.target {
            VStack(alignment: .leading, spacing: 8) {
                HStack(alignment: .firstTextBaseline, spacing: 10) {
                    Text(start.uppercased()).foregroundStyle(Theme.chainStart)
                    Image(systemName: "arrow.right")
                        .foregroundStyle(.secondary)
                        .accessibilityLabel("to")
                    Text(target.uppercased()).foregroundStyle(Theme.chainEnd)
                }
                .font(.system(.title2, design: .monospaced).weight(.bold))

                if let deadline = table.deadlineMs, racing {
                    TimelineView(.periodic(from: .now, by: 0.25)) { context in
                        let now = Int64(context.date.timeIntervalSince1970 * 1000)
                        Text("\(RaceText.clock(msLeft: deadline - now)) left")
                            .font(Theme.headlineFont.monospacedDigit())
                            .foregroundStyle(Theme.warningOrange)
                    }
                }
            }
            if let par = table.par {
                Text("par \(RaceText.steps(RaceText.parSteps(par)))").font(Theme.captionFont).foregroundStyle(.secondary)
            }
        }
    }

    private var myLadder: some View {
        VStack(alignment: .leading, spacing: 12) {
            ScrollView(.horizontal, showsIndicators: false) {
                HStack(spacing: 8) {
                    ForEach(Array(([table.start ?? ""] + ladder).enumerated()), id: \.offset) { _, word in
                        Text(word.uppercased())
                            .font(.system(size: 16, weight: .medium, design: .monospaced))
                            .padding(.horizontal, 10)
                            .padding(.vertical, 6)
                            .background(RoundedRectangle(cornerRadius: 8).stroke(Color.secondary.opacity(0.5)))
                    }
                }
            }
            .accessibilityElement(children: .combine)
            .accessibilityLabel("Your ladder: \(([table.start ?? ""] + ladder).joined(separator: ", "))")

            if climbing {
                HStack(spacing: 8) {
                    TextField("Next word", text: $draft)
                        .font(.system(size: 20, design: .monospaced))
                        .typedAs(.lowercase)
                        .submitLabel(.go)
                        .focused($typing)
                        .textFieldStyle(.roundedBorder)
                        .onSubmit { submitDraft() }
                    Button("Play", action: submitDraft)
                        .buttonStyle(.borderedProminent)
                        .tint(Theme.primaryFill)
                        .disabled(!able || draft.trimmingCharacters(in: .whitespaces).isEmpty)
                }
                .controlSize(.large)
                Button("Take back") { session.retract() }
                    .buttonStyle(.bordered)
                    .disabled(!able || ladder.isEmpty)
            }
        }
    }

    private func submitDraft() {
        if session.play(draft) { draft = "" }
    }

    @ViewBuilder
    private func shortestLadder(_ solution: [String]) -> some View {
        if solvedRace == model.raceKey {
            VStack(alignment: .leading, spacing: 8) {
                Text(solution.map { $0.uppercased() }.joined(separator: " → "))
                    .font(.system(size: 15, design: .monospaced))
                    .accessibilityLabel("A shortest ladder: \(solution.joined(separator: ", "))")
                Button("Hide the ladder") { solvedRace = nil }
            }
        } else {
            Button("Show a shortest ladder") { solvedRace = model.raceKey }
        }
    }

    private var runnersCard: some View {
        VStack(alignment: .leading, spacing: 10) {
            if friendRoom != nil, !racing {
                Text("Runners").font(Theme.headlineFont).accessibilityAddTraits(.isHeader)
            }
            ForEach(table.runners, id: \.playerId) { runner in
                HStack(alignment: .top) {
                    VStack(alignment: .leading, spacing: 2) {
                        Text(RaceText.you(runner.playerId, viewer: viewer))
                            .font(.system(size: 16, weight: .semibold, design: .rounded))
                            .foregroundStyle(runner.playerId == viewer ? Theme.accent : .primary)
                        Text(line(runner)).font(Theme.captionFont).foregroundStyle(.secondary)
                        if !racing, let rungs = runner.ladder, !rungs.isEmpty {
                            Text(([table.start ?? ""] + rungs).joined(separator: " → "))
                                .font(.system(size: 13, design: .monospaced))
                                .foregroundStyle(.secondary)
                        }
                    }
                    Spacer()
                    if model.showsWins {
                        Text("\(runner.wins) \(runner.wins == 1 ? "win" : "wins")").font(Theme.captionFont)
                    }
                }
                .accessibilityElement(children: .combine)
            }
        }
        .cardStyle()
    }

    private func line(_ runner: WordchainRunner) -> String {
        let climbed = runner.finishedAtMs != nil ? "finished in \(RaceText.steps(runner.words))" : RaceText.steps(runner.words)
        return runner.left ? "\(climbed) · left" : climbed
    }

    @ViewBuilder
    private var actions: some View {
        switch table.phase {
        case .waiting, .over:
            VStack(spacing: 12) {
                Picker("Letters", selection: $letters) {
                    Text("3 letters").tag(3)
                    Text("4 letters").tag(4)
                    Text("5 letters").tag(5)
                }
                .pickerStyle(.segmented)
                Button {
                    session.start(letters: letters)
                } label: {
                    Text(model.startLabel).frame(maxWidth: .infinity)
                }
                .buttonStyle(PrimaryActionStyle())
                .disabled(session.connection != .connected)
            }
        case .closed:
            VStack(spacing: 12) {
                if friendRoom != nil, session.state.raceEntryBlocked {
                    Text("No race is open to join right now.")
                        .font(Theme.bodyFont)
                        .foregroundStyle(.secondary)
                }
                Button {
                    session.prepareRace()
                } label: {
                    Text(session.state.opening ? "Opening…" : "Play again").frame(maxWidth: .infinity)
                }
                .buttonStyle(PrimaryActionStyle())
                .disabled(session.connection != .connected || session.state.opening || session.state.roomRequest != nil
                          || (friendRoom != nil && session.state.raceEntryBlocked))
                if friendRoom == nil {
                    Button("Stop") { session.leaveRoom() }
                        .disabled(session.state.opening || session.state.roomRequest != nil)
                }
            }
        case .racing:
            EmptyView()
        }
    }

    private func announce(_ text: String?) {
        #if os(iOS)
        if let text { AccessibilityNotification.Announcement(text).post() }
        #endif
    }
}
