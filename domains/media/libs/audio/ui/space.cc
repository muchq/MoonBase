#include "domains/media/libs/audio/ui/space.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <utility>

#include "domains/media/libs/audio/dsp/filter.h"
#include "domains/media/libs/audio/ui/SpaceAssets.h"
#include "domains/media/libs/audio/ui/look.h"
#include "domains/media/libs/audio/ui/poster.h"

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
            .velocity = juce::Colour(0xffbe185d),
            .wheel = juce::Colour(0xff56650a),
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
            .velocity = juce::Colour(0xffff6f9f),
            .wheel = juce::Colour(0xffd3dc4a),
            .veil = juce::Colour(0x409fd8ff),
            .mist = juce::Colour(0x9ec9c2ff),
            .nebula = {look::kNight,
                       [] {
                         return Load(SpaceAssets::data_SpaceNight_jpg,
                                     SpaceAssets::data_SpaceNight_jpgSize);
                       }},
            .planet = LoadPlanet()} {}

std::unique_ptr<juce::Component> CreateSpaceScene(juce::AudioProcessorValueTreeState& state,
                                                  const Moons& moons, const Space& space) {
  return std::make_unique<Scene>(state, moons, space);
}

Poster MoonPoster(const juce::String& line, const Space& space) {
  const auto moon = std::make_shared<juce::Image>();
  const auto halo = std::make_shared<Halo>();
  return {line, [&space, moon, halo](juce::Graphics& g, juce::Rectangle<float> window,
                                     const Moment& now) {
            constexpr float kTwoPi = juce::MathConstants<float>::twoPi;
            const auto stage = Stage(window);
            if (moon->isNull())
              *moon = MoonPicture(juce::roundToInt(0.58f * stage.getWidth()),
                                  juce::Colour(0xfffffaf0), juce::Colour(0xff54488f), 0.42f);
            const auto& theme = space.nebula.theme();
            DrawStars(g, window, now, juce::Colours::white);
            const float arrived = Arrive(now.seconds, 1.4f);
            const float radius = 0.29f * stage.getWidth() * (0.86f + 0.14f * arrived);
            const auto middle =
                stage.getCentre().translated(0.0f, 5.0f * std::sin(0.7f * now.seconds)) -
                now.lean * 12.0f;
            halo->Draw(g, middle, 0.61f * stage.getWidth(), juce::Colours::white.withAlpha(0.75f));

            // One string, all the way round. It hums, and a click plucks it.
            const float hum = 0.018f + 0.012f * std::sin(0.9f * now.seconds);
            const float pluck = 0.13f * std::exp(-now.poked / 0.9f);
            const auto tilt = juce::AffineTransform::rotation(-0.42f).translated(middle);
            const auto string = [&](bool near, float share) {
              constexpr int kSteps = 220;
              juce::Path path;
              for (int i = 0; i <= kSteps; ++i) {
                const float turn = (static_cast<float>(i) / kSteps + (near ? 0.0f : 1.0f)) / 2.0f;
                const float swing =
                    hum * std::sin(kTwoPi * (9.0f * turn - 0.55f * now.seconds)) +
                    pluck * std::sin(kTwoPi * (6.0f * turn)) * std::cos(26.0f * now.poked);
                const float out = radius * (1.62f + share * swing * 2.0f);
                const float angle = kTwoPi * turn;
                juce::Point<float> at(out * std::cos(angle),
                                      0.27f * out * std::sin(angle) + share * radius * swing);
                at = at.transformedBy(tilt);
                i == 0 ? path.startNewSubPath(at) : path.lineTo(at);
              }
              return path;
            };
            const auto draw = [&](bool near) {
              g.setColour(theme.blue.withAlpha(0.16f));
              g.strokePath(string(near, 1.0f), juce::PathStrokeType(9.0f));
              g.setColour(space.lfo.withAlpha(0.55f));
              g.strokePath(string(near, -0.8f), juce::PathStrokeType(1.4f));
              g.setColour(theme.blue);
              g.strokePath(string(near, 1.0f), juce::PathStrokeType(3.0f));
            };
            draw(false);
            g.setOpacity(1.0f);
            g.drawImage(*moon, juce::Rectangle(2.0f * radius, 2.0f * radius).withCentre(middle));
            draw(true);
          }};
}

Poster PlanetPoster(const juce::String& line, const Space& space) {
  const auto halo = std::make_shared<Halo>();
  return {
      line, [&space, halo](juce::Graphics& g, juce::Rectangle<float> window, const Moment& now) {
        constexpr float kTwoPi = juce::MathConstants<float>::twoPi;
        DrawStars(g, window, now, juce::Colours::white);
        const auto stage = Stage(window);
        const float arrived = Arrive(now.seconds, 1.4f);
        const float radius = 0.205f * stage.getWidth() * (0.86f + 0.14f * arrived);
        const auto middle =
            stage.getCentre().translated(0.0f, 5.0f * std::sin(0.6f * now.seconds)) -
            now.lean * 14.0f;
        halo->Draw(g, middle, 0.47f * stage.getWidth(), juce::Colour(0x80ffb36b));
        const juce::Graphics::ScopedSaveState state(g);
        g.addTransform(
            juce::AffineTransform::rotation(juce::degreesToRadians(-24.0f)).translated(middle));
        const float thrown = std::exp(-now.poked / 0.7f) * std::min(now.poked / 0.08f, 1.0f);
        // Each on its own orbit, at its own pace, as notes in a chord are.
        const auto each = [&](const auto& visit) {
          for (int i = 0; i < Moons::kMost; ++i) {
            const auto n = static_cast<float>(i);
            const float out = radius * (1.6f + 0.115f * n) * (0.6f + 0.4f * arrived) *
                              (1.0f + 0.24f * thrown * (0.4f + 0.1f * n));
            visit(i, out, kTwoPi * (n * 0.382f + now.seconds * 0.16f / (1.0f + 0.16f * n)));
          }
        };
        const auto draw = [&](bool near) {
          each([&](int i, float out, float angle) {
            constexpr float kFlat = 0.3f;
            // Where it has been.
            constexpr int kTrail = 26;
            const auto hue = std::array{space.lfo, space.envelope, space.second_envelope,
                                        juce::Colour(0xff35c3ff)}[static_cast<size_t>(i) % 4];
            for (int back = kTrail; back > 0; --back) {
              const float from = angle - 0.028f * static_cast<float>(back);
              const float to = from + 0.03f;
              if ((std::sin(to) >= 0.0f) != near) continue;
              const float left = 1.0f - static_cast<float>(back) / kTrail;
              g.setColour(hue.withAlpha(0.75f * left * left));
              g.drawLine(out * std::cos(from), kFlat * out * std::sin(from), out * std::cos(to),
                         kFlat * out * std::sin(to), 1.0f + 2.2f * left);
            }
            if ((std::sin(angle) >= 0.0f) != near) return;
            const float size =
                radius * (0.075f + 0.014f * static_cast<float>(i * 5 % 4)) * (1.0f + 0.5f * thrown);
            const juce::Point<float> at(out * std::cos(angle), kFlat * out * std::sin(angle));
            DrawHalo(g, at, size * (2.6f + 3.0f * thrown), hue.withAlpha(0.6f));
            juce::ColourGradient shade(juce::Colours::white,
                                       at.translated(-0.5f * size, -0.4f * size), hue,
                                       at.translated(0.9f * size, 0.6f * size), true);
            g.setGradientFill(shade);
            g.fillEllipse(juce::Rectangle(2.0f * size, 2.0f * size).withCentre(at));
          });
        };
        draw(false);
        g.setImageResamplingQuality(juce::Graphics::highResamplingQuality);
        g.setOpacity(1.0f);
        g.drawImage(space.planet,
                    juce::Rectangle(4.5f * radius, 2.25f * radius).withCentre({0.0f, 0.0f}));
        draw(true);
      }};
}

}  // namespace audio
