#include "domains/media/apps/studio/render.h"

#include <chrono>
#include <iostream>
#include <optional>
#include <string_view>
#include <thread>

#include "domains/media/apps/studio/part.h"
#include "domains/media/apps/studio/search.h"
#include "domains/media/libs/engine/exporter.h"
#include "domains/media/libs/project/project.h"

namespace studio {
namespace {

int Fail(const juce::String& why) {
  std::cerr << why << "\n";
  return 1;
}

// As JUCE takes only whole paths.
juce::File FileAt(const char* path) {
  return juce::File::getCurrentWorkingDirectory().getChildFile(juce::String::fromUTF8(path));
}

int Render(const juce::File& folder, const juce::File& to, const juce::File& program,
           const juce::File& remembered) {
  const juce::ScopedJuceInitialiser_GUI juce;
  if (to.isDirectory()) return Fail(to.getFullPathName() + " is a folder.");
  project::Project song;
  if (const auto opened = project::Open(folder, song); opened.failed())
    return Fail(opened.getErrorMessage());
  juce::KnownPluginList installed;
  for (const auto& plugin : Installed(program, remembered)) installed.addType(plugin);
  const auto find = [&](const project::Track& track) -> Found {
    return {.plugin = project::Find(*track.instrument, installed)};
  };
  const auto [job, silent, loading] = Place(song, find, engine::Job().rate, Part::kSong, to);
  for (const int id : silent) {
    const auto& track = *project::Find(song, id);
    Fail(track.name + " can't play: " +
         (track.instrument ? track.instrument->name + " isn't installed."
                           : juce::String("it has no instrument.")));
  }
  if (!silent.empty()) return 1;
  if (job.outputs.empty() || !Has(song, Part::kSong)) return Fail("There is nothing to render.");

  std::optional<engine::Exporter::End> end;
  engine::Exporter exporter(program, job, [&](const auto& how) { end = how; });
  while (!end) {
    exporter.Tick();
    std::this_thread::sleep_for(std::chrono::milliseconds(engine::Exporter::kTickMs));
  }
  if (end->how.failed()) return Fail(end->how.getErrorMessage() + ".");
  if (const auto too_loud = TooLoud(end->peak); too_loud.isNotEmpty())
    std::cerr << "It is " << too_loud << ", so most players will distort it.\n";
  return 0;
}

}  // namespace

std::optional<int> Render(int argc, char** argv, const juce::File& program,
                          const juce::File& remembered) {
  if (argc < 2 || std::string_view(argv[1]) != "render") return std::nullopt;
  if (argc == 5 && std::string_view(argv[3]) == "-o")
    return Render(FileAt(argv[2]), FileAt(argv[4]), program, remembered);
  std::cerr << "Usage: " << argv[0] << " render SONG.mqstudio -o FILE.wav\n";
  return 2;
}

}  // namespace studio
