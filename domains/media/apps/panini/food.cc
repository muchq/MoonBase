#include "domains/media/apps/galah/bird.h"

#include <algorithm>
#include <initializer_list>

namespace galah {
namespace {

const juce::Colour kInk{0xff2a1626};
const juce::Colour kDim{0xffc3adbd};  // What a sleeping one fades to.

}  // namespace

void DrawBird(juce::Graphics& g, const Plumage& plumage, juce::Point<float> feet, float tall,
              const Pose& pose) {
  // Drawn facing right, 100 tall, with its feet at the origin and up as less.
  const float scale = tall * plumage.tall / 100.0f;
  const float girth = 0.6f + 0.4f * pose.wide;  // Its head and legs widen less.
  const auto place = [&](float wide) {
    return juce::AffineTransform::scale(scale * (pose.left ? -wide : wide), scale)
        .rotated(pose.turn)
        .translated(feet);
  };
  const auto body = place(pose.wide), head = place(girth);
  const auto tint = [&](juce::Colour colour) {
    return pose.asleep ? colour.interpolatedWith(kDim, 0.6f) : colour;
  };
  const auto fill = [&](const juce::Path& path, juce::Colour colour,
                        const juce::AffineTransform& at) {
    g.setColour(tint(colour));
    g.fillPath(path, at);
  };
  const auto blob = [&](juce::Colour colour, float x, float y, float wide, float high, float turn,
                        const juce::AffineTransform& at) {
    juce::Path path;
    path.addEllipse(-wide / 2.0f, -high / 2.0f, wide, high);
    path.applyTransform(juce::AffineTransform::rotation(turn).translated(x, y));
    fill(path, colour, at);
  };
  const auto shape = [](std::initializer_list<juce::Point<float>> curve) {
    juce::Path path;
    const auto* const p = curve.begin();
    path.startNewSubPath(p[0]);
    for (size_t i = 1; i + 1 < curve.size(); i += 2) path.quadraticTo(p[i], p[i + 1]);
    path.closeSubPath();
    return path;
  };

  // The far wing, when they are out.
  if (pose.flap > 0.02f) {
    auto far = shape(
        {{-4.0f, -52.0f}, {-2.0f, -88.0f}, {-34.0f, -118.0f}, {-34.0f, -78.0f}, {-22.0f, -44.0f}});
    far.applyTransform(juce::AffineTransform::rotation(-1.9f * (1.0f - pose.flap), -10.0f, -50.0f));
    fill(far, plumage.wing.darker(0.35f), body);
  }
  // The tail, hanging behind or cocked.
  auto tail = shape({{-8.0f, -26.0f},
                     {-26.0f, -18.0f},
                     {-52.0f, 12.0f},
                     {-44.0f, 14.0f},
                     {-38.0f, 14.0f},
                     {-22.0f, 0.0f},
                     {-2.0f, -14.0f}});
  tail.applyTransform(juce::AffineTransform::rotation(1.75f * plumage.tail, -10.0f, -24.0f));
  fill(tail, plumage.wing.darker(0.15f), body);
  // Feet round the wire.
  for (float x : {-5.0f, 7.0f}) blob(kInk, x, -1.0f, 5.0f, 9.0f, 0.0f, head);

  blob(plumage.body, -1.0f, -35.0f, 50.0f, 62.0f, 0.42f, body);
  blob(plumage.belly, 7.0f, -31.0f, 31.0f, 47.0f, 0.36f, body);
  blob(plumage.face, 11.0f, -72.0f, 41.0f, 38.0f, 0.0f, head);
  if (plumage.crested) {
    fill(shape({{-7.0f, -80.0f},
                {-13.0f, -96.0f},
                {-6.0f, -106.0f},
                {4.0f, -103.0f},
                {22.0f, -88.0f},
                {8.0f, -78.0f},
                {-7.0f, -80.0f}}),
         plumage.cap, head);
  } else {
    fill(shape({{-10.0f, -74.0f},
                {-8.0f, -93.0f},
                {12.0f, -92.0f},
                {28.0f, -91.0f},
                {30.0f, -78.0f},
                {10.0f, -84.0f},
                {-10.0f, -74.0f}}),
         plumage.cap, head);
  }
  if (plumage.masked)
    fill(
        shape(
            {{-10.0f, -72.0f}, {8.0f, -82.0f}, {31.0f, -72.0f}, {10.0f, -67.0f}, {-10.0f, -72.0f}}),
        plumage.wing.darker(0.5f), head);

  // The beak opens from its hinge.
  const float open = 0.32f * std::clamp(pose.sing, 0.0f, 1.0f);
  const float reach = 29.0f + 21.0f * plumage.beak_long, deep = 8.5f * plumage.beak_deep;
  auto upper = shape({{26.0f, -73.0f - deep},
                      {reach, -73.0f - deep},
                      {reach + 1.0f, -68.0f},
                      {reach - 8.0f, -71.0f},
                      {26.0f, -70.0f}});
  auto lower = shape({{26.0f, -71.0f},
                      {reach - 10.0f, -71.0f},
                      {reach - 5.0f, -69.0f},
                      {reach - 10.0f, -72.0f + deep},
                      {25.0f, -71.0f + deep}});
  if (open > 0.0f) {
    fill(shape(
             {{26.0f, -76.0f}, {34.0f, -73.0f}, {38.0f, -71.0f}, {34.0f, -68.0f}, {26.0f, -66.0f}}),
         juce::Colour(0xffa8283c), head);
    upper.applyTransform(juce::AffineTransform::rotation(-open, 26.0f, -72.0f));
    lower.applyTransform(juce::AffineTransform::rotation(open, 26.0f, -71.0f));
  }
  fill(lower, plumage.beak.darker(0.25f), head);
  fill(upper, plumage.beak, head);

  if (pose.asleep) {
    juce::Path lid;
    lid.startNewSubPath(13.0f, -74.0f);
    lid.quadraticTo(17.5f, -70.0f, 22.0f, -74.0f);
    juce::Path line;
    juce::PathStrokeType(2.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded)
        .createStrokedPath(line, lid);
    fill(line, kInk, head);
  } else {
    if (plumage.masked) blob(juce::Colours::white, 17.5f, -74.5f, 11.0f, 11.0f, 0.0f, head);
    blob(kInk, 17.5f, -74.5f, 8.0f, 8.0f, 0.0f, head);
    blob(juce::Colours::white, 19.2f, -76.4f, 2.8f, 2.8f, 0.0f, head);
  }

  // The near wing, folded or up.
  auto wing = shape({{8.0f, -52.0f},
                     {8.0f, -26.0f},
                     {-26.0f, -8.0f},
                     {-31.0f, -34.0f},
                     {-15.0f, -54.0f},
                     {-4.0f, -60.0f},
                     {8.0f, -52.0f}});
  auto tip = shape({{-6.0f, -20.0f},
                    {-12.0f, -12.0f},
                    {-30.0f, -5.0f},
                    {-26.0f, -20.0f},
                    {-20.0f, -26.0f},
                    {-12.0f, -24.0f},
                    {-6.0f, -20.0f}});
  const auto raise =
      juce::AffineTransform::scale(1.0f, 1.0f + 0.35f * pose.flap, 0.0f, -50.0f)
          .followedBy(juce::AffineTransform::rotation(2.3f * pose.flap, -6.0f, -50.0f));
  wing.applyTransform(raise);
  tip.applyTransform(raise);
  fill(wing, plumage.wing, body);
  fill(tip, plumage.wing.darker(0.35f), body);
}

}  // namespace galah
