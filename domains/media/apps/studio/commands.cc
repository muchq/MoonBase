#include "domains/media/apps/studio/commands.h"

#include <array>

#include "domains/media/apps/studio/desk.h"

namespace studio {
namespace {

struct Command {
  const char* name;
  char key;
  bool shift;
  void (Files::*run)();
};
constexpr std::array<Command, 4> kCommands{{{"New", 'n', false, &Files::New},
                                            {"Open...", 'o', false, &Files::Open},
                                            {"Save", 's', false, &Files::Save},
                                            {"Save as...", 's', true, &Files::SaveAs}}};

const Command& CommandOf(juce::CommandID id) { return kCommands[static_cast<size_t>(id) - 1]; }

}  // namespace

Commands::Commands(Session& session, Files& files) : session_(session), files_(files) {
  manager_.registerAllCommandsForTarget(this);
  manager_.setFirstCommandTarget(this);
  setApplicationCommandManagerToWatch(&manager_);
}

Commands::~Commands() { setApplicationCommandManagerToWatch(nullptr); }

juce::PopupMenu Commands::getMenuForIndex(int index, const juce::String&) {
  if (index == 1) return SoundMenu(session_.engine());
  juce::Array<juce::CommandID> commands;
  getAllCommands(commands);
  juce::PopupMenu menu;
  for (const auto command : commands) menu.addCommandItem(&manager_, command);
#if !JUCE_MAC  // Which has its own, where every app does.
  menu.addSeparator();
  menu.addItem("Quit", [] { juce::JUCEApplicationBase::getInstance()->systemRequestedQuit(); });
#endif
  return menu;
}

void Commands::getAllCommands(juce::Array<juce::CommandID>& commands) {
  for (int id = 1; id <= static_cast<int>(kCommands.size()); ++id) commands.add(id);
}

void Commands::getCommandInfo(juce::CommandID command, juce::ApplicationCommandInfo& info) {
  const auto& [name, key, shift, run] = CommandOf(command);
  info.setInfo(name, name, "File", 0);
  info.addDefaultKeypress(
      key, juce::ModifierKeys::commandModifier | (shift ? juce::ModifierKeys::shiftModifier : 0));
}

bool Commands::perform(const InvocationInfo& info) {
  (files_.*CommandOf(info.commandID).run)();
  return true;
}

}  // namespace studio
