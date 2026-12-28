#include "domains/media/libs/audio/testing/page.h"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <map>
#include <regex>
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
  std::string diagrams;  // The Mermaid ones.
};

Page Split(const std::string& markdown) {
  Page page;
  std::istringstream lines(markdown);
  bool fenced = false;
  bool diagram = false;
  for (std::string line; std::getline(lines, line);) {
    if (line.starts_with("```")) {
      fenced = !fenced;
      diagram = fenced && line == "```mermaid";
    } else if (!fenced) {
      page.prose += line + "\n";
    } else if (diagram) {
      page.diagrams += line + "\n";
    }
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
  static const std::regex kLink(R"(\[([^\]]*)\]\(([^)#\s]*)(?:#([^)\s]*))?\))");
  static const std::regex kTest(R"(`(\w+)\.(\w+)`)");
  static const std::regex kCode("`([^`]+)`");
  static const std::regex kFile(R"(\w+\.(?:h|cc|bzl|bazel|md)\b)");
  static const std::regex kColours(R"((?:^|\n)\s*((?:classDef|style|linkStyle|%%\{)[^\n]*))");

  std::vector<std::string> problems;
  const std::string markdown = Read(path);
  const Page page = Split(markdown);
  std::map<std::string, std::string> linked;  // What is in each file, by name.
  std::string prose = page.prose;             // Less what the links say for themselves.

  for (const std::smatch& link : All(page.prose, kLink)) {
    const std::string text = link[1];
    const std::string target = link[2];
    const std::string heading = link[3];
    std::smatch test;
    const bool names_test = std::regex_match(text, test, kTest) && !std::regex_search(text, kFile);
    const std::string whole = link.str();
    prose.replace(prose.find(whole), whole.size(), names_test ? "" : text);
    if (target.find("://") != std::string::npos) continue;

    const fs::path file = target.empty() ? path : (path.parent_path() / target).lexically_normal();
    if (!fs::exists(file)) {
      problems.push_back("no file: " + target);
      continue;
    }
    const std::string contents = fs::is_regular_file(file) ? Read(file) : "";
    if (!target.empty()) linked[file.filename()] += contents;
    if (!heading.empty() && !HasHeading(contents, heading))
      problems.push_back("no heading: " + target + "#" + heading);
    if (names_test && !std::regex_search(contents, std::regex("TEST(?:_F|_P)?\\(" + test.str(1) +
                                                              ",\\s*" + test.str(2) + "\\)")))
      problems.push_back("no test: " + test.str(1) + "." + test.str(2) + " in " + target);
  }

  const std::string named = prose + page.diagrams;
  for (const std::smatch& file : All(named, kFile))
    if (!linked.contains(file.str())) problems.push_back("not linked: " + file.str());

  const auto in_linked = [&](const std::string& word) {
    return std::ranges::any_of(linked, [&](const auto& file) { return Has(file.second, word); });
  };
  for (const std::smatch& span : All(prose, kCode)) {
    const std::string code = span[1];
    if (std::regex_match(code, kFile) || in_linked(code)) continue;
    // A member, which only says its class where it is defined.
    const size_t scope = code.find("::");
    if (scope == std::string::npos || !in_linked(code.substr(0, scope)) ||
        !in_linked(code.substr(scope + 2)))
      problems.push_back("not in a linked file: " + code);
  }

  if (page.diagrams.empty()) problems.push_back("no diagram");
  for (const std::smatch& line : All(page.diagrams, kColours))
    problems.push_back("a diagram sets its colours: " + line.str(1));
  return problems;
}

}  // namespace audio::testing
