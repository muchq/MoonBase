#include "domains/media/libs/engine/exporter.h"

#include <algorithm>
#include <chrono>
#include <thread>
#include <utility>

#include "domains/media/libs/engine/messages.h"
#include "domains/media/libs/engine/modes.h"
#include "domains/media/libs/engine/process.h"
#include "domains/media/libs/engine/watchdog.h"

namespace engine {

Exporter::Exporter(const juce::File& program, Job job, std::function<void(const End&)> done,
                   juce::RelativeTime patience)
    : gone_(std::move(job.gone)),
      done_(std::move(done)),
      from_(static_cast<double>(job.from)),
      to_(static_cast<double>(job.to)),
      process_(Process::Start(program, kRenderMode)) {
  startTimer(kTickMs);
  if (process_ == nullptr) return;
  const int ticks = static_cast<int>(patience.inMilliseconds()) / kTickMs;
  watchdog_ = std::make_unique<Watchdog>(*process_, ticks, ticks);
  for (auto& output : job.outputs) {
    const auto folder = output.file.getParentDirectory();
    std::vector<juce::File> made;
    for (auto each = folder; !each.exists(); each = each.getParentDirectory()) made.push_back(each);
    folder.createDirectory();
    // As one could be a link to nowhere.
    std::erase_if(made, [](const auto& each) { return !each.isDirectory(); });
    folders_.insert(folders_.begin(), made.begin(), made.end());
    files_.push_back(std::make_unique<juce::TemporaryFile>(output.file));
    output.file = files_.back()->getFile();
  }
  ForEachPlugin(job, [&](const auto& each, int) { names_.add(each.plugin.name); });
  // The settings can be large, and the message thread has a window to draw. So nobody waits for
  // this thread, not even one that cancels.
  std::packaged_task<juce::MemoryBlock()> pack(
      [job = std::move(job)] { return Pack({Kind::kRender, 0, Write(job)}); });
  packed_ = pack.get_future();
  std::thread(std::move(pack)).detach();
}

Exporter::~Exporter() {
  process_.reset();  // Before what it writes to goes.
  files_.clear();
  for (const auto& folder : folders_) folder.deleteFile();  // Which leaves it if it isn't empty.
}

void Exporter::Tick() {
  if (process_ == nullptr) return Finish(juce::Result::fail("The renderer couldn't start"));
  if (packed_.valid() && packed_.wait_for(std::chrono::seconds(0)) == std::future_status::ready)
    process_->channel().Send(packed_.get());
  const auto& board = process_->board();
  if (board.told > 0 && to_ > from_)
    progress = std::clamp((board.position - from_) / (to_ - from_), 0.0, 1.0);
  const auto death = watchdog_->Look();
  for (const auto& packed : process_->channel().Receive(0)) {
    const auto message = Unpack(packed);
    auto why = message.rest.toString();
    for (const auto& file : files_)  // As the player knows it.
      why = why.replace(file->getFile().getFullPathName(), file->getTargetFile().getFullPathName());
    if (message.kind == Kind::kFailed)
      return Finish(juce::Result::fail(names_[message.plugin - 1] + " failed to load: " + why));
    if (message.kind == Kind::kRendered)
      return Finish(why.isEmpty() ? Keep() : juce::Result::fail(why));
  }
  if (!death) return;
  const auto& name = names_[death->plugin - 1];
  Finish(juce::Result::fail(name.isEmpty() ? juce::String("The renderer quit unexpectedly")
                            : death->hung  ? name + " stopped responding"
                                           : name + " crashed"));
}

juce::Result Exporter::Keep() {
  peak_ = process_->board().peak;
  struct Kept {
    juce::File target, before;  // What was there, if anything.
  };
  // A track that adds nothing has none.
  std::erase_if(files_, [&](const auto& file) {
    if (file->getFile().existsAsFile()) return false;
    gone_.push_back(file->getTargetFile());
    return true;
  });
  std::vector<Kept> kept;
  const auto keep = [&](const juce::File& target, juce::TemporaryFile* file) {
    const auto before =
        target.getSiblingFile("." + target.getFileName() + ".before").getNonexistentSibling();
    // The last needs none, as nothing can go wrong after it.
    const bool aside = (file && file == files_.back().get()) || !target.existsAsFile() ||
                       target.moveFileTo(before);
    if (aside && (!file || file->overwriteTargetFileWithTemporary())) {
      kept.push_back({target, before});
      return true;
    }
    if (before.exists()) before.moveFileTo(target);
    for (const auto& each : kept)
      each.before.exists() ? each.before.replaceFileIn(each.target) : each.target.deleteFile();
    return false;
  };
  const auto fail = [](const juce::File& target) {
    return juce::Result::fail("Can't write to " + target.getFullPathName());
  };
  for (const auto& target : gone_)
    if (!keep(target, nullptr)) return fail(target);
  for (const auto& file : files_)
    if (!keep(file->getTargetFile(), file.get())) return fail(file->getTargetFile());
  for (const auto& each : kept) each.before.deleteFile();
  return juce::Result::ok();
}

void Exporter::Finish(const juce::Result& how) {
  stopTimer();
  process_.reset();
  const End end{how, peak_};
  const auto done = std::move(done_);
  done(end);
}

}  // namespace engine
