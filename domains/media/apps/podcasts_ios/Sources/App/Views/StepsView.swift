import Charts
import PodcastKit
import SwiftUI
import UIKit

/// The week's steps as a bar chart, today last, counted again while the tab
/// shows. The top stat is the daily average until a touch on a bar shows
/// that day's count; tapping the same day again goes back to the average,
/// and dragging moves between days.
struct StepsView: View {
    @Environment(AppModel.self) private var model
    @Environment(\.scenePhase) private var phase
    @Environment(\.tabIsSelected) private var tabIsSelected
    @State private var report: StepsReport?
    /// The start of the day picked on the chart; nil is the average.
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
        .overlay(alignment: .topLeading) {
            Color.clear.frame(width: 1, height: 1)
                .accessibilityElement()
                .accessibilityIdentifier("steps-piano")
                .accessibilityValue(model.pianoRunning ? "playing" : "stopped")
                .accessibilityHidden(!model.isDemo)
        }
        // Another tab can keep Steps in the hierarchy, so disappearing alone
        // misses it.
        .onDisappear { model.stopPiano() }
        .onChange(of: phase == .active && tabIsSelected) { _, showing in
            if !showing { model.stopPiano() }
        }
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
        let day = selection.map(week.day(at:))
        return List {
            Section {
                VStack(alignment: .leading, spacing: 4) {
                    Text(day == nil ? "DAILY AVERAGE" : "TOTAL").font(.caption.weight(.semibold)).foregroundStyle(.secondary)
                    HStack(alignment: .firstTextBaseline, spacing: 4) {
                        Text((day?.count.steps ?? week.average).formatted())
                            .font(.system(size: 40, weight: .bold, design: .rounded))
                            .monospacedDigit()
                            .accessibilityIdentifier("steps-selected")
                        Text("steps").foregroundStyle(.secondary)
                    }
                    Text(day.map { Self.caption($0, isToday: $0 == week.today) } ?? "Last 7 days")
                        .foregroundStyle(.secondary)
                        .accessibilityIdentifier("steps-selected-day")
                    chart(week, selected: day)
                        .padding(.top, 8)
                }
                .padding(.vertical, 8)
            }
            .rowsOverBackground()
        }
    }

    /// One bar a day, oldest on the left. A drag selects the day under the
    /// finger as it moves; a tap selects one, or clears it when it already is.
    private func chart(_ week: StepWeek, selected day: StepDay?) -> some View {
        Chart {
            ForEach(week.bars) { bar in
                BarMark(x: .value("Day", bar.interval.start, unit: .day),
                        y: .value("Steps", bar.count.steps))
                    .foregroundStyle(Color.accentColor.opacity(day == nil || bar == day ? 1 : 0.4))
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
            if let day {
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
                    .gesture(DragGesture(minimumDistance: 10).onChanged { drag in
                        guard let date = date(at: drag.location, proxy, geometry) else { return }
                        let day = week.scrubbed(to: date)
                        if day != selection { play(week, at: date) }
                        selection = day
                    }.exclusively(before: SpatialTapGesture().onEnded { tap in
                        guard let date = date(at: tap.location, proxy, geometry) else { return }
                        play(week, at: date)
                        selection = week.toggled(selection, at: date)
                    }))
            }
        }
        .frame(height: 220)
        .accessibilityIdentifier("steps-chart")
    }

    /// With the thumb piano on, sounds the bar under `date`.
    private func play(_ week: StepWeek, at date: Date) {
        guard model.thumbPiano else { return }
        model.pluck(week.note(at: date, in: model.pianoTuning))
    }

    /// The date under `location` in the chart's plot, if any.
    private func date(at location: CGPoint, _ proxy: ChartProxy, _ geometry: GeometryProxy) -> Date? {
        guard let plot = proxy.plotFrame else { return nil }
        return proxy.value(atX: location.x - geometry[plot].origin.x)
    }

    /// "Today" or the day's date, then how far, where the phone can tell.
    private static func caption(_ day: StepDay, isToday: Bool) -> String {
        let when = isToday ? "Today" : day.interval.start.formatted(.dateTime.weekday(.wide).month(.abbreviated).day())
        guard let meters = day.count.meters else { return when }
        let distance = Measurement(value: meters, unit: UnitLength.meters)
        return "\(when) · \(distance.formatted(.measurement(width: .abbreviated, usage: .road)))"
    }
}
