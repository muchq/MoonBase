#include "domains/media/libs/audio/ui/editor.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <span>
#include <utility>

#include "domains/media/libs/audio/dsp/copies.h"
#include "domains/media/libs/audio/dsp/song.h"
#include "domains/media/libs/audio/plugin/fx_ids.h"
#include "domains/media/libs/audio/ui/product.h"

namespace audio {
namespace {

using look::kGrid;

constexpr int kMargin = 2 * kGrid;
constexpr int kWindowTop = kGrid + PresetBar::kHeight + kGrid;
constexpr int kMore = 5 * kGrid;

void DrawDots(juce::Graphics& g, juce::Rectangle<int> area) {
  for (const float x : {-7.0f, 0.0f, 7.0f})
    g.fillEllipse(
        juce::Rectangle(4.0f, 4.0f).withCentre(area.toFloat().getCentre().translated(x, 0.0f)));
}

// Words on a plate just big enough for them.
class Plate final : public juce::Label {
 public:
  explicit Plate(const look::Theme& theme) : theme_(theme) {
    setFont(look::Type());
    setColour(textColourId, theme.ink);
    setJustificationType(juce::Justification::centred);
    setInterceptsMouseClicks(false, false);
    Say({}, 0);
  }

  // A line too long for `most` is cut short.
  void Say(const juce::String& text, int most) {
    setText(text, juce::dontSendNotification);
    const auto lines = juce::StringArray::fromLines(text);
    float width = 0.0f;
    for (const auto& line : lines)
      width = std::max(width, juce::GlyphArrangement::getStringWidth(getFont(), line));
    const int cells = static_cast<int>(std::ceil(width / static_cast<float>(kGrid))) + 4;
    setSize(std::clamp(cells * kGrid, 4 * kGrid, std::max(4 * kGrid, most / kGrid * kGrid)),
            lines.size() * kTextRow + kGrid);
  }

  void paint(juce::Graphics& g) override {
    g.setColour(theme_.menu);
    g.fillRoundedRectangle(getLocalBounds().toFloat(), 6.0f);
    Label::paint(g);
  }

 private:
  const look::Theme& theme_;
};

std::vector<SourceView> Numbered(std::vector<SourceView> sources) {
  for (size_t i = 0; i < sources.size(); ++i) sources[i].index = i;
  return sources;
}

juce::String FormatOf(const juce::AudioProcessor& plugin) {
  using Processor = juce::AudioProcessor;
  if (plugin.wrapperType == Processor::wrapperType_Undefined) return {};
  if (plugin.wrapperType == Processor::wrapperType_AudioUnit) return " Audio Unit";
  if (plugin.wrapperType == Processor::wrapperType_Standalone) return " app";
  return " " + juce::String(Processor::getWrapperTypeDescription(plugin.wrapperType));
}

}  // namespace

Editor::Editor(Setup setup)
    : AudioProcessorEditor(setup.state.processor),
      state_(setup.state),
      kept_(setup.presets),
      backdrop_(setup.backdrop),
      window_height_(setup.window_height),
      invitation_(setup.invitation),
      sources_(Numbered(std::move(setup.sources))),
      routes_(std::move(setup.routes)),
      mark_(setup.mark),
      poster_(setup.poster.draw ? std::move(setup.poster)
                                : MarkPoster(mark_, backdrop_.theme().ink)),
      look_(backdrop_.theme()),
      brand_(setup.state.processor.getName(), mark_),
      presets_(setup.presets),
      more_("more", "More", DrawDots, [this] { OpenMenu(More(), more_); }),
      note_(std::make_unique<Plate>(look_.theme())),
      bottom_(kWindowTop + window_height_ + kMargin) {
  setLookAndFeel(&look_);
  addAndMakeVisible(brand_);
  addAndMakeVisible(presets_);
  addAndMakeVisible(more_);
  presets_.on_hint = [this](const juce::String& text) { Hint(text); };
  hint_.setComponentID("hint");
  hint_.setFont(look::Type());
  hint_.setColour(juce::Label::textColourId, look_.theme().ink);
  hint_.setJustificationType(juce::Justification::centred);
  hint_.setInterceptsMouseClicks(false, false);
  addAndMakeVisible(hint_);
  Hint({});
  presets_.on_note = [this](const juce::String& text) { Note(text); };
  note_->setComponentID("preset note");
  addChildComponent(*note_);
}

Editor::~Editor() { setLookAndFeel(nullptr); }

Subject ThisPlugin(const juce::AudioProcessor& plugin) {
  const auto product = ThisProduct();
  return {plugin.getName(), "Version " + product.version + FormatOf(plugin) + " by muchq",
          // Without the name over it, which is on the poster.
          product.changes.fromFirstOccurrenceOf("\n", false, false)};
}

juce::PopupMenu Editor::More() {
  juce::PopupMenu menu;
  // JUCE runs an action a moment after the click, when the editor may be gone.
  const auto later = [self = SafePointer<Editor>(this)](auto show) {
    return [=] {
      if (self != nullptr) show(*self);
    };
  };
  menu.addItem("About " + processor.getName(), later([](Editor& editor) { editor.ShowAbout(); }));
  menu.addItem("Licenses", later([](Editor& editor) { editor.ShowLicenses(); }));
  return menu;
}

void Editor::ShowAbout() {
  if (about_ == nullptr)
    about_ = std::make_unique<About>(
        ThisPlugin(processor), backdrop_, poster_,
        [this] {
          about_->Close();
          ShowLicenses([this] { ShowAbout(); });
        },
        [](const juce::URL& url) { url.launchInDefaultBrowser(); });
  Open(*about_);
}

void Editor::ShowLicenses(std::function<void()> closed) {
  if (licenses_ == nullptr) licenses_ = std::make_unique<Licenses>(backdrop_, mark_);
  Open(*licenses_, std::move(closed));
}

void Editor::Open(Sheet& page, std::function<void()> closed) {
  // Under a page, its scene would have the page drawn again whenever it moved. Only its painting
  // stops: a meter has to go on, or it would come back to a peak from long ago.
  page.on_open = [this, closed = std::move(closed)](bool open) {
    window_->setVisible(!open);
    if (!open) closed();
  };
  page.Show(*this);
}

void Editor::paint(juce::Graphics& g) {
  g.drawImage(panel_, getLocalBounds().toFloat());
  if (!look_.theme().glow.isTransparent()) DrawLights(g);
}

void Editor::DrawLights(juce::Graphics& g) {
  const auto light = [&](juce::Rectangle<int> area, float corner, juce::Colour colour) {
    look::Place(g, parts_->Glow(area.getWidth(), area.getHeight(), corner, colour),
                area.expanded(look::kSpill));
  };
  const std::function<void(juce::Component&)> visit = [&](juce::Component& parent) {
    for (auto* child : parent.getChildren()) {
      if (!child->isVisible()) continue;
      const auto area = getLocalArea(&parent, child->getBounds());
      const float round = static_cast<float>(area.getHeight()) / 2.0f;
      if (const auto* dial = dynamic_cast<look::Dial*>(child)) {
        if (dial->in_use) light(area, round, dial->cap);
      } else if (const auto* handle = dynamic_cast<SourceHandle*>(child)) {
        light(area.reduced(2, 0).withTrimmedBottom(4), round, handle->source().colour);
      } else if (dynamic_cast<Key*>(child) != nullptr) {
        light(look::KeyTop(area), 6.0f, look_.theme().glow);
      } else {
        visit(*child);
      }
    }
  };
  visit(*this);
}

void Editor::resized() {
  brand_.setTopLeftPosition(kMargin, kGrid);
  // In the middle, if the name leaves room.
  presets_.setTopLeftPosition(
      std::max((getWidth() - presets_.getWidth()) / 2 / kGrid * kGrid, brand_.getRight() + kGrid),
      kGrid);
  more_.setBounds(presets_.getRight(), kGrid, kMore, PresetBar::kHeight);
  window_->setBounds(kMargin, kWindowTop, getWidth() - 2 * kMargin, window_height_);
  hint_.setBounds(
      getLocalBounds().withTrimmedBottom(kGrid).removeFromBottom(kTextRow).reduced(kMargin, 0));
  look::Backdrop::Layout layout{
      getLocalBounds(), window_->getBounds(), {}, more_.getBounds().getUnion(brand_.getBounds())};
  for (const auto& row : rows_)
    for (const auto& section : row)
      if (!Shut() || &row != &rows_.back()) layout.cards.push_back(section->getBounds());
  if (fold_ != nullptr) {
    layout.cards.push_back(fold_->getBounds());
    layout.tallest = Height(true);
  }
  panel_ = backdrop_.Panel(layout);
}

Editor::Controls Editor::Knobs(std::initializer_list<const char*> ids, int width) {
  Controls controls;
  for (const char* id : ids) {
    const auto route = std::find_if(routes_.begin(), routes_.end(),
                                    [&](const RouteView& r) { return r.id == id; });
    auto knob =
        std::make_unique<Knob>(state_, id, sources_, route == routes_.end() ? nullptr : &*route);
    knob->on_hint = [this](const juce::String& text) { Hint(text); };
    jassert(!knob->routable() || width >= kColumn);
    knob->setSize(width, knob->getHeight());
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

namespace {

std::vector<Sketch> Labels(std::span<const NoteLength> notes) {
  std::vector<Sketch> labels;
  for (const auto& note : notes) labels.push_back(Words(note.label));
  return labels;
}

}  // namespace

Editor::Controls Editor::Swings(const char* shape, const char* sync, const char* rate,
                                const char* run) {
  Controls controls = run == nullptr ? Knobs({rate}) : Knobs({rate}, kNarrow);
  if (run != nullptr) {
    std::vector<Sketch> runs;
    for (const char* name : kLfoRuns) runs.push_back(Words(name));
    controls.insert(controls.begin(), Drop(run, 9 * kGrid, std::move(runs)));
  }
  controls.insert(controls.begin(), Drop(sync, 10 * kGrid, Labels(kNoteLengths)));
  controls.insert(
      controls.begin(),
      Drop(shape, run == nullptr ? 14 * kGrid : 9 * kGrid,
           {Cycles(Wave::kTriangle, 0.5f), Cycles(Wave::kPulse, 0.5f), Cycles(Wave::kSaw, 0.5f),
            Cycles(Wave::kSaw, 0.5f, true), Steps(), Swinging(LfoShape::kSmooth),
            Swinging(LfoShape::kPerlin), Swinging(LfoShape::kWalk), Swinging(LfoShape::kCoin)}));
  auto& follows = grays_.emplace_back(std::make_unique<juce::ParameterAttachment>(
      *state_.getParameter(sync), [&knob = KnobFor(rate)](float length) {
        knob.SetUnused(juce::roundToInt(length) == 0 ? "" : "Synced");
      }));
  follows->sendInitialUpdate();
  return controls;
}

Editor::Controls Editor::Copies(const char* unison, const char* detune) {
  Controls controls = Knobs({detune});
  std::vector<Sketch> counts{Words("Off")};
  for (int copies = 2; copies <= kMostCopies; ++copies)
    counts.push_back(Words(juce::String(juce::CharPointer_UTF8("\u00d7")) + juce::String(copies)));
  controls.insert(controls.begin(), Drop(unison, Dropdown::kWidth, std::move(counts)));
  unison_ = std::make_unique<juce::ParameterAttachment>(
      *state_.getParameter(unison), [&knob = KnobFor(detune)](float choice) {
        knob.SetUnused(juce::roundToInt(choice) == 0 ? "Unison off" : "");
      });
  unison_->sendInitialUpdate();
  return controls;
}

Knob& Editor::KnobFor(const char* id) {
  return **std::find_if(knobs_.begin(), knobs_.end(),
                        [&](const Knob* knob) { return knob->id() == id; });
}

std::unique_ptr<Section> Editor::Titled(const juce::String& title, Controls controls) {
  return std::make_unique<Section>(title, nullptr, std::move(controls));
}

std::unique_ptr<SourceHandle> Editor::HandleFor(size_t source) {
  auto handle = std::make_unique<SourceHandle>(sources_[source]);
  handle->on_drag = [this](const SourceView& from, const juce::MouseEvent& event, bool dropped) {
    const auto at = event.getEventRelativeTo(this).getPosition();
    if (!dropped) DraggedOver(at);
    for (Knob* knob : knobs_) {
      if (!knob->routable()) continue;
      const bool shown = knob->getParentComponent()->isVisible();
      const bool over = shown && getLocalArea(knob, knob->getLocalBounds()).contains(at);
      knob->Offer(dropped || !shown ? nullptr : &from, over);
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
  return handle;
}

std::unique_ptr<Section> Editor::Moving(size_t source, Controls controls) {
  return std::make_unique<Section>(sources_[source].name, HandleFor(source), std::move(controls));
}

std::unique_ptr<Section> Editor::Handles(const juce::String& title,
                                         std::initializer_list<size_t> sources) {
  auto section = Titled(title, {});
  std::vector<std::unique_ptr<SourceHandle>> handles;
  for (const size_t source : sources) handles.push_back(HandleFor(source));
  section->AddHandles(std::move(handles));
  return section;
}

void Editor::Add(Row row) {
  for (auto& section : row) Show(*section);
  rows_.push_back(std::move(row));
  bottom_ += kSectionHeight + kMargin;
}

void Editor::Show(Section& section) {
  addAndMakeVisible(section);
  section.setTopLeftPosition(kMargin, bottom_);
  const auto& caps = look_.theme().caps;
  const auto& inside = section.getChildren();
  if (caps.empty() || std::ranges::none_of(inside, [](const juce::Component* child) {
        return dynamic_cast<const Knob*>(child) != nullptr;
      }))
    return;
  const auto cap = section.handle() != nullptr ? section.handle()->source().colour
                                               : caps[titled_++ % caps.size()];
  for (auto* child : inside)
    if (auto* const knob = dynamic_cast<Knob*>(child)) knob->SetCap(cap);
}

void Editor::AddPages(std::vector<std::unique_ptr<Section>> pages) {
  for (auto& page : pages) Show(*page);
  paged_ = rows_.size();
  Row first;
  first.push_back(std::move(pages.front()));
  pages.erase(pages.begin());
  more_pages_ = std::move(pages);
  rows_.push_back(std::move(first));
  bottom_ += kSectionHeight + kMargin;
  ShowPage(0);
}

void Editor::ShowPage(size_t page) {
  rows_[paged_].front()->setVisible(page == 0);
  for (size_t i = 0; i < more_pages_.size(); ++i) more_pages_[i]->setVisible(page == i + 1);
}

void Editor::AddFx(int delay_columns) {
  const auto toggle = [&](const char* id, int width = Picker::kNumber) {
    return Pick(id, width, {Words("Off"), Words("On")});
  };
  auto lengths = Labels(kEchoLengths);
  lengths.insert(lengths.begin(), Words("Off"));
  auto delay = Titled(
      "Delay", Together(toggle(fx::kDelayOn), Drop(fx::kDelaySync, 10 * kGrid, std::move(lengths)),
                        Knobs({fx::kDelayTime, fx::kDelayFeedback}, kNarrow),
                        toggle(fx::kDelayPingPong, 5 * kGrid), Knobs({fx::kDelayMix}, kNarrow)));
  auto reverb =
      Titled("Reverb", Together(toggle(fx::kReverbOn), Knobs({fx::kReverbSize, fx::kReverbDecay,
                                                              fx::kReverbDamping, fx::kReverbMix},
                                                             kNarrow)));
  const auto on = [this](const char* id) { return state_.getParameter(id)->getValue() > 0.0f; };
  const auto follow = [&](const char* id, std::function<void()> show) {
    grays_
        .emplace_back(std::make_unique<juce::ParameterAttachment>(
            *state_.getParameter(id), [show = std::move(show)](float) { show(); }))
        ->sendInitialUpdate();
  };
  const auto show_delay = [this, on] {
    const juce::String off = on(fx::kDelayOn) ? "" : "Off";
    for (const char* id : {fx::kDelayFeedback, fx::kDelayMix}) KnobFor(id).SetUnused(off);
    KnobFor(fx::kDelayTime)
        .SetUnused(off.isEmpty() && on(fx::kDelaySync) ? juce::String("Synced") : off);
  };
  follow(fx::kDelayOn, show_delay);
  follow(fx::kDelaySync, show_delay);
  follow(fx::kReverbOn, [this, on] {
    for (const char* id : {fx::kReverbSize, fx::kReverbDecay, fx::kReverbDamping, fx::kReverbMix})
      KnobFor(id).SetUnused(on(fx::kReverbOn) ? "" : "Off");
  });

  fold_ = std::make_unique<Fold>("fx", "FX",
                                 Fold::Switches{{"Delay", state_.getParameter(fx::kDelayOn)},
                                                {"Reverb", state_.getParameter(fx::kReverbOn)}});
  fold_->setTopLeftPosition(kMargin, bottom_);
  fold_->setToggleState(kept_.fx_open(), juce::dontSendNotification);
  fold_->onClick = [this] {
    kept_.SetFxOpen(fold_->getToggleState());
    OpenFx(fold_->getToggleState());
  };
  // The host may open another project under this window.
  fold_->on_tick = [this] {
    if (kept_.fx_open() != fold_->getToggleState()) OpenFx(kept_.fx_open());
  };
  addAndMakeVisible(*fold_);
  bottom_ += Fold::kHeight + kGrid;
  AddRow(Across(delay_columns, std::move(delay)), Across(4 - delay_columns, std::move(reverb)));
}

void Editor::OpenFx(bool open) {
  fold_->setToggleState(open, juce::dontSendNotification);
  for (auto& section : rows_.back()) section->setVisible(open);
  setSize(getWidth(), Height(!Shut()));
}

int Editor::Height(bool open) const {
  return (!open ? fold_->getBottom() : bottom_ - kMargin) + kGrid + kTextRow + kGrid;
}

void Editor::Finish(juce::Component& window) {
  window_ = &window;
  addAndMakeVisible(window);
  const auto columns = [](const Row& row) {
    int count = 0;
    for (const auto& section : row) count += section->span;
    return static_cast<size_t>(count);
  };
  const bool shared =
      std::ranges::adjacent_find(rows_, std::ranges::not_equal_to{}, columns) == rows_.end();
  // Where each row's columns start, and where one more would.
  std::vector<std::vector<int>> starts;
  for (const Row& row : rows_) starts.emplace_back(columns(row) + 1, kMargin);
  const auto each = [&](const auto& visit) {
    for (size_t i = 0; i < rows_.size(); ++i) {
      size_t column = 0;
      for (const auto& section : rows_[i]) {
        auto& columns = starts[shared ? 0 : i];
        const size_t next = column + static_cast<size_t>(section->span);
        visit(*section, columns[column], columns[next]);
        column = next;
      }
    }
  };
  // Each pass settles one more column.
  for (size_t pass = 1; pass < std::ranges::max(starts, {}, &std::vector<int>::size).size(); ++pass)
    each([](const Section& section, int start, int& next) {
      next = std::max(next, start + section.getWidth() + kMargin);
    });
  int width = kMargin + brand_.getWidth() + kGrid + presets_.getWidth() + kMore + kMargin;
  for (const auto& row : starts) width = std::max(width, row.back());
  for (auto& row : starts) row.back() = width;
  each([](Section& section, int start, int next) {
    section.setTopLeftPosition(start, section.getY());
    section.Widen(next - kMargin - start);
  });
  for (auto& page : more_pages_) {
    const auto& first = *rows_[paged_].front();
    jassert(page->getWidth() <= first.getWidth());
    page->setTopLeftPosition(first.getPosition());
    page->Widen(first.getWidth());
  }
  if (fold_ != nullptr) {
    fold_->setSize(width - 2 * kMargin, Fold::kHeight);
    for (auto& section : rows_.back()) section->setVisible(fold_->getToggleState());
  }
  setSize(width, Height(!Shut()));
}

void Editor::Hint(const juce::String& text) {
  juce::StringArray names;
  for (const auto& source : sources_) names.add(source.name);
  const auto rest =
      invitation_ + (names.isEmpty() ? juce::String()
                                     : "Drag " + names.joinIntoString(", ", 0, names.size() - 1) +
                                           (names.size() > 1 ? " or " : "") +
                                           names[names.size() - 1] + " onto a knob to move it");
  hint_.setText(text.isNotEmpty() ? text : rest, juce::dontSendNotification);
}

void Editor::Note(const juce::String& text) {
  auto& plate = static_cast<Plate&>(*note_);
  plate.Say(text, getWidth());
  const int x = presets_.getX() + presets_.Named().getCentreX() - plate.getWidth() / 2;
  plate.setTopLeftPosition(
      std::clamp(x / kGrid * kGrid, 0, std::max(0, getWidth() - plate.getWidth())),
      kWindowTop + kGrid);
  plate.setVisible(text.isNotEmpty());
  plate.toFront(false);
}

}  // namespace audio
