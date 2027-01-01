#include "domains/media/libs/engine/renderer.h"

#include <juce_audio_processors/juce_audio_processors.h>
#include <sys/resource.h>

#include <cstdlib>
#include <memory>
#include <thread>
#include <utility>
#include <vector>

#include "domains/media/libs/engine/attach.h"
#include "domains/media/libs/engine/channel.h"
#include "domains/media/libs/engine/loader.h"
#include "domains/media/libs/engine/messages.h"
#include "domains/media/libs/engine/render.h"

namespace engine {
namespace {

class Renderer final : private juce::Timer {
 public:
  Renderer(Board& board, int socket) : board_(board), channel_(socket) {
    juce::addDefaultFormatsToManager(formats_);
    startTimer(100);
  }

  // On a thread of its own. Doesn't return.
  [[noreturn]] void Listen() {
    while (!channel_.closed())
      for (const auto& packed : channel_.Receive(50))
        juce::MessageManager::callAsync(
            [this, job = ReadJob(Unpack(packed).rest)]() mutable { Do(std::move(job)); });
    std::_Exit(0);  // The app has what it wants, or doesn't want it any more.
  }

 private:
  // It renders on another thread, as a plug-in may need this one meanwhile.
  void Do(Job job) {
    std::vector<juce::AudioProcessor*> plugins;
    bool failed = false;
    ForEachPlugin(job, [&](auto& each, int number) {
      if (failed) return;
      const Running running(board_.message, number);
      suspects_.push_back(
          std::make_unique<Suspect>(number, each.plugin.fileOrIdentifier.toStdString()));
      juce::String error;
      auto plugin =
          Load(formats_, each.plugin, each.settings, job.rate, kRenderBlock, error, Pace::kOffline);
      failed = plugin == nullptr;
      if (failed) return Say(Kind::kFailed, number, error);
      each.settings.reset();  // Which can be large.
      if constexpr (requires { each.hears; })
        SetSidechain(*plugin, each.hears != 0, job.rate, kRenderBlock);
      if constexpr (requires { each.signals; })
        if (each.signals) TurnOnOutputs(*plugin, job.rate, kRenderBlock);
      plugins.push_back(plugin.get());
      plugins_.push_back(std::move(plugin));
    });
    if (failed) return;
    std::thread([this, job = std::move(job), plugins] {
      Say(Kind::kRendered, 0, Render(job, plugins, board_).getErrorMessage());
    }).detach();
  }

  void Say(Kind kind, int plugin, const juce::String& why) {
    channel_.Send(Pack({kind, plugin, {why.toRawUTF8(), why.getNumBytesAsUTF8()}}));
  }

  void timerCallback() override { ++board_.message.turns; }  // As a plug-in can hang this thread.

  Board& board_;
  Channel channel_;
  juce::AudioPluginFormatManager formats_;
  std::vector<std::unique_ptr<Suspect>> suspects_;
  std::vector<std::unique_ptr<juce::AudioPluginInstance>> plugins_;
};

}  // namespace

int ServeRender() {
  setpriority(PRIO_PROCESS, 0, 10);  // The engine comes first. First here, as threads inherit it.
  auto* const board = Attach();
  if (board == nullptr) return 1;
  Renderer renderer(*board, kChannelFile);
  std::thread([&] { renderer.Listen(); }).detach();
  juce::MessageManager::getInstance()->runDispatchLoop();
  std::_Exit(0);
}

}  // namespace engine
