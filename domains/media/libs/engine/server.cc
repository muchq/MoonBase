#include "domains/media/libs/engine/server.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cstdlib>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <set>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

#include "domains/media/libs/engine/attach.h"
#include "domains/media/libs/engine/audio_out.h"
#include "domains/media/libs/engine/channel.h"
#include "domains/media/libs/engine/loader.h"
#include "domains/media/libs/engine/messages.h"
#include "domains/media/libs/engine/midi_in.h"
#include "domains/media/libs/engine/one_at_a_time.h"
#include "domains/media/libs/engine/rack_player.h"
#include "domains/media/libs/engine/sound_loader.h"
#include "domains/media/libs/engine/turns.h"
#include "domains/media/libs/engine/undo_keys.h"

namespace engine {
namespace {

// What is held on the computer's keyboard, whatever window has the focus. Only X11 has to be asked.
class Keyboard {
 public:
#if JUCE_LINUX
  Keyboard() : display_(X11<void*(const char*)>("XOpenDisplay")(nullptr)) {}
  ~Keyboard() {
    if (display_ != nullptr) X11<int(void*)>("XCloseDisplay")(display_);
  }
  // Of ASCII, which is how X11 numbers them too.
  bool Holds(char key) const {
    if (display_ == nullptr) return true;
    std::array<char, 32> held{};
    X11<int(void*, char*)>("XQueryKeymap")(display_, held.data());
    const unsigned code = X11<unsigned char(void*, unsigned long)>("XKeysymToKeycode")(
        display_, static_cast<unsigned long>(key));
    return (held[code / 8] >> (code % 8) & 1) != 0;
  }

 private:
  template <typename Function>
  Function* X11(const char* name) const {
    return reinterpret_cast<Function*>(x11_.getFunction(name));
  }

  mutable juce::DynamicLibrary x11_{"libX11.so.6"};
  void* const display_;
#else
  bool Holds(char) const { return true; }
#endif
};

// Notices when a plug-in's settings change, on any thread.
class Loaded final : private juce::AudioProcessorListener {
 public:
  // `settings` are how it saves those that the app has, if it has any.
  // Calls `on_touched`, on any thread, with what the player takes hold of, and `on_undo` and
  // `on_keys` with what is held in its window, as Engine does.
  Loaded(std::unique_ptr<Suspect> suspect, std::unique_ptr<juce::AudioPluginInstance> plugin,
         juce::MemoryBlock settings, std::function<void(const juce::String&)> on_touched,
         std::function<void(const juce::String&)> on_keys, std::function<void(bool)> on_undo)
      : on_touched_(std::move(on_touched)),
        on_keys_(std::move(on_keys)),
        on_undo_(std::move(on_undo)),
        suspect_(std::move(suspect)),
        plugin_(std::move(plugin)),
        settings_(std::move(settings)),
        fetches_(settings_.isEmpty() ? 1 : 0),
        knobs_(static_cast<size_t>(plugin_->getParameters().size())) {
    plugin_->addListener(this);
  }
  ~Loaded() override { plugin_->removeListener(this); }

  juce::AudioPluginInstance& plugin() { return *plugin_; }

  // Whether its settings may have changed since they were taken.
  bool due() const { return fetches_ > 0; }
  struct Taken {
    juce::MemoryBlock settings;
    bool drifted;  // As the plug-in said nothing, even as they were taken, and a curve moved it.
    int turn;      // Of the player's, or 0.
  };
  // If they aren't what the app has.
  std::optional<Taken> TakeSettings() {
    Count(fetches_);
    Taken taken;
    plugin_->getStateInformation(taken.settings);
    const bool said = says_ > 0;
    Count(says_);
    taken.turn = turns_.Take(Now());
    if (taken.settings == settings_) return {};
    settings_ = taken.settings;
    taken.drifted = std::exchange(moved_, false) && !said;
    return taken;
  }
  // A curve or a signal has.
  void Moved() {
    moved_ = true;
    turns_.Moved(Now());
  }
  // These, and no others.
  void SetCurved(const std::set<const juce::AudioProcessorParameter*>& parameters) {
    for (size_t i = 0; i < knobs_.size(); ++i)
      knobs_[i].curved = parameters.contains(plugin_->getParameters()[static_cast<int>(i)]);
  }
  bool open() const { return open_; }
  void Restore(const juce::MemoryBlock& settings) {
    plugin_->setStateInformation(settings.getData(), static_cast<int>(settings.getSize()));
    settings_.reset();
    plugin_->getStateInformation(settings_);  // It may save the same otherwise.
    fetches_ = says_ = 0;
    Settle();
  }

  // As they are now, and as they were taken last.
  const Offers& TakeOffers() {
    offers_ = {.sidechain = HasSidechain(*plugin_), .main = plugin_->getMainBusNumOutputChannels()};
    for (const auto* const each : Automatable(*plugin_))
      offers_.parameters.push_back({each->getParameterID().toStdString(),
                                    each->getName(64).toStdString(), each->getValue()});
    const int buses = plugin_->getBusCount(false);
    for (int bus = 0; bus < buses; ++bus) {
      const auto channels = plugin_->getChannelLayoutOfBus(false, bus).getChannelTypes();
      for (const auto channel : channels) {
        juce::StringArray name;
        if (buses > 1 || channels.size() == 1) name.add(plugin_->getBus(false, bus)->getName());
        if (channels.size() > 1) name.add(juce::AudioChannelSet::getChannelTypeName(channel));
        offers_.outputs.push_back(name.joinIntoString(" ").toStdString());
      }
    }
    return offers_;
  }
  const Offers& offers() const { return offers_; }

  void Show() {
    if (window_ == nullptr) {
      suspect_->SetWindow(true);
      window_ = std::make_unique<Window>(
          *plugin_,
          [this] {
            window_.reset();
            suspect_->SetWindow(false);
            open_ = false;
            Settle();
          },
          on_keys_, on_undo_);
      Settle();
      open_ = true;
    }
#if JUCE_MAC
    juce::Process::makeForegroundProcess();
#endif
    window_->setMinimised(false);
    window_->toFront(true);
  }

 private:
  // The plug-in's own, or its controls in a list if it has none.
  class Window final : public juce::DocumentWindow, private juce::Timer {
   public:
    Window(juce::AudioPluginInstance& plugin, std::function<void()> on_close,
           std::function<void(const juce::String&)> on_keys, std::function<void(bool)> on_undo)
        : DocumentWindow(plugin.getName(), juce::Colours::black, minimiseButton | closeButton),
          on_close_(std::move(on_close)),
          on_keys_(std::move(on_keys)) {
      setUsingNativeTitleBar(true);
      auto* editor = plugin.createEditorAndMakeActive();
      if (editor == nullptr) editor = new juce::GenericAudioProcessorEditor(plugin);
      setContentOwned(editor, true);
      setResizable(editor->isResizable(), false);
      centreWithSize(getWidth(), getHeight());
      setVisible(true);
      undo_keys_ = std::make_unique<UndoKeys>(*this, std::move(on_undo));
    }
    ~Window() override {
      undo_keys_.reset();
      Hold({});
      clearContentComponent();
    }

   private:
    static constexpr std::string_view kKeys = "abcdefghijklmnopqrstuvwxyz; ";

    static constexpr int kLooksEveryMs = 20;

    static bool InAShortcut() {
      return juce::ModifierKeys::currentModifiers.isAnyModifierKeyDown();
    }
    static int CodeOf(char key) { return juce::CharacterFunctions::toUpperCase(key); }

    // These come only if the plug-in has no use for the key.
    bool keyPressed(const juce::KeyPress& key) override {
      if (undo_keys_ != nullptr && undo_keys_->Take(key)) return true;
      if (InAShortcut()) return DocumentWindow::keyPressed(key);
      const auto which =
          std::ranges::find_if(kKeys, [&](char each) { return key.isKeyCode(CodeOf(each)); });
      if (which == kKeys.end()) return DocumentWindow::keyPressed(key);
      if (std::exchange(keys_[static_cast<size_t>(which - kKeys.begin())].left, false)) Take();
      return true;  // Or macOS beeps.
    }
    bool keyStateChanged(bool) override { return Take(); }
    void activeWindowStatusChanged() override {
      DocumentWindow::activeWindowStatusChanged();
      // Another gets the rest of them.
      if (!isActiveWindow()) Leave([](char) { return true; });
    }
    // As the plug-in may have taken the focus, and then nothing says that one came up.
    void timerCallback() override {
      Leave([this](char key) { return !keyboard_.Holds(key); });
    }

    // Takes those that are held for up, whatever JUCE says, until they go down again.
    void Leave(const std::function<bool(char)>& which) {
      for (size_t i = 0; i < kKeys.size(); ++i)
        if (keys_[i].down && which(kKeys[i])) keys_[i].left = true;
      Take();
    }
    // Whether anything has changed.
    bool Take() {
      juce::String held;
      for (size_t i = 0; i < kKeys.size(); ++i) {
        auto& key = keys_[i];
        const bool says = juce::KeyPress::isKeyCurrentlyDown(CodeOf(kKeys[i]));
        key.left = key.left && says;
        const bool down = says && !key.left;
        // One that went down in a shortcut is still not a note once Ctrl is up.
        key.note = down && (key.note || (!key.down && !InAShortcut()));
        key.down = down;
        if (key.note) held << kKeys[i];
      }
      return Hold(held);
    }
    bool Hold(const juce::String& held) {
      if (held == held_) return false;
      held_ = held;
      held.isEmpty() ? stopTimer() : startTimer(kLooksEveryMs);
      on_keys_(held);
      return true;
    }

    // Later, as this is still running. The plug-in may be gone by then.
    void closeButtonPressed() override {
      juce::MessageManager::callAsync([window = SafePointer<Window>(this)] {
        if (window == nullptr) return;
        const auto on_close = window->on_close_;  // Which ends it.
        on_close();
      });
    }

    const std::function<void()> on_close_;
    const std::function<void(const juce::String&)> on_keys_;
    struct Key {
      bool down = false, note = false;
      bool left = false;  // To another window, which hears it come up instead.
    };
    std::array<Key, kKeys.size()> keys_{};
    const Keyboard keyboard_;
    std::unique_ptr<UndoKeys> undo_keys_;
    juce::String held_;  // As it was said last.
  };

  // Down, unless it has been set again meanwhile.
  static void Count(std::atomic<int>& left) {
    if (int now = left; now > 0) left.compare_exchange_strong(now, now - 1);
  }
  void Settle() {
    for (auto& knob : knobs_) knob.held = false;
    turns_.Settle(Now());
  }
  static double Now() { return juce::Time::getMillisecondCounterHiRes(); }
  // Twice, as a plug-in can say so before the part of it that is saved has changed.
  void Changed(bool said, Turns::Sign sign) {
    if (said) {
      turns_.Change(sign, open_, Now());
      says_ = 2;
    }
    fetches_ = 2;
  }
  // A meter is a parameter too, but not one that a player turns.
  void audioProcessorParameterChanged(juce::AudioProcessor* plugin, int index, float) override {
    const auto* const parameter = plugin->getParameters()[index];
    const bool curved =
        index < static_cast<int>(knobs_.size()) && knobs_[static_cast<size_t>(index)].curved;
    Changed(parameter == nullptr || parameter->isAutomatable(),
            curved ? Turns::kOther : Turns::kKnob);
  }
  void audioProcessorChanged(juce::AudioProcessor*, const ChangeDetails& what) override {
    Changed(what.nonParameterStateChanged || what.programChanged || what.parameterInfoChanged,
            Turns::kOther);
  }

  void audioProcessorParameterChangeGestureBegin(juce::AudioProcessor* plugin, int index) override {
    const auto* const parameter =
        dynamic_cast<juce::HostedAudioProcessorParameter*>(plugin->getParameters()[index]);
    if (!parameter || !parameter->isAutomatable() || IsProgram(*parameter)) return;
    if (index < static_cast<int>(knobs_.size()) &&
        !knobs_[static_cast<size_t>(index)].held.exchange(true))
      turns_.Begin(index, Now());
    on_touched_(parameter->getParameterID());
  }
  void audioProcessorParameterChangeGestureEnd(juce::AudioProcessor*, int index) override {
    if (index < static_cast<int>(knobs_.size()) &&
        knobs_[static_cast<size_t>(index)].held.exchange(false))
      turns_.End(Now());
  }
  // JUCE has no other way to tell. A plug-in made with it takes hold of this one by itself.
  bool IsProgram(const juce::AudioProcessorParameter& parameter) const {
    const int programs = plugin_->getNumPrograms();
    return programs > 1 && parameter.getNumSteps() == programs &&
           parameter.getText(parameter.getValue(), 128) ==
               plugin_->getProgramName(plugin_->getCurrentProgram()).substring(0, 128);
  }

  const std::function<void(const juce::String&)> on_touched_, on_keys_;
  const std::function<void(bool)> on_undo_;
  const std::unique_ptr<Suspect> suspect_;  // Until all of its code has run.
  const std::unique_ptr<juce::AudioPluginInstance> plugin_;
  std::unique_ptr<Window> window_;
  juce::MemoryBlock settings_;
  Offers offers_ = {};
  std::atomic<int> fetches_, says_ = 0;
  Turns turns_;
  struct Knob {
    std::atomic<bool> held = false, curved = false;
  };
  std::vector<Knob> knobs_;         // By the number of each parameter.
  std::atomic<bool> open_ = false;  // Its window.
  bool moved_ = false;              // Since its settings last changed.
};

class Server final : private juce::Timer {
 public:
  Server(Board& board, int socket, std::unique_ptr<juce::AudioIODeviceType> outputs,
         std::unique_ptr<MidiPorts> ports)
      : board_(board),
        channel_(socket),
        rack_(board),
        player_(rack_, board_.load),
        outputs_(std::move(outputs)),
        ports_(std::move(ports)) {
    juce::addDefaultFormatsToManager(formats_);
    startTimer(100);
  }

  // On a thread of its own. Doesn't return.
  [[noreturn]] void Listen() {
    while (!channel_.closed())
      for (const auto& packed : channel_.Receive(50)) {
        auto message = Unpack(packed);
        if (message.kind == Kind::kPlay) {
          rack_.Send(
              message.plugin,
              juce::MidiMessage(message.rest.getData(), static_cast<int>(message.rest.getSize()),
                                juce::Time::getMillisecondCounterHiRes() * 0.001));
        } else if (message.kind == Kind::kListen) {
          Listen(message.plugin);  // These here, as the message thread may be busy with loading.
        } else if (message.kind == Kind::kNotes) {
          rack_.SetNotes(message.plugin, ReadNotes(message.rest));
        } else if (message.kind == Kind::kSounds) {
          sounds_.Load(message.plugin, ReadSounds(message.rest));
        } else if (message.kind == Kind::kMix) {
          rack_.SetMix(message.plugin, ReadMix(message.rest));
        } else if (message.kind == Kind::kCurves) {
          rack_.SetCurves(message.plugin, ReadCurves(message.rest));
        } else if (message.kind == Kind::kTimeline) {
          const auto timeline = ReadTimeline(message.rest);
          sounds_.SetTimeline(timeline);
          rack_.SetTimeline(timeline);
        } else if (message.kind == Kind::kPlaySong || message.kind == Kind::kCountIn) {
          const double from = ReadTicks(message.rest);
          sounds_.Prepare(from);
          rack_.PlaySong(from, message.kind == Kind::kCountIn);
        } else if (message.kind == Kind::kStopSong) {
          rack_.StopSong();
        } else {
          juce::MessageManager::callAsync(
              [this, message] { tasks_.Run([this, message] { Do(message); }); });
        }
      }
    std::_Exit(0);  // The app has gone. A plug-in may hang, so none is asked.
  }

 private:
  void Do(const Message& message) {
    if (message.kind == Kind::kChoose) Choose(ReadChoice(message.rest));
    if (message.kind == Kind::kLoad) Load(message);
    if (message.kind == Kind::kRestore) Restore(message);
    if (message.kind == Kind::kRemove) Remove(message.plugin);
    if (message.kind == Kind::kChains) SetChains(ReadChains(message.rest));
    if (message.kind == Kind::kShow) Show(message.plugin);
    if (message.kind == Kind::kFetch) Fetch(message.plugin, message.rest);
  }

  // The first thing that the app says, so nothing opens that wasn't chosen.
  void Choose(const Choice& choice) {
    if (!out_) {
      out_.emplace(player_, choice.output, choice.buffer, std::move(outputs_));
      {
        const std::scoped_lock lock(listening_lock_);
        in_.emplace(*ports_, choice.off, To(listening_), &board_.received);
      }
      out_->on_change = in_->on_change = [this] { SayDevices(); };
      return SayDevices();
    }
    const bool keyboards = choice.off != in_->off();
    if (keyboards) in_->TurnOff(choice.off);
    // Only if need be, as it starts the sound again and ends every note. The same choice again is
    // to try for an output that wasn't there.
    if (choice.output != out_->output() || choice.buffer != out_->buffer() ||
        (!keyboards && choice.output.isNotEmpty() && choice.output != out_->Playing()))
      out_->Choose(choice.output, choice.buffer);
  }

  void SayDevices() {
    sounds_.SetRate(rack_.rate());
    const Devices devices{out_->Outputs(),    out_->Playing(),     out_->SampleRate(),
                          out_->BufferSize(), out_->BufferSizes(), in_->Inputs()};
    if (devices == said_) return;
    said_ = devices;
    channel_.Send(Pack({Kind::kDevices, 0, Write(devices)}));
  }

  MidiIn::Send To(int number) {
    return [this, number](const auto& message) { rack_.Send(number, message); };
  }

  // On any thread.
  void Listen(int number) {
    const std::scoped_lock lock(listening_lock_);
    // It would let go of what is held.
    if (std::exchange(listening_, number) == number) return;
    if (in_) in_->SendTo(To(number));
  }

  void Remove(int number) {
    rack_.Remove(number);  // Which has its notes even if it never loaded.
    const auto loaded = loaded_.find(number);
    if (loaded == loaded_.end()) return;
    // The app has let go of it already, so if it fails now nobody is to blame.
    const Running running(board_.message, number);
    loaded_.erase(loaded);
  }

  void Restore(const Message& message) {
    if (const auto loaded = loaded_.find(message.plugin); loaded != loaded_.end()) {
      const Running running(board_.message, message.plugin);
      loaded->second->Restore(message.rest);
    }
    channel_.Send(Pack({Kind::kRestored, message.plugin}));
  }

  void Show(int number) {
    const auto loaded = loaded_.find(number);
    if (loaded == loaded_.end()) return;
    const Running running(board_.message, number);
    loaded->second->Show();
  }

  void Fetch(int request, const juce::MemoryBlock& plugins) {
    std::set<int> only;
    juce::MemoryInputStream in(plugins, false);
    while (!in.isExhausted()) only.insert(in.readInt());
    for (const auto& [number, loaded] : loaded_)
      if (only.empty() || only.contains(number)) SendSettings(number, *loaded, true);
    channel_.Send(Pack({Kind::kFetched, request}));
  }

  void SendSettings(int number, Loaded& loaded, bool asked) {
    if (rack_.TakeMoved(number)) loaded.Moved();
    if (loaded.open()) loaded.SetCurved(rack_.Curved(number));
    if (!asked && !loaded.due()) return;
    const Running running(board_.message, number);
    if (auto last = loaded.offers(); asked && loaded.TakeOffers() != last)
      channel_.Send(Pack({Kind::kOffers, number, Write(loaded.offers())}));
    const auto taken = loaded.TakeSettings();
    if (!taken) return;
    juce::MemoryOutputStream out;
    if (taken->turn != 0) out.writeInt(taken->turn);
    out << taken->settings;
    channel_.Send(Pack({taken->turn != 0 ? Kind::kTurned
                        : taken->drifted ? Kind::kDrifted
                                         : Kind::kSettings,
                        number, out.getMemoryBlock()}));
  }

  void SetChains(const Chains& chains) {
    const auto last = std::exchange(hear_, {}), moved = std::exchange(move_, {});
    auto meanwhile = chains;
    std::vector<int> changing;
    for (const auto& [owner, chain] : chains) {
      if (chain.signals) move_.insert(owner);
      if (const auto loaded = loaded_.find(owner);
          loaded != loaded_.end() && moved.contains(owner) != chain.signals &&
          HasOutputsToSet(loaded->second->plugin(), chain.signals))
        changing.push_back(owner);
      for (const auto& link : chain.links) {
        if (link.hears != 0) hear_.insert(link.number);
        // Whether or not it did as it was told, as one that refuses would again.
        const auto loaded = loaded_.find(link.number);
        if (loaded == loaded_.end() || !HasSidechain(loaded->second->plugin()) ||
            last.contains(link.number) == (link.hears != 0))
          continue;
        changing.push_back(link.number);
        meanwhile[owner].silent = true;  // Or it would be heard without the effect.
      }
    }
    if (!changing.empty()) rack_.SetChains(meanwhile);
    for (const int number : changing) {
      auto& plugin = loaded_.at(number)->plugin();
      rack_.TakeOut(number);
      const Running running(board_.message, number);
      SetBuses(number, plugin);
      rack_.Add(number, plugin);
      if (chains.contains(number)) SendPlaying(number);  // With the names of its outputs.
    }
    rack_.SetChains(chains);
  }

  void Load(const Message& message) {
    const int number = message.plugin;
    juce::MemoryInputStream in(message.rest, false);
    juce::PluginDescription description;
    if (const auto xml = juce::parseXML(in.readString())) description.loadFromXml(*xml);
    juce::MemoryBlock settings;
    in.readIntoMemoryBlock(settings);

    juce::String error;
    std::unique_ptr<Loaded> loaded;
    {
      const Running running(board_.message, number);
      auto suspect = std::make_unique<Suspect>(number, description.fileOrIdentifier.toStdString());
      if (auto plugin =
              engine::Load(formats_, description, settings, rack_.rate(), rack_.block(), error)) {
        if (!settings.isEmpty()) {
          settings.reset();
          plugin->getStateInformation(settings);  // It may save the same otherwise.
        }
        SetBuses(number, *plugin);
        const auto say = [this](Kind kind, int about) {
          return [this, kind, about](const juce::String& what) {
            channel_.Send(Pack({kind, about, {what.toRawUTF8(), what.getNumBytesAsUTF8()}}));
          };
        };
        loaded = std::make_unique<Loaded>(
            std::move(suspect), std::move(plugin), settings, say(Kind::kTouched, number),
            say(Kind::kKeys, 0), [this](bool again) {
              const char byte = 1;
              channel_.Send(Pack({Kind::kUndo, 0, {&byte, again ? size_t{1} : size_t{0}}}));
            });
      }
    }
    if (loaded == nullptr)
      return channel_.Send(
          Pack({Kind::kFailed, number, {error.toRawUTF8(), error.getNumBytesAsUTF8()}}));
    rack_.Add(number, loaded->plugin());
    loaded_[number] = std::move(loaded);
    SendPlaying(number);
  }

  void SetBuses(int number, juce::AudioProcessor& plugin) {
    SetSidechain(plugin, hear_.contains(number), rack_.rate(), rack_.block());
    SetOutputs(plugin, move_.contains(number), rack_.rate(), rack_.block());
  }

  void SendPlaying(int number) {
    channel_.Send(Pack({Kind::kPlaying, number, Write(loaded_.at(number)->TakeOffers())}));
  }

  void timerCallback() override {
    if (out_ && ++ticks_ % (AudioOut::kTickMs / getTimerInterval()) == 0) out_->Tick();
    if (out_) sounds_.SetRate(rack_.rate());
    ++board_.message.turns;  // A plug-in can hang this thread in a timer of its own too.
    if (tasks_.busy()) return;
    tasks_.Run([this] {
      rack_.FollowLatency();
      for (const auto& [number, loaded] : loaded_) SendSettings(number, *loaded, false);
    });
  }

  Board& board_;
  Channel channel_;
  juce::AudioPluginFormatManager formats_;
  Rack rack_;
  RackPlayer player_;
  SoundLoader sounds_{[this](int number, auto sounds) { rack_.SetSounds(number, sounds); },
                      [this] { return board_.position.load(); }};
  std::unique_ptr<juce::AudioIODeviceType> outputs_;  // Until it has begun.
  const std::unique_ptr<MidiPorts> ports_;
  std::optional<AudioOut> out_;
  std::mutex listening_lock_;  // For these two. Once `in_` is there it stays.
  std::optional<MidiIn> in_;
  int listening_ = 0;
  Devices said_;
  int ticks_ = 0;
  OneAtATime tasks_;
  std::map<int, std::unique_ptr<Loaded>> loaded_;
  std::set<int> hear_;  // Those whose sidechain has something.
  std::set<int> move_;  // Those whose outputs move others.
};

}  // namespace

int Serve(const std::function<std::unique_ptr<juce::AudioIODeviceType>()>& outputs,
          const std::function<std::unique_ptr<MidiPorts>()>& ports) {
  auto* const board = Attach();
  if (board == nullptr) return 1;
  Server server(*board, kChannelFile, outputs ? outputs() : nullptr,
                ports ? ports() : std::make_unique<SystemMidi>());
  std::thread([&] { server.Listen(); }).detach();
  juce::MessageManager::getInstance()->runDispatchLoop();
  std::_Exit(0);
}

}  // namespace engine
