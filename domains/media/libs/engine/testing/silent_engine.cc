#include <fcntl.h>
#include <poll.h>
#include <unistd.h>

#include <array>
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <memory>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

#include "domains/media/libs/engine/helper.h"
#include "domains/media/libs/engine/server.h"

namespace {

// Plays to nowhere, at the pace of a sound card. The headset is pulled out after a second, and is
// back once something has tried to open it. Nothing says either.
class Nowhere final : public juce::AudioIODevice {
 public:
  explicit Nowhere(const juce::String& name) : AudioIODevice(name, "Nowhere") {}
  ~Nowhere() override { close(); }

  juce::StringArray getOutputChannelNames() override { return {"Left", "Right"}; }
  juce::StringArray getInputChannelNames() override { return {}; }
  juce::Array<double> getAvailableSampleRates() override { return {Rate()}; }
  juce::Array<int> getAvailableBufferSizes() override { return {256, 480}; }
  int getDefaultBufferSize() override { return 480; }
  juce::String open(const juce::BigInteger&, const juce::BigInteger& out, double,
                    int samples) override {
    if (getName() == "Headset" && pulled_out_.exchange(false)) return "It has gone";
    channels_ = out;
    samples_ = samples;
    open_ = true;
    return {};
  }
  void close() override { stop(), open_ = false; }
  bool isOpen() override { return open_; }
  void start(juce::AudioIODeviceCallback* callback) override {
    callback->audioDeviceAboutToStart(this);
    callback_ = callback;
    playing_ = true;
    thread_ = std::thread([this] { Play(); });
  }
  void stop() override {
    playing_ = false;
    if (thread_.joinable()) thread_.join();
    if (callback_ != nullptr) std::exchange(callback_, nullptr)->audioDeviceStopped();
  }
  bool isPlaying() override { return playing_; }
  juce::String getLastError() override { return {}; }
  int getCurrentBufferSizeSamples() override { return samples_; }
  double getCurrentSampleRate() override { return Rate(); }
  int getCurrentBitDepth() override { return 32; }
  juce::BigInteger getActiveOutputChannels() const override { return channels_; }
  juce::BigInteger getActiveInputChannels() const override { return {}; }
  int getOutputLatencyInSamples() override { return 0; }
  int getInputLatencyInSamples() override { return 0; }

 private:
  // $RATE, if there is one.
  static double Rate() {
    const char* const rate = std::getenv("RATE");
    return rate == nullptr ? 48000 : std::atof(rate);
  }

  void Play() {
    std::vector<float> left(static_cast<size_t>(samples_)), right = left;
    const std::array out{left.data(), right.data()};
    const auto begun = std::chrono::steady_clock::now();
    for (auto next = begun; playing_;) {
      if (getName() == "Headset" && next > begun + std::chrono::seconds(1)) {
        pulled_out_ = true;
        return;
      }
      callback_->audioDeviceIOCallbackWithContext(nullptr, 0, out.data(), 2, samples_, {});
      std::this_thread::sleep_until(
          next += std::chrono::microseconds(static_cast<int>(1e6 * samples_ / Rate())));
    }
  }

  inline static std::atomic<bool> pulled_out_ = false;
  juce::BigInteger channels_;
  int samples_ = 0;
  bool open_ = false;
  std::atomic<bool> playing_ = false;
  juce::AudioIODeviceCallback* callback_ = nullptr;
  std::thread thread_;
};

class NowhereType final : public juce::AudioIODeviceType {
 public:
  NowhereType() : AudioIODeviceType("Nowhere") {}
  void scanForDevices() override {}
  juce::StringArray getDeviceNames(bool input) const override {
    return input ? juce::StringArray() : juce::StringArray{"Speakers", "Headphones", "Headset"};
  }
  int getDefaultDeviceIndex(bool) const override { return 0; }
  int getIndexOfDevice(juce::AudioIODevice* device, bool input) const override {
    return device == nullptr ? -1 : getDeviceNames(input).indexOf(device->getName());
  }
  bool hasSeparateInputsAndOutputs() const override { return true; }
  juce::AudioIODevice* createDevice(const juce::String& output, const juce::String&) override {
    return new Nowhere(output);
  }
};

// One keyboard, played by whoever writes messages of three bytes to the pipe called $KEYBOARD.
class Pipe final : public engine::MidiPorts {
 public:
  std::vector<juce::MidiDeviceInfo> Available() override { return {{"Keyboard", "pipe"}}; }
  std::unique_ptr<Connection> Open(const juce::String&, Receive receive) override {
    return std::make_unique<Reader>(std::move(receive));
  }

 private:
  class Reader final : public Connection {
   public:
    explicit Reader(Receive receive)
        : file_(open(std::getenv("KEYBOARD"), O_RDWR)), thread_([this, receive] {
            pollfd wait{file_, POLLIN, 0};
            std::array<juce::uint8, 3> bytes;
            while (!done_)
              if (poll(&wait, 1, 10) == 1 && read(file_, bytes.data(), 3) == 3)
                receive({bytes.data(), 3});
          }) {}
    ~Reader() override {
      done_ = true;
      thread_.join();
      close(file_);
    }
    bool alive() const override { return true; }

   private:
    const int file_;
    std::atomic<bool> done_ = false;
    std::thread thread_;
  };
};

}  // namespace

int main(int argc, char** argv) {
  if (argc > 1 && std::string_view(argv[1]) == "--render") return *engine::Help(argc, argv);
  return engine::Serve([] { return std::make_unique<NowhereType>(); },
                       [] { return std::make_unique<Pipe>(); });
}
