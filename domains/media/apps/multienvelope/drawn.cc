#include "domains/media/apps/multienvelope/drawn.h"

#include <algorithm>
#include <array>

namespace multienvelope {
namespace {

constexpr char kName[] = "shapes";

juce::String WrittenOne(const Shape& shape) {
  juce::String text(shape.hold());
  for (int i = 0; i < shape.size(); ++i)
    text << ";" << juce::String(shape[i].x, 6) << "," << juce::String(shape[i].y, 6) << ","
         << juce::String(shape[i].bend, 6);
  return text;
}

Shape ReadOne(const juce::String& text) {
  juce::StringArray parts;
  parts.addTokens(text, ";", "");
  std::array<Point, Shape::kMost> points;
  const int size = std::min(parts.size() - 1, Shape::kMost);
  for (int i = 0; i < size; ++i) {
    juce::StringArray numbers;
    numbers.addTokens(parts[i + 1], ",", "");
    points[static_cast<size_t>(i)] = {numbers[0].getFloatValue(), numbers[1].getFloatValue(),
                                      numbers[2].getFloatValue()};
  }
  return Shape(std::span<const Point>(points.data(), static_cast<size_t>(std::max(size, 0))),
               parts[0].getIntValue());
}

}  // namespace

Shapes FreshShapes() {
  Shapes shapes;
  for (size_t i = 0; i < kOutputs; ++i)
    shapes[i] =
        i < kEnvelopes
            ? Shape({{0.0f, 0.0f}, {0.1f, 1.0f, -0.5f}, {0.4f, 0.5f, -0.5f}, {1.0f, 0.0f}}, 2)
            : Shape({{0.0f, 0.0f}, {0.5f, 1.0f}, {1.0f, 0.0f}});
  return shapes;
}

juce::String Written(const Shapes& shapes) {
  juce::StringArray all;
  for (const auto& shape : shapes) all.add(WrittenOne(shape));
  return all.joinIntoString("|");
}

Shapes Read(const juce::String& text) {
  juce::StringArray each;
  each.addTokens(text, "|", "");
  Shapes shapes = FreshShapes();
  for (size_t i = 0; i < kOutputs; ++i)
    if (const auto& one = each[static_cast<int>(i)]; one.containsChar(';'))
      shapes[i] = ReadOne(one);
  return shapes;
}

Drawn::Drawn(audio::Presets& presets) : presets_(presets) {
  presets_.OnAttachment(
      [this](const audio::Attachment& attached) {
        const Shapes read = Read(attached.data);
        const juce::SpinLock::ScopedLockType locked(lock_);
        shapes_ = read;
        ++version_;
      },
      {},
      // So that a preset saved before anything is drawn still brings the shapes it plays.
      {kName, Written(FreshShapes())});
}

Drawn::~Drawn() {
  presets_.OnAttachment([](const audio::Attachment&) {});
}

Shapes Drawn::All() const {
  const juce::SpinLock::ScopedLockType locked(lock_);
  return shapes_;
}

void Drawn::Set(size_t output, const Shape& shape) {
  Shapes all = All();
  if (all[output] == shape) return;
  all[output] = shape;
  presets_.Attach({kName, Written(all)});
}

void Drawn::Take(Shapes& shapes, int& seen) const {
  if (version_.load() == seen) return;
  const juce::SpinLock::ScopedTryLockType locked(lock_);
  if (!locked.isLocked()) return;
  shapes = shapes_;
  seen = version_.load();
}

}  // namespace multienvelope
