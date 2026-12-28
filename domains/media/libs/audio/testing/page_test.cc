#include "domains/media/libs/audio/testing/page.h"

#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace audio::testing {
namespace {

using ::testing::ElementsAre;
using ::testing::IsEmpty;

constexpr char kDiagram[] = "```mermaid\nflowchart LR\n  a[\"voice.h\"] --> b\n```\n";
constexpr char kLinks[] = "[`voice.h`](../voice.h) and [tests](../voice_test.cc).\n";

class ProblemsTest : public ::testing::Test {
 protected:
  ProblemsTest() {
    std::filesystem::remove_all(root);
    Write("voice.h", "class Voice {\n  float Next();\n};\n");
    Write("voice_test.cc",
          "TEST_F(VoiceTest, Plays) {}\n"
          "TEST(VoiceTest,\n     HasAVeryLongName) {}\n");
    Write("README.md", "# Moono\n\n## Visual language, `drawn`\n");
  }

  void Write(const std::string& name, const std::string& text) {
    const auto path = root / name;
    std::filesystem::create_directories(path.parent_path());
    std::ofstream(path) << text;
  }
  // Of a page that is right but for `text`.
  std::vector<std::string> With(const std::string& text) {
    Write("docs/PAGE.md", kDiagram + std::string(kLinks) + text);
    return Problems(root / "docs/PAGE.md");
  }

  const std::filesystem::path root = std::filesystem::path(::testing::TempDir()) / "page";
};

TEST_F(ProblemsTest, APageThatIsRightHasNone) {
  EXPECT_THAT(With("[`VoiceTest.Plays`](../voice_test.cc), "
                   "[`VoiceTest.HasAVeryLongName`](../voice_test.cc), "
                   "[look](../README.md#visual-language-drawn), [web](https://example.com/x.h), "
                   "`Voice::Next`, `Next()` and [here](#top)\n\n# Top\n"),
              IsEmpty());
}

TEST_F(ProblemsTest, ALinkToNothing) {
  EXPECT_THAT(With("[gone](../gone.h)"), ElementsAre("no file: ../gone.h"));
}

TEST_F(ProblemsTest, ALinkToAHeadingThatIsNotThere) {
  EXPECT_THAT(With("[look](../README.md#look)"), ElementsAre("no heading: ../README.md#look"));
  EXPECT_THAT(With("[here](#nowhere)"), ElementsAre("no heading: #nowhere"));
}

TEST_F(ProblemsTest, ATestThatIsNotInTheFileItLinksTo) {
  EXPECT_THAT(With("[`VoiceTest.Sings`](../voice_test.cc)"),
              ElementsAre("no test: VoiceTest.Sings in ../voice_test.cc"));
  EXPECT_THAT(With("[`VoiceTest.Play`](../voice_test.cc)"),
              ElementsAre("no test: VoiceTest.Play in ../voice_test.cc"));
  EXPECT_THAT(With("[`VoiceTest.Plays`](../voice.h)"),
              ElementsAre("no test: VoiceTest.Plays in ../voice.h"));
}

TEST_F(ProblemsTest, AFileWithoutALink) {
  EXPECT_THAT(With("Then `synth.cc` plays."), ElementsAre("not linked: synth.cc"));
  EXPECT_THAT(With("```mermaid\nflowchart LR\n  a[\"synth.cc\"]\n```\n"),
              ElementsAre("not linked: synth.cc"));
}

TEST_F(ProblemsTest, CodeThatNoLinkedFileHas) {
  EXPECT_THAT(With("`Voice::Sing`"), ElementsAre("not in a linked file: Voice::Sing"));
  EXPECT_THAT(With("`Nex`"), ElementsAre("not in a linked file: Nex"));
}

TEST_F(ProblemsTest, NoDiagram) {
  Write("docs/PAGE.md", kLinks);
  EXPECT_THAT(Problems(root / "docs/PAGE.md"), ElementsAre("no diagram"));
}

TEST_F(ProblemsTest, ADiagramWithColoursOfItsOwn) {
  for (const char* line : {"classDef hot fill:#f00", "style a fill:#f00", "linkStyle 0 color:red",
                           "%%{init: {'theme': 'dark'}}%%"})
    EXPECT_THAT(With("```mermaid\nflowchart LR\n  " + std::string(line) + "\n```\n"),
                ElementsAre("a diagram sets its colours: " + std::string(line)));
}

TEST_F(ProblemsTest, NoPage) {
  EXPECT_THAT(Problems(root / "docs/GONE.md"), ElementsAre("no page"));
}

}  // namespace
}  // namespace audio::testing
