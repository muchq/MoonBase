#include "domains/media/apps/studio/render.h"

#include <chrono>
#include <csignal>
#include <filesystem>
#include <iostream>
#include <optional>
#include <string_view>
#include <system_error>
#include <thread>
#include <utility>

#include "domains/media/apps/studio/library.h"
#include "domains/media/apps/studio/part.h"
#include "domains/media/libs/engine/exporter.h"
#include "domains/media/libs/engine/job.h"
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

// The signal that stops it, once one has come.
volatile std::sig_atomic_t stopped = 0;
constexpr int kStopped = -1;

int RenderSong(const juce::File& folder, juce::File to, const juce::File& program,
               const juce::StringArray& folders, const juce::File& remembered) {
  const juce::ScopedJuceInitialiser_GUI juce;
  // Another takes its place, so it can't be a device.
  std::error_code none;
  const auto there = std::filesystem::status(to.getFullPathName().toStdString(), none);
  if (there.type() != std::filesystem::file_type::regular &&
      there.type() != std::filesystem::file_type::not_found)
    return Fail(to.getFullPathName() + " isn't a file.");
  while (to.isSymbolicLink()) to = to.getLinkedTarget();
  project::Project song;
  if (const auto opened = project::Open(folder, song); opened.failed())
    return Fail(opened.getErrorMessage());
  if (project::HasAutosave(folder))
    std::cerr << folder.getFileNameWithoutExtension()
              << " has unsaved changes. Rendering the last saved version.\n";
  constexpr char kNothing[] = "Nothing to render.";
  if (!Has(song, Part::kSong)) return Fail(kNothing);

  juce::KnownPluginList installed;
  for (const auto& plugin : Installed(program, folders, remembered).plugins)
    installed.addType(plugin);
  const auto look = [&](int, const project::Plugin& plugin) -> Found {
    return {.plugin = project::Find(plugin, installed)};
  };
  auto [job, silent, loading, missing, stops] =
      Place(song, folder, look, engine::Job().rate, Part::kSong, to);
  for (const int id : silent) {
    const auto& track = *project::Find(song, id);
    Fail(track.name + " can't play: " +
         (track.instrument ? track.instrument->name + " isn't installed."
                           : juce::String("it has no instrument.")));
  }
  for (const int id : missing) Fail(project::PluginOf(song, id)->name + " isn't installed.");
  const auto lost = DropLost(job);
  for (const auto& file : lost) Fail("Can't read " + file + ".");
  if (!silent.empty() || !missing.empty() || !lost.isEmpty()) return 1;
  if (AllMuted(song)) return Fail("Nothing to render: everything is muted.");
  if (job.outputs.empty()) return Fail(kNothing);

  for (const int signal : {SIGHUP, SIGINT, SIGTERM})
    if (std::signal(signal, SIG_IGN) != SIG_IGN)
      std::signal(signal, [](int which) { stopped = which; });
  std::optional<engine::Exporter::End> end;
  // As it goes, so does what it hasn't finished.
  engine::Exporter exporter(program, std::move(job), [&](const auto& how) { end = how; });
  while (!end && stopped == 0) {
    exporter.Tick();
    std::this_thread::sleep_for(std::chrono::milliseconds(engine::Exporter::kTickMs));
  }
  if (WasStopped(stopped, end)) return kStopped;
  if (end->how.failed()) return Fail(end->how.getErrorMessage() + ".");
  if (const auto too_loud = TooLoud(end->peak); too_loud.isNotEmpty())
    std::cerr << "Peak is " << too_loud << " and will clip.\n";
  return 0;
}

}  // namespace

bool WasStopped(int signal, const std::optional<engine::Exporter::End>& end) {
  return signal != 0 && (!end || end->how.failed());
}

std::optional<int> Render(int argc, char** argv, const juce::File& program,
                          const juce::StringArray& folders, const juce::File& remembered) {
  if (argc < 2 || std::string_view(argv[1]) != "render") return std::nullopt;
  if (argc == 5 && std::string_view(argv[3]) == "-o") {
    const int code = RenderSong(FileAt(argv[2]), FileAt(argv[4]), program, folders, remembered);
    // A shell goes on to the next unless the signal itself ends it.
    if (code == kStopped) {
      const int signal = stopped;
      std::signal(signal, SIG_DFL);
      std::raise(signal);
    }
    return code;
  }
  std::cerr << "Usage: " << argv[0] << " render SONG.mqstudio -o FILE.wav\n";
  return 2;
}

}  // namespace studio
