#ifndef DOMAINS_MEDIA_LIBS_PROJECT_SHARED_H
#define DOMAINS_MEDIA_LIBS_PROJECT_SHARED_H

#include <juce_core/juce_core.h>

#include <memory>
#include <utility>

namespace project {

// A value that never changes, which its copies share. So a song can be copied for each step of undo
// and for another thread to save, however large its samplers' settings are.
template <typename T>
class Shared {
 public:
  Shared() : Shared(T()) {}
  Shared(T value) : value_(std::make_shared<const T>(std::move(value))) {}

  const T& operator*() const { return *value_; }
  const T* operator->() const { return value_.get(); }
  operator const T&() const { return *value_; }

  friend bool operator==(const Shared& a, const Shared& b) {
    return a.value_ == b.value_ || *a.value_ == *b.value_;
  }

 private:
  std::shared_ptr<const T> value_;
};

// What a plug-in saves. Each has a name of its own for good, which its file in a project goes by.
class Settings {
 public:
  Settings() = default;
  Settings(juce::MemoryBlock bytes) : Settings(std::move(bytes), juce::Uuid().toString()) {}
  Settings(juce::MemoryBlock bytes, juce::String name)
      : bytes_(std::move(bytes)), name_(std::move(name)) {}

  const juce::MemoryBlock& operator*() const { return *bytes_; }
  const juce::MemoryBlock* operator->() const { return &*bytes_; }
  const juce::String& name() const { return name_; }

  // Whatever their names.
  friend bool operator==(const Settings& a, const Settings& b) { return a.bytes_ == b.bytes_; }

 private:
  Shared<juce::MemoryBlock> bytes_;
  juce::String name_;
};

}  // namespace project

#endif
