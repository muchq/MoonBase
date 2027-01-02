#include "domains/media/libs/audio/ui/reader.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <ostream>

#include "domains/media/libs/audio/ui/look.h"

namespace audio {
using Kind = Passage::Kind;

void PrintTo(const Passage& passage, std::ostream* out) {
  *out << static_cast<int>(passage.kind) << (passage.apart ? " apart " : " ") << passage.text;
}

namespace {

TEST(PassagesTest, AChangelog) {
  EXPECT_EQ(PassagesOf("## 1.1.0\n\n- One.\n- Two.\n\n## 1.0.0\n"),
            (std::vector<Passage>{{Kind::kHeading, "1.1.0", false},
                                  {Kind::kItem, "One.", true},
                                  {Kind::kItem, "Two.", false},
                                  {Kind::kHeading, "1.0.0", true}}));
}

TEST(PassagesTest, AnItemLosesItsMarksForBold) {
  EXPECT_EQ(
      PassagesOf("- **A track that is as long as a whole line of\n  it** and more.\n\n****\n"),
      (std::vector<Passage>{
          {Kind::kItem, "A track that is as long as a whole line of it and more.", false},
          {Kind::kText, "****", true}}));
}

TEST(PassagesTest, JoinsWhatWasWrapped) {
  EXPECT_EQ(PassagesOf("Permission is hereby granted, free of charge, to any person\n"
                       "obtaining a copy.\n\n"
                       "  * Redistributions in binary form must reproduce the above\n"
                       "    copyright notice.\n"),
            (std::vector<Passage>{{Kind::kText,
                                   "Permission is hereby granted, free of charge, to any person "
                                   "obtaining a copy.",
                                   false},
                                  {Kind::kItem,
                                   "Redistributions in binary form must reproduce the above "
                                   "copyright notice.",
                                   true}}));
}

TEST(PassagesTest, JoinsWhatWasIndentedToo) {
  EXPECT_EQ(
      PassagesOf("      \"Licensor\" shall mean the copyright owner or entity authorized by\n"
                 "      the copyright owner that is granting the License.\n\n"
                 "  1. The origin of this software must not be misrepresented; you must not\n"
                 "     claim that you wrote the original software.\n"
                 "   (a) You must give any other recipients of the Work or Derivative\n"
                 "       Works a copy of this License; and\n"),
      (std::vector<Passage>{
          {Kind::kText,
           "\"Licensor\" shall mean the copyright owner or entity authorized by the copyright "
           "owner that is granting the License.",
           false},
          {Kind::kText,
           "1. The origin of this software must not be misrepresented; you must not claim that "
           "you wrote the original software.",
           true},
          {Kind::kText,
           "(a) You must give any other recipients of the Work or Derivative Works a copy of "
           "this License; and",
           false}}));
}

TEST(PassagesTest, KeepsLinesThatWereNot) {
  const juce::String holder = "Copyright (c) 2010-2026 Somebody With A Rather Long Name";
  EXPECT_EQ(PassagesOf("MIT License\n" + holder + "\n" + holder + "\n" + holder +
                       "\n    http://www.apache.org/licenses/\n#hashtag"),
            (std::vector<Passage>{{Kind::kText, "MIT License", false},
                                  {Kind::kText, holder, false},
                                  {Kind::kText, holder, false},
                                  {Kind::kText, holder, false},
                                  {Kind::kText, "http://www.apache.org/licenses/", false},
                                  {Kind::kText, "#hashtag", false}}));
}

TEST(ReaderTest, WrappedLinesTakeTheirRoom) {
  const juce::ScopedJuceInitialiser_GUI juce;
  look::LookAndFeel look(look::kDay);
  Reader reader;
  reader.setLookAndFeel(&look);
  reader.Read({{Kind::kText, juce::String::repeatedString("Some words. ", 40), false}});
  const auto height = [&](int width) {
    reader.setSize(width, 50);
    return dynamic_cast<juce::Viewport&>(*reader.getChildComponent(0))
        .getViewedComponent()
        ->getHeight();
  };
  EXPECT_GT(height(150), 2 * height(400));
  reader.setLookAndFeel(nullptr);
}

TEST(ReaderTest, StartsEachTextAtItsTop) {
  const juce::ScopedJuceInitialiser_GUI juce;
  look::LookAndFeel look(look::kDay);
  Reader reader;
  reader.setLookAndFeel(&look);
  reader.setSize(400, 200);
  const std::vector<Passage> many(100, {Kind::kText, "Some words.", true});
  auto& view = dynamic_cast<juce::Viewport&>(*reader.getChildComponent(0));
  reader.Read(many);
  EXPECT_GT(view.getViewedComponent()->getHeight(), 1000);
  view.setViewPosition(0, 500);
  EXPECT_EQ(view.getViewPositionY(), 500);
  reader.Read(many);
  EXPECT_EQ(view.getViewPositionY(), 0);
  reader.setLookAndFeel(nullptr);
}

}  // namespace
}  // namespace audio
