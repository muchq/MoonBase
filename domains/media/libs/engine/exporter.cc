#include "domains/media/libs/engine/exporter.h"

#include <algorithm>
#include <utility>

#include "domains/media/libs/engine/messages.h"
#include "domains/media/libs/engine/modes.h"
#include "domains/media/libs/engine/process.h"
#include "domains/media/libs/engine/watchdog.h"

namespace engine {

Exporter::Folders::~Folders() {
  for (const auto& folder : made) folder.deleteFile();  // Which leaves it if it isn't empty.
}

Exporter::Exporter(const juce::File& program, const Job& job, std::function<void(const End&)> done,
                   juce::RelativeTime patience)
    : done_(std::move(done)),
      from_(static_cast<double>(job.from)),
      to_(static_cast<double>(job.to)),
      process_(Process::Start(program, kRenderMode)) {
  startTimer(kTickMs);
  if (process_ == nullptr) return;
  const int ticks = static_cast<int>(patience.inMilliseconds()) / kTickMs;
  watchdog_ = std::make_unique<Watchdog>(*process_, ticks, ticks);
  auto written = job;
  for (auto& output : written.outputs) {
    const auto folder = output.file.getParentDirectory();
    if (!folder.exists() && folder.createDirectory().wasOk()) folders_.made.push_back(folder);
    files_.push_back(std::make_unique<juce::TemporaryFile>(output.file));
    output.file = files_.back()->getFile();
    for (const auto& track : output.tracks) names_.add(track.plugin.name);
  }
  process_->channel().Send(Pack({Kind::kRender, 0, Write(written)}));
}

Exporter::~Exporter() {
  process_.reset();  // Before what it writes to goes.
}

void Exporter::Tick() {
  if (process_ == nullptr) return Finish(juce::Result::fail("The export can't be started"));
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
      return Finish(juce::Result::fail(names_[message.plugin - 1] + " can't be loaded: " + why));
    if (message.kind == Kind::kRendered)
      return Finish(why.isEmpty() ? Keep() : juce::Result::fail(why));
  }
  if (!death) return;
  const auto& name = names_[death->plugin - 1];
  Finish(juce::Result::fail(name.isEmpty() ? juce::String("The export ended by itself")
                            : death->hung  ? name + " stopped answering"
                                           : name + " crashed"));
}

juce::Result Exporter::Keep() {
  peak_ = process_->board().peak;
  for (const auto& file : files_)
    if (!file->overwriteTargetFileWithTemporary())
      return juce::Result::fail("Can't write to " + file->getTargetFile().getFullPathName());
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
