#include <gtest/gtest.h>

#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <sstream>
#include <string>

namespace {

std::uint32_t Word(const std::string& bytes, size_t offset) {
  std::uint32_t word = 0;
  if (offset + sizeof(word) <= bytes.size()) std::memcpy(&word, &bytes[offset], sizeof(word));
  return word;
}

// The oldest macOS a 64-bit Mach-O file loads on, from its LC_BUILD_VERSION.
std::string MinimumMacos(const std::string& binary) {
  constexpr std::uint32_t kMagic = 0xfeedfacf, kBuildVersion = 0x32;
  if (Word(binary, 0) != kMagic) return "not a Mach-O file";
  size_t offset = 32;
  for (std::uint32_t left = Word(binary, 16); left > 0; --left) {
    if (Word(binary, offset) == kBuildVersion) {
      const std::uint32_t version = Word(binary, offset + 12);
      return std::to_string(version >> 16) + "." + std::to_string(version >> 8 & 0xff);
    }
    offset += Word(binary, offset + 4);
  }
  return "no build version";
}

TEST(MacosTest, BothBundlesNeedMacos26) {
  std::istringstream bundles(std::getenv("BUNDLES"));
  int count = 0;
  for (std::string bundle; bundles >> bundle; ++count) {
    std::ifstream file(bundle + "/Contents/MacOS/Monosynth", std::ios::binary);
    const std::string binary{std::istreambuf_iterator<char>(file), {}};
    EXPECT_EQ(MinimumMacos(binary), "26.0") << bundle;
  }
  EXPECT_EQ(count, 2);
}

}  // namespace
