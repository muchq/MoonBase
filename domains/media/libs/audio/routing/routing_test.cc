#include "domains/media/libs/audio/routing/routing.h"

#include <gtest/gtest.h>

#include <array>

namespace audio {
namespace {

// A drum with three sources and two controls, none of them Moono's.
struct Reach {
  float pitch = 0.0f;
  float drive = 0.0f;
};
struct Drum {
  Reach hit{};
  Reach wheel{};
  Reach wobble{};
};
using DrumSource = Source<Drum, Reach>;
constexpr std::array kSources{DrumSource{"Hit", &Drum::hit, 0},
                              DrumSource{"Wheel", &Drum::wheel, 1},
                              DrumSource{"Wobble", &Drum::wobble, 2}};
constexpr std::array<Route<Reach, 3>, 2> kRoutes{{
    {"pitch", "Pitch", &Reach::pitch, 48.0f, {"a", "b", "c"}, {24.0f, 2.0f, 1.0f}},
    {"drive", "Drive", &Reach::drive, 1.0f, {"d", "e", "f"}, {0.5f, 0.5f, 0.5f}},
}};
using DrumModulation = Modulation<kSources, kRoutes>;

TEST(ModulationTest, EachSourceMovesEachControlByItsLevelTimesItsDepth) {
  const Drum drum{.hit = {24.0f, 0.5f}, .wheel = {2.0f, 0.0f}, .wobble = {0.0f, -0.25f}};
  DrumModulation modulation;
  modulation.Snap(drum);
  modulation.Next(drum, {0.5f, 1.0f, -1.0f}, 0.1f);
  EXPECT_FLOAT_EQ(modulation.Of(&Reach::pitch), 0.5f * 24.0f + 2.0f);
  EXPECT_FLOAT_EQ(modulation.Of(&Reach::drive), 0.5f * 0.5f + 0.25f);
}

TEST(ModulationTest, NothingRoutedMovesNothing) {
  DrumModulation modulation;
  modulation.Next({}, {1.0f, 1.0f, 1.0f}, 0.1f);
  EXPECT_EQ(modulation.Of(&Reach::pitch), 0.0f);
  EXPECT_EQ(modulation.Of(&Reach::drive), 0.0f);
}

// The sources' levels are used as they come, so an envelope keeps its attack.
TEST(ModulationTest, AChangedDepthArrivesSmoothlyAndALevelAtOnce) {
  DrumModulation modulation;
  modulation.Snap({});
  const Drum drum{.wheel = {.pitch = 2.0f}, .wobble = {.drive = 1.0f}};
  modulation.Next(drum, {0.0f, 1.0f, 1.0f}, 0.25f);
  EXPECT_FLOAT_EQ(modulation.Of(&Reach::pitch), 0.5f);
  EXPECT_FLOAT_EQ(modulation.Of(&Reach::drive), 0.25f);
  for (int i = 0; i < 100; ++i) modulation.Next(drum, {0.0f, 1.0f, 1.0f}, 0.25f);
  EXPECT_NEAR(modulation.Of(&Reach::pitch), 2.0f, 1e-3f);
  EXPECT_NEAR(modulation.Of(&Reach::drive), 1.0f, 1e-3f);
  modulation.Next(drum, {0.0f, -1.0f, 1.0f}, 0.25f);
  EXPECT_NEAR(modulation.Of(&Reach::pitch), -2.0f, 1e-3f);
}

}  // namespace
}  // namespace audio
