#ifndef DOMAINS_MEDIA_LIBS_AUDIO_TESTING_EDITOR_TEST_H
#define DOMAINS_MEDIA_LIBS_AUDIO_TESTING_EDITOR_TEST_H

#include <gtest/gtest.h>
#include <juce_audio_processors/juce_audio_processors.h>

#include <cstdlib>
#include <functional>
#include <memory>
#include <optional>
#include <stdexcept>
#include <utility>
#include <vector>

#include "domains/media/libs/audio/testing/contrast.h"
#include "domains/media/libs/audio/ui/controls.h"
#include "domains/media/libs/audio/ui/look.h"

namespace audio::testing {

// Records what a component asks to repaint, which one off screen drops.
struct RepaintRecorder final : juce::CachedComponentImage {
  using Areas = juce::RectangleList<int>;
  RepaintRecorder(juce::Rectangle<int> all, std::shared_ptr<Areas> areas)
      : all_(all), areas_(std::move(areas)) {}
  void paint(juce::Graphics&) override {}
  bool invalidateAll() override { return invalidate(all_); }
  bool invalidate(const juce::Rectangle<int>& area) override {
    areas_->add(area);
    return true;
  }
  void releaseResources() override {}
  const juce::Rectangle<int> all_;
  const std::shared_ptr<Areas> areas_;  // Closing the editor repaints after the test body ends.
};

// Opens the editor of the plug-in it is linked with.
class EditorTest : public ::testing::Test {
 protected:
  EditorTest() : plugin(createPluginFilter()), editor(plugin->createEditorAndMakeActive()) {}
  ~EditorTest() override { Close(); }

  // The order JUCE's format wrappers use.
  void Close() {
    if (editor != nullptr) plugin->editorBeingDeleted(editor.get());
    editor.reset();
  }

  juce::RangedAudioParameter& Parameter(const juce::String& id) {
    for (auto* parameter : plugin->getParameters()) {
      auto* ranged = dynamic_cast<juce::RangedAudioParameter*>(parameter);
      if (ranged != nullptr && ranged->getParameterID() == id) return *ranged;
    }
    throw std::runtime_error("no parameter " + id.toStdString());
  }

  // Everything below the editor, depth first.
  std::vector<juce::Component*> Descendants() const {
    std::vector<juce::Component*> all;
    const std::function<void(juce::Component&)> visit = [&](juce::Component& parent) {
      for (auto* child : parent.getChildren()) {
        all.push_back(child);
        visit(*child);
      }
    };
    visit(*editor);
    return all;
  }

  template <typename T = juce::Component>
  T& Find(const juce::String& id) const {
    for (auto* component : Descendants())
      if (auto* match = dynamic_cast<T*>(component);
          match != nullptr && component->getComponentID() == id)
        return *match;
    throw std::runtime_error("no component " + id.toStdString());
  }

  juce::Button& Choice(const juce::String& parameter, const juce::String& name) const {
    return Find<juce::Button>(parameter + " " + name);
  }

  const look::Theme& Theme() const { return look::ThemeOf(*editor); }
  juce::Colour ColourOf(const juce::String& source) const {
    return Find<SourceHandle>(source + " source").source().colour;
  }

  static std::vector<juce::PopupMenu::Item> Items(const juce::PopupMenu& menu) {
    std::vector<juce::PopupMenu::Item> items;
    for (juce::PopupMenu::MenuItemIterator each(menu); each.next();)
      items.push_back(each.getItem());
    return items;
  }

  // The parameters that have one.
  std::vector<juce::String> Dropdowns() const {
    std::vector<juce::String> ids;
    for (auto* component : Descendants())
      if (dynamic_cast<Dropdown*>(component) != nullptr) ids.push_back(component->getComponentID());
    return ids;
  }

  juce::Image Picture(juce::Component& component, float scale = 1.0f) const {
    return component.createComponentSnapshot(component.getLocalBounds(), false, scale);
  }

  // Pixels of about this colour, over any backdrop.
  static int Pixels(const juce::Image& image, juce::Colour colour) {
    const auto near = [](int a, int b) { return std::abs(a - b) <= 24; };
    int count = 0;
    for (int y = 0; y < image.getHeight(); ++y)
      for (int x = 0; x < image.getWidth(); ++x) {
        const auto pixel = image.getPixelAt(x, y);
        count += pixel.getAlpha() > 200 && near(pixel.getRed(), colour.getRed()) &&
                 near(pixel.getGreen(), colour.getGreen()) &&
                 near(pixel.getBlue(), colour.getBlue());
      }
    return count;
  }

  // Pieces of a picture with clear space between them.
  static int Pieces(const juce::Image& image) {
    std::vector<juce::Point<int>> left;
    juce::Image seen(juce::Image::SingleChannel, image.getWidth(), image.getHeight(), true);
    const auto visit = [&](juce::Point<int> at) {
      if (!image.getBounds().contains(at) || image.getPixelAt(at.x, at.y).getAlpha() < 16 ||
          seen.getPixelAt(at.x, at.y).getAlpha() != 0)
        return false;
      seen.setPixelAt(at.x, at.y, juce::Colours::white);
      left.push_back(at);
      return true;
    };
    int count = 0;
    for (int y = 0; y < image.getHeight(); ++y)
      for (int x = 0; x < image.getWidth(); ++x) {
        count += visit({x, y});
        while (!left.empty()) {
          const auto at = left.back();
          left.pop_back();
          for (const auto step : {juce::Point(1, 0), {-1, 0}, {0, 1}, {0, -1}}) visit(at + step);
        }
      }
    return count;
  }

  // The left button at a point of `component`.
  static juce::MouseEvent Mouse(juce::Component& component, juce::Point<float> at) {
    const auto now = juce::Time::getCurrentTime();
    return {juce::Desktop::getInstance().getMainMouseSource(),
            at,
            juce::ModifierKeys::leftButtonModifier,
            0.0f,
            0.0f,
            0.0f,
            0.0f,
            0.0f,
            &component,
            &component,
            now,
            at,
            now,
            1,
            false};
  }

  // Drags a source by its handle and lets go over the middle of `target`.
  void DragSource(const juce::String& source, juce::Component& target) {
    auto& handle = Find(source + " source");
    const auto end =
        Mouse(handle, handle.getLocalPoint(&target, target.getLocalBounds().getCentre()).toFloat());
    handle.mouseDown(Mouse(handle, {4.0f, 4.0f}));
    handle.mouseDrag(end);
    handle.mouseUp(end);
    handle.mouseExit(end);  // JUCE holds this back until the button is up.
  }

  float Value(const juce::String& id) {
    auto& parameter = Parameter(id);
    return parameter.convertFrom0to1(parameter.getValue());
  }

  static bool Same(const juce::Image& a, const juce::Image& b) {
    for (int y = 0; y < a.getHeight(); ++y)
      for (int x = 0; x < a.getWidth(); ++x)
        if (a.getPixelAt(x, y) != b.getPixelAt(x, y)) return false;
    return a.getBounds() == b.getBounds();
  }

  juce::ScopedJuceInitialiser_GUI juce_;
  std::unique_ptr<juce::AudioProcessor> plugin;
  std::unique_ptr<juce::AudioProcessorEditor> editor;
};

// Drawing the pictures is most of what opening an editor costs, and sanitizers
// make it slow. One left open keeps them from one test to the next.
class KeepsThePictures : public ::testing::Environment {
 public:
  void SetUp() override {
    juce_.emplace();
    plugin_.reset(createPluginFilter());
    editor_.reset(plugin_->createEditorAndMakeActive());
  }
  void TearDown() override {
    plugin_->editorBeingDeleted(editor_.get());
    editor_.reset();
    plugin_.reset();
    juce_.reset();
  }

 private:
  std::optional<juce::ScopedJuceInitialiser_GUI> juce_;
  std::unique_ptr<juce::AudioProcessor> plugin_;
  std::unique_ptr<juce::AudioProcessorEditor> editor_;
};
inline const auto* const kKeepsThePictures =
    ::testing::AddGlobalTestEnvironment(new KeepsThePictures);

}  // namespace audio::testing

#endif
