#include "domains/media/libs/audio/presets/randomize.h"

#include <algorithm>
#include <cmath>
#include <random>
#include <set>
#include <utility>

namespace audio {

std::vector<Chances::Pick::Option> Chances::InOrder(const std::vector<float>& weights) {
  std::vector<Pick::Option> options;
  for (const float weight : weights)
    options.push_back({static_cast<float>(options.size()), weight});
  return options;
}

std::vector<float> Roll(const juce::AudioProcessorValueTreeState& state, const Chances& chances,
                        float amount, std::uint32_t seed) {
  std::mt19937 source(seed);
  const auto chance = [&] { return std::uniform_real_distribution<float>(0.0f, 1.0f)(source); };
  Sound sound;
  std::map<juce::String, const juce::RangedAudioParameter*> parameters;
  for (auto* each : state.processor.getParameters()) {
    const auto* const parameter = dynamic_cast<const juce::RangedAudioParameter*>(each);
    if (parameter == nullptr) continue;
    parameters[parameter->getParameterID()] = parameter;
    sound[parameter->getParameterID()] = parameter->convertFrom0to1(parameter->getValue());
  }

  const float whole = 2.0f * amount - 1.0f;  // The odds of what can't go part of the way.
  std::set<juce::String> swapped;
  for (const auto& [id, options] : chances.picks) {
    float total = 0.0f;
    for (const auto& option : options) total += option.weight;
    float left = chance() * total;
    const bool swap = chance() < whole;
    if (!swap || options.empty()) continue;
    const auto landed = std::ranges::find_if(options, [&](const Chances::Pick::Option& option) {
      left -= option.weight;
      return left < 0.0f;
    });
    sound[id] = (landed == options.end() ? options.front() : *landed).value;
    swapped.insert(id);
  }

  if (chance() < whole) {
    auto ways = chances.ways;
    for (const auto& way : ways) {
      sound[way.id] = 0.0f;
      swapped.insert(way.id);
    }
    std::erase_if(ways, [](const Chances::Way& way) { return way.most == 0.0f; });
    auto count = std::min({ways.size(), size_t{3}, static_cast<size_t>(1.0f + 3.0f * chance())});
    for (; count > 0; --count) {
      const auto at = static_cast<size_t>(chance() * static_cast<float>(ways.size()));
      std::swap(ways[std::min(at, ways.size() - 1)], ways.back());
      sound[ways.back().id] = ways.back().most * (0.2f + 0.8f * chance());
      ways.pop_back();
    }
  }

  for (const auto& [id, low, high, lean] : chances.spans) {
    const auto& parameter = *parameters.at(id);
    const float from = parameter.convertTo0to1(low), to = parameter.convertTo0to1(high);
    sound[id] = parameter.convertFrom0to1(from + (to - from) * std::pow(chance(), lean));
  }

  chances.mend(sound);

  std::vector<float> values;
  for (const auto* each : state.processor.getParameters()) values.push_back(each->getValue());
  const auto move = [&](const juce::String& id, float share) {
    const auto& parameter = *parameters.at(id);
    float& value = values[static_cast<size_t>(parameter.getParameterIndex())];
    value += share * (parameter.convertTo0to1(sound.at(id)) - value);
  };
  for (const auto& id : swapped) move(id, 1.0f);
  for (const auto& span : chances.spans) move(span.id, amount);
  return values;
}

}  // namespace audio
