#ifndef DOMAINS_MEDIA_APPS_STUDIO_COMMANDS_H
#define DOMAINS_MEDIA_APPS_STUDIO_COMMANDS_H

#include <juce_gui_basics/juce_gui_basics.h>

#include <vector>

#include "domains/media/apps/studio/arrangement.h"
#include "domains/media/apps/studio/files.h"
#include "domains/media/apps/studio/session.h"
#include "domains/media/apps/studio/transport.h"

namespace studio {

// The menus, and the keys that do the same.
class Commands final : public juce::MenuBarModel, public juce::ApplicationCommandTarget {
 public:
  // All must outlive this.
  Commands(Session& session, Files& files, Transport& transport, Arrangement& arrangement);
  ~Commands() override;

  juce::KeyListener& keys() { return *manager_.getKeyMappings(); }

  juce::StringArray getMenuBarNames() override {
    return {"File", "Edit", "Track", "Play", "Sound"};
  }
  juce::PopupMenu getMenuForIndex(int index, const juce::String&) override;
  void menuItemSelected(int, int) override {}

 private:
  juce::ApplicationCommandTarget* getNextCommandTarget() override { return nullptr; }
  void getAllCommands(juce::Array<juce::CommandID>& commands) override;
  void getCommandInfo(juce::CommandID command, juce::ApplicationCommandInfo& info) override;
  bool perform(const InvocationInfo& info) override;

  struct Command;
  const Command& Of(juce::CommandID id) const;

  Session& session_;
  const std::vector<Command> commands_;
  juce::ApplicationCommandManager manager_;
};

}  // namespace studio

#endif
