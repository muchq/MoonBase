#ifndef DOMAINS_MEDIA_LIBS_AUDIO_TESTING_ICON_CHECKS_H
#define DOMAINS_MEDIA_LIBS_AUDIO_TESTING_ICON_CHECKS_H

#include <gtest/gtest.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include <cstdlib>
#include <functional>
#include <utility>
#include <vector>

namespace audio::testing {

// That the .icns file at $ICON has what `draw` draws, in every size. Leaves one that does, and a
// picture of it, in test.outputs.
inline void ExpectIcon(const std::function<juce::Image(int)>& draw) {
  const std::vector<std::pair<const char*, int>> kinds{{"ic07", 128}, {"ic08", 256}, {"ic09", 512}};
  juce::MemoryOutputStream pictures;
  for (const auto& [kind, size] : kinds) {
    juce::MemoryOutputStream png;
    juce::PNGImageFormat().writeImageToStream(draw(size), png);
    pictures.write(kind, 4);
    pictures.writeIntBigEndian(static_cast<int>(png.getDataSize()) + 8);
    pictures << png.getMemoryBlock();
  }
  if (const char* const dir = std::getenv("TEST_UNDECLARED_OUTPUTS_DIR")) {
    juce::FileOutputStream out(juce::File(dir).getChildFile("icon.icns"));
    out.write("icns", 4);
    out.writeIntBigEndian(static_cast<int>(pictures.getDataSize()) + 8);
    out << pictures.getMemoryBlock();
    juce::FileOutputStream png(juce::File(dir).getChildFile("icon.png"));
    juce::PNGImageFormat().writeImageToStream(draw(512), png);
  }
  const juce::String advice = "Copy icon.icns from test.outputs to docs/";
  juce::FileInputStream kept(
      juce::File::getCurrentWorkingDirectory().getChildFile(std::getenv("ICON")));
  ASSERT_TRUE(kept.openedOk()) << advice;
  char kind[5] = {};
  kept.read(kind, 4);
  ASSERT_STREQ(kind, "icns");
  ASSERT_EQ(kept.readIntBigEndian(), kept.getTotalLength());
  for (const auto& [expected, size] : kinds) {
    kept.read(kind, 4);
    ASSERT_STREQ(kind, expected) << advice;
    juce::MemoryBlock png;
    kept.readIntoMemoryBlock(png, kept.readIntBigEndian() - 8);
    const auto was = juce::ImageFileFormat::loadFrom(png.getData(), png.getSize());
    const auto now = draw(size);
    ASSERT_EQ(was.getBounds(), now.getBounds()) << advice;
    int changed = 0;
    for (int y = 0; y < size; ++y)
      for (int x = 0; x < size; ++x) {
        const auto a = was.getPixelAt(x, y), b = now.getPixelAt(x, y);
        // Another compiler changes a pixel here and there.
        changed += std::abs(a.getAlpha() - b.getAlpha()) > 8 ||
                   (a.getAlpha() > 8 && (std::abs(a.getRed() - b.getRed()) > 8 ||
                                         std::abs(a.getGreen() - b.getGreen()) > 8 ||
                                         std::abs(a.getBlue() - b.getBlue()) > 8));
      }
    EXPECT_LE(changed, size * size / 100) << "pixels look different. " << advice;
  }
  EXPECT_TRUE(kept.isExhausted());
}

}  // namespace audio::testing

#endif
