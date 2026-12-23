/// The one line each of Settings' screens shows beside its link.
public enum SettingsSummary {
    public static func appearance(mode: AppAppearance, background: Background, pastels: Bool) -> String {
        var parts = [mode.rawValue.capitalized]
        if background != .none { parts.append(background.name) }
        if pastels { parts.append("Pastels") }
        return parts.joined(separator: ", ")
    }

    public static func downloads(auto: Bool, transcribes: Bool) -> String {
        transcribes ? "\(auto ? "Auto" : "Manual"), Transcribed" : (auto ? "Auto" : "Manual")
    }

    public static func steps(playing: Bool, timbre: PluckSynth.Timbre, tuning: PianoTuning) -> String {
        playing ? "\(timbre.name) in \(tuning.name)" : "Off"
    }
}
