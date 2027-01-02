import XCTest

/// Only what needs a real keyboard and screen. The input logic behind these
/// (Return submits, stale errors clear, hints, Undo) is in WordEntryTests.
final class WordEditorUITests: XCTestCase {
    override func setUpWithError() throws {
        continueAfterFailure = false
    }

    /// Lets a keyboard dismissal finish, so a check can't pass mid-animation.
    private func settle() {
        _ = XCTWaiter.wait(for: [XCTestExpectation(description: "settle")], timeout: 1)
    }

    func testSettingsCanBeChangedAndSurviveRelaunch() {
        let app = XCUIApplication(bundleIdentifier: "com.muchq.wordchains")
        app.launch()

        assertMenuSharesTitleRow(in: app)
        openMenuPage("Settings", in: app)

        let sound = app.switches["settings-sound-effects"]
        let haptics = app.switches["settings-haptics"]
        let motion = app.switches["settings-reduce-motion"]
        XCTAssertTrue(haptics.appears(timeout: 5))
        XCTAssertTrue(motion.exists)
        XCTAssertEqual(sound.value as? String, "1")
        XCTAssertEqual(haptics.value as? String, "1")
        XCTAssertEqual(motion.value as? String, "0")
        capture("06-settings")

        setSwitch(sound, to: "0")
        setSwitch(haptics, to: "0")
        setSwitch(motion, to: "1")
        returnFromMenuPage("Settings", in: app)
        XCTAssertTrue(app.buttons["Play"].appears(timeout: 5))

        app.terminate()
        app.launch()
        openMenuPage("Settings", in: app)
        XCTAssertTrue(haptics.appears(timeout: 5))
        XCTAssertEqual(sound.value as? String, "0")
        XCTAssertEqual(haptics.value as? String, "0")
        XCTAssertEqual(motion.value as? String, "1")

        setSwitch(sound, to: "1")
        setSwitch(haptics, to: "1")
        setSwitch(motion, to: "0")
        returnFromMenuPage("Settings", in: app)
        XCTAssertTrue(app.buttons["Play"].isHittable)
    }

    private func setSwitch(_ element: XCUIElement, to value: String) {
        // In a Form, XCTest includes the label in the switch's frame.
        let control = element.coordinate(withNormalizedOffset: CGVector(dx: 0.9, dy: 0.5))
        for _ in 0..<2 {
            if element.value as? String == value { return }
            control.tap()
            let changed = XCTNSPredicateExpectation(
                predicate: NSPredicate(format: "value == %@", value), object: element
            )
            if XCTWaiter.wait(for: [changed], timeout: 3) == .completed { return }
        }
        XCTAssertEqual(element.value as? String, value, element.identifier)
    }

    func testMenuOpensHelpAndAbout() {
        let app = XCUIApplication(bundleIdentifier: "com.muchq.wordchains")
        app.launch()

        let menu = app.buttons["menu-open"]
        XCTAssertTrue(menu.appears(timeout: 30))
        XCTAssertFalse(app.buttons["menu-settings"].exists)
        menu.tap()
        let help = app.buttons["Help"]
        XCTAssertTrue(help.appears(timeout: 5))
        XCTAssertTrue(app.buttons["About"].exists)
        XCTAssertTrue(app.buttons["Settings"].exists)
        capture("09-open-menu")
        help.tap()

        XCTAssertTrue(app.staticTexts["How to play"].appears(timeout: 5))
        XCTAssertTrue(app.descendants(matching: .any)["help-example"].exists)
        XCTAssertTrue(app.staticTexts["Controls"].exists)
        capture("10-help")
        returnFromMenuPage("Help", in: app)

        openMenuPage("About", in: app)
        XCTAssertTrue(app.navigationBars["About"].appears(timeout: 5))
        XCTAssertTrue(app.staticTexts.containing(NSPredicate(format: "label BEGINSWITH %@", "Version ")).firstMatch.exists)
        XCTAssertFalse(app.descendants(matching: .any)["Source code"].exists)
        XCTAssertTrue(app.descendants(matching: .any)["about-app-store"].exists)
        XCTAssertTrue(app.descendants(matching: .any)["about-share"].exists)
        // A version bump adds its entry to Changelog.
        let version = app.staticTexts.containing(NSPredicate(format: "label BEGINSWITH %@", "Version ")).firstMatch
        let installed = String(version.label.dropFirst("Version ".count))
        let entry = app.staticTexts["changelog-\(installed)"]
        XCTAssertTrue(entry.appears(timeout: 5), "no changelog entry for \(installed)")
        capture("11-about")
        returnFromMenuPage("About", in: app)
        XCTAssertTrue(menu.appears(timeout: 5))
    }

    private func openMenuPage(_ page: String, in app: XCUIApplication) {
        let menu = app.buttons["menu-open"]
        XCTAssertTrue(menu.appears(timeout: 30))
        menu.tap()
        let item = app.buttons[page]
        XCTAssertTrue(item.appears(timeout: 5))
        item.tap()
    }

    private func returnFromMenuPage(_ page: String, in app: XCUIApplication) {
        let navigationBar = app.navigationBars[page]
        XCTAssertTrue(navigationBar.appears(timeout: 5))
        XCTAssertFalse(navigationBar.buttons["Done"].exists)
        let back = navigationBar.buttons.firstMatch
        XCTAssertTrue(back.isHittable)
        back.tap()
        XCTAssertTrue(app.buttons["menu-open"].appears(timeout: 5))
    }

    func testRaceFriendsCopiesTheInviteAndStartsAutomatically() {
        let app = XCUIApplication(bundleIdentifier: "com.muchq.wordchains")
        app.launchArguments = ["-raceRoomUITest"]
        app.launch()

        let race = app.buttons["Race friends"]
        XCTAssertTrue(race.appears(timeout: 30))
        for _ in 0..<4 where !race.isHittable { app.swipeUp() }
        race.tap()
        let create = app.buttons["Create invite code"]
        XCTAssertTrue(create.appears(timeout: 5))
        create.tap()

        let code = app.staticTexts["race-room-code"]
        XCTAssertTrue(code.appears(timeout: 5))
        XCTAssertEqual(code.label, "AB12")
        let copyCode = app.buttons["Copy invite code"]
        XCTAssertTrue(copyCode.exists)
        XCTAssertFalse(app.buttons["Practice"].exists)
        capture("12-race-room-created")
        let copyButtonWidth = copyCode.frame.width
        copyCode.tap()
        XCTAssertEqual(copyCode.value as? String, "Copied")
        XCTAssertEqual(copyCode.frame.width, copyButtonWidth, accuracy: 1)
        capture("20-race-invite-copied")
        let reset = XCTNSPredicateExpectation(
            predicate: NSPredicate(format: "value != %@", "Copied"), object: copyCode
        )
        XCTAssertEqual(XCTWaiter.wait(for: [reset], timeout: 6), .completed)
        XCTAssertTrue(copyCode.isHittable)
        copyCode.tap()
        XCTAssertEqual(copyCode.value as? String, "Copied")

        XCTAssertFalse(app.navigationBars.buttons["Leave"].exists)
        app.buttons["race-back"].tap()
        XCTAssertTrue(race.appears(timeout: 5))
        for _ in 0..<4 where !race.isHittable { app.swipeUp() }
        race.tap()

        let field = app.textFields["Invite code"]
        field.tap()
        field.typeText("AB12")
        app.buttons["Join"].tap()

        XCTAssertTrue(app.descendants(matching: .any)["word-input"].appears(timeout: 15))
        XCTAssertFalse(app.buttons["Start the race"].exists)
        let nextWord = wordInput(app)
        XCTAssertTrue(app.keyboards.firstMatch.appears(timeout: 5))
        XCTAssertFalse(app.navigationBars.staticTexts["Race room"].exists)
        XCTAssertFalse(app.navigationBars.buttons["Leave"].exists)
        assertPuzzleHeading(in: app, back: "race-back")
        capture("16-race-friends")
        nextWord.tap()
        nextWord.typeText("sailed\n")
        XCTAssertTrue(app.staticTexts["Must be 4 letters"].appears(timeout: 5))
        let play = app.buttons["word-submit"]
        XCTAssertFalse(play.isEnabled, "Return clears a locally refused race word")

        nextWord.typeText("zzzz\n")
        let rejection = app.staticTexts["Not in dictionary"]
        XCTAssertTrue(rejection.appears(timeout: 5))
        XCTAssertFalse(play.isEnabled, "Return clears a refused race word")

        nextWord.tap()
        nextWord.typeText("zzzz")
        XCTAssertTrue(play.isEnabled)
        play.tap()
        XCTAssertTrue(rejection.exists)
        XCTAssertFalse(play.isEnabled, "Play clears a refused race word")

        nextWord.tap()
        nextWord.typeText("cord\n")
        XCTAssertTrue(app.keyboards.firstMatch.exists, "Return keeps the race keyboard up")
        nextWord.typeText("card")
        XCTAssertEqual(nextWord.value as? String, "card")
        XCTAssertFalse(play.isEnabled, "The valid word is still in flight")

        // The fixture holds its reply until the app resumes, so the next
        // draft is in the field before the rung arrives.
        resumeRace(in: app)
        let takeBack = app.buttons["word-undo"]
        XCTAssertTrue(takeBack.isEnabled, "The hub accepted the first rung")
        XCTAssertEqual(nextWord.value as? String, "card", "A rung arriving preserves type-ahead")
        XCTAssertFalse(rejection.exists, "A rung arriving dismisses an earlier refusal")

        takeBack.tap()
        XCTAssertFalse(takeBack.isEnabled)
        XCTAssertFalse(play.isEnabled, "Taking back a rung clears the draft")

        nextWord.tap()
        nextWord.typeText("coal")
        XCTAssertTrue(play.isEnabled)
        resumeRace(in: app)
        XCTAssertEqual(app.staticTexts["puzzle-start"].label, "COOL")
        XCTAssertFalse(play.isEnabled, "A new race clears the draft even with the same rung count")

        resumeRace(in: app)
        let nextRace = app.buttons["Next race"]
        XCTAssertTrue(nextRace.appears(timeout: 5))
        XCTAssertTrue(app.staticTexts["alex got to WARM first, in 7 steps. You hadn’t started."].exists)
        XCTAssertTrue(app.staticTexts["First to finish wins."].exists)
        XCTAssertFalse(app.descendants(matching: .any)["word-input"].exists)
        XCTAssertFalse(code.exists)
        XCTAssertFalse(copyCode.exists)
        capture("19-race-friends-finish")

        // One tap asks; it takes the friend's answer to start.
        nextRace.tap()
        let invitation = app.staticTexts["race-invitation"]
        XCTAssertTrue(invitation.appears(timeout: 5))
        XCTAssertEqual(invitation.label, "Waiting for alex…")
        XCTAssertFalse(nextRace.exists)
        XCTAssertTrue(app.staticTexts["First to finish wins."].exists, "The results stay up")
        app.buttons["Cancel"].tap()

        // The friend asks instead.
        let accept = app.buttons["Accept"]
        XCTAssertTrue(accept.appears(timeout: 5))
        XCTAssertEqual(invitation.label, "alex wants another race, with 5 letters.")
        for _ in 0..<4 where !accept.isHittable { app.swipeUp() }
        capture("23-race-invitation")
        app.buttons["Not now"].tap()
        XCTAssertTrue(nextRace.appears(timeout: 5))
        XCTAssertFalse(invitation.exists)
        nextRace.tap()
        XCTAssertTrue(invitation.appears(timeout: 5))
        capture("24-race-invitation-waiting")

        let word = app.buttons["define-coal"].firstMatch
        XCTAssertTrue(word.exists)
        word.tap()
        let entry = app.descendants(matching: .any)["word-definition"]
        XCTAssertTrue(entry.appears(timeout: 10), app.debugDescription)
        XCTAssertTrue(entry.label.contains("fossil fuel"), "WordNet's gloss ships in the bundle: \(entry.label)")
        resumeRace(in: app)
        XCTAssertTrue(entry.disappears(timeout: 5), "A rematch's countdown closes the definition")
        XCTAssertTrue(app.descendants(matching: .any)["word-input"].appears(timeout: 10))
    }

    func testAnAppTooOldToRaceIsSentToTheAppStore() {
        let app = XCUIApplication(bundleIdentifier: "com.muchq.wordchains")
        app.launchArguments = ["-raceOutdatedUITest"]
        app.launch()
        let friends = app.buttons["Race friends"]
        XCTAssertTrue(friends.appears(timeout: 30))
        for _ in 0..<4 where !friends.isHittable { app.swipeUp() }
        friends.tap()
        XCTAssertTrue(app.staticTexts["race-update"].appears(timeout: 5))
        XCTAssertTrue(app.descendants(matching: .any)["race-update-link"].isHittable)
        XCTAssertFalse(app.buttons["Quick race"].exists)
        XCTAssertFalse(app.buttons["Create invite code"].exists)
        capture("25-race-update")

        app.buttons["race-back"].tap()
        XCTAssertTrue(friends.appears(timeout: 5), "Back returns to the menu")
    }

    func testQuickRaceKeepsTheNewestRungAndInputVisible() {
        let app = XCUIApplication(bundleIdentifier: "com.muchq.wordchains")
        app.launchArguments = ["-raceRoomUITest"]
        app.launch()
        let friends = app.buttons["Race friends"]
        XCTAssertTrue(friends.appears(timeout: 30))
        for _ in 0..<4 where !friends.isHittable { app.swipeUp() }
        friends.tap()
        let quick = app.buttons["Quick race"]
        XCTAssertTrue(quick.appears(timeout: 5))
        quick.tap()

        XCTAssertTrue(app.descendants(matching: .any)["word-input"].appears(timeout: 5))
        let keyboard = app.keyboards.firstMatch
        XCTAssertTrue(keyboard.appears(timeout: 5))
        let field = wordInput(app)
        XCTAssertFalse(app.buttons["word-hint"].exists)
        for (index, word) in ["cord", "card", "ward", "word", "wore", "worn", "warn"].enumerated() {
            field.typeText(word + "\n")
            XCTAssertTrue(app.descendants(matching: .any)["chain-word-\(index + 1)"].appears(timeout: 5))
        }

        let latest = app.descendants(matching: .any)["chain-word-7"]
        let target = app.descendants(matching: .any)["chain-target"]
        XCTAssertEqual(latest.label, "WARN")
        XCTAssertTrue(latest.isHittable)
        XCTAssertTrue(target.isHittable)
        XCTAssertLessThanOrEqual(target.frame.maxY, field.frame.minY)
        XCTAssertTrue(field.isHittable)
        XCTAssertTrue(keyboard.exists)
        XCTAssertFalse(app.navigationBars.staticTexts["Word chains · W1"].exists)
        XCTAssertFalse(app.navigationBars.buttons["Leave"].exists)
        assertPuzzleHeading(in: app, back: "race-back")
        capture("14-quick-race")

        app.buttons["race-back"].tap()
        let leave = app.buttons["Leave the race"]
        XCTAssertTrue(leave.appears(timeout: 5))
        leave.tap()
        XCTAssertTrue(friends.appears(timeout: 5))
    }

    private func resumeRace(in app: XCUIApplication) {
        XCUIDevice.shared.press(.home)
        XCTAssertTrue(app.wait(for: .runningBackground, timeout: 5) || app.state == .runningBackgroundSuspended)
        app.activate()
    }

    func testModeSelectionKeepsMenuLayoutStable() {
        let app = XCUIApplication(bundleIdentifier: "com.muchq.wordchains")
        app.launchArguments = ["-UIPreferredContentSizeCategoryName", "UICTContentSizeCategoryXXXL"]
        app.launch()

        let labels = ["Quick Play", "Daily Challenge", "Time Attack"]
        let buttons = labels.map { label in
            app.buttons.containing(NSPredicate(format: "label CONTAINS %@", label)).firstMatch
        }
        XCTAssertTrue(buttons[0].appears(timeout: 30))
        assertMenuSharesTitleRow(in: app)
        XCTAssertEqual(buttons.map { $0.label }, labels)
        let initialFrames = buttons.map { $0.frame }

        for selected in [1, 2, 0] {
            buttons[selected].tap()
            settle()
            XCTAssertTrue(buttons[selected].isSelected)
            for (index, button) in buttons.enumerated() {
                XCTAssertEqual(button.frame.minY, initialFrames[index].minY, accuracy: 1)
                XCTAssertEqual(button.frame.height, initialFrames[index].height, accuracy: 1)
            }
        }
    }

    private func assertMenuSharesTitleRow(in app: XCUIApplication) {
        let title = app.staticTexts["Word Chains"]
        let menu = app.buttons["menu-open"]
        XCTAssertTrue(title.appears(timeout: 30))
        XCTAssertTrue(menu.exists)
        settle()
        XCTAssertEqual(menu.frame.midY, title.frame.midY, accuracy: 3)
        XCTAssertEqual(title.frame.midX, app.frame.midX, accuracy: 3)
        XCTAssertLessThan(title.frame.height, 70, "The home title should fit on one line.")
        XCTAssertLessThanOrEqual(menu.frame.maxX, title.frame.minX)
        XCTAssertGreaterThanOrEqual(menu.frame.width.rounded(), 44)
        XCTAssertGreaterThanOrEqual(menu.frame.height.rounded(), 44)
    }

    private func startPuzzle(mode: String? = nil, difficulty: String? = nil, arguments: [String] = []) -> XCUIApplication {
        let app = XCUIApplication(bundleIdentifier: "com.muchq.wordchains")
        app.launchArguments = arguments
        let launchStarted = ContinuousClock.now
        app.launch()
        print("Word Chains timing: app launch took \(launchStarted.duration(to: .now))")
        if let mode {
            let button = app.buttons.containing(NSPredicate(format: "label CONTAINS %@", mode)).firstMatch
            XCTAssertTrue(button.appears(timeout: 30))
            button.tap()
        }
        if let difficulty {
            let button = app.buttons.containing(NSPredicate(format: "label BEGINSWITH %@", difficulty)).firstMatch
            XCTAssertTrue(button.appears(timeout: 5))
            for _ in 0..<4 where !button.isHittable { app.swipeUp() }
            XCTAssertTrue(button.isHittable)
            button.tap()
        }
        let play = app.buttons["Play"]
        XCTAssertTrue(play.appears(timeout: 30))
        for _ in 0..<4 where !play.isHittable { app.swipeUp() }
        XCTAssertTrue(play.isHittable)
        let playStarted = ContinuousClock.now
        play.tap()
        XCTAssertTrue(app.descendants(matching: .any)["word-input"].appears(timeout: 5))
        print("Word Chains timing: \(mode ?? "Quick Play") Play to word input took \(playStarted.duration(to: .now))")
        return app
    }

    private func definableWords(in app: XCUIApplication) -> XCUIElementQuery {
        app.buttons.matching(NSPredicate(format: "identifier BEGINSWITH %@", "define-"))
    }

    private func capture(_ screen: String) {
        settle()
        let attachment = XCTAttachment(data: XCUIScreen.main.screenshot().pngRepresentation, uniformTypeIdentifier: "public.png")
        attachment.name = "WordChains-\(screen)"
        attachment.lifetime = .keepAlways
        add(attachment)
    }

    /// The one-line, vertical-axis field; which element type iOS reports for
    /// it is an implementation detail, so accept either.
    private func wordInput(_ app: XCUIApplication) -> XCUIElement {
        let field = app.textFields["word-input"]
        return field.exists ? field : app.textViews["word-input"]
    }

    // `hasFocus` follows the focus engine, not the first responder, so it is
    // false for a text field with the keyboard up. What the player sees is
    // the keyboard, and keystrokes still landing in the field.
    func testReturnKeepsTheKeyboardWhetherEmptyOrRejected() {
        let app = startPuzzle()
        let field = wordInput(app)
        let keyboard = app.keyboards.firstMatch
        XCTAssertTrue(keyboard.appears(timeout: 5))

        field.typeText("\n")
        settle()
        XCTAssertTrue(keyboard.exists, "Return on an empty field")

        field.typeText("zzzzz\n")
        XCTAssertTrue(app.staticTexts["word-feedback"].appears(timeout: 5))
        settle()
        XCTAssertTrue(keyboard.exists, "Return on a rejected word")
        XCTAssertFalse(app.buttons["word-submit"].isEnabled, "The rejected word left the field")
        XCTAssertTrue(app.staticTexts["word-feedback"].exists, "Clearing the field keeps the error visible")

        field.typeText("a")
        XCTAssertEqual(field.value as? String, "a", "The field holds only what was typed since")
        XCTAssertFalse(app.staticTexts["word-feedback"].exists, "Typing after a rejected Return clears the error")
    }

    // An accepted word leaves the field on screen, not just in the model:
    // a stale word would ride along with the next keystroke.
    func testReturnOnAValidWordClearsTheFieldWithNoError() {
        let app = startPuzzle()
        let field = wordInput(app)
        XCTAssertTrue(app.keyboards.firstMatch.appears(timeout: 5))
        app.buttons["word-hint"].tap()
        let hinted = field.value as? String
        field.typeText("\n")
        settle()
        XCTAssertFalse(app.staticTexts["word-feedback"].exists, "No error after an accepted word")
        XCTAssertNotEqual(field.value as? String, hinted, "The accepted word left the field")
        field.typeText("a")
        XCTAssertEqual(field.value as? String, "a", "The field holds only what was typed since")
    }

    func testUndoClearsTheFieldOnScreen() {
        let app = startPuzzle()
        let field = wordInput(app)
        XCTAssertTrue(app.keyboards.firstMatch.appears(timeout: 5))
        app.buttons["word-hint"].tap()
        field.typeText("\n")
        settle()
        field.typeText("b")
        app.buttons["word-undo"].tap()
        field.typeText("c")
        XCTAssertEqual(field.value as? String, "c", "Undo left nothing behind in the field")
    }

    func testErrorDoesNotMoveTheInputRowOrPushItUnderTheKeyboard() {
        let app = startPuzzle()
        let field = wordInput(app)
        let submit = app.buttons["word-submit"]
        XCTAssertTrue(app.keyboards.firstMatch.appears(timeout: 5))
        field.typeText("zzzzz")
        let before = field.frame
        submit.tap()
        XCTAssertTrue(app.staticTexts["word-feedback"].appears(timeout: 5))
        XCTAssertFalse(submit.isEnabled, "The rejected word left the field")
        XCTAssertEqual(field.frame.minY, before.minY, accuracy: 1)
        XCTAssertTrue(field.isHittable)
        XCTAssertTrue(submit.isHittable)
        XCTAssertLessThanOrEqual(submit.frame.maxY, app.keyboards.firstMatch.frame.minY)
    }

    func testControlsMeetTheMinimumTapTarget() {
        let app = startPuzzle()
        for id in ["game-menu", "word-undo", "word-hint", "word-submit"] {
            let frame = app.buttons[id].frame
            // Frames come back as 43.99999…; compare whole points.
            XCTAssertGreaterThanOrEqual(frame.width.rounded(), 44, id)
            XCTAssertGreaterThanOrEqual(frame.height.rounded(), 44, id)
        }
    }

    func testPuzzleHeadingFitsAtTheLargestTextSize() {
        let app = startPuzzle(arguments: ["-UIPreferredContentSizeCategoryName", "UICTContentSizeCategoryAccessibilityXXXL"])
        assertPuzzleHeading(in: app, back: "game-menu", difficulty: "puzzle-difficulty-compact")
        let difficulty = app.descendants(matching: .any)["puzzle-difficulty-compact"]
        XCTAssertEqual(difficulty.label, "Medium")
        XCTAssertEqual(difficulty.frame.width, 32, accuracy: 1)
        XCTAssertTrue(wordInput(app).isHittable)
        capture("17-quick-play-large-type")
    }

    private func assertPuzzleHeading(
        in app: XCUIApplication, back identifier: String, difficulty: String = "puzzle-difficulty"
    ) {
        let back = app.buttons[identifier]
        let mode = app.staticTexts["puzzle-mode"]
        let badge = app.descendants(matching: .any)[difficulty]
        XCTAssertTrue(back.isHittable)
        XCTAssertTrue(mode.exists)
        XCTAssertTrue(badge.exists)
        XCTAssertEqual(back.frame.midY, mode.frame.midY, accuracy: 3)
        XCTAssertEqual(badge.frame.midY, mode.frame.midY, accuracy: 3)
        XCTAssertLessThanOrEqual(back.frame.maxX, mode.frame.minX)
        XCTAssertLessThanOrEqual(mode.frame.maxX, badge.frame.minX)
    }

    func testTimeAttackHasNoHintButOffersASkip() {
        let app = startPuzzle(mode: "Time Attack")
        XCTAssertTrue(app.descendants(matching: .any)["time-attack-bar"].appears(timeout: 5))
        XCTAssertFalse(app.buttons["word-hint"].exists)

        XCTAssertTrue(app.keyboards.firstMatch.appears(timeout: 5))
        let skip = app.buttons["word-skip"]
        XCTAssertTrue(skip.isHittable)
        XCTAssertGreaterThanOrEqual(skip.frame.width.rounded(), 44)
        XCTAssertGreaterThanOrEqual(skip.frame.height.rounded(), 44)
        XCTAssertEqual(skip.label, "Skip, costs 50 points")
        XCTAssertFalse(app.staticTexts["word-feedback"].exists)
        skip.tap()
        let feedback = app.staticTexts["word-feedback"]
        XCTAssertTrue(feedback.appears(timeout: 5))
        XCTAssertEqual(feedback.label, "Skipped, −50 points. 1 skip left")
        XCTAssertTrue(app.keyboards.firstMatch.exists, "The keyboard stays up for the next puzzle")
        capture("22-time-attack-skip")
    }

    func testDailyChallengeHasNoHintsAndCanReturnToMenu() {
        let app = startPuzzle(mode: "Daily Challenge", arguments: ["-sprintHints"])
        XCTAssertTrue(app.keyboards.firstMatch.appears(timeout: 5))
        let field = wordInput(app)
        XCTAssertTrue(field.isHittable)
        XCTAssertFalse(app.buttons["word-hint"].exists)
        assertPuzzleHeading(in: app, back: "game-menu")
        capture("02-daily-challenge")

        field.typeText("a")
        XCTAssertTrue(app.buttons["word-submit"].isHittable)
        XCTAssertTrue(app.buttons["word-submit"].isEnabled)

        let menu = app.buttons["game-menu"]
        XCTAssertTrue(menu.appears(timeout: 5))
        XCTAssertEqual(menu.label, "Back to menu")
        XCTAssertTrue(menu.isHittable)
        menu.tap()

        let quickPlay = app.buttons.containing(NSPredicate(format: "label CONTAINS %@", "Quick Play")).firstMatch
        XCTAssertTrue(quickPlay.appears(timeout: 5))
        XCTAssertFalse(app.descendants(matching: .any)["word-input"].exists)
        let title = app.staticTexts["Word Chains"]
        for _ in 0..<4 where !title.isHittable { app.swipeDown() }
        XCTAssertTrue(title.isHittable)
        capture("01-menu")
    }

    /// Medium: the other daily tests solve Easy and Hard.
    func testAnUnfinishedDailyKeepsItsChainAcrossRelaunch() throws {
        let app = startPuzzle(mode: "Daily Challenge")
        let field = wordInput(app)
        XCTAssertTrue(app.keyboards.firstMatch.appears(timeout: 5))
        let start = app.staticTexts["puzzle-start"].label.lowercased()
        let target = app.staticTexts["puzzle-target"].label.lowercased()
        let graphURL = try XCTUnwrap(Bundle(for: WordEditorUITests.self).url(forResource: "word_graph", withExtension: "json"))
        let graph = try JSONDecoder().decode(TestWordGraph.self, from: Data(contentsOf: graphURL))
        let next = try graph.path(from: start, to: target)[1]
        field.typeText(next + "\n")
        let played = app.descendants(matching: .any)["chain-word-1"]
        XCTAssertTrue(played.appears(timeout: 5))
        XCTAssertEqual(played.label, next.uppercased())

        app.terminate()
        app.launch()
        let daily = app.buttons["Daily Challenge"]
        XCTAssertTrue(daily.appears(timeout: 30))
        daily.tap()
        XCTAssertEqual(daily.value as? String, "In progress")
        capture("28-daily-in-progress-menu")
        let easy = app.buttons.containing(NSPredicate(format: "label BEGINSWITH %@", "Easy")).firstMatch
        let medium = app.buttons.containing(NSPredicate(format: "label BEGINSWITH %@", "Medium")).firstMatch
        for _ in 0..<4 where !easy.isHittable { app.swipeUp() }
        easy.tap()
        XCTAssertNotEqual(daily.value as? String, "In progress", "only Medium was played")
        medium.tap()
        XCTAssertEqual(daily.value as? String, "In progress")
        let play = app.buttons["Play"]
        for _ in 0..<4 where !play.isHittable { app.swipeUp() }
        play.tap()
        XCTAssertTrue(played.appears(timeout: 5))
        XCTAssertEqual(played.label, next.uppercased())
        XCTAssertEqual(app.staticTexts["puzzle-start"].label.lowercased(), start)
        capture("29-daily-resumed")
    }

    func testFinishedDailyShowsItsSavedChainAndShareSheetAfterRelaunch() throws {
        let app = startPuzzle(
            mode: "Daily Challenge", difficulty: "Easy",
            arguments: ["-UIPreferredContentSizeCategoryName", "UICTContentSizeCategoryXXXL"]
        )
        let field = wordInput(app)
        XCTAssertTrue(app.keyboards.firstMatch.appears(timeout: 5))

        let start = app.staticTexts["puzzle-start"].label.lowercased()
        let target = app.staticTexts["puzzle-target"].label.lowercased()
        let graphURL = try XCTUnwrap(Bundle(for: WordEditorUITests.self).url(forResource: "word_graph", withExtension: "json"))
        let graph = try JSONDecoder().decode(TestWordGraph.self, from: Data(contentsOf: graphURL))
        let words = try graph.path(from: start, to: target)
        for word in words.dropFirst() {
            field.typeText(word + "\n")
        }

        let chain = words.map { app.buttons["define-\($0)"] }
        let share = app.buttons["Share Result"]
        XCTAssertTrue(share.appears(timeout: 5))
        XCTAssertTrue(chain.allSatisfy(\.exists), "Every word of the chain is shown")
        XCTAssertFalse(app.buttons["Play Again"].exists)

        app.terminate()
        app.launch()
        let daily = app.buttons["Daily Challenge"]
        XCTAssertTrue(daily.appears(timeout: 30))
        daily.tap()
        let play = app.buttons["Play"]
        for _ in 0..<4 where !play.isHittable { app.swipeUp() }
        XCTAssertTrue(play.isHittable)
        XCTAssertNotEqual(daily.value as? String, "Solved today")
        capture("18-daily-unsolved-menu")
        let timeAttack = app.buttons["Time Attack"]
        let unsolvedHeight = daily.frame.height
        let unsolvedSpacing = timeAttack.frame.minY - daily.frame.minY

        let easy = app.buttons.containing(NSPredicate(format: "label BEGINSWITH %@", "Easy")).firstMatch
        XCTAssertTrue(easy.appears(timeout: 5))
        for _ in 0..<4 where !easy.isHittable { app.swipeUp() }
        easy.tap()
        XCTAssertEqual(daily.value as? String, "Solved today")
        let viewResult = app.buttons["View Result"]
        for _ in 0..<4 where !viewResult.isHittable { app.swipeUp() }
        XCTAssertTrue(viewResult.isHittable)
        capture("07-daily-solved-menu")
        XCTAssertEqual(daily.frame.height, unsolvedHeight, accuracy: 1)
        XCTAssertEqual(timeAttack.frame.minY - daily.frame.minY, unsolvedSpacing, accuracy: 1)
        viewResult.tap()

        XCTAssertTrue(chain[0].appears(timeout: 5))
        XCTAssertTrue(chain.allSatisfy(\.exists), "Every word of the saved chain is shown")
        XCTAssertFalse(app.keyboards.firstMatch.exists)
        capture("08-saved-daily-result")
        for _ in 0..<4 where !share.isHittable { app.swipeUp() }
        XCTAssertTrue(share.isHittable)
        share.tap()
        let copy = app.descendants(matching: .any)["Copy"].firstMatch
        XCTAssertTrue(copy.appears(timeout: 15), "Share sheet did not show Copy.\n\(app.debugDescription)")
        let preview = app.navigationBars
            .matching(NSPredicate(format: "identifier BEGINSWITH %@", "Word Chains Daily Challenge")).firstMatch
        XCTAssertTrue(preview.exists)
        XCTAssertTrue(preview.images.firstMatch.exists)
        capture("15-daily-share")
    }

    /// A daily solved the long way offers the shortest chain, hidden until asked for.
    func testASuboptimalDailyShowsTheBestPath() throws {
        // Hard: the other daily tests need Easy and Medium unsolved.
        let app = startPuzzle(mode: "Daily Challenge", difficulty: "Hard")
        let field = wordInput(app)
        XCTAssertTrue(app.keyboards.firstMatch.appears(timeout: 5))

        let start = app.staticTexts["puzzle-start"].label.lowercased()
        let target = app.staticTexts["puzzle-target"].label.lowercased()
        let graphURL = try XCTUnwrap(Bundle(for: WordEditorUITests.self).url(forResource: "word_graph", withExtension: "json"))
        let graph = try JSONDecoder().decode(TestWordGraph.self, from: Data(contentsOf: graphURL))
        let shortest = try graph.path(from: start, to: target)
        // As long a detour as the graph gives, up to three words over, so the
        // chain wraps and the results screen is at its tallest.
        for word in try graph.detour(from: start, to: target, maxExtra: 3).dropFirst() {
            field.typeText(word + "\n")
        }

        let show = app.buttons["Show Best Path"]
        XCTAssertTrue(show.appears(timeout: 5))
        // A daily solved the long way, best-path button showing: both
        // buttons clear the home indicator with no scroll. The window has
        // no safe area to ask; 34 is the iPhone 17's home indicator.
        settle()
        let bottom = app.windows.firstMatch.frame.maxY - 34
        for button in [show, app.buttons["Done"]] {
            XCTAssertLessThanOrEqual(button.frame.maxY, bottom, "\(button.label) fits without scrolling")
        }
        let bestPath = app.descendants(matching: .any)["best-path"]
        XCTAssertFalse(bestPath.exists, "hidden until asked for")
        for _ in 0..<4 where !show.isHittable { app.swipeUp() }
        capture("26-daily-show-best-path")
        show.tap()

        XCTAssertTrue(bestPath.appears(timeout: 5))
        XCTAssertFalse(show.exists)
        for word in shortest {
            XCTAssertTrue(bestPath.buttons["define-\(word)"].exists, "\(word) is in the best path")
        }
        XCTAssertEqual(bestPath.buttons.count, shortest.count)
        for _ in 0..<4 where !bestPath.isHittable { app.swipeUp() }
        capture("27-daily-best-path")

        // The saved result, opened again from the menu, offers it too.
        let back = app.buttons["Done"]
        for _ in 0..<4 where !back.isHittable { app.swipeUp() }
        back.tap()
        let daily = app.buttons["Daily Challenge"]
        XCTAssertTrue(daily.appears(timeout: 5))
        daily.tap()
        let hard = app.buttons.containing(NSPredicate(format: "label BEGINSWITH %@", "Hard")).firstMatch
        for _ in 0..<4 where !hard.isHittable { app.swipeUp() }
        hard.tap()
        let viewResult = app.buttons["View Result"]
        for _ in 0..<4 where !viewResult.isHittable { app.swipeUp() }
        viewResult.tap()
        XCTAssertTrue(show.appears(timeout: 5), "the saved result offers the best path")
        XCTAssertFalse(bestPath.exists)
        for _ in 0..<4 where !show.isHittable { app.swipeUp() }
        show.tap()
        XCTAssertTrue(bestPath.appears(timeout: 5))
        XCTAssertEqual(bestPath.buttons.count, shortest.count)
    }

    func testQuickPlayResultsCanReturnToTheMenu() {
        let app = startPuzzle()
        let hint = app.buttons["word-hint"]
        let submit = app.buttons["word-submit"]
        XCTAssertTrue(hint.appears(timeout: 5))
        capture("03-quick-play")

        for _ in 0..<8 where hint.exists {
            hint.tap()
            submit.tap()
        }
        let newPuzzle = app.buttons["New Puzzle"]
        XCTAssertTrue(newPuzzle.appears(timeout: 5))
        capture("04-puzzle-results")

        let words = definableWords(in: app)
        XCTAssertTrue(words.firstMatch.appears(timeout: 5), "Each word in the chain is a button")
        // The last word, at the right: a popover beside it clipped its text.
        let word = words.element(boundBy: words.count - 1)
        XCTAssertTrue(word.isHittable)
        XCTAssertGreaterThanOrEqual(word.frame.width.rounded(), 44)
        XCTAssertGreaterThanOrEqual(word.frame.height.rounded(), 44)
        let entry = app.descendants(matching: .any)["word-definition"]
        XCTAssertFalse(entry.exists)
        word.tap()
        if !entry.appears(timeout: 10) {
            // An assertion message is cut to its first line in the log.
            print(app.debugDescription)
            XCTFail("A popover defines the tapped word")
        }
        XCTAssertTrue(entry.label.lowercased().hasPrefix(word.label.lowercased()), entry.label)
        capture("21-word-definition")
        // Outside the popover, clear of the status bar: the dismiss region's
        // centre can sit under it.
        let screen = app.windows.firstMatch.frame
        let away = entry.frame.midY > screen.midY ? 0.15 : 0.85
        app.coordinate(withNormalizedOffset: CGVector(dx: 0.5, dy: away)).tap()
        XCTAssertTrue(entry.disappears(timeout: 5))
        XCTAssertTrue(word.isHittable, "Closing it returns to the results")

        let back = app.buttons["Done"]
        for _ in 0..<4 where !back.isHittable { app.swipeUp() }
        XCTAssertTrue(back.isHittable)
        back.tap()
        XCTAssertTrue(app.buttons["Play"].appears(timeout: 5))
    }

    // Players get no hints in a sprint; this test turns them on to solve one.
    func testTimeAttackSummaryOffersReplayAndMenu() {
        let app = startPuzzle(mode: "Time Attack", difficulty: "Easy", arguments: ["-expireSprintInBackground", "-sprintHints"])
        let bar = app.descendants(matching: .any)["time-attack-bar"]
        XCTAssertTrue(bar.appears(timeout: 5))
        for _ in 0..<8 where !bar.label.contains("1 solved") {
            app.buttons["word-hint"].tap()
            app.buttons["word-submit"].tap()
        }
        XCTAssertTrue(bar.label.contains("1 solved"), bar.label)

        XCUIDevice.shared.press(.home)
        XCTAssertTrue(app.wait(for: .runningBackground, timeout: 5) || app.state == .runningBackgroundSuspended)
        app.activate()

        let replay = app.buttons["time-attack-replay"]
        XCTAssertTrue(replay.appears(timeout: 15))
        XCTAssertTrue(app.staticTexts["Easy · 120 seconds"].exists)
        XCTAssertTrue(definableWords(in: app).firstMatch.exists, "The solved chain is listed")
        for _ in 0..<4 where !replay.isHittable { app.swipeUp() }
        XCTAssertTrue(replay.isHittable)
        capture("05-time-attack-results")

        let back = app.buttons["Done"]
        for _ in 0..<4 where !back.isHittable { app.swipeUp() }
        XCTAssertTrue(back.isHittable)
        back.tap()
        XCTAssertTrue(app.buttons["Play"].appears(timeout: 5))
    }

    // Players get no hints in a sprint; this test turns them on to solve one.
    func testTimeAttackSolveKeepsTheKeyboardUp() {
        let app = startPuzzle(mode: "Time Attack", arguments: ["-sprintHints"])
        let field = wordInput(app)
        let keyboard = app.keyboards.firstMatch
        let bar = app.descendants(matching: .any)["time-attack-bar"]
        XCTAssertTrue(keyboard.appears(timeout: 5))
        XCTAssertTrue(bar.appears(timeout: 5))
        let row = field.frame.minY

        // Hints walk a shortest route; the longest puzzle is 7 moves.
        for _ in 0..<8 where !bar.label.contains("1 solved") {
            app.buttons["word-hint"].tap()
            app.buttons["word-submit"].tap()
        }
        XCTAssertTrue(bar.label.contains("1 solved"), bar.label)
        XCTAssertTrue(keyboard.exists, "Through the celebration")
        XCTAssertEqual(field.frame.minY, row, accuracy: 1)

        settle()
        XCTAssertTrue(keyboard.exists, "On the next puzzle")
        XCTAssertEqual(field.frame.minY, row, accuracy: 1)
        field.typeText("a")
        XCTAssertEqual(field.value as? String, "a", "Typing lands in the next puzzle's field")
    }
}

/// Find a solution in the same bundled dictionary without enabling in-app hints.
private struct TestWordGraph: Decodable {
    let nodes: [String]
    let edges: [[Int]]

    /// A chain from start to target longer than the shortest: it leaves the
    /// shortest chain at the first word with a way round.
    /// A chain longer than the shortest, as long as it can be within
    /// `maxExtra` more words.
    func detour(from start: String, to target: String, maxExtra: Int) throws -> [String] {
        let shortest = try path(from: start, to: target)
        var best: [String]?
        for (step, word) in shortest.dropLast().enumerated() {
            let prefix = Array(shortest[...step])
            let index = try XCTUnwrap(nodes.firstIndex(of: word))
            for neighbor in edges[index].map({ nodes[$0] }) where !shortest.contains(neighbor) {
                // A dead end is expected here, so this search does not assert.
                guard let rest = route(from: neighbor, to: target, avoiding: Set(prefix)) else { continue }
                let chain = prefix + rest
                if chain.count > shortest.count, chain.count <= shortest.count + maxExtra,
                   chain.count > best?.count ?? 0 {
                    best = chain
                }
            }
        }
        return try XCTUnwrap(best, "No detour from \(start) to \(target)")
    }

    func path(from start: String, to target: String) throws -> [String] {
        try XCTUnwrap(route(from: start, to: target), "No route from \(start) to \(target)")
    }

    /// A shortest chain that skips `avoiding`; nil with none.
    func route(from start: String, to target: String, avoiding: Set<String> = []) -> [String]? {
        guard let first = nodes.firstIndex(of: start), let last = nodes.firstIndex(of: target) else { return nil }
        var parents = [first: first]
        for word in avoiding { if let index = nodes.firstIndex(of: word) { parents[index] = index } }
        var queue = [first]
        var head = 0
        while head < queue.count && parents[last] == nil {
            let current = queue[head]
            head += 1
            for neighbor in edges[current] where parents[neighbor] == nil {
                parents[neighbor] = current
                queue.append(neighbor)
            }
        }
        guard parents[last] != nil else { return nil }

        var chain = [target]
        var current = last
        while current != first {
            current = parents[current]!
            chain.append(nodes[current])
        }
        return chain.reversed()
    }
}
