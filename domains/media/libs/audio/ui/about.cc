#include "domains/media/libs/audio/ui/about.h"

#include <algorithm>
#include <chrono>
#include <exception>
#include <utility>

#include "domains/media/libs/audio/ui/brand.h"
#include "domains/media/libs/audio/ui/preset_bar.h"
#include "domains/media/libs/audio/ui/product.h"

namespace audio {
namespace {

using look::kGrid;

// The most of one core that drawing may take. A slow computer gets fewer frames instead.
constexpr double kShare = 0.5;
constexpr int kTickMs = 16;
constexpr double kLeastMs = 1.9 * kTickMs;  // Every second tick, though a tick can be early.

juce::String FormatOf(const juce::AudioProcessor& plugin) {
  using Processor = juce::AudioProcessor;
  if (plugin.wrapperType == Processor::wrapperType_Undefined) return {};
  if (plugin.wrapperType == Processor::wrapperType_AudioUnit) return " Audio Unit";
  return " " + juce::String(Processor::getWrapperTypeDescription(plugin.wrapperType));
}

}  // namespace

About::About(const juce::AudioProcessor& plugin, const look::Backdrop& backdrop, Poster poster,
             std::function<void()> licenses, std::function<void(const juce::URL&)> browse)
    : Sheet(backdrop, 0.68),
      plugin_(plugin),
      poster_(std::move(poster)),
      changes_(Brand::Quiet(backdrop.theme())),
      licenses_("about licenses", "Licenses", Words("Licenses"), std::move(licenses)),
      source_("about source", "Open the source code in a browser", Words("Source code"),
              [browse = std::move(browse)] { browse(juce::URL(kSource)); }) {
  setComponentID("about");
  // With what is only painted, for a screen reader.
  setTitle("About " + plugin.getName() + ". " + poster_.line + " " + Detail());
  changes_.setComponentID("about changes");
  // Without the name over it, which is on the poster.
  changes_.Read(PassagesOf(ThisProduct().changes.fromFirstOccurrenceOf("\n", false, false)));
  addAndMakeVisible(changes_);
  addAndMakeVisible(licenses_);
  addAndMakeVisible(source_);
}

juce::String About::Detail() const {
  return "Version " + ThisProduct().version + FormatOf(plugin_) + " by muchq";
}

void About::Wait() {
  if (drawing_.joinable()) drawing_.join();
  next_ = {};
}

void About::Set(const Moment& moment) {
  Wait();
  moment_ = moment;
  Hang(Frame(moment));
  repaint();
}

juce::Image About::Frame(const Moment& moment) const {
  return Compose([&](juce::Graphics& g, juce::Rectangle<float> window) {
    if (poster_.draw) poster_.draw(g, window, moment);
  });
}

void About::mouseDown(const juce::MouseEvent& event) {
  if (!layout().window.contains(event.getPosition())) return Sheet::mouseDown(event);
  moment_.poked = 0.0f;
  ++moment_.pokes;
}

void About::mouseMove(const juce::MouseEvent& event) {
  const auto window = layout().window.toFloat();
  const auto from = event.position - window.getCentre();
  mouse_ = {std::clamp(2.0f * from.x / window.getWidth(), -1.0f, 1.0f),
            std::clamp(2.0f * from.y / window.getHeight(), -1.0f, 1.0f)};
}

void About::parentHierarchyChanged() {
  if (getParentComponent() == nullptr) {
    Wait();  // Closing frees what it draws with.
    return stopTimer();
  }
  if (isTimerRunning()) return;
  moment_ = {};
  rest_until_ms_ = 0.0;
  last_ms_ = juce::Time::getMillisecondCounterHiRes();
  startTimer(kTickMs);
}

void About::timerCallback() {
  const double now_ms = juce::Time::getMillisecondCounterHiRes();
  // Out of here, an exception would end the host. A poster is not worth that.
  try {
    if (next_.valid()) {
      if (next_.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return;
      drawing_.join();
      const auto drawn = next_.get();
      Hang(drawn.picture);
      repaint(layout().window);
      rest_until_ms_ = last_ms_ + std::max(drawn.took_ms / kShare, kLeastMs);
    }
    if (now_ms < rest_until_ms_) return;
    // Minimised, or in a window that its host has hidden.
    if (const auto* peer = getPeer(); peer != nullptr && !(isShowing() && peer->isShowing()))
      return;
    // One left behind another window picks up where it was.
    const float passed = std::min(static_cast<float>(now_ms - last_ms_) / 1000.0f, 0.1f);
    last_ms_ = now_ms;
    moment_.seconds += passed;
    moment_.poked = std::min(moment_.poked + passed, Moment::kLongAgo);
    moment_.lean += (mouse_ - moment_.lean) * 0.12f;
    std::packaged_task<Drawn()> task([this, moment = moment_, now_ms] {
      auto picture = Frame(moment);
      return Drawn{std::move(picture), juce::Time::getMillisecondCounterHiRes() - now_ms};
    });
    auto next = task.get_future();
    drawing_ = std::thread(std::move(task));
    next_ = std::move(next);
  } catch (const std::exception&) {
    rest_until_ms_ = now_ms + 1000.0;
  }
}

void About::Arrange(juce::Rectangle<int> area, look::Backdrop::Layout& layout) {
  Wait();  // It reads the last layout.
  layout.window = area;
  const bool wide = area.getWidth() > 800;
  auto words = area.reduced((wide ? 6 : 3) * kGrid, (wide ? 6 : 3) * kGrid);
  words.setWidth((area.getWidth() * (wide ? 40 : 46) / 100) / kGrid * kGrid);
  auto keys = words.removeFromBottom(PresetBar::kHeight);
  licenses_.setBounds(keys.removeFromLeft(12 * kGrid));
  source_.setBounds(keys.removeFromLeft(15 * kGrid));
  words.removeFromBottom(2 * kGrid);
  name_ = words.removeFromTop((wide ? 11 : 8) * kGrid);
  // As large as fits.
  const float size = wide ? 72.0f : 48.0f;
  const float needs =
      juce::GlyphArrangement::getStringWidth(look::Type().withPointHeight(size), plugin_.getName());
  name_size_ = size * std::min(1.0f, static_cast<float>(name_.getWidth()) / (needs + 2.0f));
  line_ = words.removeFromTop(poster_.line.isEmpty() ? 0 : 4 * kGrid);
  detail_ = words.removeFromTop(3 * kGrid);
  words.removeFromTop((wide ? 4 : 2) * kGrid);
  changes_.setBounds(words);
}

void About::DrawWords(juce::Graphics& g) {
  if (!words) return;
  const auto& theme = look::ThemeOf(*this);
  DrawName(g, plugin_.getName(), name_, name_size_);
  g.setFont(look::Type().withPointHeight(16.0f));
  g.drawText(poster_.line, line_, juce::Justification::centredLeft, false);
  g.setFont(look::Type());
  g.setColour(Brand::Quiet(theme));
  g.drawText(Detail(), detail_, juce::Justification::centredLeft, false);
}

}  // namespace audio
