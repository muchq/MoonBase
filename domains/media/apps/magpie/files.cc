#include "domains/media/apps/magpie/files.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <string_view>
#include <utility>

namespace magpie {
namespace {

using Bytes = std::span<const std::uint8_t>;

// A number up to 8 bytes long, or 0 past the end.
std::uint64_t Number(Bytes from, size_t at, size_t bytes, bool big) {
  if (at > from.size() || from.size() - at < bytes) return 0;
  std::uint64_t value = 0;
  for (size_t i = 0; i < bytes; ++i)
    value |= std::uint64_t{from[at + i]} << (8 * (big ? bytes - 1 - i : i));
  return value;
}

bool Says(Bytes from, size_t at, std::string_view text) {
  return from.size() >= at + text.size() && std::ranges::equal(from.subspan(at, text.size()), text);
}

// The first chunk of that name, as much of it as is there.
Bytes Chunk(Bytes file, std::string_view name, bool big) {
  for (size_t at = 12; at + 8 <= file.size();) {
    const Bytes rest = file.subspan(at + 8);
    const size_t size = Number(file, at + 4, 4, big);
    if (Says(file, at, name)) {
      // Lengths are often written last, so without any it goes on to the end.
      const bool begun = size == 0 && Number(file, 4, 4, big) <= at;
      return begun ? rest : rest.first(std::min(size, rest.size()));
    }
    at += 8 + size + size % 2;
  }
  return {};
}

struct Layout {
  Bytes data{};
  size_t channels = 0;
  size_t bytes = 0;  // A sample.
  double rate = 0.0;
  bool compressed = false, floats = false, big = false, offset = false;
};

Layout WavLayout(Bytes file) {
  const Bytes about = Chunk(file, "fmt ", false);
  Layout layout{.data = Chunk(file, "data", false),
                .channels = Number(about, 2, 2, false),
                .rate = static_cast<double>(Number(about, 4, 4, false))};
  auto kind = Number(about, 0, 2, false);
  if (kind == 0xfffe) kind = Number(about, 24, 2, false);  // The rest of it says.
  layout.compressed = kind != 1 && kind != 3;
  layout.floats = kind == 3;
  // Of its container, which its bits may not fill.
  if (layout.channels > 0) layout.bytes = Number(about, 12, 2, false) / layout.channels;
  layout.offset = layout.bytes == 1;
  return layout;
}

Layout AiffLayout(Bytes file) {
  const Bytes about = Chunk(file, "COMM", true), sound = Chunk(file, "SSND", true);
  // It has 80 bits.
  const double part = static_cast<double>(Number(about, 10, 8, true));
  const int exponent = static_cast<int>(Number(about, 8, 2, true)) - 16383 - 63;
  Layout layout{.channels = Number(about, 0, 2, true),
                .bytes = (Number(about, 6, 2, true) + 7) / 8,
                .rate = std::ldexp(part, exponent),
                .big = true};
  const size_t start = 8 + Number(sound, 0, 4, true);
  if (start < sound.size()) layout.data = sound.subspan(start);
  if (Says(file, 8, "AIFF")) return layout;
  const auto is = [&](std::string_view kind) { return Says(about, 18, kind); };
  layout.big = !is("sowt");
  layout.offset = is("raw ");
  layout.floats = is("fl32") || is("FL32") || is("fl64") || is("FL64");
  layout.compressed = std::ranges::none_of(
      std::array{"NONE", "twos", "sowt", "raw ", "in24", "in32", "fl32", "FL32", "fl64", "FL64"},
      is);
  return layout;
}

float Sample(const Layout& layout, size_t at) {
  const std::uint64_t bits = Number(layout.data, at, layout.bytes, layout.big);
  if (layout.floats)
    return layout.bytes == 4 ? std::bit_cast<float>(static_cast<std::uint32_t>(bits))
                             : static_cast<float>(std::bit_cast<double>(bits));
  // To the top of the word, and so with its sign.
  auto word = static_cast<std::uint32_t>(bits) << (32 - 8 * layout.bytes);
  if (layout.offset) word ^= 0x80000000u;
  return static_cast<float>(static_cast<std::int32_t>(word)) / 2147483648.0f;
}

}  // namespace

Decoded Decode(Bytes file) {
  const auto refuse = [](const char* why) { return Decoded{{}, why}; };
  if (file.size() > kLargestFile) return refuse("That file is over 32 MB");
  const bool wav = Says(file, 0, "RIFF") && Says(file, 8, "WAVE");
  const bool aiff = Says(file, 0, "FORM") && (Says(file, 8, "AIFF") || Says(file, 8, "AIFC"));
  if (!wav && !aiff) return refuse("That isn't a WAV or AIFF file");
  const Layout layout = wav ? WavLayout(file) : AiffLayout(file);
  if (layout.compressed) return refuse("That file is compressed, which Magpie can't read");
  if (layout.channels == 0 || !(layout.rate >= 1000.0 && layout.rate <= 384000.0) ||
      (layout.floats ? layout.bytes != 4 && layout.bytes != 8
                     : layout.bytes < 1 || layout.bytes > 4))
    return refuse("That file is damaged");
  const size_t frame = layout.channels * layout.bytes;
  const size_t length = layout.data.size() / frame;
  if (length == 0) return refuse("There is no sound in that file");
  if (static_cast<double>(length) > kLongest * layout.rate)
    return refuse("That is over a minute long");
  Samples samples{.left = std::vector<float>(length), .rate = static_cast<float>(layout.rate)};
  if (layout.channels > 1) samples.right.resize(length);
  for (size_t i = 0; i < length; ++i) {
    samples.left[i] = Sample(layout, i * frame);
    if (layout.channels > 1) samples.right[i] = Sample(layout, i * frame + layout.bytes);
  }
  return {std::move(samples), {}};
}

}  // namespace magpie
