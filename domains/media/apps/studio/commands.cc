#include "domains/media/apps/studio/commands.h"

#include <array>

#include "domains/media/apps/studio/desk.h"

namespace studio {
namespace {

struct Command {
  const char* menu;
  const char* name;
  char key;
  bool shift;
  void (*run)(Files&, Session&);
  // What it would do, for one that can only do it if there is something.
  juce::String (*what)(const Session&) = nullptr;
};
constexpr std::array<Command, 6> kCommands{{
    {"File", "New", 'n', false, [](auto& files, auto&) { files.New(); }},
    {"File", "Open...", 'o', false, [](auto& files, auto&) { files.Open(); }},
    {"File", "Save", 's', false, [](auto& files, auto&) { files.Save(); }},
    {"File", "Save as...", 's', true, [](auto& files, auto&) { files.SaveAs(); }},
    {"Edit", "Undo", 'z', false, [](auto&, auto& session) { session.Undo(); },
     [](const auto& session) { return session.undoes(); }},
    {"Edit", "Redo", 'z', true, [](auto&, auto& session) { session.Redo(); },
     [](const auto& session) { return session.redoes(); }},
}};

const Command& CommandOf(juce::CommandID id) { return kCommands[static_cast<size_t>(id) - 1]; }

}  // namespace

Commands::Commands(Session& session, Files& files) : session_(session), files_(files) {
  manager_.registerAllCommandsForTarget(this);
  manager_.setFirstCommandTarget(this);
  setApplicationCommandManagerToWatch(&manager_);
}

Commands::~Commands() { setApplicationCommandManagerToWatch(nullptr); }

juce::PopupMenu Commands::getMenuForIndex(int index, const juce::String& name) {
  if (index == 2) return SoundMenu(session_.engine());
  juce::Array<juce::CommandID> commands;
  getAllCommands(commands);
  juce::PopupMenu menu;
  for (const auto command : commands)
    if (name == CommandOf(command).menu) menu.addCommandItem(&manager_, command);
  if (index == 1) return menu;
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
  const auto& [menu, name, key, shift, run, what] = CommandOf(command);
  const auto text = what ? (juce::String(name) + " " + what(session_)).trim() : name;
  info.setInfo(text, name, menu, 0);
  info.setActive(!what || session_.waits() || what(session_).isNotEmpty());
  info.addDefaultKeypress(
      key, juce::ModifierKeys::commandModifier | (shift ? juce::ModifierKeys::shiftModifier : 0));
}

bool Commands::perform(const InvocationInfo& info) {
  CommandOf(info.commandID).run(files_, session_);
  return true;
}

}  // namespace studio
