#ifndef DOMAINS_MEDIA_APPS_MAGPIE_TESTING_H
#define DOMAINS_MEDIA_APPS_MAGPIE_TESTING_H

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

// Sound files, made up.
namespace magpie::testing {

using Bytes = std::vector<std::uint8_t>;

inline void Put(Bytes& to, std::uint64_t value, size_t bytes, bool big) {
  for (size_t i = 0; i < bytes; ++i)
    to.push_back(static_cast<std::uint8_t>(value >> (8 * (big ? bytes - 1 - i : i))));
}
inline void Put(Bytes& to, const std::string& text) {
  to.insert(to.end(), text.begin(), text.end());
}
inline void PutChunk(Bytes& to, const std::string& id, const Bytes& body, bool big) {
  Put(to, id);
  Put(to, body.size(), 4, big);
  to.insert(to.end(), body.begin(), body.end());
  if (body.size() % 2 == 1) to.push_back(0);
}

struct Format {
  int channels = 1;
  int rate = 48000;
  size_t bytes = 2;  // A sample.
  bool floats = false;
};

// Channels take turns.
inline Bytes Data(const std::vector<float>& samples, const Format& format, bool big, bool offset) {
  Bytes data;
  for (float sample : samples) {
    if (format.floats) {
      std::uint64_t bits = 0;
      if (format.bytes == 4) {
        std::memcpy(&bits, &sample, 4);
      } else {
        const double wide = sample;
        std::memcpy(&bits, &wide, 8);
      }
      Put(data, bits, format.bytes, big);
      continue;
    }
    const double scale = std::exp2(8.0 * static_cast<double>(format.bytes) - 1.0);
    const auto whole = static_cast<std::int64_t>(
        std::clamp(std::round(static_cast<double>(sample) * scale), -scale, scale - 1.0));
    Put(data, static_cast<std::uint64_t>(whole + (offset ? 128 : 0)), format.bytes, big);
  }
  return data;
}

inline Bytes Wav(const std::vector<float>& samples, const Format& format = {},
                 bool extensible = false) {
  const size_t frame = static_cast<size_t>(format.channels) * format.bytes;
  Bytes about;
  Put(about, extensible ? 0xfffe : format.floats ? 3 : 1, 2, false);
  Put(about, static_cast<std::uint64_t>(format.channels), 2, false);
  Put(about, static_cast<std::uint64_t>(format.rate), 4, false);
  Put(about, static_cast<std::uint64_t>(format.rate) * frame, 4, false);
  Put(about, frame, 2, false);
  Put(about, 8 * format.bytes, 2, false);
  if (extensible) {
    Put(about, 22, 2, false);
    Put(about, 8 * format.bytes, 2, false);
    Put(about, 3, 4, false);
    Put(about, format.floats ? 3 : 1, 2, false);
    about.resize(40);
  }
  Bytes body;
  Put(body, "WAVE");
  PutChunk(body, "LIST", Bytes(5, 'x'), false);  // Of no interest, and an odd length.
  PutChunk(body, "fmt ", about, false);
  PutChunk(body, "data", Data(samples, format, false, format.bytes == 1), false);
  Bytes file;
  PutChunk(file, "RIFF", body, false);
  return file;
}

// `kind` is that of an AIFC, or nothing for a plain AIFF.
inline Bytes Aiff(const std::vector<float>& samples, const Format& format = {},
                  const std::string& kind = "") {
  Bytes about;
  Put(about, static_cast<std::uint64_t>(format.channels), 2, true);
  Put(about, samples.size() / static_cast<size_t>(format.channels), 4, true);
  Put(about, 8 * format.bytes, 2, true);
  int exponent = 0;
  const double part = std::frexp(static_cast<double>(format.rate), &exponent);
  Put(about, static_cast<std::uint64_t>(exponent - 1 + 16383), 2, true);
  Put(about, static_cast<std::uint64_t>(std::ldexp(part, 64)), 8, true);
  if (!kind.empty()) {
    Put(about, kind);
    Put(about, 0, 2, true);
  }
  Bytes sound(8);
  const Bytes data = Data(samples, format, kind != "sowt", kind == "raw ");
  sound.insert(sound.end(), data.begin(), data.end());
  Bytes body;
  Put(body, kind.empty() ? "AIFF" : "AIFC");
  PutChunk(body, "SSND", sound, true);  // Either can come first.
  PutChunk(body, "COMM", about, true);
  Bytes file;
  PutChunk(file, "FORM", body, true);
  return file;
}

}  // namespace magpie::testing

#endif
