#include "domains/media/libs/audio/testing/poster_checks.h"

#include <gtest/gtest.h>
#include <juce_audio_processors/juce_audio_processors.h>

#include <optional>

#include "domains/media/libs/audio/testing/editor_test.h"
#include "domains/media/libs/audio/ui/about.h"
#include "domains/media/libs/audio/ui/editor.h"

namespace audio::testing {
namespace {

class PosterTest : public EditorTest {
 protected:
  PosterTest() {
    for (const auto& each : Items(dynamic_cast<Editor&>(*editor).More()))
      if (each.text.startsWith("About")) each.action();
    for (auto* child : editor->getChildren())
      if (auto* const about = dynamic_cast<About*>(child)) poster.emplace(*about, Theme());
  }

  std::optional<PosterChecks> poster;
};

TEST_F(PosterTest, WordsRead) { poster.value().WordsRead(); }
TEST_F(PosterTest, SaysWhatThePluginIs) { poster.value().SaysWhatItIs(); }
TEST_F(PosterTest, TheInstallersIsUpToDate) { poster.value().IsUpToDate(); }

}  // namespace
}  // namespace audio::testing
