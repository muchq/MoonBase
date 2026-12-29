#include "domains/media/apps/hopscotch/parameters.h"

#include <cstddef>

#include "domains/media/libs/audio/plugin/parameters.h"

namespace hopscotch {
namespace {

// Where each cut reads "Off".
constexpr float kNoLowCut = 20.0f, kNoHighCut = 20000.0f;

bool CutsLow(float hz) { return hz >= kNoLowCut + 0.5f; }
bool CutsHigh(float hz) { return hz <= kNoHighCut - 5.0f; }

constinit const audio::Unit kLowCuts = {
    [](float hz, int length) {
      return CutsLow(hz) ? audio::kHertz.format(hz, length) : juce::String("Off");
    },
    [](const juce::String& text) {
      return text.containsIgnoreCase("off") ? kNoLowCut : audio::kHertz.parse(text);
    }};
constinit const audio::Unit kHighCuts = {
    [](float hz, int length) {
      return CutsHigh(hz) ? audio::kHertz.format(hz, length) : juce::String("Off");
    },
    [](const juce::String& text) {
      return text.containsIgnoreCase("off") ? kNoHighCut : audio::kHertz.parse(text);
    }};

// Where a note is in Sync's list.
float Sync(const juce::String& name) {
  for (size_t i = 0; i < kNotes.size(); ++i)
    if (name == kNotes[i].name) return static_cast<float>(i + 1);
  jassertfalse;
  return 0.0f;
}

}  // namespace

juce::AudioProcessorValueTreeState::ParameterLayout CreateParameters() {
  const audio::DelaySettings initial;
  juce::StringArray notes{"Off"};
  for (const auto& note : kNotes) notes.add(note.name);
  juce::AudioProcessorValueTreeState::ParameterLayout layout;
  layout.add(audio::Choice(id::kNote, "Sync", notes, juce::roundToInt(Sync("1/8 dotted"))),
             audio::FloatOn(id::kTime, "Time",
                            audio::Ratios(audio::Delay::kShortest, audio::Delay::kLongest),
                            initial.time_s, audio::kQuickSeconds),
             audio::Float(id::kFeedback, "Feedback", {0.0f, 1.0f, 0.5f}, initial.feedback,
                          audio::kPercent),
             audio::FloatOn(id::kLowCut, "Low Cut", audio::Ratios(kNoLowCut, 2000.0f), kNoLowCut,
                            kLowCuts),
             audio::FloatOn(id::kHighCut, "High Cut", audio::Ratios(200.0f, kNoHighCut), kNoHighCut,
                            kHighCuts),
             audio::Choice(id::kPingPong, "Ping-Pong", {"Off", "On"}, initial.ping_pong ? 1 : 0),
             audio::Float(id::kMix, "Mix", {0.0f, 1.0f, 0.5f}, initial.mix, audio::kPercent));
  return layout;
}

const std::vector<audio::FactorySound>& FactorySounds() {
  static const std::vector<audio::FactorySound> kSounds{
      {"Init", {}},
      {"Slapback",
       {{id::kNote, 0.0f},
        {id::kTime, 0.11f},
        {id::kFeedback, 0.12f},
        {id::kLowCut, 150.0f},
        {id::kHighCut, 5000.0f},
        {id::kMix, 0.3f}}},
      {"Quarter Throw",
       {{id::kNote, Sync("1/4")},
        {id::kFeedback, 0.5f},
        {id::kLowCut, 250.0f},
        {id::kHighCut, 4000.0f},
        {id::kMix, 0.3f}}},
      {"Side to Side",
       {{id::kNote, Sync("1/8")},
        {id::kFeedback, 0.55f},
        {id::kLowCut, 180.0f},
        {id::kHighCut, 7000.0f},
        {id::kPingPong, 1.0f}}},
      {"Running Sixteenths",
       {{id::kNote, Sync("1/16 dotted")},
        {id::kFeedback, 0.35f},
        {id::kLowCut, 300.0f},
        {id::kPingPong, 1.0f},
        {id::kMix, 0.4f}}},
      {"Dub Chamber",
       {{id::kNote, Sync("1/4 dotted")},
        {id::kFeedback, 0.78f},
        {id::kLowCut, 300.0f},
        {id::kHighCut, 1800.0f},
        {id::kMix, 0.45f}}},
      {"Tin Can",
       {{id::kNote, 0.0f},
        {id::kTime, 0.012f},
        {id::kFeedback, 0.8f},
        {id::kLowCut, 400.0f},
        {id::kHighCut, 6000.0f},
        {id::kMix, 0.4f}}},
      {"Hold That Thought",
       {{id::kNote, Sync("1/2")},
        {id::kFeedback, 0.9f},
        {id::kHighCut, 9000.0f},
        {id::kPingPong, 1.0f}}},
  };
  return kSounds;
}

SettingsReader::SettingsReader(const juce::AudioProcessorValueTreeState& state)
    : note_(*state.getRawParameterValue(id::kNote)),
      time_(*state.getRawParameterValue(id::kTime)),
      feedback_(*state.getRawParameterValue(id::kFeedback)),
      low_cut_(*state.getRawParameterValue(id::kLowCut)),
      high_cut_(*state.getRawParameterValue(id::kHighCut)),
      ping_pong_(*state.getRawParameterValue(id::kPingPong)),
      mix_(*state.getRawParameterValue(id::kMix)) {}

audio::DelaySettings SettingsReader::Read(const audio::Song& song) const {
  const int note = juce::roundToInt(note_.load());
  const float low_cut = low_cut_, high_cut = high_cut_;
  return {.time_s = note == 0
                        ? time_.load()
                        : audio::Delay::SecondsOf(kNotes[static_cast<size_t>(note - 1)], song),
          .feedback = feedback_,
          .low_cut_hz = CutsLow(low_cut) ? low_cut : 0.0f,
          .high_cut_hz = CutsHigh(high_cut) ? high_cut : 0.0f,
          .ping_pong = ping_pong_ >= 0.5f,
          .mix = mix_};
}

}  // namespace hopscotch
