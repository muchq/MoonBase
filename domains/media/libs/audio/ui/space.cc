#include "domains/media/libs/audio/ui/space.h"

#include <cmath>
#include <utility>

#include "domains/media/libs/audio/dsp/filter.h"
#include "domains/media/libs/audio/ui/SpaceAssets.h"
#include "domains/media/libs/audio/ui/look.h"

namespace audio {
namespace {

using look::kGrid;

// What the scene draws of a sound.
struct Sound {
  FilterSettings filter;
  float attack_s, decay_s, sustain, release_s;
  bool operator==(const Sound&) const = default;
};
class Reader {
 public:
  explicit Reader(const juce::AudioProcessorValueTreeState& state) : state_(state) {}
  Sound Read() const {
    return {{static_cast<FilterType>(juce::roundToInt(type_->load())),
             static_cast<FilterSlope>(juce::roundToInt(slope_->load())), *cutoff_, *resonance_},
            *attack_,
            *decay_,
            *sustain_,
            *release_};
  }
  float Initial(const char* id) const {
    const auto& parameter = *state_.getParameter(id);
    return parameter.convertFrom0to1(parameter.getDefaultValue());
  }

 private:
  using Value = const std::atomic<float>*;
  const juce::AudioProcessorValueTreeState& state_;
  const Value type_ = state_.getRawParameterValue("filter_type");
  const Value slope_ = state_.getRawParameterValue("filter_slope");
  const Value cutoff_ = state_.getRawParameterValue("cutoff");
  const Value resonance_ = state_.getRawParameterValue("resonance");
  const Value attack_ = state_.getRawParameterValue("attack");
  const Value decay_ = state_.getRawParameterValue("decay");
  const Value sustain_ = state_.getRawParameterValue("sustain");
  const Value release_ = state_.getRawParameterValue("release");
};

juce::Image Load(const unsigned char* data, size_t size) {
  return juce::ImageFileFormat::loadFrom(data, size);
}

class Scene final : public juce::Component, private juce::Timer {
 public:
  Scene(juce::AudioProcessorValueTreeState& state, const Moons& moons, const Space& space)
      : reader_(state),
        moons_(moons),
        space_(space),
        cutoff_(*state.getParameter("cutoff"), [this](float) { repaint(); }),
        resonance_(*state.getParameter("resonance"), [this](float) { repaint(); }) {
    setComponentID("scene");
    setMouseCursor(juce::MouseCursor::PointingHandCursor);
    startTimerHz(30);
  }

  bool hitTest(int x, int y) override {
    return Planet().getDistanceFrom(juce::Point<int>(x, y).toFloat()) <= kPlanet;
  }

  void mouseDown(const juce::MouseEvent& event) override {
    grip_ = Planet() - event.position;
    cutoff_.beginGesture();
    resonance_.beginGesture();
  }

  void mouseDrag(const juce::MouseEvent& event) override {
    const auto planet = event.position + grip_;
    const float along = juce::jlimit(0.0f, 1.0f, planet.x / static_cast<float>(getWidth()));
    const float down = planet.y / static_cast<float>(getHeight());
    cutoff_.setValueAsPartOfGesture(kLowHz * std::pow(kHighHz / kLowHz, along));
    resonance_.setValueAsPartOfGesture(
        juce::jlimit(0.0f, 1.0f, (kPlanetLow - down) / kPlanetClimb));
  }

  void mouseUp(const juce::MouseEvent&) override {
    cutoff_.endGesture();
    resonance_.endGesture();
  }

  void mouseDoubleClick(const juce::MouseEvent&) override {
    cutoff_.setValueAsCompleteGesture(reader_.Initial("cutoff"));
    resonance_.setValueAsCompleteGesture(reader_.Initial("resonance"));
  }

  void paint(juce::Graphics& g) override {
    drawn_ = reader_.Read();
    g.setColour(space_.veil);
    g.fillPath(EnvelopeBank());
    {
      const juce::Graphics::ScopedSaveState saved(g);
      g.addTransform(AroundPlanet());
      DrawMoons(g, false);
      g.setImageResamplingQuality(juce::Graphics::highResamplingQuality);
      g.setOpacity(1.0f);  // Not the last colour's.
      g.drawImage(space_.planet,
                  juce::Rectangle<float>(4.5f * kPlanet, 2.25f * kPlanet).withCentre({}));
      DrawMoons(g, true);
    }
    g.setColour(space_.mist);
    g.fillPath(FilterMist());
    look::Place(g, space_.nebula.Glass(), getLocalBounds());
  }

 private:
  static constexpr float kLowHz = 20.0f;
  static constexpr float kHighHz = 20000.0f;
  static constexpr float kPlanet = 3.0f * kGrid;  // Its radius, without the rings.
  // Where the planet stands without resonance, and how far full resonance lifts
  // it, as parts of the height.
  static constexpr float kPlanetLow = 0.4f;
  static constexpr float kPlanetClimb = 0.2f;
  static constexpr float kMoon = 0.16f * kPlanet;  // Its radius.
  // Half the moon's orbit, which lies along the rings, as in TippyCasts.
  static constexpr float kOrbitWidth = 2.65f * kPlanet;
  static constexpr float kOrbitHeight = 0.29f * kOrbitWidth;

  void timerCallback() override {
    const Sound sound = reader_.Read();
    const std::pair moons(moons_.phase.load(), moons_.out.load());
    if (sound != seen_) {
      repaint();
    } else if (moons != seen_moons_) {
      repaint(Orbit());
    }
    seen_ = sound;
    seen_moons_ = moons;
  }

  // From the planet's centre and the plane of its rings.
  juce::AffineTransform AroundPlanet() const {
    return juce::AffineTransform::rotation(juce::degreesToRadians(-24.0f)).translated(Planet());
  }

  // All a moon can cover: a box round its orbit, whose corners leave room for
  // the moon itself.
  juce::Rectangle<int> Orbit() const {
    return juce::Rectangle<float>(2.0f * kOrbitWidth, 2.0f * kOrbitHeight)
        .withCentre({})
        .transformedBy(AroundPlanet())
        .getSmallestIntegerContainer();
  }

  // Those on the near side of the planet, or on the far side.
  void DrawMoons(juce::Graphics& g, bool near) const {
    for (int i = 0; i < Moons::kMost; ++i) {
      if ((moons_.out >> i & 1u) == 0) continue;
      const float angle =
          juce::MathConstants<float>::twoPi * (moons_.phase + static_cast<float>(i) / Moons::kMost);
      const juce::Point<float> moon(kOrbitWidth * std::cos(angle), kOrbitHeight * std::sin(angle));
      if ((moon.y >= 0.0f) == near) DrawMoon(g, moon);
    }
  }

  void DrawMoon(juce::Graphics& g, juce::Point<float> centre) const {
    const auto light = centre + juce::Point<float>(-0.65f, -0.36f) * kMoon;
    juce::ColourGradient shade(juce::Colours::white, light, space_.lfo,
                               light.translated(1.45f * kMoon, 0.0f), true);
    shade.addColour(0.35, juce::Colours::cyan);
    g.setGradientFill(shade);
    g.fillEllipse(juce::Rectangle<float>(2.0f * kMoon, 2.0f * kMoon).withCentre(centre));
  }

  juce::Point<float> Planet() const {
    const Sound sound = reader_.Read();
    return {static_cast<float>(getWidth()) * std::log(sound.filter.cutoff_hz / kLowHz) /
                std::log(kHighHz / kLowHz),
            static_cast<float>(getHeight()) * (kPlanetLow - kPlanetClimb * sound.filter.resonance)};
  }

  // Closes an outline, given as heights from 0 to 1, down to the ground.
  template <typename Height>
  juce::Path Bank(Height height) const {
    const auto width = static_cast<float>(getWidth());
    const auto ground = static_cast<float>(getHeight());
    juce::Path path;
    path.startNewSubPath(0.0f, ground);
    for (float x = 0.0f; x <= width; x += 2.0f) path.lineTo(x, ground * (1.0f - height(x / width)));
    path.lineTo(width, ground);
    path.closeSubPath();
    return path;
  }

  juce::Path FilterMist() const {
    return Bank([this](float x) {
      const float hz = kLowHz * std::pow(kHighHz / kLowHz, x);
      const float db = juce::Decibels::gainToDecibels(Filter::Magnitude(hz, drawn_.filter), -60.0f);
      return juce::jmap(juce::jlimit(-36.0f, 20.0f, db), -36.0f, 20.0f, 0.02f, 0.5f);
    });
  }

  juce::Path EnvelopeBank() const {
    // Square roots let a 5 ms attack and a 5 s release share the picture.
    const float attack = std::sqrt(drawn_.attack_s) + 0.1f;
    const float decay = std::sqrt(drawn_.decay_s) + 0.1f;
    const float release = std::sqrt(drawn_.release_s) + 0.1f;
    constexpr float kHold = 0.8f;
    const float total = attack + decay + kHold + release;
    return Bank([=, this](float x) {
      const auto ease = [](float t) { return t * t * (3.0f - 2.0f * t); };
      float t = x * total;
      float level = 0.0f;
      if (t < attack) {
        level = ease(t / attack);
      } else if ((t -= attack) < decay) {
        level = juce::jmap(ease(t / decay), 1.0f, drawn_.sustain);
      } else if ((t -= decay) < kHold) {
        level = drawn_.sustain;
      } else if ((t -= kHold) < release) {
        level = drawn_.sustain * (1.0f - ease(t / release));
      }
      return 0.12f + 0.42f * level;
    });
  }

  const Reader reader_;
  const Moons& moons_;
  const Space& space_;
  juce::ParameterAttachment cutoff_;
  juce::ParameterAttachment resonance_;
  juce::Point<float> grip_;  // From where the mouse holds the planet to its centre.
  Sound drawn_;
  // What the timer last saw. Painting can't keep this: it may cover only a part.
  Sound seen_ = reader_.Read();
  std::pair<float, std::uint32_t> seen_moons_{moons_.phase, moons_.out};
};

// The same picture, from shadow to light in other colours.
juce::Image Recoloured(juce::Image picture, const juce::ColourGradient& colours) {
  juce::Image::BitmapData pixels(picture, juce::Image::BitmapData::readWrite);
  for (int y = 0; y < pixels.height; ++y)
    for (int x = 0; x < pixels.width; ++x)
      pixels.setPixelColour(x, y,
                            colours.getColourAtPosition(static_cast<double>(
                                pixels.getPixelColour(x, y).getPerceivedBrightness())));
  return picture;
}

juce::Image LoadPlanet() {
  const auto whole = Load(SpaceAssets::data_SpacePlanet_png, SpaceAssets::data_SpacePlanet_pngSize);
  // Halved, since drawing it at a tenth of its size would skip pixels.
  return whole.rescaled(whole.getWidth() / 2, whole.getHeight() / 2,
                        juce::Graphics::highResamplingQuality);
}

}  // namespace

DaySpace::DaySpace()
    : Space{.lfo = juce::Colour(0xff7434d8),
            .lfo_text = juce::Colour(0xff7434d8),
            .envelope = juce::Colour(0xffc2410c),
            .envelope_text = juce::Colour(0xffa8370a),
            .second_envelope = juce::Colour(0xff0f766e),
            .veil = juce::Colour(0x59ffffff),
            .mist = juce::Colour(0xb8ffffff),
            .nebula = {look::kDay,
                       [] {
                         return Load(SpaceAssets::data_SpaceDay_jpg,
                                     SpaceAssets::data_SpaceDay_jpgSize);
                       }},
            .planet = LoadPlanet()} {}

NightSpace::NightSpace()
    : Space{.lfo = juce::Colour(0xffa367ff),
            .lfo_text = juce::Colour(0xffc4a0ff),
            .envelope = juce::Colour(0xffff7a45),
            .envelope_text = juce::Colour(0xffff9a70),
            .second_envelope = juce::Colour(0xff2fd6b4),
            .veil = juce::Colour(0x409fd8ff),
            .mist = juce::Colour(0x9ec9c2ff),
            .nebula = {look::kNight,
                       [] {
                         return Load(SpaceAssets::data_SpaceNight_jpg,
                                     SpaceAssets::data_SpaceNight_jpgSize);
                       }},
            .planet = LoadPlanet()} {}

Moonlight::Moonlight()
    : lfo(0xffffa8dc), second_lfo(0xff9fdcff), mist(0x66bff2e6), nebula(look::kMoonlight, [] {
        juce::ColourGradient colours(juce::Colour(0xff020c12), 0.0f, 0.0f, juce::Colour(0xfffff1c9),
                                     1.0f, 0.0f, false);
        colours.addColour(0.25, juce::Colour(0xff06323f));
        colours.addColour(0.5, juce::Colour(0xff157a80));
        colours.addColour(0.75, juce::Colour(0xff7fd0bb));
        return Recoloured(
            Load(SpaceAssets::data_SpaceNight_jpg, SpaceAssets::data_SpaceNight_jpgSize), colours);
      }) {}

std::unique_ptr<juce::Component> CreateSpaceScene(juce::AudioProcessorValueTreeState& state,
                                                  const Moons& moons, const Space& space) {
  return std::make_unique<Scene>(state, moons, space);
}

}  // namespace audio
