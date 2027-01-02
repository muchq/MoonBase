#ifndef DOMAINS_MEDIA_APPS_STUDIO_COMMANDS_H
#define DOMAINS_MEDIA_APPS_STUDIO_COMMANDS_H

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <vector>

#include "domains/media/apps/studio/arrangement.h"
#include "domains/media/apps/studio/files.h"
#include "domains/media/apps/studio/session.h"
#include "domains/media/apps/studio/transport.h"

namespace studio {

// The menus, and the keys that do the same.
class Commands final : public juce::MenuBarModel,
                       public juce::ApplicationCommandTarget,
                       private juce::KeyListener {
 public:
  // All must outlive this.
  Commands(Session& session, Files& files, Transport& transport, Arrangement& arrangement);
  ~Commands() override;

  juce::KeyListener& keys() { return *this; }
  std::function<bool(const juce::KeyPress&)> is_down = [](const juce::KeyPress& key) {
    return key.isCurrentlyDown();
  };

  juce::StringArray getMenuBarNames() override {
    return {"File", "Edit", "Track", "Notes", "Transport", "View"};
  }
  juce::PopupMenu getMenuForIndex(int index, const juce::String&) override;
  void menuItemSelected(int, int) override {}
  // What is about the app and not the song. On a Mac it goes in the app's own menu.
  juce::PopupMenu OfTheApp();
  std::function<void()> on_settings = [] {}, on_about = [] {};
  // Whether the piano is shown, and to have it or not.
  std::function<bool()> piano = [] { return false; };
  std::function<void(bool)> on_piano = [](bool) {};

 private:
  juce::PopupMenu MenuOf(const juce::String& name);
  juce::PopupMenu Recent();
  bool keyPressed(const juce::KeyPress& key, juce::Component* from) override;
  bool keyStateChanged(bool down, juce::Component* from) override;
  juce::ApplicationCommandTarget* getNextCommandTarget() override { return nullptr; }
  void getAllCommands(juce::Array<juce::CommandID>& commands) override;
  void getCommandInfo(juce::CommandID command, juce::ApplicationCommandInfo& info) override;
  bool perform(const InvocationInfo& info) override;

  struct Command;
  const Command& Of(juce::CommandID id) const;

  Files& files_;
  const std::vector<Command> commands_;
  juce::ApplicationCommandManager manager_;
  juce::KeyPress held_;   // The last one, until it is up.
  bool repeats_ = false;  // It is being pressed again without that.
};

}  // namespace studio

#endif
