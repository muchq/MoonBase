#ifndef DOMAINS_MEDIA_LIBS_AUDIO_TESTING_PAGE_H
#define DOMAINS_MEDIA_LIBS_AUDIO_TESTING_PAGE_H

#include <filesystem>
#include <string>
#include <vector>

namespace audio::testing {

// What a page about the code gets wrong, a line for each. It is right if:
//
// - every [link](like this) in the tree leads to a file, and to a heading if it names one
// - a link reading `Suite.Name` leads to the file with that test, and one reading
//   `file.h` to that file
// - every file it names, in a diagram or other block too, is one that it links to
// - all other `code` is in a file that it links to, and pages don't count
// - it has a Mermaid diagram, which leaves the colours to GitHub's theme
std::vector<std::string> Problems(const std::filesystem::path& page);

}  // namespace audio::testing

#endif
