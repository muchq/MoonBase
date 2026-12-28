package otel_contract

import (
	"os"
	"regexp"
	"sort"
	"strings"
	"testing"

	"github.com/stretchr/testify/assert"
	"github.com/stretchr/testify/require"
)

// The games_hub event vocabulary: the hub writes event names,
// variants, outcomes and surfaces from game_events.h, and the stats
// reader keys its rollup on the same words, collapsing any it does not
// know to "other". The two live in different languages; this is the one
// place that says they are the same words. A word added on the C++ side
// without its Go twin would quietly become an "other" row, which reads
// as a vocabulary that drifted rather than one that grew.
//
// The event *names* are the sharper half: an unknown value still counts
// its line, but an unknown event name is skipped entirely, so an event the hub
// grows would go unrecorded until this fails.

const (
	hubDir            = "../../../games/apis/games_hub/"
	hubEventsHeader   = hubDir + "game_events.h"
	hubEventsCc       = hubDir + "game_events.cc"
	hubSurfaceH       = hubDir + "surface.h"
	hubHostedGameH    = hubDir + "hosted_game.h"
	hubCc             = hubDir + "hub.cc"
	adaptersH         = hubDir + "adapters.h"
	hubWorldH         = hubDir + "world.h"
	rummyTableCc      = "../../../games/libs/cards/rummy/table.cc"
	statsGames        = "../../apis/stats/games.go"
	dejaHub           = "../../../ai/apis/deja/src/hub.rs"
	promProxyRegistry = "../../apis/prom_proxy/registry.go"
)

// The quoted values of `inline constexpr std::string_view <prefix>… = "…"`.
func cppConstants(t *testing.T, source []byte, prefix string) []string {
	t.Helper()
	declaration := regexp.MustCompile(
		`inline constexpr std::string_view ` + prefix + `\w+ = "([^"]+)"`)
	var values []string
	for _, match := range declaration.FindAllSubmatch(source, -1) {
		values = append(values, string(match[1]))
	}
	require.NotEmpty(t, values, "no %s* constants in %s", prefix, hubEventsHeader)
	sort.Strings(values)
	return values
}

// The keys of a `name = map[string]bool{"a": true, …}` declaration, or of
// a const block's quoted values.
func goWords(t *testing.T, source []byte, pattern *regexp.Regexp, what string) []string {
	t.Helper()
	block := pattern.FindSubmatch(source)
	require.NotNil(t, block, "no %s in %s; if it was renamed, rename it here too", what, statsGames)
	var values []string
	for _, match := range regexp.MustCompile(`"([^"]+)"`).FindAllSubmatch(block[1], -1) {
		values = append(values, string(match[1]))
	}
	require.NotEmpty(t, values, "parsed an empty %s out of %s", what, statsGames)
	sort.Strings(values)
	return values
}

func TestHubEventNamesAgreeBetweenGamesHubAndStats(t *testing.T) {
	header, err := os.ReadFile(hubEventsHeader)
	require.NoError(t, err)
	reader, err := os.ReadFile(statsGames)
	require.NoError(t, err)

	// hubEvents is the map that gates ConsumeGameEvents, so it is what has
	// to agree. The names are spelled into it as literals for that reason:
	// a constant declared beside the map and never added to it would pass
	// a pin on the constant while the event it named went on being
	// skipped.
	fromGo := goWords(t, reader,
		regexp.MustCompile(`(?s)hubEvents = map\[string\]bool\{(.*?)\n\t\}`), "hubEvents")
	assert.Equal(t, cppConstants(t, header, "kEvent"), fromGo,
		"the hub writes event names stats does not read, or the other way round. An event "+
			"name this reader does not know is skipped outright, not counted as \"other\": "+
			"the whole event would go unrecorded.")
}

func TestHubEventValuesAgreeBetweenGamesHubAndStats(t *testing.T) {
	header, err := os.ReadFile(hubEventsHeader)
	require.NoError(t, err)
	surface, err := os.ReadFile(hubSurfaceH)
	require.NoError(t, err)
	reader, err := os.ReadFile(statsGames)
	require.NoError(t, err)

	assert.Equal(t, cppConstants(t, header, "kOutcome"), goWords(t, reader,
		regexp.MustCompile(`hubOutcomes = map\[string\]bool\{([^}]*)\}`), "hubOutcomes"),
		"an ending the hub can write that stats would count as \"other\"")

	assert.Equal(t, gameWords(t), goWords(t, reader,
		regexp.MustCompile(`hubVariants = map\[string\]bool\{([^}]*)\}`), "hubVariants"),
		"a game the hub can host that stats would count as \"other\"")

	assert.Equal(t, surfaceWords(t, surface), goWords(t, reader,
		regexp.MustCompile(`hubSurfaces = map\[string\]bool\{([^}]*)\}`), "hubSurfaces"),
		"a shape a room can be that stats would count as \"other\"")
}

// One game's adapter as this contract reads it: the word its kind is
// written as, and the counter series its envelope counts on.
type hubGame struct {
	header, name, commandSeries, eventSeries string
}

// Every game the hub hosts, from the one place each is declared: the
// <game>_adapter.h headers adapters.h includes, each spelling its kName and
// its series. An adapter header missing from this target's data fails the
// read; one adapters.h does not include, or a GameKind with no adapter,
// fails the count against the enum.
func hubGames(t *testing.T) []hubGame {
	t.Helper()
	adapters, err := os.ReadFile(adaptersH)
	require.NoError(t, err)
	hosted, err := os.ReadFile(hubHostedGameH)
	require.NoError(t, err)

	constant := func(source []byte, header, name string) string {
		matches := regexp.MustCompile(`static constexpr std::string_view `+name+
			` = "([a-z_]+)";`).FindAllSubmatch(source, -1)
		require.Len(t, matches, 1, "%s declares %s %d times; want once", header, name, len(matches))
		return string(matches[0][1])
	}
	var games []hubGame
	for _, include := range regexp.MustCompile(
		`#include "domains/games/apis/games_hub/(\w+_adapter\.h)"`).FindAllSubmatch(adapters, -1) {
		header := string(include[1])
		source, err := os.ReadFile(hubDir + header)
		require.NoError(t, err, "add //domains/games/apis/games_hub:%s to otel_contract's data", header)
		games = append(games, hubGame{header, constant(source, header, "kName"),
			constant(source, header, "kCommandSeries"), constant(source, header, "kEventSeries")})
	}

	kinds := regexp.MustCompile(`enum class GameKind \{([^}]*)\}`).FindSubmatch(hosted)
	require.NotNil(t, kinds, "no enum class GameKind in %s", hubHostedGameH)
	require.Len(t, games, len(regexp.MustCompile(`\bk\w+`).FindAll(kinds[1], -1)),
		"adapters.h includes a different number of <game>_adapter.h headers than GameKind has kinds")
	return games
}

// Every word a game is recorded under, sorted: each adapter's
// kName and, since a rummy table's deals are recorded by variant,
// rummy::recordedName's.
func gameWords(t *testing.T) []string {
	t.Helper()
	words := map[string]bool{}
	for _, game := range hubGames(t) {
		words[game.name] = true
	}
	source, err := os.ReadFile(rummyTableCc)
	require.NoError(t, err)
	body := regexp.MustCompile(`(?s)recordedName\(Variant variant\) \{(.*?)\n\}`).FindSubmatch(source)
	require.NotNil(t, body, "no recordedName in %s", rummyTableCc)
	for _, match := range regexp.MustCompile(`"([a-z_]+)"`).FindAllSubmatch(body[1], -1) {
		words[string(match[1])] = true
	}
	var sorted []string
	for word := range words {
		sorted = append(sorted, word)
	}
	sort.Strings(sorted)
	return sorted
}

// prom_proxy gives each game's envelope a group of its own on the
// games_hub page, a tile per series. A game the hub hosts without them
// counts its traffic where nobody looks. (The per-game charts are not
// pinned: each costs two range queries against the page's budget.)
func TestEveryHubGameHasItsPromProxyTiles(t *testing.T) {
	registry, err := os.ReadFile(promProxyRegistry)
	require.NoError(t, err)
	for _, game := range hubGames(t) {
		for _, series := range []string{game.commandSeries, game.eventSeries} {
			tile := regexp.MustCompile(`counter\("[^"]+", "` + series + `", "", ` + "`" + series +
				"_total`" + `\)`)
			assert.True(t, tile.Match(registry),
				"%s counts on %s and prom_proxy has no tile for it", game.header, series)
		}
	}
}

// Every way games_hub declares a quick-race seek can end has its tile on the
// games_hub page, and the page reads the wait series beside them: an outcome
// added on one side and not the other is a count nobody sees.
func TestEveryQuickSeekOutcomeHasItsPromProxyTile(t *testing.T) {
	hub, err := os.ReadFile(hubCc)
	require.NoError(t, err)
	registry, err := os.ReadFile(promProxyRegistry)
	require.NoError(t, err)
	outcomes := regexp.MustCompile(`\{"quick_seeks", \{\{"outcome", "([a-z_]+)"\}\}\}`).
		FindAllSubmatch(hub, -1)
	require.NotEmpty(t, outcomes, "no quick_seeks series declared in %s", hubCc)
	for _, outcome := range outcomes {
		selector := `quick_seeks_total{outcome="` + string(outcome[1]) + `"}`
		assert.True(t, strings.Contains(string(registry), selector),
			"games_hub counts %s and prom_proxy has no tile for it", selector)
	}
	assert.True(t, strings.Contains(string(registry), "quick_seek_wait_ms_total"),
		"prom_proxy reads no quick-seek wait")
}

// The surface spellings, sorted, from SurfaceKindName's `return "…";`
// lines — SurfaceJson renders them through it, so it is the declaration
// site.
func surfaceWords(t *testing.T, source []byte) []string {
	t.Helper()
	body := regexp.MustCompile(`(?s)SurfaceKindName\(const Surface& surface\) \{(.*?)\n\}`).
		FindSubmatch(source)
	require.NotNil(t, body, "no SurfaceKindName in %s", hubSurfaceH)
	var words []string
	for _, match := range regexp.MustCompile(`return "([a-z_]+)";`).FindAllSubmatch(body[1], -1) {
		words = append(words, string(match[1]))
	}
	require.NotEmpty(t, words, "no surface spellings in SurfaceKindName")
	sort.Strings(words)
	return words
}

// The JSON keys are the other half of the vocabulary, and the quieter
// one: an event name the reader does not know is skipped loudly, but a
// renamed field simply arrives as its type's zero value, so a renamed
// `players` would read as a table of nobody rather than as an error.
func TestHubEventFieldNamesAgreeBetweenGamesHubAndStats(t *testing.T) {
	writer, err := os.ReadFile(hubEventsCc)
	require.NoError(t, err)
	reader, err := os.ReadFile(statsGames)
	require.NoError(t, err)

	// Every `"key":` the line builders format, in Line's own fixed prefix
	// and in each event's fields.
	written := map[string]bool{}
	for _, match := range regexp.MustCompile(`"(\w+)":`).FindAllSubmatch(writer, -1) {
		written[string(match[1])] = true
	}
	require.NotEmpty(t, written, "no JSON keys in %s", hubEventsCc)

	// hubEventLine's tags, plus the one field the reader leaves on the
	// floor on purpose: room is on every line in S3 and in no rollup row,
	// because an aggregate keyed by it would be one row per room forever.
	read := map[string]bool{"room": true}
	line := regexp.MustCompile(`(?s)type hubEventLine struct \{(.*?)\n\}`).FindSubmatch(reader)
	require.NotNil(t, line, "no hubEventLine in %s", statsGames)
	for _, match := range regexp.MustCompile("`json:\"(\\w+)\"`").FindAllSubmatch(line[1], -1) {
		read[string(match[1])] = true
	}

	for key := range written {
		assert.True(t, read[key],
			"games_hub writes %q and the stats reader has no field for it: the column would "+
				"arrive as a zero rather than as an error", key)
	}
}

// The seat cap the reader bounds a table by is the hub's kTableSeatCap,
// read as text like the rest of the contract; adapters.h holds it to the
// most seats any game's adapter allows. Raise the engine to five seats
// without raising the reader and every five-seat table becomes a players
// of -1: a row that says "past the bound" about a perfectly ordinary game.
func TestTheTableCapAgreesBetweenGamesHubAndStats(t *testing.T) {
	adapters, err := os.ReadFile(adaptersH)
	require.NoError(t, err)
	reader, err := os.ReadFile(statsGames)
	require.NoError(t, err)

	seats := regexp.MustCompile(`inline constexpr std::size_t kTableSeatCap = (\d+);`).FindSubmatch(adapters)
	require.NotNil(t, seats, "no kTableSeatCap in %s", adaptersH)
	bound := regexp.MustCompile(`hubMaxSeats\s+= (\d+)`).FindSubmatch(reader)
	require.NotNil(t, bound, "no hubMaxSeats in %s", statsGames)
	assert.Equal(t, string(seats[1]), string(bound[1]),
		"the hub seats a table differently than the reader will count one")
}

// hubMaxMembers has no twin on purpose, and this says so rather than
// leaving the next reader to look for one: nothing caps a room, so 16 is
// the reader's own ceiling on how many rows one room shape may mint.
func TestTheRoomCeilingIsTheReadersAlone(t *testing.T) {
	hub, err := os.ReadFile(hubCc)
	require.NoError(t, err)
	assert.NotRegexp(t, `kMaxMembers|kMaxRoomSize`, string(hub),
		"the hub grew a room cap; hubMaxMembers should be pinned to it rather than "+
			"documented as a reader-side ceiling")
}

// deja reads the same lines as a second source, and bounds the
// same four vocabularies itself — it is another process again, and a word
// it does not know becomes a token rather than a grammar the hub can grow
// behind its back. Same pin, third language.
func TestHubEventVocabularyAgreesWithDeja(t *testing.T) {
	header, err := os.ReadFile(hubEventsHeader)
	require.NoError(t, err)
	surface, err := os.ReadFile(hubSurfaceH)
	require.NoError(t, err)
	reader, err := os.ReadFile(dejaHub)
	require.NoError(t, err)

	// const NAME: [&str; N] = ["a", "b"];
	rustWords := func(name string) []string {
		block := regexp.MustCompile(`(?s)const ` + name + `: \[&str; \d+\] = \[(.*?)\];`).
			FindSubmatch(reader)
		require.NotNil(t, block, "no %s in %s; if it was renamed, rename it here too", name, dejaHub)
		var values []string
		for _, match := range regexp.MustCompile(`"([^"]+)"`).FindAllSubmatch(block[1], -1) {
			values = append(values, string(match[1]))
		}
		require.NotEmpty(t, values, "parsed an empty %s out of %s", name, dejaHub)
		sort.Strings(values)
		return values
	}

	assert.Equal(t, cppConstants(t, header, "kEvent"), rustWords("EVENTS"),
		"an event the hub can write that deja would read as \"other\"")
	assert.Equal(t, cppConstants(t, header, "kOutcome"), rustWords("OUTCOMES"),
		"an ending the hub can write that deja would read as \"other\"")

	assert.Equal(t, surfaceWords(t, surface), rustWords("SURFACES"),
		"a shape a room can be that deja would read as \"other\"")

	assert.Equal(t, gameWords(t), rustWords("VARIANTS"),
		"a game the hub can host that deja would read as \"other\"")
}

// The field names are the sharper pin for deja too, and sharper still
// than they are for stats: `ts`, `event` and `room` carry no serde
// default, so renaming one in game_events.cc fails every parse and the
// whole source goes dead behind a warning per line. The rest default, so
// a rename there collapses an event class to "other" forever. Neither is
// caught by the stats pin when the C++ and the Go reader are renamed
// together, which is the realistic way it happens.
func TestHubEventFieldNamesAgreeBetweenGamesHubAndDeja(t *testing.T) {
	writer, err := os.ReadFile(hubEventsCc)
	require.NoError(t, err)
	reader, err := os.ReadFile(dejaHub)
	require.NoError(t, err)

	read := map[string]bool{}
	line := regexp.MustCompile(`(?s)struct HubLine \{(.*?)\n\}`).FindSubmatch(reader)
	require.NotNil(t, line, "no HubLine in %s", dejaHub)
	for _, match := range regexp.MustCompile(`(?m)^\s+(\w+): `).FindAllSubmatch(line[1], -1) {
		read[string(match[1])] = true
	}
	require.NotEmpty(t, read, "parsed no fields out of HubLine")

	for _, match := range regexp.MustCompile(`"(\w+)":`).FindAllSubmatch(writer, -1) {
		key := string(match[1])
		assert.True(t, read[key],
			"games_hub writes %q and deja's HubLine has no field for it: the column "+
				"arrives as a zero, or the whole line fails to parse and the source "+
				"goes quiet", key)
	}
}

// deja calls a table's seats a word, bounded by what the engine deals, so
// the same drift that would make stats say -1 would make deja mint a
// token per size instead.
func TestTheTableCapAgreesBetweenGamesHubAndDeja(t *testing.T) {
	adapters, err := os.ReadFile(adaptersH)
	require.NoError(t, err)
	reader, err := os.ReadFile(dejaHub)
	require.NoError(t, err)

	seats := regexp.MustCompile(`inline constexpr std::size_t kTableSeatCap = (\d+);`).FindSubmatch(adapters)
	require.NotNil(t, seats, "no kTableSeatCap in %s", adaptersH)
	bound := regexp.MustCompile(`const MAX_SEATS: i64 = (\d+);`).FindSubmatch(reader)
	require.NotNil(t, bound, "no MAX_SEATS in %s", dejaHub)
	assert.Equal(t, string(seats[1]), string(bound[1]),
		"the hub seats a table differently than deja will name one")
}

// geometry_changed names the world it reshaped, and a player in no room
// is in the plaza — so deja has one lane that is the lobby rather than a
// session. It spells that name itself, and this is what keeps the two
// spellings the same word.
func TestThePlazaIsSpelledTheSameInGamesHubAndDeja(t *testing.T) {
	world, err := os.ReadFile(hubWorldH)
	require.NoError(t, err)
	reader, err := os.ReadFile(dejaHub)
	require.NoError(t, err)

	plaza := regexp.MustCompile(`kPlaza = "([a-z_]+)"`).FindSubmatch(world)
	require.NotNil(t, plaza, "no kPlaza in %s", hubWorldH)
	// The lane key, not the bare word: deja's prose says "lobby" too, and
	// a substring match on that would pass while the key it builds and
	// the world the hub names had drifted apart.
	want := "hub:" + string(plaza[1])
	assert.Contains(t, string(reader), want,
		"the hub calls the lobby world something deja does not build a lane for: its one "+
			"non-session lane would go unremarked rather than documented")
}

// prom_proxy's Games tiles select games_finished by outcome (#1670): each
// value must be one the hub writes, or the tile reads zero forever.
func TestPromProxyGameOutcomesAreTheHubs(t *testing.T) {
	header, err := os.ReadFile(hubEventsHeader)
	require.NoError(t, err)
	registry, err := os.ReadFile(promProxyRegistry)
	require.NoError(t, err)
	outcomes := cppConstants(t, header, "kOutcome")
	selected := regexp.MustCompile(`games_finished_total\{outcome="(\w+)"\}`).FindAllSubmatch(registry, -1)
	require.NotEmpty(t, selected, "prom_proxy selects no games_finished outcome")
	for _, match := range selected {
		assert.Contains(t, outcomes, string(match[1]))
	}
}
