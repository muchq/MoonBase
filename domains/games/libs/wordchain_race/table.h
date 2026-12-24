#ifndef DOMAINS_GAMES_LIBS_WORDCHAIN_RACE_TABLE_H
#define DOMAINS_GAMES_LIBS_WORDCHAIN_RACE_TABLE_H

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "absl/status/status.h"
#include "absl/status/statusor.h"
#include "domains/games/libs/wordchain_race/dictionary.h"

namespace wordchain_race {

/// The most runners a race seats.
inline constexpr int kMaxRunners = 4;

/// One runner's climb: the words played after the start, in order.
struct Runner {
  std::string player_id;
  std::vector<std::string> ladder;
  /// When the ladder reached the target.
  std::optional<int64_t> finished_ms;
  /// Left the table. A runner who left keeps their ladder and any finish,
  /// and plays no more.
  bool left = false;
  /// Seated, but not in this race: nothing is played, and nobody waits.
  bool sitting_out = false;
  bool operator==(const Runner&) const = default;
};

/// How a race ended.
enum class Ending {
  /// A heads-up racer finished, or a regular room race settled.
  kFinished,
  /// The clock ran out.
  kTimeout,
  /// Too few runners stayed to race on.
  kLeave,
};

/// A race: every runner climbs the same puzzle on their own ladder, against
/// one clock.
///
///   - A word is a dictionary word one letter from the runner's last (the
///     start, before any), never one their ladder already holds. Reaching
///     the target finishes the runner and ends a heads-up race.
///   - A runner may take back their last word until they finish.
///   - In a regular room race, the winner is the finisher with the fewest words, the earlier finish
///     breaking a tie; finishers level on both share the win. Nobody wins
///     if nobody finished. A finish on par
///     (optimal - 1 words) cannot be beaten, so it ends the race.
///
/// How far before a race's start a word is still taken: instances' clocks
/// differ by about this much, and a countdown is 3 s.
inline constexpr int64_t kStartSlackMs = 1000;

/// A seat is a runner's place among those still seated, the hub's roster
/// order: a runner who leaves gives up their seat but stays in the race.
class Race {
 public:
  /// The race starts `start_delay_ms` after it opens (a quick race's
  /// countdown), and its clock runs from the start; nothing is played
  /// before it.
  [[nodiscard]] static absl::StatusOr<Race> open(std::vector<std::string> players, Puzzle puzzle,
                                                 int64_t now_ms, int64_t duration_ms,
                                                 int64_t start_delay_ms = 0,
                                                 bool first_finish_wins = false,
                                                 const std::vector<std::string>& sitting_out = {});
  /// The full truth, for a stored row: refused unless every ladder is a
  /// chain from the start that finishes exactly when it reaches the target,
  /// and `ending` is set exactly when the race is over. The dictionary is
  /// not consulted; play already was.
  [[nodiscard]] static absl::StatusOr<Race> restore(Puzzle puzzle, std::vector<Runner> runners,
                                                    int64_t started_ms, int64_t deadline_ms,
                                                    std::optional<Ending> ending,
                                                    bool first_finish_wins = false);

  [[nodiscard]] absl::StatusOr<Race> play(int seat, std::string_view word,
                                          const Dictionary& dictionary, int64_t now_ms) const;
  [[nodiscard]] absl::StatusOr<Race> retract(int seat, int64_t now_ms) const;
  /// The runner at `seat` leaves; the race ends if everyone still seated
  /// has finished.
  [[nodiscard]] absl::StatusOr<Race> leave(int seat) const;

  /// In play past its deadline: the hub's sweep ends it with expire.
  [[nodiscard]] bool timeUp(int64_t now_ms) const;
  /// Ended on the clock; refused unless timeUp(now_ms), so a replay against
  /// a newer race cannot end it.
  [[nodiscard]] absl::StatusOr<Race> expire(int64_t now_ms) const;
  /// Ended because too few runners stayed; a table closing does this.
  [[nodiscard]] Race endByLeave() const;

  [[nodiscard]] bool isOver() const { return ending_.has_value(); }
  [[nodiscard]] bool firstFinishWins() const { return first_finish_wins_; }
  /// One runner, racing alone for practice.
  [[nodiscard]] bool practice() const { return runners_.size() == 1; }
  [[nodiscard]] const std::optional<Ending>& ending() const { return ending_; }
  /// The best finishers, seated or not, once the race is over, in the order
  /// they joined: one, unless several share the fewest words and the same
  /// finish; none if nobody finished.
  [[nodiscard]] std::vector<std::string> winners() const;
  /// Finishers best first (fewest words, then earliest; level ones in the
  /// order they joined), then everyone else in the order they joined.
  [[nodiscard]] std::vector<std::string> standings() const;

  [[nodiscard]] const Puzzle& puzzle() const { return puzzle_; }
  /// Every runner, seated or not, in the order they joined.
  [[nodiscard]] const std::vector<Runner>& runners() const { return runners_; }
  [[nodiscard]] int64_t startedMs() const { return started_ms_; }
  [[nodiscard]] int64_t deadlineMs() const { return deadline_ms_; }
  /// The seated runners, by seat.
  [[nodiscard]] std::vector<std::string> players() const;
  /// `id`'s seat, or -1.
  [[nodiscard]] int playerIndex(std::string_view id) const;

 private:
  Race(Puzzle puzzle, std::vector<Runner> runners, int64_t started_ms, int64_t deadline_ms,
       std::optional<Ending> ending, bool first_finish_wins)
      : puzzle_(std::move(puzzle)),
        runners_(std::move(runners)),
        started_ms_(started_ms),
        deadline_ms_(deadline_ms),
        ending_(ending),
        first_finish_wins_(first_finish_wins) {}

  /// The runners_ index of `seat`, or -1.
  [[nodiscard]] int runnerOf(int seat) const;
  [[nodiscard]] absl::StatusOr<int> playable(int seat, int64_t now_ms) const;
  /// The ending play has reached, if any, under the race's finish rule.
  [[nodiscard]] std::optional<Ending> settled() const;

  Puzzle puzzle_;
  std::vector<Runner> runners_;
  int64_t started_ms_ = 0;
  int64_t deadline_ms_ = 0;
  std::optional<Ending> ending_;
  bool first_finish_wins_ = false;
};

/// A line of the table's score sheet: how one race ended, and its winners,
/// none if nobody finished.
struct RaceScore {
  std::vector<std::string> winners;
  Ending ending = Ending::kFinished;
  bool operator==(const RaceScore&) const = default;
};

/// The line a finished race scores.
[[nodiscard]] RaceScore ScoreOf(const Race& finished);

/// How long an invitation to the next race stands, and how long the race it
/// starts counts down.
inline constexpr int64_t kNextRaceWaitMs = 30'000;
inline constexpr int64_t kNextRaceCountdownMs = 3'000;

/// An invitation to the table's next race, on the asker's puzzle and clock,
/// and who has answered. Whoever is in neither list has not.
struct NextRace {
  Puzzle puzzle;
  int64_t duration_ms = 0;
  int64_t expires_ms = 0;
  std::string asked_by;
  /// In the order they agreed, the asker among them.
  std::vector<std::string> in;
  std::vector<std::string> out;
  bool operator==(const NextRace&) const = default;
};

/// A race table: one to kMaxRunners seats racing one puzzle after another.
///
///   - A race's end is a line on the score sheet; the table stays open for
///     the next, on a fresh puzzle.
///   - Runners agree to the next race: one asks, and it starts once every
///     seat has answered and two or more are in, whoever declined sitting
///     it out. Silence declines at the deadline. The invitation ends if its
///     asker withdraws, fewer than two are in, or anyone leaves.
///   - A leave gives up the seat. With fewer than two seats left the table
///     closes, and a race in play ends by leave, its best finisher (if any)
///     winning.
///   - A table of one practises: it stays open until its runner leaves.
class Table {
 public:
  [[nodiscard]] static absl::StatusOr<Table> open(std::vector<std::string> players, Puzzle puzzle,
                                                  int64_t now_ms, int64_t duration_ms,
                                                  int64_t start_delay_ms = 0,
                                                  bool first_finish_wins = false);
  /// The full truth, for a stored row: refused unless a finished race's
  /// line ends the sheet, an invitation stands only between races with an
  /// answer owed, the table is closed exactly when fewer seats
  /// remain than it stays open with, its race over then, and only a closed table's close
  /// ended a race.
  [[nodiscard]] static absl::StatusOr<Table> restore(Race race, std::vector<RaceScore> score_sheet,
                                                     bool closed, bool ended_by_close,
                                                     std::optional<NextRace> next_race = {});

  /// A change to the race in play; a race it ends is scored. Refused
  /// between races and once the table is closed.
  [[nodiscard]] absl::StatusOr<Table> inRace(
      const std::function<absl::StatusOr<Race>(const Race&)>& change) const;
  /// The next race for every seat at once, unasked: a practice table's.
  /// Only between races.
  [[nodiscard]] absl::StatusOr<Table> next(Puzzle puzzle, int64_t now_ms, int64_t duration_ms,
                                           int64_t start_delay_ms = 0) const;
  /// The runner at `seat` is in for the next race: asks for one on
  /// `puzzle`, or agrees to the one asked, whose puzzle and clock stand.
  [[nodiscard]] absl::StatusOr<Table> wantNext(int seat, Puzzle puzzle, int64_t now_ms,
                                               int64_t duration_ms) const;
  /// The runner at `seat` is out of the race asked; the asker's ends it.
  /// Past the deadline, either answer finds the invitation settled as the
  /// sweep would settle it; a race that starts stands, and a want made
  /// after an invitation lapsed asks afresh.
  [[nodiscard]] absl::StatusOr<Table> declineNext(int seat, int64_t now_ms) const;
  /// An invitation past its deadline, which settleNext closes.
  [[nodiscard]] bool nextRaceDue(int64_t now_ms) const;
  /// The invitation settled without the answers still owed; refused unless
  /// nextRaceDue(now_ms), so a replay cannot close a newer one.
  [[nodiscard]] absl::StatusOr<Table> settleNext(int64_t now_ms) const;
  [[nodiscard]] const std::optional<NextRace>& nextRace() const { return next_race_; }
  [[nodiscard]] absl::StatusOr<Table> removePlayer(int seat) const;

  /// Closed: too few seats left.
  [[nodiscard]] bool isOver() const { return closed_; }
  /// A table of one: its runner races alone, for practice.
  [[nodiscard]] bool practice() const { return race_.practice(); }
  /// The close ended the race in play, which the sheet's last line scores.
  /// Its ending is that line's, not always kLeave: a close whose leave left
  /// every runner done settles the race as kFinished.
  [[nodiscard]] bool endedByClose() const { return ended_by_close_; }
  [[nodiscard]] const Race& race() const { return race_; }
  [[nodiscard]] const std::vector<RaceScore>& scoreSheet() const { return score_sheet_; }
  [[nodiscard]] std::vector<std::string> players() const { return race_.players(); }
  [[nodiscard]] int playerIndex(std::string_view id) const { return race_.playerIndex(id); }

 private:
  Table(Race race, std::vector<RaceScore> score_sheet, bool closed, bool ended_by_close)
      : race_(std::move(race)),
        score_sheet_(std::move(score_sheet)),
        closed_(closed),
        ended_by_close_(ended_by_close) {}

  /// `invitation` with its answers in: the race it starts, or none.
  [[nodiscard]] absl::StatusOr<Table> settled(const NextRace& invitation, int64_t now_ms) const;

  Race race_;
  std::vector<RaceScore> score_sheet_;
  std::optional<NextRace> next_race_;
  bool closed_ = false;
  bool ended_by_close_ = false;
};

}  // namespace wordchain_race

#endif  // DOMAINS_GAMES_LIBS_WORDCHAIN_RACE_TABLE_H
