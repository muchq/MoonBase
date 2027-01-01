#ifndef DOMAINS_MEDIA_APPS_STUDIO_ANSWERS_H
#define DOMAINS_MEDIA_APPS_STUDIO_ANSWERS_H

#include <gtest/gtest.h>

#include <deque>
#include <functional>
#include <utility>
#include <vector>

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
  void ChooseToOpen(const juce::String& what, const juce::File&,
                    std::function<void(juce::File)> answer) override {
    title = what;
    if (chooses_later) return choosing = std::move(answer), void();
    answer(folder);
  }
  void ChooseSounds(const juce::File&,
                    std::function<void(std::vector<juce::File>)> answer) override {
    answer(sounds);
  }
  void ChooseToSave(const juce::String&, const juce::File& where,
                    std::function<void(juce::File)> answer) override {
    suggested = where;
    answer(folder);
  }

  void ShowProgress(const juce::String& what, double& how_far,
                    std::function<void()> on_cancel) override {
    EXPECT_EQ(progress, nullptr);
    exporting = what;
    ++exports;
    progress = &how_far;
    cancel = std::move(on_cancel);
  }
  void EndProgress() override { progress = nullptr; }

  std::deque<const char*> answers;
  juce::File folder, suggested;
  std::vector<juce::File> sounds;
  juce::String title;  // Of the last that it chose to open.
  juce::StringArray asked;
  std::function<void(int)> waiting;
  juce::String exporting;
  int exports = 0;
  double* progress = nullptr;  // While it is shown.
  std::function<void()> cancel;
  bool chooses_later = false;
  std::function<void(juce::File)> choosing;
};

}  // namespace studio

#endif
