#include "domains/media/apps/studio/library.h"

#include <algorithm>
#include <optional>
#include <utility>

#include "domains/media/libs/engine/scanner.h"

namespace studio {

juce::StringArray SystemFolders() {
  juce::StringArray folders;
  const auto all = juce::VST3PluginFormatHeadless().getDefaultLocationsToSearch();
  for (int i = 0; i < all.getNumPaths(); ++i) folders.addIfNotAlreadyThere(all.getRawString(i));
  return folders;
}

Finds Installed(const juce::File& program, const juce::StringArray& folders,
                const juce::File& remembered, const engine::GoOn& go_on) {
  juce::KnownPluginList list;
  list.setCustomScanner(std::make_unique<engine::Scanner>(program));
  juce::VST3PluginFormatHeadless format;
  auto paths = format.getDefaultLocationsToSearch();
  for (const auto& folder : folders) paths.add(juce::File(folder));
  const auto empty = engine::FindPlugins(list, format, paths, remembered, go_on);
  Finds finds{.plugins = list.getTypes(), .skipped = {}};
  std::ranges::stable_sort(finds.plugins, [](const auto& one, const auto& other) {
    return one.name.compareNatural(other.name) < 0;
  });
  // It knows of those in folders that don't count any more too.
  const auto counts = [&](const juce::File& file) {
    for (int i = 0; i < paths.getNumPaths(); ++i)
      if (file.isAChildOf(paths[i])) return true;
    return false;
  };
  for (const auto& file : list.getBlacklistedFiles())
    if (counts(juce::File::createFileWithoutCheckingPath(file)))
      finds.skipped.push_back({file, true});
  for (const auto& file : empty) finds.skipped.push_back({file, false});
  return finds;
}

class Library::Job final : private juce::ThreadPoolJob {
 public:
  explicit Job(const Library& library)
      : ThreadPoolJob("plug-ins"), library_(library), folders_(library.folders_) {
    pool_.addJob(this, false);
  }
  // Waits for it, and a plug-in that it has open goes.
  ~Job() override { pool_.removeAllJobs(true, -1); }

  juce::String doing() const {
    const juce::ScopedLock lock(saying_);
    return doing_;
  }
  // Once it has them all.
  std::optional<Finds> Take() {
    const juce::ScopedLock lock(saying_);
    return std::exchange(finds_, {});
  }

 private:
  JobStatus runJob() override {
    auto finds =
        Installed(library_.program_, folders_, library_.remembered_, [this](const auto& path) {
          const juce::ScopedLock lock(saying_);
          doing_ = path;
          return !shouldExit();
        });
    const juce::ScopedLock lock(saying_);
    finds_ = std::move(finds);
    return jobHasFinished;
  }

  const Library& library_;
  const juce::StringArray folders_;
  juce::CriticalSection saying_;
  juce::String doing_;
  std::optional<Finds> finds_;
  juce::ThreadPool pool_{1};
};

Library::Library(juce::File program, juce::File remembered, juce::Array<juce::File> others)
    : program_(std::move(program)),
      remembered_(std::move(remembered)),
      others_(std::move(others)) {}

Library::~Library() = default;

void Library::Look() {
  job_.reset();
  job_ = std::make_unique<Job>(*this);
  startTimer(kTickMs);
  on_change();
}

void Library::Tick() {
  auto finds = job_ ? job_->Take() : std::nullopt;
  if (!finds) return;
  finds_ = *std::move(finds);
  job_.reset();
  stopTimer();
  on_change();
}

juce::String Library::doing() const { return job_ ? job_->doing() : juce::String(); }

void Library::SetFolders(const juce::StringArray& folders) {
  folders_ = folders;
  Look();
}

void Library::Add(const juce::File& folder) {
  const auto path = folder.getFullPathName();
  if (folders_.contains(path) || SystemFolders().contains(path)) return;
  folders_.add(path);
  Look();
}

void Library::Remove(const juce::String& folder) {
  folders_.removeString(folder);
  Look();
}

void Library::TryAgain(const juce::String& plugin) {
  job_.reset();  // Which writes that file too.
  engine::Forget(remembered_, plugin);
  for (const auto& other : others_) engine::Forget(other, plugin);
  Look();
}

void Library::TryAllAgain() {
  job_.reset();
  remembered_.deleteFile();
  for (const auto& other : others_) other.deleteFile();
  Look();
}

}  // namespace studio
