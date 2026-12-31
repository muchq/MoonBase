#include "domains/media/libs/engine/attach.h"

#include <juce_events/juce_events.h>
#include <sys/mman.h>

#include "domains/media/libs/engine/messages.h"

#if JUCE_MAC
// JUCE calls it from an app's `main`, and has it in no header.
namespace juce {
void initialiseNSApplication();
}
#endif

namespace engine {

Board* Attach() {
  void* const shared =
      mmap(nullptr, sizeof(Board), PROT_READ | PROT_WRITE, MAP_SHARED, kBoardFile, 0);
  if (shared == MAP_FAILED) return nullptr;
  auto* const board = static_cast<Board*>(shared);
  RecordCrashes(*board);
  // As far as JUCE knows this is an app, or a mistake that a plug-in makes with X would end it.
  juce::JUCEApplicationBase::createInstance = []() -> juce::JUCEApplicationBase* {
    return nullptr;
  };
#if JUCE_MAC
  juce::initialiseNSApplication();  // Or there is no message loop to run.
#endif
  static const juce::ScopedJuceInitialiser_GUI juce;
#if JUCE_MAC
  juce::Process::setDockIconVisible(false);  // The app has the only one.
#endif
  return board;
}

}  // namespace engine
