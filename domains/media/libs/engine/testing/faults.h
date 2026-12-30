#ifndef DOMAINS_MEDIA_LIBS_ENGINE_TESTING_FAULTS_H
#define DOMAINS_MEDIA_LIBS_ENGINE_TESTING_FAULTS_H

namespace engine::testing {

// The notes on which Faulty does something else. On any other it holds its level, 0.25 at first.
enum Fault : int {
  kAborts = 1,
  kHangs,
  kExits,
  kOverflowsTheStack,
  kAbortsOnAThreadOfItsOwn,
  kIsKilled,
  // On the message thread, a moment later:
  kTurnsUp,          // To 0.75.
  kAbortsWhenAsked,  // For its settings.
  kHangsWhenAsked,
  kFaults,
};

// It aborts as its settings are restored, if they have this level.
constexpr float kDeadlyLevel = 0.9f;

}  // namespace engine::testing

#endif
