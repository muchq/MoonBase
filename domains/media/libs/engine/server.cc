#include "domains/media/libs/engine/server.h"

#include <sys/mman.h>

#include <atomic>
#include <cstdlib>
#include <map>
#include <memory>
#include <thread>
#include <utility>

#include "domains/media/libs/engine/channel.h"
#include "domains/media/libs/engine/loader.h"
#include "domains/media/libs/engine/messages.h"

namespace engine {
namespace {

// Notices when a plug-in's settings change, on any thread.
class Loaded final : private juce::AudioProcessorListener {
 public:
  // `changed` if the app hasn't had them yet.
  Loaded(std::unique_ptr<juce::AudioPluginInstance> plugin, int request, bool changed)
      : request(request), plugin_(std::move(plugin)), changed_(changed) {
    plugin_->addListener(this);
  }
  ~Loaded() override { plugin_->removeListener(this); }

  juce::AudioPluginInstance& plugin() { return *plugin_; }

  // Since the last call.
  bool TakeChanged() { return changed_.exchange(false); }

  const int request;

 private:
  void audioProcessorParameterChanged(juce::AudioProcessor*, int, float) override {
    changed_ = true;
  }
  void audioProcessorChanged(juce::AudioProcessor*, const ChangeDetails&) override {
    changed_ = true;
  }

  const std::unique_ptr<juce::AudioPluginInstance> plugin_;
  std::atomic<bool> changed_;
};

class Server final : private juce::Timer {
 public:
  Server(Board& board, int socket) : board_(board), channel_(socket), rack_(board) {
    juce::addHeadlessDefaultFormatsToManager(formats_);
    startTimer(100);
  }

  Rack& rack() { return rack_; }

  // On a thread of its own. Doesn't return.
  [[noreturn]] void Listen() {
    while (!channel_.closed())
      for (const auto& packed : channel_.Receive(50)) {
        auto message = Unpack(packed);
        if (message.kind == Kind::kPlay) {
          rack_.Send(message.track, juce::MidiMessage(message.rest.getData(),
                                                      static_cast<int>(message.rest.getSize())));
        } else {
          juce::MessageManager::callAsync([this, message] { Do(message); });
        }
      }
    std::_Exit(0);  // The app has gone. A plug-in may hang, so none is asked.
  }

 private:
  void Do(const Message& message) {
    Remove(message.track);
    if (message.kind == Kind::kSet) Load(message);
  }

  void Remove(int track) {
    const auto loaded = loaded_.find(track);
    if (loaded == loaded_.end()) return;
    rack_.Remove(track);
    const Running running(board_.message, track);
    loaded_.erase(loaded);
  }

  void Load(const Message& message) {
    const int track = message.track;
    juce::MemoryInputStream in(message.rest, false);
    juce::PluginDescription description;
    if (const auto xml = juce::parseXML(in.readString())) description.loadFromXml(*xml);
    juce::MemoryBlock settings;
    in.readIntoMemoryBlock(settings);

    juce::String error = "There is nothing here that plays " + description.pluginFormatName;
    {
      const Running running(board_.message, track);
      for (auto* const format : formats_.getFormats()) {
        if (format->getName() != description.pluginFormatName) continue;
        auto plugin = engine::Load(*format, description, rack_.rate(), rack_.block(), error);
        if (plugin == nullptr) continue;
        if (!settings.isEmpty())
          plugin->setStateInformation(settings.getData(), static_cast<int>(settings.getSize()));
        loaded_[track] =
            std::make_unique<Loaded>(std::move(plugin), message.request, settings.isEmpty());
      }
    }
    if (const auto loaded = loaded_.find(track); loaded != loaded_.end()) {
      rack_.Add(track, loaded->second->plugin());
      channel_.Send(Pack({Kind::kPlaying, track, message.request}));
    } else {
      channel_.Send(Pack(
          {Kind::kFailed, track, message.request, {error.toRawUTF8(), error.getNumBytesAsUTF8()}}));
    }
  }

  void timerCallback() override {
    for (const auto& [track, loaded] : loaded_) {
      if (!loaded->TakeChanged()) continue;
      juce::MemoryBlock settings;
      {
        const Running running(board_.message, track);
        loaded->plugin().getStateInformation(settings);
      }
      channel_.Send(Pack({Kind::kSettings, track, loaded->request, settings}));
    }
  }

  Board& board_;
  Channel channel_;
  juce::AudioPluginFormatManager formats_;
  Rack rack_;
  std::map<int, std::unique_ptr<Loaded>> loaded_;
};

}  // namespace

int Serve(const std::function<void(Rack&)>& start) {
  void* const shared =
      mmap(nullptr, sizeof(Board), PROT_READ | PROT_WRITE, MAP_SHARED, kBoardFile, 0);
  if (shared == MAP_FAILED) return 1;
  auto& board = *static_cast<Board*>(shared);
  RecordCrashes(board);
  const juce::ScopedJuceInitialiser_GUI juce;
  Server server(board, kChannelFile);
  start(server.rack());
  std::thread([&] { server.Listen(); }).detach();
  juce::MessageManager::getInstance()->runDispatchLoop();
  std::_Exit(0);
}

}  // namespace engine
