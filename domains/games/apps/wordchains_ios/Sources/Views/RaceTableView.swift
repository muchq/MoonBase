import SwiftUI

/// A word ladder race at a hub table: everyone climbs the same puzzle on
/// one clock. The hub checks every word and says why it refuses one, so
/// this only draws the view: the viewer's own ladder while racing, everyone
/// else's as a step count until the race is over. It reads the same as the
/// web table (muchq.github.io WordchainTable).
struct RaceTableView: View {
    let session: RaceSession
    let table: WordchainView

    @State private var entry = WordEntry()
    @State private var fieldText = ""
    @State private var shakeAttempt = 0
    @State private var letters = 4
    @State private var confirmingLeave = false
    /// The race whose shortest ladder the viewer asked to see.
    @State private var solvedRace: String?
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
        VStack(spacing: 0) {
            if racing, let me, let start = table.start, let target = table.target,
               let difficulty = Difficulty(rawValue: start.count) {
                raceBoard(start: start, target: target, difficulty: difficulty, steps: me.words)
            } else {
                roomAndResults
            }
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
        .onChange(of: model.noticeKey) { _, _ in session.dismissNotice() }
        .onChange(of: model.lastLetters, initial: true) { _, last in
            if let last { letters = last }
        }
        .onChange(of: fieldText) { _, typed in
            guard typed != entry.text else { return }
            _ = entry.change(to: typed, limit: model.lastLetters, onEdit: session.dismissNotice, send: sendWord)
            if fieldText != entry.text { DispatchQueue.main.async { fieldText = entry.text } }
        }
        .onChange(of: table) { previous, _ in
            let before = RaceTable(view: previous, viewer: viewer)
            if model.raceKey != before.raceKey || ladder.count < before.ladder.count {
                entry.clear()
                fieldText = entry.text
            }
            if scenePhase == .active { feedback.play(model.sounds(since: previous)) }
        }
        .onChange(of: session.state.wordRefusals) { _, _ in
            if scenePhase == .active {
                feedback.play([.refusal])
                if !feedback.reduceMotion {
                    withAnimation(Theme.quickSpring) { shakeAttempt += 1 }
                }
            }
        }
        .onChange(of: session.state.notice) { _, notice in announce(notice) }
        .onChange(of: table.result) { _, result in announce(result.map(model.said)) }
    }

    private var roomAndResults: some View {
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
                if let notice = session.state.notice {
                    Text(notice).font(Theme.captionFont).foregroundStyle(Theme.errorRed)
                }
                runnersCard
                actions
            }
            .padding(.horizontal, Theme.cardPadding)
            .padding(.vertical, 16)
        }
    }

    private func raceBoard(start: String, target: String, difficulty: Difficulty, steps: Int) -> some View {
        VStack(spacing: 0) {
            PuzzleHeader(start: start, target: target, difficulty: difficulty, mode: raceMode, steps: steps)
            raceProgress
            Divider()
            ChainView(chain: [start] + ladder, target: target, difficulty: difficulty)
                .frame(maxWidth: .infinity, maxHeight: .infinity)
                .background(Theme.secondaryBackground)
            Divider()
            if climbing {
                raceEditor
            } else if let hint = model.hint {
                Text(hint)
                    .font(Theme.bodyFont)
                    .frame(maxWidth: .infinity)
                    .padding(Theme.cardPadding)
                    .background(Theme.cardBackground)
            }
        }
    }

    private var raceMode: String {
        if table.isPractice { return "Practice" }
        return session.state.inQuickRace ? "Quick Race" : "Race Friends"
    }

    private var raceProgress: some View {
        HStack(spacing: 14) {
            if let deadline = table.deadlineMs {
                TimelineView(.periodic(from: .now, by: 0.25)) { context in
                    let now = Int64(context.date.timeIntervalSince1970 * 1000)
                    Label("\(RaceText.clock(msLeft: deadline - now)) left", systemImage: "timer")
                        .monospacedDigit()
                        .fixedSize()
                }
            }
            ScrollView(.horizontal) {
                HStack(spacing: 14) {
                    ForEach(table.runners.filter { $0.playerId != viewer }, id: \.playerId) { runner in
                        Label("\(runner.playerId) · \(line(runner))", systemImage: "person")
                    }
                    if let par = table.par {
                        Text("Par \(RaceText.steps(RaceText.parSteps(par)))")
                    }
                }
            }
            .scrollIndicators(.hidden)
        }
        .font(Theme.captionFont)
        .foregroundStyle(.secondary)
        .fixedSize(horizontal: false, vertical: true)
        .padding(.horizontal, Theme.cardPadding)
        .padding(.bottom, 10)
        .background(Theme.cardBackground)
    }

    private var raceEditor: some View {
        let notice = session.state.notice
        let sending = session.state.sending
        return WordEditor(
            text: $fieldText, canUndo: able && !ladder.isEmpty,
            canSubmit: able && !entry.text.trimmingCharacters(in: .whitespaces).isEmpty,
            message: notice ?? (sending ? "Sending…" : ""),
            feedbackIcon: notice == nil ? "hourglass" : "exclamationmark.triangle",
            messageColor: notice == nil ? .secondary : Theme.errorRed,
            borderColor: notice == nil ? Theme.accent : Theme.errorRed,
            shakeAttempt: shakeAttempt, undo: { session.retract() }, submit: {
                entry.submit(send: sendWord)
                fieldText = entry.text
            }
        )
    }

    private func sendWord(_ word: String) -> Bool? {
        session.play(word) ? true : nil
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
