// Compiled once for each plug-in, by plugin.bzl.
#include "domains/media/libs/audio/ui/product.h"

#include PRODUCT_CHANGES_HEADER

namespace audio {

Product ThisProduct() {
  return {PRODUCT_VERSION,
          juce::String::fromUTF8(reinterpret_cast<const char*>(PRODUCT_CHANGES::data_CHANGELOG_md),
                                 static_cast<int>(PRODUCT_CHANGES::data_CHANGELOG_mdSize))};
}

}  // namespace audio
