import SwiftUI

struct MenuView: View {
    @Bindable var game: GameState
    let settings: SettingsView
    @State private var menuPage: MenuPage?
    @State private var selectedMode: GameMode = .quickPlay
    @State private var selectedDifficulty: Difficulty = .medium
    @State private var showGame = false
    @State private var savedDailyResult: PuzzleResult?
    @State private var today = Date.now
    @State private var animateIn = false
    @Environment(\.gameFeedback.reduceMotion) private var reduceMotion
    @Environment(\.dynamicTypeSize) private var dynamicTypeSize
    @Environment(\.scenePhase) private var scenePhase
    private let menuTargetSize: CGFloat = 44

    private var dailyIsSolved: Bool { game.dailyResult(difficulty: selectedDifficulty, date: today) != nil }
    private var canViewDailyResult: Bool { selectedMode == .dailyChallenge && dailyIsSolved }

    var body: some View {
        NavigationStack {
            ScrollView {
                VStack(spacing: Theme.sectionSpacing) {
                    header
                    modeSelector
                    difficultySelector
                    playButton
                    raceButton
                    statsCard
                }
                .padding(.horizontal, Theme.cardPadding)
                .padding(.top, 8)
                .padding(.bottom, 40)
            }
            .background(Theme.secondaryBackground.ignoresSafeArea())
            .navigationDestination(item: $menuPage) { page in
                Group {
                    switch page {
                    case .about: AboutView()
                    case .settings: settings
                    case .help: HelpView()
                    }
                }
                .navigationTitle(page.rawValue)
                .inlineTitle()
            }
            .navigationDestination(isPresented: $showGame) {
                GameView(game: game)
            }
            .navigationDestination(item: $savedDailyResult) { result in
                ResultsView(
                    result: result, bestPath: game.graph.flatMap(result.bestPath(in:)),
                    celebrate: false, onMenu: { savedDailyResult = nil }
                )
            }
            .onAppear {
                today = .now
                withAnimation(reduceMotion ? nil : Theme.springAnimation.delay(0.1)) {
                    animateIn = true
                }
            }
            .onChange(of: scenePhase) { _, phase in
                if phase == .active { today = .now }
            }
            .onReceive(NotificationCenter.default.publisher(for: .NSCalendarDayChanged)) { _ in today = .now }
            .onReceive(NotificationCenter.default.publisher(for: .NSSystemTimeZoneDidChange)) { _ in today = .now }
        }
    }

    // MARK: - Header

    private var header: some View {
        VStack(spacing: 8) {
            HStack(spacing: 8) {
                menuButton

                Text("Word Chains")
                    .font(Theme.titleFont)
                    .foregroundStyle(.primary)
                    .lineLimit(1)
                    .minimumScaleFactor(0.5)
                    .frame(maxWidth: .infinity)
                    .accessibilityAddTraits(.isHeader)

                Color.clear
                    .frame(width: menuTargetSize, height: menuTargetSize)
                    .accessibilityHidden(true)
            }

            Text("Change one letter at a time")
                .font(Theme.bodyFont)
                .foregroundStyle(.secondary)
        }
        .padding(.top, 12)
        .opacity(animateIn ? 1 : 0)
        .offset(y: animateIn ? 0 : 20)
    }

    private var menuButton: some View {
        Menu {
            ForEach(MenuPage.allCases) { page in
                Button { menuPage = page } label: {
                    Label(page.rawValue, systemImage: page.icon)
                }
            }
        } label: {
            Image(systemName: "line.3.horizontal")
                .font(.system(size: 18, weight: .semibold))
                .foregroundStyle(Theme.accent)
                .frame(width: menuTargetSize, height: menuTargetSize)
                .contentShape(Rectangle())
        }
        .buttonStyle(.plain)
        #if os(macOS)
        .menuStyle(.borderlessButton)
        .menuIndicator(.hidden)
        #endif
        .accessibilityLabel("Menu")
        .accessibilityIdentifier("menu-open")
    }

    // MARK: - Mode Selector

    private var modeSelector: some View {
        VStack(alignment: .leading, spacing: 12) {
            Text("Game Mode")
                .font(Theme.captionFont)
                .foregroundStyle(.secondary)
                .textCase(.uppercase)
                .tracking(1)

            VStack(spacing: 8) {
                ForEach(GameMode.allCases) { mode in
                    let solved = mode == .dailyChallenge && dailyIsSolved
                    let inProgress = mode == .dailyChallenge && !solved
                        && game.dailyInProgress(difficulty: selectedDifficulty, date: today)
                    Button {
                        withAnimation(reduceMotion ? nil : Theme.quickSpring) {
                            selectedMode = mode
                        }
                    } label: {
                        HStack(spacing: 14) {
                            Image(systemName: mode.iconName)
                                .font(.system(size: 20))
                                .foregroundStyle(selectedMode == mode ? .white : Theme.accent)
                                .frame(width: 36, height: 36)
                                .background(
                                    RoundedRectangle(cornerRadius: 10, style: .continuous)
                                        .fill(selectedMode == mode ? Theme.primaryFill : Theme.accent.opacity(0.12))
                                )
                                .overlay(alignment: .bottomTrailing) {
                                    if solved {
                                        Image(systemName: "checkmark")
                                            .font(.system(size: 8, weight: .bold))
                                            .foregroundStyle(Theme.cardBackground)
                                            .frame(width: 16, height: 16)
                                            .background(Theme.chainStart, in: Circle())
                                            .overlay(Circle().strokeBorder(Theme.cardBackground, lineWidth: 1.5))
                                            .offset(x: 4, y: 4)
                                    } else if inProgress {
                                        Image(systemName: "ellipsis")
                                            .font(.system(size: 8, weight: .bold))
                                            .foregroundStyle(Theme.cardBackground)
                                            .frame(width: 16, height: 16)
                                            .background(Theme.warningOrange, in: Circle())
                                            .overlay(Circle().strokeBorder(Theme.cardBackground, lineWidth: 1.5))
                                            .offset(x: 4, y: 4)
                                    }
                                }
                                .accessibilityHidden(true)

                            Text(mode.rawValue)
                                .font(.system(.headline, design: .rounded))
                                .foregroundStyle(.primary)
                                .frame(maxWidth: .infinity, alignment: .leading)

                            Image(systemName: "checkmark.circle.fill")
                                .foregroundStyle(Theme.accent)
                                .opacity(selectedMode == mode ? 1 : 0)
                                .accessibilityHidden(true)
                        }
                        .padding(14)
                        .contentShape(Rectangle())
                        .background(
                            RoundedRectangle(cornerRadius: 14, style: .continuous)
                                .fill(selectedMode == mode ? Theme.accent.opacity(0.08) : Color.clear)
                        )
                        .overlay(
                            RoundedRectangle(cornerRadius: 14, style: .continuous)
                                .strokeBorder(selectedMode == mode ? Theme.accent.opacity(0.3) : Color.clear, lineWidth: 1.5)
                        )
                    }
                    .buttonStyle(.plain)
                    .accessibilityLabel(mode.rawValue)
                    .accessibilityValue(solved ? "Solved today" : inProgress ? "In progress" : "")
                    .accessibilityAddTraits(selectedMode == mode ? .isSelected : [])
                }
            }
        }
        .cardStyle()
        .opacity(animateIn ? 1 : 0)
        .offset(y: animateIn ? 0 : 30)
    }

    // MARK: - Difficulty

    private var difficultySelector: some View {
        VStack(alignment: .leading, spacing: 12) {
            Text("Difficulty")
                .font(Theme.captionFont)
                .foregroundStyle(.secondary)
                .textCase(.uppercase)
                .tracking(1)

            difficultyLayout {
                ForEach(Difficulty.allCases) { diff in
                    Button {
                        withAnimation(reduceMotion ? nil : Theme.quickSpring) {
                            selectedDifficulty = diff
                        }
                    } label: {
                        VStack(spacing: 6) {
                            Text(diff.label)
                                .font(.system(.subheadline, design: .rounded).weight(.semibold))
                            Text("\(diff.letterCount) letters")
                                .font(Theme.captionFont)
                        }
                        .frame(maxWidth: .infinity)
                        .padding(.vertical, 14)
                        .foregroundStyle(diff.color)
                        .background(
                            RoundedRectangle(cornerRadius: 12, style: .continuous)
                                .fill(diff.color.opacity(0.1))
                        )
                        .overlay(
                            RoundedRectangle(cornerRadius: 12, style: .continuous)
                                .stroke(selectedDifficulty == diff ? diff.color : Color.clear, lineWidth: 2)
                        )
                    }
                    .buttonStyle(.plain)
                    .accessibilityAddTraits(selectedDifficulty == diff ? .isSelected : [])
                }
            }
        }
        .cardStyle()
        .opacity(animateIn ? 1 : 0)
        .offset(y: animateIn ? 0 : 40)
    }

    private var difficultyLayout: AnyLayout {
        if dynamicTypeSize.isAccessibilitySize {
            AnyLayout(VStackLayout(spacing: 10))
        } else {
            AnyLayout(HStackLayout(spacing: 10))
        }
    }

    // MARK: - Play Button

    // Racing others on the games hub; needs the network, unlike the
    // single-player modes above.
    private var raceButton: some View {
        NavigationLink {
            RaceLobbyView()
        } label: {
            HStack(spacing: 10) {
                Image(systemName: "person.3.fill")
                    .font(.system(size: 16))
                Text("Race friends")
                    .font(.system(size: 18, weight: .semibold, design: .rounded))
            }
            .foregroundStyle(Theme.accent)
            .frame(maxWidth: .infinity)
            .padding(.vertical, 16)
            .background(
                RoundedRectangle(cornerRadius: 16, style: .continuous)
                    .stroke(Theme.accent.opacity(0.5), lineWidth: 1.5)
            )
        }
        .buttonStyle(.plain)
        .opacity(animateIn ? 1 : 0)
        .offset(y: animateIn ? 0 : 50)
    }

    private var playButton: some View {
        Button {
            let date = Date.now
            today = date
            if selectedMode == .dailyChallenge, let result = game.dailyResult(difficulty: selectedDifficulty, date: date) {
                savedDailyResult = result
            } else if game.startNewGame(mode: selectedMode, difficulty: selectedDifficulty, date: date) {
                showGame = true
            }
        } label: {
            if canViewDailyResult {
                Label("View Result", systemImage: "checkmark.circle")
            } else {
                Label("Play", systemImage: "play.fill")
            }
        }
        .buttonStyle(PrimaryActionStyle())
        .disabled(game.isLoading || game.graph == nil)
        .opacity(animateIn ? 1 : 0)
        .offset(y: animateIn ? 0 : 50)
    }

    // MARK: - Stats

    private var statsCard: some View {
        VStack(alignment: .leading, spacing: 12) {
            Text("Stats")
                .font(Theme.captionFont)
                .foregroundStyle(.secondary)
                .textCase(.uppercase)
                .tracking(1)

            HStack(spacing: 0) {
                statItem(value: "\(game.puzzlesSolved)", label: "Solved")
                Divider().frame(height: 36)
                statItem(value: "\(game.optimalSolves)", label: "Optimal")
                Divider().frame(height: 36)
                statItem(value: "\(game.bestStreak)", label: "Best Streak")
                Divider().frame(height: 36)
                statItem(value: "\(game.totalScore)", label: "Score")
            }
        }
        .cardStyle()
        .opacity(animateIn ? 1 : 0)
        .offset(y: animateIn ? 0 : 60)
    }

    private func statItem(value: String, label: String) -> some View {
        VStack(spacing: 4) {
            Text(value)
                .font(.system(size: 22, weight: .bold, design: .rounded))
                .foregroundStyle(.primary)
            Text(label)
                .font(Theme.captionFont)
                .foregroundStyle(.secondary)
        }
        .frame(maxWidth: .infinity)
    }
}
