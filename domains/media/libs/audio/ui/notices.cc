#include "domains/media/libs/audio/ui/NoticeTexts.h"
#include "domains/media/libs/audio/ui/product.h"

namespace audio {
namespace {

juce::String Text(const unsigned char* data, size_t size) {
  return juce::String::fromUTF8(reinterpret_cast<const char*>(data), static_cast<int>(size)).trim();
}

}  // namespace

std::vector<Notice> Notices(const juce::String& ours) {
  namespace texts = NoticeTexts;
  std::vector<Notice> notices{
      {ours, {}, "Apache-2.0", Text(texts::data_LICENSE, texts::data_LICENSESize)},
      {"Inter", {}, "OFL-1.1", Text(texts::data_LICENSE_txt, texts::data_LICENSE_txtSize)},
  };
  // JUCE, and the libraries inside it.
  const auto juce = juce::JSON::parse(Text(texts::data_notices_json, texts::data_notices_jsonSize));
  if (const auto* each = juce.getArray())
    for (const auto& notice : *each)
      notices.push_back({notice["name"], notice["version"], notice["license"], notice["text"]});
  return notices;
}

}  // namespace audio
