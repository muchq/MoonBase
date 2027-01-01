#include "domains/media/apps/studio/commands.h"

#include <functional>
#include <utility>

namespace studio {
namespace {

constexpr int kNone = 0;  // Of the keys.
constexpr int kPlain = 0, kCommand = juce::ModifierKeys::commandModifier,
              kWithShift = kCommand | juce::ModifierKeys::shiftModifier;

constexpr char kApp[] = "MuchQ Studio";

bool Always() { return true; }

}  // namespace

struct Commands::Command {
  const char* menu;
  const char* name;
  int key, modifiers;
  std::function<void()> run;
  std::function<bool()> can = Always;
  std::function<bool()> on = {};  // If it turns something on and off.
  // What it would do, to say after its name.
  std::function<juce::String()> what = [] { return juce::String(); };
};

Commands::Commands(Session& session, Files& files, Transport& transport, Arrangement& arrangement)
    : commands_{
          {kApp, "About MuchQ Studio", kNone, kPlain, [this] { on_about(); }},
          {kApp, "Settings...", ',', kCommand, [this] { on_settings(); }},
          {"File", "New", 'n', kCommand, [&] { files.New(); }},
          {"File", "Open...", 'o', kCommand, [&] { files.Open(); }},
          {"File", "Save", 's', kCommand, [&] { files.Save(); }},
          {"File", "Save as...", 's', kWithShift, [&] { files.SaveAs(); }},
          {"File", "Export song...", 'e', kCommand, [&] { files.Export(Part::kSong); },
           [&] { return Has(session.song(), Part::kSong); }},
          {"File", "Export loop...", 'e', kWithShift, [&] { files.Export(Part::kLoop); },
           [&] { return Has(session.song(), Part::kLoop); }},
          {"File", "Export selection...", kNone, kPlain,
           [&] {
             files.Export(Part::kSelection, arrangement.selection().value_or(engine::Loop()));
           },
           [&] { return arrangement.selection() && !arrangement.roll().spot(); }},
          {"File", "Export each track...", kNone, kPlain, [&] { files.Export(Part::kEachTrack); },
           [&] { return Has(session.song(), Part::kEachTrack); }},
          {"Edit",
           "Undo",
           'z',
           kCommand,
           [&] { session.Undo(); },
           [&] { return session.waits() || session.undoes().isNotEmpty(); },
           {},
           [&] { return session.undoes(); }},
          {"Edit",
           "Redo",
           'z',
           kWithShift,
           [&] { session.Redo(); },
           [&] { return session.waits() || session.redoes().isNotEmpty(); },
           {},
           [&] { return session.redoes(); }},
          {"Edit", "Duplicate clip", 'd', kCommand, [&] { arrangement.DuplicateClip(); },
           [&] { return arrangement.chosen() && !arrangement.roll().spot(); }},
          {"Edit", "Unlink clip", kNone, kPlain, [&] { arrangement.UnlinkClip(); },
           [&] { return arrangement.linked(); }},
          {"Edit", "Delete clip", juce::KeyPress::backspaceKey, kPlain,
           [&] { arrangement.DeleteClip(); },
           [&] { return arrangement.chosen() && !arrangement.roll().spot(); }},
          {"Edit", "Delete point", juce::KeyPress::backspaceKey, kPlain,
           [&] { arrangement.DeletePoint(); },
           [&] { return arrangement.point() && !arrangement.roll().spot(); }},
          {"Track", "Add track", 't', kCommand, [&] { session.AddTrack(); }},
          {"Track", "Add bus", kNone, kPlain, [&] { session.AddBus(); }},
          {"Track", "Delete track", juce::KeyPress::backspaceKey, kCommand,
           [&] { session.DeleteTrack(); }, [&] { return session.track() != 0; }},
          {"Notes", "Piano roll", 'p', kCommand,
           [&] { arrangement.ShowNotes(!arrangement.roll().spot()); },
           [&] { return arrangement.chosen().has_value(); },
           [&] { return arrangement.roll().spot().has_value(); }},
          {"Notes", "Choose all notes", 'a', kCommand, [&] { arrangement.roll().ChooseAll(); },
           [&] { return !arrangement.roll().empty(); }},
          {"Notes", "Quantize notes", 'u', kCommand, [&] { arrangement.roll().Quantize(); },
           [&] { return !arrangement.roll().empty(); }},
          {"Notes", "Delete notes", juce::KeyPress::backspaceKey, kPlain,
           [&] { arrangement.roll().Delete(); },
           [&] { return !arrangement.roll().chosen().empty(); }},
          {"Play", "Play", juce::KeyPress::spaceKey, kPlain, [&] { transport.Toggle(); }, Always,
           [&] { return transport.playing(); }},
          {"Play", "Back to the start", juce::KeyPress::returnKey, kPlain,
           [&] { transport.GoTo(0); }},
          {"Play", "Record", 'r', kCommand, [&] { transport.Record(); }, Always,
           [&] { return transport.recording(); }},
          {"Play", "Loop", 'l', kCommand, [&] { transport.SetLooping(!transport.looping()); },
           Always, [&] { return transport.looping(); }},
          {"Play", "Metronome", 'k', kCommand, [&] { session.SetMetronome(!session.metronome()); },
           Always, [&] { return session.metronome(); }},
          {"Play", "Count in", 'k', kWithShift,
           [&] { transport.SetCountsIn(!transport.counts_in()); }, Always,
           [&] { return transport.counts_in(); }},
          {"Play", "Zoom in", '=', kCommand, [&] { arrangement.Zoom(2); }},
          {"Play", "Zoom out", '-', kCommand, [&] { arrangement.Zoom(0.5); }},
      } {
  manager_.registerAllCommandsForTarget(this);
  manager_.setFirstCommandTarget(this);
  setApplicationCommandManagerToWatch(&manager_);
}

Commands::~Commands() { setApplicationCommandManagerToWatch(nullptr); }

const Commands::Command& Commands::Of(juce::CommandID id) const {
  return commands_[static_cast<size_t>(id) - 1];
}

juce::PopupMenu Commands::MenuOf(const juce::String& name) {
  juce::Array<juce::CommandID> commands;
  getAllCommands(commands);
  juce::PopupMenu menu;
  for (const auto command : commands)
    if (name == Of(command).menu) menu.addCommandItem(&manager_, command);
  return menu;
}

juce::PopupMenu Commands::OfTheApp() { return MenuOf(kApp); }

juce::PopupMenu Commands::getMenuForIndex(int, const juce::String& name) {
  auto menu = MenuOf(name);
#if !JUCE_MAC
  if (name == "File") {
    menu.addSeparator();
    const auto of_the_app = OfTheApp();
    for (juce::PopupMenu::MenuItemIterator each(of_the_app); each.next();)
      menu.addItem(each.getItem());
    menu.addItem("Quit", [] { juce::JUCEApplicationBase::getInstance()->systemRequestedQuit(); });
  }
#endif
  return menu;
}

void Commands::getAllCommands(juce::Array<juce::CommandID>& commands) {
  for (int id = 1; id <= static_cast<int>(commands_.size()); ++id) commands.add(id);
}

void Commands::getCommandInfo(juce::CommandID id, juce::ApplicationCommandInfo& info) {
  const auto& command = Of(id);
  info.setInfo((juce::String(command.name) + " " + command.what()).trim(), command.name,
               command.menu, 0);
  info.setActive(command.can());
  info.setTicked(command.on && command.on());
  if (command.key != kNone) info.addDefaultKeypress(command.key, command.modifiers);
  if (command.key == juce::KeyPress::backspaceKey)
    info.addDefaultKeypress(juce::KeyPress::deleteKey, command.modifiers);
}

bool Commands::perform(const InvocationInfo& info) {
  const auto& command = Of(info.commandID);
  if (!command.on || !repeats_) command.run();
  return true;
}

bool Commands::keyPressed(const juce::KeyPress& key, juce::Component* from) {
  repeats_ = key == std::exchange(held_, key);
  const bool used = manager_.getKeyMappings()->keyPressed(key, from);
  repeats_ = false;
  return used;
}

bool Commands::keyStateChanged(bool down, juce::Component* from) {
  if (!is_down(held_)) held_ = {};
  return manager_.getKeyMappings()->keyStateChanged(down, from);
}

}  // namespace studio
