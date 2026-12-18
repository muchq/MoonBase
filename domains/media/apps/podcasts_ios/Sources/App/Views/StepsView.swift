import Charts
import PodcastKit
import SwiftUI
import UIKit

/// The week's steps as a bar chart, today last, counted again while the tab
/// shows. Today is selected until a touch on the chart picks another day.
struct StepsView: View {
    @Environment(AppModel.self) private var model
    @Environment(\.scenePhase) private var phase
    @State private var report: StepsReport?
    /// Where the chart was last touched; nil is today.
    @State private var selection: Date?
    /// Counting starts over when the date changes.
    @State private var day = Calendar.current.startOfDay(for: .now)

    var body: some View {
        Group {
            switch report {
            case nil:
                ProgressView("Loading steps…")
            case .unavailable?:
                ContentUnavailableView("No Step Counting", systemImage: "figure.walk",
                                       description: Text("This iPhone can't count steps."))
            case .denied?:
                ContentUnavailableView {
                    Label("Motion & Fitness Is Off", systemImage: "figure.walk")
                } description: {
                    Text("Allow Motion & Fitness for TippyCasts to see your steps.")
                } actions: {
                    if let url = URL(string: UIApplication.openSettingsURLString) {
                        Link("Open Settings", destination: url)
                    }
                }
            case .week(let days)?:
                week(days)
            }
        }
        .tabBackground()
        .navigationTitle("Steps")
        .safeAreaInset(edge: .bottom) { MiniPlayer() }
        .onChange(of: day) { selection = nil }
        .task(id: phase == .active ? day : nil) {
            guard phase == .active else { return }
            for await next in StepsReport.live(from: model.pedometer, until: .now, calendar: .current) {
                report = next
            }
        }
        .onReceive(NotificationCenter.default.publisher(for: .NSCalendarDayChanged).receive(on: DispatchQueue.main)) { _ in
            day = Calendar.current.startOfDay(for: .now)
        }
    }

    private func week(_ days: [StepDay]) -> some View {
        let week = StepWeek(days: days)
        let day = week.day(at: selection)
        return List {
            Section {
                VStack(alignment: .leading, spacing: 4) {
                    Text("TOTAL").font(.caption.weight(.semibold)).foregroundStyle(.secondary)
                    HStack(alignment: .firstTextBaseline, spacing: 4) {
                        Text(day.count.steps.formatted())
                            .font(.system(size: 40, weight: .bold, design: .rounded))
                            .monospacedDigit()
                            .accessibilityIdentifier("steps-selected")
                        Text("steps").foregroundStyle(.secondary)
                    }
                    Text(Self.caption(day, isToday: day == week.today))
                        .foregroundStyle(.secondary)
                        .accessibilityIdentifier("steps-selected-day")
                    chart(week, selected: day)
                        .padding(.top, 8)
                }
                .padding(.vertical, 8)
            } footer: {
                Text("You averaged \(week.average.formatted()) steps a day over the last 7 days.")
                    .accessibilityIdentifier("steps-average")
            }
            .rowsOverBackground()
        }
    }

    /// One bar a day, oldest on the left; touching the chart selects the day
    /// under the finger, and the selection stays when the finger lifts.
    private func chart(_ week: StepWeek, selected day: StepDay) -> some View {
        Chart {
            ForEach(week.bars) { bar in
                BarMark(x: .value("Day", bar.interval.start, unit: .day),
                        y: .value("Steps", bar.count.steps))
                    .foregroundStyle(Color.accentColor.opacity(bar == day ? 1 : 0.4))
                    .accessibilityLabel(Text(bar.interval.start, format: .dateTime.weekday(.wide)))
                    .accessibilityValue("\(bar.count.steps) steps")
            }
            RuleMark(y: .value("Steps", StepWeek.target))
                .foregroundStyle(.green)
                .lineStyle(StrokeStyle(lineWidth: 1))
                .annotation(position: .top, alignment: .leading) {
                    Text("Goal").font(.caption2).foregroundStyle(.green)
                }
                .accessibilityLabel("Goal")
                .accessibilityValue(StepWeek.target.formatted())
            RuleMark(y: .value("Steps", week.average))
                .foregroundStyle(.secondary)
                .lineStyle(StrokeStyle(lineWidth: 1, dash: [4, 3]))
                .annotation(position: .top, alignment: .leading) {
                    Text("Avg").font(.caption2).foregroundStyle(.secondary)
                }
                .accessibilityLabel("Average")
                .accessibilityValue(week.average.formatted())
            if selection != nil {
                RuleMark(x: .value("Day", day.interval.start, unit: .day),
                         yStart: .value("Steps", day.count.steps), yEnd: .value("Steps", week.axis.top))
                    .foregroundStyle(.secondary)
                    .lineStyle(StrokeStyle(lineWidth: 1))
            }
        }
        .chartYScale(domain: 0...week.axis.top)
        .chartYAxis {
            AxisMarks(position: .trailing, values: .stride(by: Double(week.axis.step)))
        }
        .chartXAxis {
            AxisMarks(values: .stride(by: .day)) { _ in
                AxisValueLabel(format: .dateTime.weekday(.abbreviated), centered: true)
            }
        }
        .chartOverlay { proxy in
            GeometryReader { geometry in
                Rectangle().fill(.clear).contentShape(Rectangle())
                    .gesture(DragGesture(minimumDistance: 0).onChanged { drag in
                        guard let plot = proxy.plotFrame else { return }
                        let x = drag.location.x - geometry[plot].origin.x
                        if let date: Date = proxy.value(atX: x) { selection = date }
                    })
            }
        }
        .frame(height: 220)
        .accessibilityIdentifier("steps-chart")
    }

    /// "Today" or the day's date, then how far, where the phone can tell.
    private static func caption(_ day: StepDay, isToday: Bool) -> String {
        let when = isToday ? "Today" : day.interval.start.formatted(.dateTime.weekday(.wide).month(.abbreviated).day())
        guard let meters = day.count.meters else { return when }
        let distance = Measurement(value: meters, unit: UnitLength.meters)
        return "\(when) · \(distance.formatted(.measurement(width: .abbreviated, usage: .road)))"
    }
}
