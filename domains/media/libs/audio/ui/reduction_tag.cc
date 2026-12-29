#include "domains/media/libs/audio/ui/reduction_tag.h"

namespace audio {

void ReductionTag::Add(float db) {
  if (db < worst_db_ && --frames_left_ > 0) return;
  worst_db_ = db;
  frames_left_ = 45;
}

juce::String ReductionTag::Text() const {
  return (worst_db_ < 0.05f ? "0.0" : "-" + juce::String(worst_db_, 1)) + " dB";
}

void ReductionTag::Draw(juce::Graphics& g, juce::Rectangle<float> area, juce::Colour ink,
                        juce::Colour paper) const {
  g.setColour(paper);
  g.fillRoundedRectangle(area, 4.0f);
  g.setColour(ink.withAlpha(0.35f));
  g.drawRoundedRectangle(area, 4.0f, 1.0f);
  g.setColour(ink);
  auto text = area.reduced(0.0f, 4.0f);
  g.setFont(look::Type().withPointHeight(11.0f));
  g.drawText("Gain reduction", text.removeFromTop(1.75f * look::kGrid),
             juce::Justification::centred, false);
  g.setFont(look::Type());
  g.drawText(Text(), text, juce::Justification::centred, false);
}

}  // namespace audio
