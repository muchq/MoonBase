#include "domains/media/apps/studio/library.h"

#include <algorithm>
#include <optional>
#include <utility>

#include "domains/media/libs/engine/scanner.h"

namespace studio {
namespace {

// Of two copies the order is by where they are, or a song could have another one the next time.
juce::Array<juce::PluginDescription> InOrder(const juce::KnownPluginList& list) {
  auto plugins = list.getTypes();
  std::ranges::sort(plugins, [](const auto& one, const auto& other) {
    const int by_name = one.name.compareNatural(other.name);
    return by_name < 0 || (by_name == 0 && one.fileOrIdentifier < other.fileOrIdentifier);
  });
  return plugins;
}

}  // namespace

juce::String Progress(const engine::Search& search) {
  const juce::String scanning = "Scanning plug-ins";
  return search.all == 0 ? scanning
                         : scanning + ", " + juce::String(std::min(search.done + 1, search.all)) +
                               " of " + juce::String(search.all);
}

juce::StringArray SystemFolders() {
  juce::StringArray folders;
  const auto all = juce::VST3PluginFormatHeadless().getDefaultLocationsToSearch();
  for (int i = 0; i < all.getNumPaths(); ++i) folders.addIfNotAlreadyThere(all.getRawString(i));
  return folders;
}

Finds Installed(const juce::File& program, const juce::StringArray& folders,
                const juce::File& remembered, const engine::GoOn& go_on, const OnFound& on_found) {
  juce::KnownPluginList list;
  engine::Scanner scanner(program);
  juce::VST3PluginFormatHeadless format;
  auto all = SystemFolders();
  all.addArray(folders);
  juce::FileSearchPath paths;
  for (const auto& folder : all) paths.add(juce::File(folder));
  int had = 0;
  const auto empty =
      engine::FindPlugins(list, scanner, format, paths, remembered, [&](const auto& search) {
        if (std::exchange(had, list.getNumTypes()) != list.getNumTypes()) on_found(InOrder(list));
        return go_on(search);
      });
  Finds finds{.plugins = InOrder(list), .skipped = {}, .gone = {}};
  for (const auto& folder : all)
    if (!juce::File(folder).isDirectory()) finds.gone.add(folder);
  for (const auto& file : list.getBlacklistedFiles()) finds.skipped.push_back({file, true});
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

  engine::Search search() const {
    const juce::ScopedLock lock(saying_);
    return search_;
  }
  // If there are more since the last time.
  std::optional<juce::Array<juce::PluginDescription>> TakePlugins() {
    const juce::ScopedLock lock(saying_);
    return std::exchange(plugins_, {});
  }
  // Once it has them all.
  std::optional<Finds> Take() {
    const juce::ScopedLock lock(saying_);
    return std::exchange(finds_, {});
  }

 private:
  JobStatus runJob() override {
    auto finds = Installed(
        library_.program_, folders_, library_.remembered_,
        [this](const auto& search) {
          const juce::ScopedLock lock(saying_);
          search_ = search;
          return !shouldExit();
        },
        [this](const auto& plugins) {
          const juce::ScopedLock lock(saying_);
          plugins_ = plugins;
        });
    const juce::ScopedLock lock(saying_);
    finds_ = std::move(finds);
    return jobHasFinished;
  }

  const Library& library_;
  const juce::StringArray folders_;
  juce::CriticalSection saying_;
  engine::Search search_;
  std::optional<juce::Array<juce::PluginDescription>> plugins_;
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
  search_ = {};
  job_ = std::make_unique<Job>(*this);
  startTimer(kTickMs);
  on_change();
}

void Library::Tick() {
  if (job_ == nullptr) return;
  if (auto finds = job_->Take()) {
    finds_ = *std::move(finds);
    has_looked_ = true;
    search_ = {};
    job_.reset();
    stopTimer();
    on_plugins();
    on_change();
    return;
  }
  // Before the plug-ins, so that none is counted that isn't there yet.
  auto search = job_->search();
  if (auto plugins = job_->TakePlugins(); plugins && !has_looked_) {
    finds_.plugins = *std::move(plugins);
    on_plugins();
  }
  if (search != search_) {
    search_ = std::move(search);
    on_progress();
  }
}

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
