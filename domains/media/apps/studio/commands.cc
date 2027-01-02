#include "domains/media/apps/studio/commands.h"

#include <algorithm>
#include <functional>
#include <utility>

namespace studio {
namespace {

constexpr int kNone = 0;  // Of the keys.
constexpr int kPlain = 0, kCommand = juce::ModifierKeys::commandModifier,
              kShift = juce::ModifierKeys::shiftModifier, kWithShift = kCommand | kShift;

constexpr char kApp[] = "MuchQ Studio";
constexpr char kOpen[] = "Open...";

bool Always() { return true; }

// The track that the menu is about, unless that is the main one.
const project::Track* Shown(const Session& session) {
  return project::Find(session.song(), session.shown());
}
bool IsHeard(const Session& session) { return Shown(session) && !Shown(session)->mover; }

constexpr char kClip[] = "Clip", kPoint[] = "Point", kNotes[] = "Notes";

// What the Edit menu is about, or nothing.
juce::String Chosen(Arrangement& arrangement) {
  if (arrangement.roll().spot()) return arrangement.roll().chosen().empty() ? "" : kNotes;
  return arrangement.point() ? kPoint : arrangement.chosen() ? kClip : "";
}

std::function<bool()> HasNotes(Arrangement& arrangement) {
  return [&] { return Chosen(arrangement) == kNotes; };
}

std::function<void()> Nudge(Arrangement& arrangement, int steps, int keys) {
  return [&arrangement, steps, keys] { arrangement.roll().Nudge(steps, keys); };
}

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
    : files_(files),
      commands_{
          {kApp, "About MuchQ Studio", kNone, kPlain, [this] { on_about(); }},
          {kApp, "Settings...", ',', kCommand, [this] { on_settings(); }},
          {"File", "New", 'n', kCommand, [&] { files.New(); }},
          {"File", kOpen, 'o', kCommand, [&] { files.Open(); }},
          {"File", "Save", 's', kCommand, [&] { files.Save(); }},
          {"File", "Save As...", 's', kWithShift, [&] { files.SaveAs(); }},
          {"File", "Import Audio...", 'i', kWithShift,
           [&] { files.Import(static_cast<engine::Tick>(transport.position())); }},
          {"File", "Export Song...", 'e', kCommand, [&] { files.Export(Part::kSong); },
           [&] { return Has(session.song(), Part::kSong); }},
          {"File", "Export Loop...", 'e', kWithShift, [&] { files.Export(Part::kLoop); },
           [&] { return Has(session.song(), Part::kLoop); }},
          {"File", "Export Selection...", kNone, kPlain,
           [&] {
             files.Export(Part::kSelection, arrangement.selection().value_or(engine::Loop()));
           },
           [&] { return arrangement.selection() && !arrangement.roll().spot(); }},
          {"File", "Export Tracks...", kNone, kPlain, [&] { files.Export(Part::kEachTrack); },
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
          {"Edit", "Cut", 'x', kCommand, [&] { arrangement.roll().Cut(); }, HasNotes(arrangement)},
          {"Edit", "Copy", 'c', kCommand, [&] { arrangement.roll().Copy(); },
           HasNotes(arrangement)},
          {"Edit", "Paste", 'v', kCommand, [&] { arrangement.roll().Paste(); },
           [&] { return arrangement.roll().can_paste(); }},
          {"Edit",
           "Duplicate",
           'd',
           kCommand,
           [&] {
             arrangement.roll().spot() ? arrangement.roll().Duplicate()
                                       : arrangement.DuplicateClip();
           },
           [&] { return Chosen(arrangement) == kClip || Chosen(arrangement) == kNotes; },
           {},
           [&] { return Chosen(arrangement) == kPoint ? "" : Chosen(arrangement); }},
          {"Edit",
           "Delete",
           juce::KeyPress::backspaceKey,
           kPlain,
           [&] {
             const auto what = Chosen(arrangement);
             if (what == kNotes) arrangement.roll().Delete();
             if (what == kPoint) arrangement.DeletePoint();
             if (what == kClip) arrangement.DeleteClip();
           },
           [&] { return Chosen(arrangement).isNotEmpty(); },
           {},
           [&] { return Chosen(arrangement); }},
          {"Edit", "Select All", 'a', kCommand, [&] { arrangement.roll().ChooseAll(); },
           [&] { return !arrangement.roll().empty(); }},
          {"Edit", "Select None", juce::KeyPress::escapeKey, kPlain,
           [&] { arrangement.roll().ChooseNone(); }, HasNotes(arrangement)},
          {"Edit", "Split Clip at Playhead", 'b', kCommand,
           [&] { arrangement.SplitClip(static_cast<engine::Tick>(transport.position())); },
           [&] { return arrangement.can_split(static_cast<engine::Tick>(transport.position())); }},
          {"Edit", "Make Clip Unique", kNone, kPlain, [&] { arrangement.UnlinkClip(); },
           [&] { return arrangement.linked(); }},
          {"Edit", "Bounce Clip to New Track", kNone, kPlain, [&] { arrangement.BounceClip(); },
           [&] { return arrangement.can_bounce(); }},
          {"Track", "Add MIDI Track", 't', kCommand, [&] { session.AddTrack(); }},
          {"Track", "Add Audio Track", kNone, kPlain, [&] { session.AddAudioTrack(); }},
          {"Track", "Add Bus", kNone, kPlain, [&] { session.AddBus(); }},
          {"Track", "Rename Track...", kNone, kPlain, [&] { arrangement.RenameTrack(); },
           [&] { return session.shown() > 0 && !arrangement.roll().spot(); }},
          {"Track", "Group into New Bus", kNone, kPlain,
           [&] { session.AddBus(Session::Feed::kOut); }, [&] { return IsHeard(session); }},
          {"Track", "Send to New Bus", kNone, kPlain, [&] { session.AddBus(Session::Feed::kSend); },
           [&] { return IsHeard(session); }},
          {"Track", "Use as Modulator", kNone, kPlain,
           [&] { session.SetMover(!Shown(session)->mover); },
           [&] { return Shown(session) && Shown(session)->instrument; },
           [&] { return Shown(session) && Shown(session)->mover; }},
          {"Track", "Bounce in Place", kNone, kPlain,
           [&] { session.on_bounce({.track = session.shown(), .in_place = true}); },
           [&] { return session.CanBounce(session.shown()); }},
          {"Track", "Bounce to New Track", kNone, kPlain,
           [&] { session.on_bounce({.track = session.shown()}); },
           [&] { return session.CanBounce(session.shown()); }},
          {"Track", "Delete Track", juce::KeyPress::backspaceKey, kCommand,
           [&] { session.DeleteTrack(); }, [&] { return session.shown() > 0; }},
          {"Notes", "Piano Roll", 'p', kCommand,
           [&] { arrangement.ShowNotes(!arrangement.roll().spot()); },
           [&] { return arrangement.has_notes(); },
           [&] { return arrangement.roll().spot().has_value(); }},
          {"Notes", "Pencil", 'b', kPlain,
           [&] { arrangement.roll().SetPencil(!arrangement.roll().pencil()); },
           [&] { return arrangement.roll().spot().has_value(); },
           [&] { return arrangement.roll().pencil(); }},
          {"Notes", "Quantize Notes", 'u', kCommand, [&] { arrangement.roll().Quantize(); },
           [&] { return !arrangement.roll().empty(); }},
          {"Notes", "Move Up", juce::KeyPress::upKey, kPlain, Nudge(arrangement, 0, 1),
           HasNotes(arrangement)},
          {"Notes", "Move Down", juce::KeyPress::downKey, kPlain, Nudge(arrangement, 0, -1),
           HasNotes(arrangement)},
          {"Notes", "Octave Up", juce::KeyPress::upKey, kShift, Nudge(arrangement, 0, 12),
           HasNotes(arrangement)},
          {"Notes", "Octave Down", juce::KeyPress::downKey, kShift, Nudge(arrangement, 0, -12),
           HasNotes(arrangement)},
          {"Notes", "Move Left", juce::KeyPress::leftKey, kPlain, Nudge(arrangement, -1, 0),
           HasNotes(arrangement)},
          {"Notes", "Move Right", juce::KeyPress::rightKey, kPlain, Nudge(arrangement, 1, 0),
           HasNotes(arrangement)},
          {"Transport", "Play", juce::KeyPress::spaceKey, kPlain, [&] { transport.Toggle(); },
           Always, [&] { return transport.playing(); }},
          {"Transport", "Return to Start", juce::KeyPress::returnKey, kPlain,
           [&] { transport.GoTo(0); }},
          {"Transport", "Record", 'r', kCommand, [&] { transport.Record(); }, Always,
           [&] { return transport.recording(); }},
          {"Transport", "Loop", 'l', kCommand, [&] { transport.SetLooping(!transport.looping()); },
           Always, [&] { return transport.looping(); }},
          {"Transport", "Metronome", 'k', kCommand,
           [&] { session.SetMetronome(!session.metronome()); }, Always,
           [&] { return session.metronome(); }},
          {"Transport", "Count-In", 'k', kWithShift,
           [&] { transport.SetCountsIn(!transport.counts_in()); }, Always,
           [&] { return transport.counts_in(); }},
          {"View", "Mixer", 'm', kWithShift, [&] { arrangement.ToggleMixer(); }, Always,
           [&] { return arrangement.mixing(); }},
          {"View", "Full-Height Mixer", kNone, kPlain, [&] { arrangement.ExpandMixer(); },
           [&] { return arrangement.mixing(); },
           [&] { return arrangement.layout() == Layout::kMixer; }},
          {"View", "Zoom In", '=', kCommand, [&] { arrangement.Zoom(2); },
           [&] { return arrangement.layout() != Layout::kMixer; }},
          {"View", "Zoom Out", '-', kCommand, [&] { arrangement.Zoom(0.5); },
           [&] { return arrangement.layout() != Layout::kMixer; }},
          {"View", "Show Piano", kNone, kPlain, [this] { on_piano(!piano()); }, Always,
           [this] { return piano(); }},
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
    if (name == Of(command).menu) {
      menu.addCommandItem(&manager_, command);
      if (juce::String(kOpen) == Of(command).name) menu.addSubMenu("Open Recent", Recent());
    }
  return menu;
}

juce::PopupMenu Commands::Recent() {
  juce::PopupMenu menu;
  const auto& songs = files_.recent();
  const auto name = [](const juce::File& song) { return song.getFileNameWithoutExtension(); };
  for (const auto& song : songs) {
    const bool twice = std::ranges::count(songs, name(song), name) > 1;
    menu.addItem(name(song) + (twice ? " (" + song.getParentDirectory().getFileName() + ")"
                                     : juce::String()),
                 [this, song] { files_.OpenRecent(song); });
  }
  if (songs.empty()) return menu;
  menu.addSeparator();
  menu.addItem("Clear List", [this] { files_.SetRecent({}); });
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
