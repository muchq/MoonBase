#include "domains/media/libs/audio/ui/look.h"

namespace audio::look {
template <typename Make>
const juce::Image& Parts::Once(Part part, Make make) {
  auto& picture = parts_[part];
  if (picture.isNull()) {
    picture = Canvas(std::get<1>(part), std::get<2>(part));
    make(picture);
  }
  return picture;
}

const juce::Image& Parts::Dial(const Theme& theme, int size, juce::Colour colour) {
  return Once({&theme, size, size, colour.getARGB()}, [&](juce::Image& canvas) {
    const auto whole = juce::Rectangle<int>(size, size).toFloat();
    const Block well{.area = whole.reduced(0.5f),
                     .corner = whole.getWidth(),
                     .bevel = 1.5f,
                     .sunk = true,
                     .face = theme.well};
    Draw(canvas, well);
    DrawShade(canvas, well, 2.5f, 0.22f);
    // Clear of the rings the sources draw.
    const float reach = 4.0f * kStroke;
    Block cap{.area = whole.reduced(reach),
              .corner = whole.getWidth(),
              .bevel = 4.0f,
              .dome = 0.6f,
              .face = theme.knob};
    if (!colour.isTransparent())
      cap.texture = [colour, draw = theme.draw_cap, radius = cap.area.getWidth() / 2.0f](
                        juce::Point<float> at) { return draw(colour, at / radius); };
    if (!theme.glow.isTransparent()) DrawGlow(canvas, cap, colour.withMultipliedAlpha(0.7f), reach);
    DrawTall(canvas, cap, 2.5f, 0.5f);
  });
}

const juce::Image& Parts::Key(const Theme& theme, int width, int height, bool down) {
  return Once({&theme, width, height, down ? 1u : 2u}, [&](juce::Image& canvas) {
    Block key{.area = KeyTop({width, height}).toFloat(),
              .corner = 6.0f,
              .bevel = 2.0f,
              .face = theme.key};
    if (!theme.caps.empty())
      key.texture = [draw = theme.draw_key, face = down ? theme.key_down : theme.key](
                        juce::Point<float> at) { return draw(face, at); };
    if (down) {
      key.area = key.area.translated(0.0f, 1.5f);
      key.sunk = true;
      key.bevel = 1.5f;
      key.face = theme.key_down;
      Draw(canvas, key);
      DrawShade(canvas, key, 3.0f, 0.3f);
    } else {
      DrawTall(canvas, key, 2.5f, 0.5f, 0.9f);
    }
  });
}

const juce::Image& Parts::Glow(int width, int height, float corner, juce::Colour colour) {
  static constexpr char kLight = 0;  // Tells these from a handle that size.
  const auto area = juce::Rectangle<int>(width, height).expanded(kSpill);
  return Once(
      {&kLight, area.getWidth(), area.getHeight(), colour.getARGB()}, [&](juce::Image& canvas) {
        DrawGlow(canvas,
                 {.area = area.withZeroOrigin().reduced(kSpill).toFloat(), .corner = corner},
                 colour.withMultipliedAlpha(0.45f), static_cast<float>(kSpill));
      });
}

const juce::Image& Parts::Handle(int width, int height, juce::Colour colour) {
  return Once({nullptr, width, height, colour.getARGB()}, [&](juce::Image& canvas) {
    const auto whole = juce::Rectangle<int>(width, height).toFloat();
    DrawTall(canvas,
             {.area = whole.reduced(2.0f, 0.0f).withTrimmedBottom(4.0f),
              .corner = whole.getHeight(),
              .bevel = 5.0f,
              .face = colour},
             2.0f, 0.5f, 0.9f);
  });
}

juce::Rectangle<int> KeyTop(juce::Rectangle<int> key) {
  return key.withSizeKeepingCentre(key.getWidth() - 6,
                                   juce::jmin(9 * kGrid / 2, key.getHeight() - kGrid));
}

void Place(juce::Graphics& g, const juce::Image& picture, juce::Rectangle<int> area) {
  g.setOpacity(1.0f);
  g.drawImage(picture, area.toFloat());
}

void DrawChevron(juce::Graphics& g, juce::Point<float> centre, float turns) {
  juce::Path path;
  path.startNewSubPath(-4.0f, -2.0f);
  path.lineTo(0.0f, 2.0f);
  path.lineTo(4.0f, -2.0f);
  g.strokePath(
      path, juce::PathStrokeType(2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded),
      juce::AffineTransform::rotation(turns * juce::MathConstants<float>::twoPi)
          .translated(centre));
}

juce::Font Type(float height) {
  const juce::SharedResourcePointer<Inter> inter;
  return juce::Font(juce::FontOptions(inter->typeface).withPointHeight(height));
}

void DrawArc(juce::Graphics& g, juce::Rectangle<float> dial, float inset,
             juce::Slider::RotaryParameters travel, float from, float to, juce::Colour colour,
             bool lit, float width) {
  const float radius = dial.getWidth() / 2.0f - kStroke - inset;
  const auto angle = [&](float position) {
    return juce::jmap(position, travel.startAngleRadians, travel.endAngleRadians);
  };
  juce::Path path;
  path.addCentredArc(dial.getCentreX(), dial.getCentreY(), radius, radius, 0.0f, angle(from),
                     angle(to), true);
  const auto stroke = [&](float across) {
    g.strokePath(path, juce::PathStrokeType(across, juce::PathStrokeType::curved,
                                            juce::PathStrokeType::rounded));
  };
  if (lit) {  // It glows a little on what is round it.
    g.setColour(colour.withMultipliedAlpha(0.18f));
    stroke(2.4f * width);
  }
  g.setColour(colour);
  stroke(width);
}

LookAndFeel::LookAndFeel(const Theme& theme) : theme_(theme) { TakeColours(); }

void LookAndFeel::TakeColours() {
  const auto& theme = theme_;
  // For what has none of its own below, as dialogs and tips.
  if (theme.flat) {
    setColourScheme({theme.menu, theme.menu, theme.menu, theme.edge, theme.ink, theme.track,
                     theme.ink, theme.track, theme.ink});
    setColour(juce::TextButton::buttonColourId, theme.key);
  }
  setColour(juce::PopupMenu::backgroundColourId, theme.menu);
  setColour(juce::PopupMenu::textColourId, theme.ink);
  setColour(juce::PopupMenu::headerTextColourId, theme.muted);
  setColour(juce::PopupMenu::highlightedBackgroundColourId, theme.track);
  setColour(juce::PopupMenu::highlightedTextColourId, theme.ink);
  setColour(juce::TextEditor::backgroundColourId, juce::Colours::transparentBlack);
  setColour(juce::TextEditor::outlineColourId, juce::Colours::transparentBlack);
  setColour(juce::TextEditor::focusedOutlineColourId, juce::Colours::transparentBlack);
  setColour(juce::TextEditor::textColourId, theme.ink);
  setColour(juce::TextEditor::highlightColourId, theme.track);
  setColour(juce::TextEditor::highlightedTextColourId, theme.ink);
  setColour(juce::Label::textColourId, theme.ink);
  setColour(juce::Label::textWhenEditingColourId, theme.ink);
  setColour(juce::ProgressBar::backgroundColourId, theme.track);
  setColour(juce::ProgressBar::foregroundColourId, theme.blue);
  setColour(juce::ScrollBar::thumbColourId, theme.muted);
  setColour(juce::CaretComponent::caretColourId, theme.blue);
}

void LookAndFeel::drawPopupMenuSectionHeader(juce::Graphics& g, const juce::Rectangle<int>& area,
                                             const juce::String& name) {
  g.setFont(Type());
  g.setColour(findColour(juce::PopupMenu::headerTextColourId));
  g.drawText(name, area.withTrimmedLeft(kGrid * 3 / 2), juce::Justification::centredLeft, true);
}

void LookAndFeel::drawMenuBarBackground(juce::Graphics& g, int, int, bool,
                                        juce::MenuBarComponent&) {
  g.fillAll(theme_.menu);
}

void LookAndFeel::drawMenuBarItem(juce::Graphics& g, int width, int height, int,
                                  const juce::String& name, bool over, bool open, bool,
                                  juce::MenuBarComponent&) {
  if (over || open) g.fillAll(theme_.track);
  g.setColour(theme_.ink);
  g.setFont(Type());
  g.drawText(name, 0, 0, width, height, juce::Justification::centred, false);
}

const Theme& ThemeOf(const juce::Component& component) {
  return dynamic_cast<const LookAndFeel&>(component.getLookAndFeel()).theme();
}

void Dial::paint(juce::Graphics& g) {
  const Theme& theme = ThemeOf(*this);
  const auto dial = getLocalBounds().toFloat();
  const auto travel = getRotaryParameters();
  const auto position = static_cast<float>(valueToProportionOfLength(getValue()));
  Place(g, parts_->Dial(theme, getWidth(), cap), getLocalBounds());
  DrawArc(g, dial, 0.0f, travel, 0.0f, 1.0f, theme.track, false);
  if (position > 0.0f)
    DrawArc(g, dial, 0.0f, travel, 0.0f, position, in_use ? theme.blue : theme.muted);

  const auto centre = dial.getCentre();
  const float reach = dial.getWidth() / 2.0f - 4.0f * kStroke;
  if (isMouseOverOrDragging()) {
    g.setColour(theme.ink.withAlpha(0.06f));
    g.fillEllipse(juce::Rectangle<float>(2.0f * reach, 2.0f * reach).withCentre(centre));
  }
  // A groove. It turns, and the light on its far side doesn't.
  const float angle = juce::jmap(position, travel.startAngleRadians, travel.endAngleRadians);
  const auto groove = [&](juce::Point<float> shift, juce::Colour colour) {
    g.setColour(colour);
    g.drawLine({centre.getPointOnCircumference(reach * 0.3f, angle) + shift,
                centre.getPointOnCircumference(reach * 0.85f, angle) + shift},
               kStroke);
  };
  if (cap.isTransparent()) {
    groove({0.7f, 0.9f}, theme.edge);
  } else {  // A line round it, to show on any.
    g.setColour(theme.edge.withAlpha(0.75f));
    g.drawLine({centre.getPointOnCircumference(reach * 0.22f, angle),
                centre.getPointOnCircumference(reach * 0.93f, angle)},
               kStroke + 2.5f);
  }
  groove({}, theme.ink);
}

}  // namespace audio::look
