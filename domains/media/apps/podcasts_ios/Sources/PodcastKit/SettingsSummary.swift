/// The one line each of Settings' screens shows beside its link.
public enum SettingsSummary {
    public static func appearance(background: Background, pastels: Bool) -> String {
        pastels ? "\(background.name), Pastels" : background.name
    }

    public static func downloads(auto: Bool, transcribes: Bool) -> String {
        transcribes ? "\(auto ? "Auto" : "Manual"), Transcribed" : (auto ? "Auto" : "Manual")
    }

    public static func steps(playing: Bool, timbre: PluckSynth.Timbre, tuning: PianoTuning) -> String {
        playing ? "\(timbre.name) in \(tuning.name)" : "Off"
    }
}
