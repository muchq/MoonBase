#ifndef DOMAINS_MEDIA_LIBS_AUDIO_UI_EDITOR_H
#define DOMAINS_MEDIA_LIBS_AUDIO_UI_EDITOR_H

#include <juce_audio_processors/juce_audio_processors.h>

#include <functional>
#include <initializer_list>
#include <memory>
#include <type_traits>
#include <vector>

#include "domains/media/libs/audio/presets/presets.h"
#include "domains/media/libs/audio/ui/about.h"
#include "domains/media/libs/audio/ui/backdrop.h"
#include "domains/media/libs/audio/ui/brand.h"
#include "domains/media/libs/audio/ui/controls.h"
#include "domains/media/libs/audio/ui/licenses.h"
#include "domains/media/libs/audio/ui/look.h"
#include "domains/media/libs/audio/ui/poster.h"
#include "domains/media/libs/audio/ui/preset_bar.h"

namespace audio {

// What the About of this one says, with what changed in each version.
Subject ThisPlugin(const juce::AudioProcessor& plugin);

// A plug-in's window: its name beside the preset bar, a picture of the sound, rows of cards, and
// a line that says what the mouse is over. A plug-in supplies the picture and
// adds its rows, all in its constructor, then calls Finish.
class Editor : public juce::AudioProcessorEditor {
 public:
  ~Editor() override;

  void paint(juce::Graphics& g) final;
  void resized() final;

  // About the plug-in itself, rather than its sound.
  juce::PopupMenu More();

  look::Backdrop& backdrop() const { return backdrop_; }
  const Sketch& mark() const { return mark_; }
  // Covers it with a page. `closed` is for when that is put away.
  void Open(Sheet& page, std::function<void()> closed = [] {});

 protected:
  // What this refers to must outlive the editor.
  struct Setup {
    juce::AudioProcessorValueTreeState& state;
    Presets& presets;
    look::Backdrop& backdrop;
    int window_height;
    juce::String invitation = {};  // What the picture offers the mouse, if anything.
    std::vector<SourceView> sources;
    std::vector<RouteView> routes;
    Sketch mark = Phases({kCrescent});  // Beside the name.
    Poster poster = {};                 // On its About, or its mark is.
  };
  explicit Editor(Setup setup);

  using Controls = std::vector<std::unique_ptr<Control>>;
  Controls Knobs(std::initializer_list<const char*> ids, int width = kColumn);
  std::unique_ptr<Control> Drop(const char* id, int width, std::vector<Sketch> sketches);
  std::unique_ptr<Control> Pick(const char* id, int button_width, std::vector<Sketch> sketches);
  // An LFO's shape, note length and rate, which only counts without a note length. And
  // for one that can, when it runs.
  Controls Swings(const char* shape, const char* sync, const char* rate, const char* run = nullptr);
  // How many copies an oscillator has and how far apart, which only counts for more than one.
  Controls Copies(const char* unison, const char* detune);
  // One made by Knobs.
  Knob& KnobFor(const char* id);

  // Several of the above in a row.
  template <typename... Parts>
  static Controls Together(Parts... parts) {
    Controls all;
    const auto add = [&](auto& part) {
      if constexpr (std::is_same_v<std::remove_cvref_t<decltype(part)>, Controls>) {
        for (auto& each : part) all.push_back(std::move(each));
      } else {
        all.push_back(std::move(part));
      }
    };
    (add(parts), ...);
    return all;
  }

  static std::unique_ptr<Section> Titled(const juce::String& title, Controls controls);
  // Under the handle of the source they shape.
  std::unique_ptr<Section> Moving(size_t source, Controls controls);
  // Of sources with nothing to shape: what the player's hands do, say.
  std::unique_ptr<Section> Handles(const juce::String& title,
                                   std::initializer_list<size_t> sources);

  static std::unique_ptr<Section> Across(int columns, std::unique_ptr<Section> section) {
    section->span = columns;
    return section;
  }
  // Lays the sections out from the left, below what is there. If every row covers as
  // many columns, Finish lines them up.
  template <typename... Sections>
  void AddRow(Sections... sections) {
    std::vector<std::unique_ptr<Section>> row;
    (row.push_back(std::move(sections)), ...);
    Add(std::move(row));
  }

  // A row of its own that shows one of these at a time, the first to begin with. The
  // first must be as wide as any.
  void AddPages(std::vector<std::unique_ptr<Section>> pages);
  void ShowPage(size_t page);

  // The delay and reverb of fx.h, last of all, in a row that folds away under a bar. Of its four
  // columns the delay has two, or as many as you say, for the gap to line up with one above.
  void AddFx(int delay_columns = 2);

  // As a source is dragged over the window, before it is offered to the knobs.
  virtual void DraggedOver(juce::Point<int>) {}

  // Says what the mouse is over, or with nothing to say, how to begin.
  void Hint(const juce::String& text);
  void Note(const juce::String& text);

  // Sets where everything goes, and shows `window`, the picture, which must outlive this.
  void Finish(juce::Component& window);

 private:
  std::unique_ptr<SourceHandle> HandleFor(size_t source);
  using Row = std::vector<std::unique_ptr<Section>>;
  void Add(Row row);
  void OpenFx(bool open);
  bool Shut() const { return fold_ != nullptr && !fold_->getToggleState(); }
  // With its last row open or shut, if there is a bar to shut it.
  int Height(bool open) const;
  // Below what is there, with its knobs in the next colour.
  void Show(Section& section);
  // The light from under what is lit, on the panel round it.
  void DrawLights(juce::Graphics& g);
  void ShowAbout();
  void ShowLicenses(std::function<void()> closed = [] {});

  juce::AudioProcessorValueTreeState& state_;
  Presets& kept_;
  look::Backdrop& backdrop_;
  juce::Component* window_ = nullptr;
  const int window_height_;
  const juce::String invitation_;
  const std::vector<SourceView> sources_;
  const std::vector<RouteView> routes_;
  const Sketch mark_;
  const Poster poster_;
  look::LookAndFeel look_;
  juce::Image panel_;
  juce::SharedResourcePointer<look::Parts> parts_;
  Brand brand_;
  PresetBar presets_;
  Key more_;
  // Made when they are first wanted.
  std::unique_ptr<About> about_;
  std::unique_ptr<Licenses> licenses_;
  juce::Label hint_;
  std::unique_ptr<juce::Label> note_;  // Over the picture, under the preset's name.
  std::vector<Knob*> knobs_;
  std::vector<std::unique_ptr<juce::ParameterAttachment>> grays_;  // Knobs that nothing uses.
  std::unique_ptr<juce::ParameterAttachment> unison_;
  std::vector<Row> rows_;
  Row more_pages_;  // Under the only section of row `paged_`.
  size_t paged_ = 0;
  size_t titled_ = 0;  // Sections with knobs and no source.
  int bottom_;         // Below the last row.
  // The bar over the last row, which it opens. Null without one.
  std::unique_ptr<Fold> fold_;
};

// The routes in a table, as an editor shows them. `in_octaves` says which have
// depths in octaves.
template <const auto& kRoutes>
std::vector<RouteView> ViewsOf(auto in_octaves) {
  std::vector<RouteView> views;
  for (const auto& route : kRoutes)
    views.push_back({route.id,
                     route.name,
                     in_octaves(route),
                     {route.ids.begin(), route.ids.end()},
                     {route.starts.begin(), route.starts.end()}});
  return views;
}

}  // namespace audio

#endif
