#include "domains/media/libs/audio/plugin/chances.h"

#include <gtest/gtest.h>

#include <utility>

namespace audio {
namespace {

// A few sounds in a thousand are nearly silent otherwise, too few for the synths' own tests.
TEST(ChancesTest, AnEnvelopeOpensABandLessThanALowPass) {
  const auto depths = [](FilterType type) {
    Sound sound{{"cutoff", 1000.0f}, {"envelope_cutoff", 2.0f}, {"envelope_2_cutoff", -1.0f}};
    OpenFilter(sound, type);
    return std::pair(sound["envelope_cutoff"], sound["envelope_2_cutoff"]);
  };
  EXPECT_EQ(depths(FilterType::kLowPass), std::pair(2.0f, -1.0f));
  for (FilterType type : {FilterType::kHighPass, FilterType::kBandPass}) {
    EXPECT_LT(depths(type).first, 1.0f);
    EXPECT_GT(depths(type).second, -0.5f);
  }
}

// Billionaire has one envelope that can, and routing is by the parameters a synth has.
TEST(ChancesTest, OpeningAFilterAddsNoRoutes) {
  Sound sound{{"cutoff", 1000.0f}};
  OpenFilter(sound, FilterType::kHighPass);
  EXPECT_EQ(sound.size(), 1u);
}

}  // namespace
}  // namespace audio
