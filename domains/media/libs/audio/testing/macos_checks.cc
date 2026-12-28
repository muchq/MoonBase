#include <gtest/gtest.h>

#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <sstream>
#include <string>
#include <vector>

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

// What a Mach-O file lets others link to, from its LC_SYMTAB.
std::vector<std::string> Exports(const std::string& binary) {
  constexpr std::uint32_t kSymbolTable = 2;
  constexpr unsigned kDebug = 0xe0, kPrivate = 0x10, kKind = 0x0e, kExternal = 0x01;
  std::vector<std::string> names;
  size_t offset = 32;
  for (std::uint32_t left = Word(binary, 16); left > 0; --left) {
    if (Word(binary, offset) == kSymbolTable) {
      const size_t symbols = Word(binary, offset + 8), strings = Word(binary, offset + 16);
      for (size_t i = 0; i < Word(binary, offset + 12); ++i) {
        const size_t entry = symbols + 16 * i;
        const unsigned type = static_cast<unsigned char>(binary.at(entry + 4));
        if ((type & (kDebug | kPrivate)) == 0 && (type & kExternal) != 0 && (type & kKind) != 0)
          names.emplace_back(&binary.at(strings + Word(binary, entry)));
      }
    }
    offset += Word(binary, offset + 4);
  }
  return names;
}

// macOS can merge what two plug-ins in a host both export, and they may not be
// the same version of it.
TEST(MacosTest, SharedCodeStaysPrivate) {
  const std::vector<std::string> namespaces{"5audio", "4juce", std::getenv("NAMESPACE")};
  std::istringstream bundles(std::getenv("BUNDLES"));
  for (std::string bundle; bundles >> bundle;) {
    std::ifstream file(bundle + "/Contents/MacOS/" + std::getenv("PRODUCT"), std::ios::binary);
    const auto exports = Exports({std::istreambuf_iterator<char>(file), {}});
    EXPECT_FALSE(exports.empty()) << bundle;
    for (const auto& name : exports)
      for (const auto& space : namespaces) EXPECT_EQ(name.find(space), std::string::npos) << name;
  }
}

TEST(MacosTest, BothBundlesNeedMacos26) {
  std::istringstream bundles(std::getenv("BUNDLES"));
  int count = 0;
  for (std::string bundle; bundles >> bundle; ++count) {
    std::ifstream file(bundle + "/Contents/MacOS/" + std::getenv("PRODUCT"), std::ios::binary);
    const std::string binary{std::istreambuf_iterator<char>(file), {}};
    EXPECT_EQ(MinimumMacos(binary), "26.0") << bundle;
  }
  EXPECT_EQ(count, 2);
}

TEST(MacosTest, BothBundlesCarryTheVersion) {
  const std::string version = std::getenv("VERSION");
  std::istringstream bundles(std::getenv("BUNDLES"));
  int count = 0;
  for (std::string bundle; bundles >> bundle; ++count) {
    std::ifstream file(bundle + "/Contents/Info.plist");
    const std::string plist{std::istreambuf_iterator<char>(file), {}};
    EXPECT_NE(plist.find("<key>CFBundleShortVersionString</key><string>" + version + "</string>"),
              std::string::npos)
        << plist;
  }
  EXPECT_EQ(count, 2);
}

}  // namespace
