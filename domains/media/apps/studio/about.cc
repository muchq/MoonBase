#include "domains/media/apps/studio/about.h"

#include <array>
#include <utility>
#include <vector>

#include "domains/media/apps/studio/StudioChanges.h"
#include "domains/media/libs/audio/ui/poster.h"
#include "domains/media/libs/audio/ui/product.h"

namespace studio {
namespace {

constexpr char kName[] = "MuchQ Studio";
constexpr char kProblem[] = "https://github.com/muchq/MoonBase/issues/new";

// What is new, with the newest version first.
juce::String Changes() {
  return juce::String::fromUTF8(reinterpret_cast<const char*>(StudioChanges::data_CHANGELOG_md),
                                StudioChanges::data_CHANGELOG_mdSize)
      .fromFirstOccurrenceOf("\n", false, false)
      .trim();
}

}  // namespace

// Clips on three tracks, and where the song is.
void DrawMark(juce::Graphics& g, juce::Rectangle<int> area) {
  struct Clip {
    float row, from, to;
  };
  constexpr std::array<Clip, 5> kClips{
      {{0, 0.0f, 0.55f}, {0, 0.62f, 1.0f}, {1, 0.2f, 0.8f}, {2, 0.0f, 0.35f}, {2, 0.45f, 1.0f}}};
  const auto all = area.toFloat();
  const float row = all.getHeight() / 3.0f, line = all.getHeight() / 24.0f;
  for (const auto& [at, from, to] : kClips)
    g.fillRoundedRectangle(
        juce::Rectangle<float>::leftTopRightBottom(
            all.getX() + from * all.getWidth(), all.getY() + at * row + line,
            all.getX() + to * all.getWidth(), all.getY() + (at + 1.0f) * row - line),
        line);
  g.fillRect(juce::Rectangle(line, all.getHeight() * 1.16f)
                 .withCentre({all.getX() + 0.585f * all.getWidth(), all.getCentreY()}));
}

juce::String Details(const engine::Devices& devices, const Finds& finds, bool looking) {
  juce::StringArray lines{juce::String(kName) + " " + STUDIO_VERSION,
                          juce::SystemStats::getOperatingSystemName(),
                          juce::SystemStats::getDeviceDescription()};
  lines.add(devices.playing.isEmpty()
                ? juce::String("No sound output")
                : devices.playing + ", " + juce::String(devices.rate / 1000.0) + " kHz, " +
                      juce::String(devices.buffer) + " samples");
  for (const auto& input : devices.inputs) lines.add(input.name + (input.on ? "" : " (off)"));
  lines.removeEmptyStrings();
  juce::String text = lines.joinIntoString("\n\n");
  text << "\n\n## Plug-ins\n\n";
  for (const auto& plugin : finds.plugins)
    text << "- " << plugin.name << " " << plugin.version << ", " << plugin.manufacturerName << ", "
         << plugin.pluginFormatName << "\n";
  for (const auto& [file, broke] : finds.skipped)
    text << "- " << juce::File::createFileWithoutCheckingPath(file).getFileName()
         << (broke ? " crashed or hung" : " has nothing in it") << "\n";
  if (looking)
    text << "Still looking\n";
  else if (finds.plugins.isEmpty() && finds.skipped.empty())
    text << "None\n";
  return text;
}

AboutPage::AboutPage(std::function<juce::String()> details, std::function<void()> closed)
    : details_(std::move(details)),
      about_(
          {kName,
           "Version " STUDIO_VERSION " by muchq",
           {},
           {{"about problem", "Report a problem", [this] { browse(juce::URL(kProblem)); }},
            {"about copy", "Copy details", [this] { copy(details_()); }}}},
          backdrop_, audio::MarkPoster(DrawMark, backdrop_.theme().blue),
          [this] { ShowLicenses(); }, [this](const auto& url) { browse(url); }),
      licenses_(backdrop_, DrawMark, audio::Notices(kName)) {
  setLookAndFeel(&look_);
  setSize(kWidth, kHeight);
  about_.on_open = [this, closed = std::move(closed)](bool open) {
    if (!open && licenses_.getParentComponent() == nullptr) closed();
  };
  licenses_.on_open = [this](bool open) {
    if (!open) about_.Show(*this);
  };
  about_.Show(*this);
  timerCallback();
  startTimer(500);
}

AboutPage::~AboutPage() { setLookAndFeel(nullptr); }

void AboutPage::timerCallback() {
  const auto details = details_();
  if (std::exchange(shown_, details) == details) return;
  // Without the first line, as the version is over it already.
  about_.SetText(Changes() + "\n\n## This computer\n\n" +
                 details.fromFirstOccurrenceOf("\n\n", false, false));
}

void AboutPage::ShowLicenses() {
  licenses_.Show(*this);
  about_.Close();  // Under it, where it would go on moving.
}

}  // namespace studio
