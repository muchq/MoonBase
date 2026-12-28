#include "domains/media/libs/audio/ui/about.h"

#include "domains/media/libs/audio/ui/product.h"

namespace audio {
namespace {

// Enough of Markdown for a changelog: headings, and a list with an item to a line.
juce::String Plain(const juce::String& markdown) {
  juce::StringArray lines;
  for (const auto& line : juce::StringArray::fromLines(markdown.trim())) {
    if (line.startsWith("# ")) continue;
    if (line.startsWith("## ")) {
      lines.add(line.substring(3));
    } else if (line.startsWith("- ")) {
      lines.add(juce::String(juce::CharPointer_UTF8("\u2022 ")) + line.substring(2));
    } else {
      lines.add(line);
    }
  }
  return lines.joinIntoString("\n").trim();
}

juce::String FormatOf(const juce::AudioProcessor& plugin) {
  using Processor = juce::AudioProcessor;
  if (plugin.wrapperType == Processor::wrapperType_Undefined) return {};
  if (plugin.wrapperType == Processor::wrapperType_AudioUnit) return ", Audio Unit";
  return ", " + juce::String(Processor::getWrapperTypeDescription(plugin.wrapperType));
}

}  // namespace

juce::String AboutText(const juce::AudioProcessor& plugin) {
  const auto product = ThisProduct();
  return "Version " + product.version + FormatOf(plugin) + "\nMade by muchq. Its source is at " +
         kSource + "\n\n" + Plain(product.changes) + "\n";
}

juce::String LicensesText() {
  const auto notices = Notices();
  const auto title = [](const Notice& notice) {
    return (notice.name + " " + notice.version).trim() + ": " + notice.license;
  };
  juce::String text;
  for (const auto& notice : notices) text << title(notice) << "\n";
  for (const auto& notice : notices) text << "\n\n\n" << title(notice) << "\n\n" << notice.text;
  return text + "\n";
}

}  // namespace audio
