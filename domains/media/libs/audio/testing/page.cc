#include "domains/media/libs/audio/testing/page.h"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <regex>
#include <set>
#include <sstream>

namespace audio::testing {
namespace {

namespace fs = std::filesystem;

std::string Read(const fs::path& path) {
  std::ostringstream text;
  text << std::ifstream(path).rdbuf();
  return text.str();
}

struct Page {
  std::string prose;     // All but the fenced blocks.
  std::string blocks;    // Those.
  std::string diagrams;  // The Mermaid ones among them.
};

Page Split(const std::string& markdown) {
  Page page;
  std::istringstream lines(markdown);
  bool fenced = false;
  bool diagram = false;
  for (std::string line; std::getline(lines, line);) {
    if (line.starts_with("```") || line.starts_with("~~~")) {
      fenced = !fenced;
      diagram = fenced && line.substr(3).starts_with("mermaid");
      continue;
    }
    (fenced ? page.blocks : page.prose) += line + "\n";
    if (diagram) page.diagrams += line + "\n";
  }
  return page;
}

std::vector<std::smatch> All(const std::string& text, const std::regex& pattern) {
  return {std::sregex_iterator(text.begin(), text.end(), pattern), std::sregex_iterator()};
}

// As GitHub names a heading in a link.
std::string Anchor(const std::string& heading) {
  std::string anchor;
  for (const unsigned char c : heading) {
    if (c == ' ') anchor += '-';
    if (std::isalnum(c) || c == '-' || c == '_') anchor += static_cast<char>(std::tolower(c));
  }
  return anchor;
}

bool HasHeading(const std::string& markdown, const std::string& anchor) {
  static const std::regex kHeading("(?:^|\n)#+ ([^\n]+)");
  return std::ranges::any_of(All(Split(markdown).prose, kHeading), [&](const std::smatch& heading) {
    return Anchor(heading[1]) == anchor;
  });
}

// As a word of its own, not the start of a longer one.
bool Has(const std::string& text, const std::string& word) {
  const auto joins = [](char a, char b) {
    const auto in_word = [](unsigned char c) { return std::isalnum(c) || c == '_'; };
    return in_word(a) && in_word(b);
  };
  for (size_t at = text.find(word); at != std::string::npos; at = text.find(word, at + 1)) {
    const size_t end = at + word.size();
    if ((at == 0 || !joins(text[at - 1], word.front())) &&
        (end == text.size() || !joins(word.back(), text[end])))
      return true;
  }
  return false;
}

}  // namespace

std::vector<std::string> Problems(const fs::path& path) {
  if (!fs::is_regular_file(path)) return {"no page"};
  static const std::regex kLink(R"re(\[([^\]]*)\]\(([^)#\s]*)(?:#([^)\s]*))?(?:\s+"[^"]*")?\))re");
  static const std::regex kFile(R"((?:[\w-]+/)*\w+\.(?:h|cc|bzl|bazel|md)\b)");
  static const std::regex kTest(R"(`(\w+)\.(\w+)`)");
  static const std::regex kCode("`([^`]+)`");
  static const std::regex kColours(
      R"((?:^|[\n;])\s*((?:(?:classDef|style|linkStyle)\b|%%\{|config:)[^\n;]*))");

  std::vector<std::string> problems;
  const Page page = Split(Read(path));
  std::set<std::string> linked;    // Paths.
  std::string code;                // What is in them.
  std::string prose = page.prose;  // Less what the links say for themselves.

  for (const std::smatch& link : All(page.prose, kLink)) {
    const std::string text = link[1];
    const std::string target = link[2];
    const std::string heading = link[3];
    const bool outside = target.find("://") != std::string::npos;
    const fs::path file = target.empty() ? path : (path.parent_path() / target).lexically_normal();

    std::smatch name;
    const bool names_file = std::regex_search(text, name, kFile);
    if (names_file && !outside && file.filename() != fs::path(name.str()).filename())
      problems.push_back(name.str() + " leads to " + target);
    const bool names_test = !names_file && std::regex_match(text, name, kTest);
    const std::string whole = link.str();
    prose.replace(prose.find(whole), whole.size(), names_test ? "" : text);

    if (!outside && !fs::exists(file)) {
      problems.push_back("no file: " + target);
      continue;
    }
    const std::string contents = !outside && fs::is_regular_file(file) ? Read(file) : "";
    if (names_test && !std::regex_search(contents, std::regex("TEST(?:_F|_P)?\\(" + name.str(1) +
                                                              ",\\s*" + name.str(2) + "\\)")))
      problems.push_back("no test: " + name.str(1) + "." + name.str(2) + " in " + target);
    if (outside) continue;
    if (!heading.empty() && !HasHeading(contents, heading))
      problems.push_back("no heading: " + target + "#" + heading);
    if (!target.empty()) linked.insert("/" + file.string());
    if (file.extension() != ".md") code += contents + "\n";
  }

  const std::string named = prose + page.blocks;
  for (const std::smatch& file : All(named, kFile))
    if (std::ranges::none_of(linked,
                             [&](const std::string& to) { return to.ends_with("/" + file.str()); }))
      problems.push_back("not linked: " + file.str());

  for (const std::smatch& match : All(prose, kCode)) {
    std::string span = match[1];
    std::ranges::replace(span, '\n', ' ');
    if (std::regex_match(span, kFile) || Has(code, span)) continue;
    // A member, which only says its class where it is defined.
    const size_t scope = span.find("::");
    if (scope == std::string::npos || !Has(code, span.substr(0, scope)) ||
        !Has(code, span.substr(scope + 2)))
      problems.push_back("not in a linked file: " + span);
  }

  if (page.diagrams.empty()) problems.push_back("no diagram");
  for (const std::smatch& line : All(page.diagrams, kColours))
    problems.push_back("a diagram sets its colours: " + line.str(1));
  return problems;
}

}  // namespace audio::testing
