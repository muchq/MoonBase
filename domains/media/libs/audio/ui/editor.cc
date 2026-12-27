#include "domains/media/libs/audio/ui/editor.h"

#include <algorithm>
#include <utility>

namespace audio {
namespace {

using look::kGrid;

constexpr int kMargin = 2 * kGrid;
constexpr int kWindowTop = kGrid + PresetBar::kHeight + kGrid;

std::vector<SourceView> Numbered(std::vector<SourceView> sources) {
  for (size_t i = 0; i < sources.size(); ++i) sources[i].index = i;
  return sources;
}

}  // namespace

Editor::Editor(Setup setup)
    : AudioProcessorEditor(setup.state.processor),
      state_(setup.state),
      backdrop_(setup.backdrop),
      window_height_(setup.window_height),
      sources_(Numbered(std::move(setup.sources))),
      routes_(std::move(setup.routes)),
      presets_(setup.presets),
      bottom_(kWindowTop + window_height_ + kMargin) {
  setLookAndFeel(&look_);
  addAndMakeVisible(presets_);
  presets_.on_hint = [this](const juce::String& text) { Hint(text); };
  hint_.setComponentID("hint");
  hint_.setFont(look::Type());
  hint_.setColour(juce::Label::textColourId, look::kInk);
  hint_.setJustificationType(juce::Justification::centred);
  hint_.setInterceptsMouseClicks(false, false);
  addAndMakeVisible(hint_);
  Hint({});
}

Editor::~Editor() { setLookAndFeel(nullptr); }

void Editor::paint(juce::Graphics& g) { g.drawImage(panel_, getLocalBounds().toFloat()); }

void Editor::resized() {
  presets_.setTopLeftPosition((getWidth() - presets_.getWidth()) / 2 / kGrid * kGrid, kGrid);
  window_->setBounds(kMargin, kWindowTop, getWidth() - 2 * kMargin, window_height_);
  hint_.setBounds(
      getLocalBounds().withTrimmedBottom(kGrid).removeFromBottom(kTextRow).reduced(kMargin, 0));
  look::Backdrop::Layout layout{getLocalBounds(), window_->getBounds(), {}};
  for (const auto& row : rows_)
    for (const auto& section : row) layout.cards.push_back(section->getBounds());
  panel_ = backdrop_.Panel(layout);
}

Editor::Controls Editor::Knobs(std::initializer_list<const char*> ids) {
  Controls controls;
  for (const char* id : ids) {
    const auto route = std::find_if(routes_.begin(), routes_.end(),
                                    [&](const RouteView& r) { return r.id == id; });
    auto knob =
        std::make_unique<Knob>(state_, id, sources_, route == routes_.end() ? nullptr : &*route);
    knob->on_hint = [this](const juce::String& text) { Hint(text); };
    knobs_.push_back(knob.get());
    controls.push_back(std::move(knob));
  }
  return controls;
}

std::unique_ptr<Control> Editor::Pick(const char* id, int button_width,
                                      std::vector<Sketch> sketches) {
  return std::make_unique<Picker>(*state_.getParameter(id), button_width, std::move(sketches));
}

std::unique_ptr<Control> Editor::Drop(const char* id, int width, std::vector<Sketch> sketches) {
  return std::make_unique<Dropdown>(*state_.getParameter(id), width, std::move(sketches));
}

Knob& Editor::KnobFor(const char* id) {
  return **std::find_if(knobs_.begin(), knobs_.end(),
                        [&](const Knob* knob) { return knob->id() == id; });
}

std::unique_ptr<Section> Editor::Titled(const juce::String& title, Controls controls) {
  return std::make_unique<Section>(title, nullptr, std::move(controls));
}

std::unique_ptr<Section> Editor::Moving(size_t source, Controls controls) {
  auto handle = std::make_unique<SourceHandle>(sources_[source]);
  handle->on_drag = [this](const SourceView& from, const juce::MouseEvent& event, bool dropped) {
    const auto at = event.getEventRelativeTo(this).getPosition();
    for (Knob* knob : knobs_) {
      if (!knob->routable()) continue;
      const bool over = getLocalArea(knob, knob->getLocalBounds()).contains(at);
      knob->Offer(dropped ? nullptr : &from, over);
      if (over && dropped) knob->Connect(from);
    }
  };
  handle->on_hover = [this](const SourceView& from, bool over) {
    for (Knob* knob : knobs_)
      if (knob->routable()) knob->Offer(over ? &from : nullptr);
    const auto invitation = "Drag " + from.name + " onto a lit knob";
    if (over) {
      Hint(invitation);
    } else if (hint_.getText() == invitation) {  // A drop has put up its own.
      Hint({});
    }
  };
  return std::make_unique<Section>(sources_[source].name, std::move(handle), std::move(controls));
}

void Editor::Add(std::vector<std::unique_ptr<Section>> row) {
  int x = kMargin;
  for (auto& section : row) {
    addAndMakeVisible(*section);
    section->setTopLeftPosition(x, bottom_);
    x += section->getWidth() + kMargin;
  }
  rows_.push_back(std::move(row));
  right_ = std::max(right_, x);
  bottom_ += kSectionHeight + kMargin;
}

void Editor::Finish(juce::Component& window) {
  window_ = &window;
  addAndMakeVisible(window);
  const int width = std::max(right_, presets_.getWidth() + 2 * kMargin);
  for (const auto& row : rows_) {
    int controls = 0;
    for (const auto& section : row) controls += section->controls();
    const int spare = (width - kMargin - row.back()->getRight()) / kGrid;
    int x = kMargin;
    int before = 0;
    for (const auto& section : row) {
      std::vector<int> cells(static_cast<size_t>(section->controls()));
      for (int& each : cells) {
        each = spare * (before + 1) / controls - spare * before / controls;
        ++before;
      }
      section->Widen(cells);
      section->setTopLeftPosition(x, section->getY());
      x = section->getRight() + kMargin;
    }
  }
  setSize(width, bottom_ - kMargin + kGrid + kTextRow + kGrid);
}

void Editor::Hint(const juce::String& text) {
  juce::StringArray names;
  for (const auto& source : sources_) names.add(source.name);
  const auto rest = names.isEmpty() ? juce::String()
                                    : "Drag " + names.joinIntoString(", ", 0, names.size() - 1) +
                                          (names.size() > 1 ? " or " : "") +
                                          names[names.size() - 1] + " onto a knob to move it";
  hint_.setText(text.isNotEmpty() ? text : rest, juce::dontSendNotification);
}

}  // namespace audio
