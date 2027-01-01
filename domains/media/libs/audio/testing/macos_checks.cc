#include <gtest/gtest.h>
#include <unistd.h>

#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <sstream>
#include <string>
#include <vector>

namespace {

std::string Read(const std::string& path) {
  std::ifstream file(path, std::ios::binary);
  return {std::istreambuf_iterator<char>(file), {}};
}

// The VST3 and the Audio Unit, and a synth's app. Or an app alone.
std::vector<std::string> Bundles() {
  std::istringstream bundles(std::getenv("BUNDLES"));
  std::vector<std::string> all{std::istream_iterator<std::string>(bundles), {}};
  EXPECT_EQ(std::to_string(all.size()), std::getenv("COUNT"));
  return all;
}

std::string Executable(const std::string& bundle) {
  return bundle + "/Contents/MacOS/" + std::getenv("PRODUCT");
}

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
// the same version of it. An app has no such company.
TEST(MacosTest, SharedCodeStaysPrivate) {
  const std::vector<std::string> namespaces{"5audio", "4juce", std::getenv("NAMESPACE")};
  for (const auto& bundle : Bundles()) {
    if (bundle.ends_with(".app")) continue;
    const auto exports = Exports(Read(Executable(bundle)));
    EXPECT_FALSE(exports.empty()) << bundle;
    for (const auto& name : exports)
      for (const auto& space : namespaces) EXPECT_EQ(name.find(space), std::string::npos) << name;
  }
}

TEST(MacosTest, EveryBundleNeedsMacos26) {
  for (const auto& bundle : Bundles())
    EXPECT_EQ(MinimumMacos(Read(Executable(bundle))), "26.0") << bundle;
}

TEST(MacosTest, EveryBundleCarriesTheVersion) {
  const std::string version = std::getenv("VERSION");
  for (const auto& bundle : Bundles()) {
    const auto plist = Read(bundle + "/Contents/Info.plist");
    EXPECT_NE(plist.find("<key>CFBundleShortVersionString</key><string>" + version + "</string>"),
              std::string::npos)
        << plist;
  }
}

TEST(MacosTest, AnAppSaysWhatItIsAndWhereItRuns) {
  for (const auto& bundle : Bundles()) {
    if (!bundle.ends_with(".app")) continue;
    const auto plist = Read(bundle + "/Contents/Info.plist");
    for (const std::string entry :
         {"<key>LSApplicationCategoryType</key><string>public.app-category.music</string>",
          "<key>LSMinimumSystemVersion</key><string>26.0</string>"})
      EXPECT_NE(plist.find(entry), std::string::npos) << entry << " in " << plist;
  }
}

TEST(MacosTest, AnAppIsApartFromItsPlugIn) {
  const std::string id = std::string("<string>") + std::getenv("APP_ID") + "</string>";
  for (const auto& bundle : Bundles()) {
    if (!bundle.ends_with(".app")) continue;
    const auto plist = Read(bundle + "/Contents/Info.plist");
    EXPECT_NE(plist.find("<key>CFBundleIdentifier</key>" + id), std::string::npos) << plist;
    EXPECT_NE(plist.find("<key>CFBundleIconFile</key><string>icon</string>"), std::string::npos);
    EXPECT_EQ(Read(bundle + "/Contents/Resources/icon.icns").substr(0, 4), "icns");
    EXPECT_EQ(access(Executable(bundle).c_str(), X_OK), 0);
    // Without one, macOS ends an app that tries, rather than asking.
    EXPECT_EQ(plist.find("NSMicrophoneUsageDescription"), std::string::npos) << plist;
  }
}

}  // namespace
