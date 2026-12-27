#include "domains/media/apps/moono/art.h"

#include "domains/media/apps/moono/MoonoAssets.h"

namespace moono {
namespace {

juce::Image Load(const unsigned char* data, size_t size) {
  return juce::ImageFileFormat::loadFrom(data, size);
}

}  // namespace

Art::Art()
    : nebula(
          [] { return Load(MoonoAssets::data_SpaceDay_jpg, MoonoAssets::data_SpaceDay_jpgSize); }) {
  const auto whole = Load(MoonoAssets::data_SpacePlanet_png, MoonoAssets::data_SpacePlanet_pngSize);
  // Halved, since drawing it at a tenth of its size would skip pixels.
  planet = whole.rescaled(whole.getWidth() / 2, whole.getHeight() / 2,
                          juce::Graphics::highResamplingQuality);
}

}  // namespace moono
