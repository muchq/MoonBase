#ifndef DOMAINS_MEDIA_LIBS_ENGINE_RENDER_H
#define DOMAINS_MEDIA_LIBS_ENGINE_RENDER_H

#include <juce_audio_processors/juce_audio_processors.h>

#include <vector>

#include "domains/media/libs/engine/board.h"
#include "domains/media/libs/engine/job.h"

namespace engine {

// The most samples that it asks a plug-in for at once.
inline constexpr int kRenderBlock = 512;
// It has rung out once it has been this quiet for so long, in seconds. If it never is, it fades out
// over the last second that it has.
inline constexpr float kQuiet = 1e-4f;
inline constexpr double kQuietFor = 2.0, kLongestRing = 30.0;

// Writes `job` as fast as it can, with the samples that Rack would play live, as floating point so
// that nothing is clipped. `plugins` are its own in ForEachPlugin's order, ready to play. `board`
// has their numbers from there, and the peak of the files. A track that adds nothing to the mix
// gets no file.
juce::Result Render(const Job& job, const std::vector<juce::AudioProcessor*>& plugins,
                    Board& board);

}  // namespace engine

#endif
