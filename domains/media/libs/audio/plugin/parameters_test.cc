#include "domains/media/libs/audio/plugin/parameters.h"

#include <gtest/gtest.h>

#include <string>
#include <utility>

namespace audio {
namespace {

TEST(UnitsTest, ValuesReadInTheirUnitsAndTypeBackIn) {
  struct Case {
    const Unit& unit;
    float value;
    const char* reads;
  };
  for (const auto& [unit, value, reads] :
       {Case{kSeconds, 0.24f, "240 ms"}, Case{kSeconds, 1.5f, "1.50 s"},
        Case{kHertz, 440.0f, "440 Hz"}, Case{kHertz, 1200.0f, "1.20 kHz"},
        Case{kSlowHertz, 0.6f, "0.60 Hz"}, Case{kPercent, 0.4f, "40%"},
        Case{kDecibels, -6.0f, "-6.0 dB"}, Case{kDecibels, kSilentDb, "Off"},
        Case{kSemitones, 7.0f, "+7.00 st"}, Case{kOctaves, -2.0f, "-2.00 oct"},
        Case{kWidth, 1.9f, "1.90 oct"}, Case{kGain, 6.0f, "+6.00 dB"}, Case{kShare, 0.2f, "+20%"},
        Case{kShare, -0.2f, "-20%"}}) {
    EXPECT_EQ(unit.format(value, 0).toStdString(), reads);
    EXPECT_NEAR(unit.parse(reads), value, 1e-4f) << reads;
  }
  EXPECT_EQ(kSeconds.format(0.9999f, 0), "1.00 s");
  EXPECT_EQ(kSemitones.format(-0.001f, 0), "0.00 st");  // Not "-0.00".
  EXPECT_EQ(kMetres.format(9.94f, 0), "9.9 m");
  EXPECT_EQ(kMetres.format(17.2384f, 0), "17 m");
}

TEST(ParametersTest, AControlIsCentredWhereItSays) {
  const auto parameter = Float("a", "A", {0.0f, 10.0f, 2.0f}, 5.0f, kPercent, 3);
  EXPECT_NEAR(parameter->convertFrom0to1(0.0f), 0.0f, 1e-4f);
  EXPECT_NEAR(parameter->convertFrom0to1(0.5f), 2.0f, 1e-4f);
  EXPECT_NEAR(parameter->convertFrom0to1(1.0f), 10.0f, 1e-4f);
  EXPECT_NEAR(parameter->convertFrom0to1(parameter->getDefaultValue()), 5.0f, 1e-4f);
  EXPECT_EQ(parameter->getVersionHint(), 3);
}

TEST(ParametersTest, EqualRatiosAreEqualSteps) {
  const auto scale = Ratios(20.0f, 20000.0f);
  EXPECT_NEAR(scale.convertFrom0to1(1.0f / 3), 200.0f, 0.1f);
  EXPECT_NEAR(scale.convertFrom0to1(2.0f / 3), 2000.0f, 1.0f);
  EXPECT_NEAR(scale.convertTo0to1(200.0f), 1.0f / 3, 1e-4f);
  // Anything can be typed in.
  for (float low : {19.0f, 0.0f, -5.0f}) EXPECT_EQ(scale.convertTo0to1(low), 0.0f) << low;
  EXPECT_EQ(scale.convertTo0to1(1e9f), 1.0f);
}

}  // namespace
}  // namespace audio
