import PodcastKit
import SwiftUI

/// Today's steps and the six days before, counted again while the tab shows.
struct StepsView: View {
    @Environment(AppModel.self) private var model
    @State private var report: StepsReport?

    var body: some View {
        Group {
            switch report {
            case nil:
                ProgressView()
            case .unavailable?:
                ContentUnavailableView("No Step Counting", systemImage: "figure.walk",
                                       description: Text("This iPhone can't count steps."))
            case .denied?:
                ContentUnavailableView("Motion & Fitness Is Off", systemImage: "figure.walk",
                                       description: Text("Turn it on for TippyCasts in Settings, under Privacy & Security."))
            case .week(let days)?:
                week(days)
            }
        }
        .tabBackground()
        .navigationTitle("Steps")
        .safeAreaInset(edge: .bottom) { MiniPlayer() }
        .task {
            repeat {
                report = await StepsReport.make(from: model.pedometer, until: .now, calendar: .current)
            } while (try? await Task.sleep(for: .seconds(10))) != nil
        }
    }

    private func week(_ days: [StepDay]) -> some View {
        List {
            if let today = days.first {
                Section {
                    VStack(alignment: .leading, spacing: 4) {
                        Text(today.count.steps.formatted())
                            .font(.system(size: 56, weight: .bold, design: .rounded))
                            .monospacedDigit()
                            .accessibilityIdentifier("steps-today")
                        Text(Self.today(today.count)).foregroundStyle(.secondary)
                    }
                    .padding(.vertical, 8)
                }
                .rowsOverBackground()
            }
            Section("Past Week") {
                ForEach(days.dropFirst()) { day in
                    LabeledContent {
                        Text(day.count.steps.formatted()).monospacedDigit()
                    } label: {
                        Text(day.interval.start, format: .dateTime.weekday(.wide))
                    }
                    .accessibilityIdentifier("steps-day")
                }
            }
            .rowsOverBackground()
        }
    }

    private static func today(_ count: StepCount) -> String {
        guard let meters = count.meters else { return "steps today" }
        let distance = Measurement(value: meters, unit: UnitLength.meters)
        return "steps today · \(distance.formatted(.measurement(width: .abbreviated, usage: .road)))"
    }
}
