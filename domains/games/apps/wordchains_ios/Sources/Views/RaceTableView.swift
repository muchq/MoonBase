import SwiftUI

/// A word ladder race at a hub table: everyone climbs the same puzzle on
/// one clock. The hub checks every word and says why it refuses one, so
/// this only draws the view: the viewer's own ladder while racing, everyone
/// else's as a step count until the race is over. It reads the same as the
/// web table (muchq.github.io WordchainTable).
struct RaceTableView: View {
    let session: RaceSession
    let table: WordchainView
    let onBack: () -> Void

    @State private var entry = WordEntry()
    @State private var fieldText = ""
    @State private var shakeAttempt = 0
    @State private var letters = 4
    /// The race whose shortest ladder the viewer asked to see.
    @State private var solvedRace: String?
    /// Said when an invitation the viewer waited on came to nothing.
    @State private var invitationNote: String?
    @State private var withdrew = false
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
            if racing, let me, let start = table.start, let target = table.target {
                raceBoard(start: start, target: target, steps: me.words)
                    .toolbar(.hidden, for: .automatic)
            } else {
                roomAndResults
            }
        }
        .onChange(of: model.noticeKey) { _, _ in session.dismissNotice() }
        .onChange(of: model.lastLetters, initial: true) { _, last in
            if let last { letters = last }
        }
        .onChange(of: table) { previous, _ in
            let before = RaceTable(view: previous, viewer: viewer)
            if model.raceKey != before.raceKey || ladder.count < before.ladder.count {
                entry.clear()
                fieldText = entry.text
            }
            if table.nextRace != previous.nextRace {
                invitationNote = withdrew ? nil : model.invitationEnded(since: previous)
                if table.nextRace == nil { withdrew = false }
                announce(invitationNote)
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
        .onChange(of: model.invitation) { _, invitation in announce(invitation?.text) }
    }

    private var roomAndResults: some View {
        ScrollView {
            VStack(alignment: .leading, spacing: 18) {
                if let friendRoom, table.phase == .waiting {
                    RaceRoomInvite(roomCode: friendRoom.roomId)
                        .cardStyle()
                }
                if let hint = model.hint {
                    Text(hint).font(Theme.bodyFont).foregroundStyle(.secondary)
                }
                if let result = table.result {
                    VStack(alignment: .leading, spacing: 4) {
                        Text(model.said(result))
                            .font(Theme.headlineFont)
                            .foregroundStyle(Theme.warningOrange)
                        if !table.isPractice, let rule = RaceText.rule(firstFinishWins: table.firstFinishWins) {
                            Text(rule).font(Theme.captionFont).foregroundStyle(.secondary)
                        }
                    }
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

    private func raceBoard(start: String, target: String, steps: Int) -> some View {
        VStack(spacing: 0) {
            PuzzleHeader(start: start, target: target, difficulty: Difficulty(rawValue: start.count),
                         mode: raceMode, steps: steps, backIdentifier: "race-back", onBack: onBack)
            raceProgress
            Divider()
            ChainView(chain: [start] + ladder, target: target)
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
            shakeAttempt: shakeAttempt, onType: edit, undo: { session.retract() }, submit: {
                entry.submit(send: sendWord)
                fieldText = entry.text
            }
        )
    }

    private func edit(_ typed: String) -> String {
        guard typed != entry.text else { return typed }
        _ = entry.change(to: typed, onEdit: session.dismissNotice, send: sendWord)
        return entry.text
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
                ChainWords(words: solution.map { $0.uppercased() }, font: .system(.subheadline, design: .monospaced))
                    .accessibilityElement(children: .contain)
                    .accessibilityLabel("A shortest ladder")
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
                VStack(alignment: .leading, spacing: 2) {
                    HStack(alignment: .top) {
                        VStack(alignment: .leading, spacing: 2) {
                            Text(RaceText.you(runner.playerId, viewer: viewer))
                                .font(.system(size: 16, weight: .semibold, design: .rounded))
                                .foregroundStyle(runner.playerId == viewer ? Theme.accent : .primary)
                            Text(line(runner)).font(Theme.captionFont).foregroundStyle(.secondary)
                        }
                        Spacer()
                        if model.showsWins {
                            Text(RaceText.score(wins: runner.wins)).font(Theme.captionFont)
                        }
                    }
                    .accessibilityElement(children: .combine)
                    if !racing, let rungs = runner.ladder, !rungs.isEmpty {
                        ChainWords(words: (table.start.map { [$0] } ?? []) + rungs,
                                   font: .system(.footnote, design: .monospaced))
                    }
                }
            }
        }
        .cardStyle()
    }

    private func line(_ runner: WordchainRunner) -> String {
        if table.result != nil { return RaceText.outcome(runner, in: table) }
        if runner.sittingOut == true { return "sitting out" }
        let climbed = runner.finishedAtMs != nil ? "finished in \(RaceText.steps(runner.words))" : RaceText.steps(runner.words)
        return runner.left ? "\(climbed) · left" : climbed
    }

    @ViewBuilder
    private var actions: some View {
        switch table.phase {
        case .over where model.invitation != nil:
            if let invitation = model.invitation { invitationCard(invitation) }
        case .waiting, .over:
            VStack(spacing: 12) {
                if let invitationNote {
                    Text(invitationNote).font(Theme.bodyFont).foregroundStyle(.secondary)
                }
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
            }
        case .racing:
            EmptyView()
        }
    }

    private func invitationCard(_ invitation: RaceInvitation) -> some View {
        VStack(spacing: 12) {
            Text(invitation.text)
                .font(Theme.headlineFont)
                .multilineTextAlignment(.center)
                .accessibilityIdentifier("race-invitation")
            if let expires = table.nextRace?.expiresAtMs {
                TimelineView(.periodic(from: .now, by: 0.25)) { context in
                    let now = Int64(context.date.timeIntervalSince1970 * 1000)
                    Text("\(RaceText.clock(msLeft: expires - now)) to answer")
                        .font(Theme.captionFont.monospacedDigit())
                        .foregroundStyle(.secondary)
                }
            }
            switch invitation {
            case .asked:
                Button { session.start(letters: letters) } label: {
                    Text("Accept").frame(maxWidth: .infinity)
                }
                .buttonStyle(PrimaryActionStyle())
                Button("Not now") { session.declineRace() }.frame(minHeight: 44)
            case .waiting:
                Button(model.withdrawLabel) {
                    withdrew = model.askedForNextRace
                    session.declineRace()
                }
                .frame(minHeight: 44)
            case .declined:
                Button("Join in") { session.start(letters: letters) }.frame(minHeight: 44)
            }
        }
        .frame(maxWidth: .infinity)
        .disabled(session.connection != .connected)
        .cardStyle()
    }

    private func announce(_ text: String?) {
        #if os(iOS)
        if let text { AccessibilityNotification.Announcement(text).post() }
        #endif
    }
}
