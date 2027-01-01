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
  kSoundsOffline,  // Holds its level only if nobody waits for it, and it gives way to others.
  kFallsBehind,    // Each block takes longer than it lasts, from now on.
  // On the message thread, a moment later:
  kHangsOnItsTimer,
  kTurnsDown,     // To 0.5, as a player does.
  kDrags,         // The same, over a second and by way of many others.
  kTurnsItself,   // To 0.5, and says so, but nobody took hold of it.
  kHolds,         // Takes hold of it and never lets go.
  kTurnsUp,       // To 0.75, as a player does.
  kTurnsUpLate,   // The same, but its settings say so only the second time they are asked for.
  kTurnsQuietly,  // To 0.75, and doesn't say so.
  // Changes its program, which has the level at 0.75, and shows something on its meter.
  kChangesProgram,
  kFidgets,  // Says over and over that something has changed, when nothing has.
  kMeters,   // Has a meter that moves from now on, and says so, as a compressor does.
  // The next time that:
  kAbortsWhenAsked,  // For its settings.
  kExitsWhenAsked,
  kHangsWhenAsked,
  kSlowWhenAsked,   // Takes three seconds.
  kAbortsAsItGoes,  // It is unloaded.
  kHangsAsItGoes,
  // While its window is open:
  kAbortsInItsWindow,
  kHangsInItsWindow,
  kUpsetsTheScreen,  // With a mistake in what it asks of X.
  kFaults,
};

// What it does as its settings are restored, if they have this level.
constexpr float kDeadlyLevel = 0.9f, kSlowLevel = 0.8f;  // The second takes two seconds.
constexpr float kDeadlyThreadLevel = 0.65f;              // Aborts on a thread of its own.
constexpr float kRewritesLevel = 0.7f;                   // Saves the same otherwise from then on.

// Its level once its window has been on the screen, and it doesn't say so.
constexpr float kSeenLevel = 0.6f;
// With the first, in its window, it says a moment later that it has the second.
constexpr float kRestlessLevel = 0.45f, kRestedLevel = 0.55f;

// FaultyEffect aborts once it hears anything louder. At first it halves what it hears.
constexpr float kLoudEnoughToAbort = 0.9f;
// With this level it is late only half a second after it has its settings.
constexpr float kLateLaterLevel = 0.4f;
// And with this one it hangs, where it would abort.
constexpr float kHangingLevel = 0.3f;
// With this one it takes no sidechain.
constexpr float kNoSidechainLevel = 0.2f;
// With this one it adds as much while its sidechain is on, even if that is silent. It is at first.
constexpr float kShowsSidechainLevel = 0.35f, kSidechainShows = 0.05f;
// It takes as long as Faulty does with kSlowLevel.

}  // namespace engine::testing

#endif
