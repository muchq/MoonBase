#ifndef DOMAINS_MEDIA_APPS_STUDIO_ANSWERS_H
#define DOMAINS_MEDIA_APPS_STUDIO_ANSWERS_H

#include <gtest/gtest.h>

#include <deque>
#include <functional>
#include <utility>

#include "domains/media/apps/studio/files.h"

namespace studio {

// Answers as the test said it would, in turn. A question that has no answer waits for one.
class Answers final : public Dialogs {
 public:
  void Ask(const juce::String& question, const juce::StringArray& buttons, int,
           std::function<void(int)> answer) override {
    asked.add(question);
    if (answers.empty()) return waiting = std::move(answer), void();
    const int button = buttons.indexOf(answers.front());
    EXPECT_GE(button, 0) << question << ": " << buttons.joinIntoString(", ");
    answers.pop_front();
    answer(button);
  }
  void ChooseToOpen(const juce::File&, std::function<void(juce::File)> answer) override {
    if (chooses_later) return choosing = std::move(answer), void();
    answer(folder);
  }
  void ChooseToSave(const juce::File& where, std::function<void(juce::File)> answer) override {
    suggested = where;
    answer(folder);
  }

  std::deque<const char*> answers;
  juce::File folder, suggested;
  juce::StringArray asked;
  std::function<void(int)> waiting;
  bool chooses_later = false;
  std::function<void(juce::File)> choosing;
};

}  // namespace studio

#endif
