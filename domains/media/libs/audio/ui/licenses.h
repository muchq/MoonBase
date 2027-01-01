#ifndef DOMAINS_MEDIA_LIBS_AUDIO_UI_LICENSES_H
#define DOMAINS_MEDIA_LIBS_AUDIO_UI_LICENSES_H

#include <memory>
#include <vector>

#include "domains/media/libs/audio/ui/product.h"
#include "domains/media/libs/audio/ui/reader.h"
#include "domains/media/libs/audio/ui/sheet.h"

namespace audio {

// The terms of everything in a plug-in or an app, one at a time from a list.
class Licenses final : public Sheet {
 public:
  // `notices` are as from Notices.
  Licenses(look::Backdrop& backdrop, Sketch mark, std::vector<Notice> notices = Notices());
  ~Licenses() override;

  juce::Rectangle<int> name_area() const { return name_; }

 private:
  class Row;

  void Arrange(juce::Rectangle<int> area, look::Backdrop::Layout& layout) override;
  void DrawWords(juce::Graphics& g) override;
  void Pick(const Notice& notice);

  const Sketch mark_;
  const std::vector<Notice> notices_;
  std::vector<std::unique_ptr<Row>> rows_;
  juce::Component list_;
  juce::Viewport view_;
  Reader terms_;
  juce::Rectangle<int> name_;
};

}  // namespace audio

#endif
