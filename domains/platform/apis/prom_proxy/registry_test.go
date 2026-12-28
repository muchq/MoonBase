package prom_proxy

import (
	"fmt"
	"regexp"
	"strconv"
	"strings"
	"testing"

	"github.com/stretchr/testify/assert"
	"github.com/stretchr/testify/require"
)

func TestRegistry_OrderAndEntriesAgree(t *testing.T) {
	assert.Len(t, serviceOrder, len(serviceRegistry))
	for _, name := range serviceOrder {
		_, ok := serviceRegistry[name]
		assert.True(t, ok, "serviceOrder entry %q missing from registry", name)
	}
}

// The #1303 guard: every standard Serving expression excludes the probe
// route, per selector — a healthcheck's steady GET /health otherwise floors
// every request count and drags every latency figure toward its
// sub-millisecond durations, indistinguishable from real traffic. The gauge
// included: no rail labels its gauge with a route (otel_contract pins that),
// and a negative matcher also matches series without the label, so the same
// filter is safe there too — gauges pass through whole.
func TestRegistry_StandardServingQueriesExcludeTheProbeRoute(t *testing.T) {
	// Per http_server_* selector, not per query: error_rate_percent names
	// three selectors, and a Contains over the whole expression passes while
	// two of them still count probes.
	selectorPattern := regexp.MustCompile(`http_server_[a-z_]+\{[^}]*\}`)
	check := func(t *testing.T, what, query string) {
		t.Helper()
		selectors := selectorPattern.FindAllString(query, -1)
		assert.NotEmpty(t, selectors, "%s has no http_server selector: %s", what, query)
		for _, selector := range selectors {
			assert.Contains(t, selector, `route!="/health"`,
				"%s counts probe traffic in %q: %s", what, selector, query)
		}
	}
	for _, name := range serviceOrder {
		for _, q := range standardScalarQueries(name, "1d") {
			check(t, "scalar for "+name, q.Query)
		}
		for key, query := range standardTimeseriesQueries(name, "5m") {
			check(t, "timeseries "+key+" for "+name, query)
		}
	}
}

// The UI classifies series by name: anything in its STANDARD_SERIES
// mirror renders on the standard charts, so a custom key that collides
// is silently reclassified and never charts. The registry comment asks
// authors to avoid this; this pins it.
func TestRegistry_CustomTimeseriesKeysDoNotShadowStandardSeries(t *testing.T) {
	for _, name := range serviceOrder {
		standard := standardTimeseriesQueries(name, "5m")
		// Expanded panel keys, not the def map's own keys: a toggleable
		// entry's map key ("command") never appears in a response — only its
		// _rate/_count panels do, and those are what could collide.
		for key := range expandCustomTimeseries(serviceRegistry[name].CustomTimeseries, "5m") {
			_, shadows := standard[key]
			assert.False(t, shadows, "service %q custom series %q shadows a standard series", name, key)
		}
	}
}

// Two CustomTimeseries entries can collide on their own without ever
// naming a standard series: a fixed def literally named "foo_rate" beside
// a toggleable def with base "foo" both expand to the same "foo_rate"
// panel. expandCustomTimeseries's map assignment is last-wins on that, so
// one def's query silently overwrites the other's rather than erroring —
// exactly the footgun portrait's cache_hit_rate (fixed) sits next to were
// anyone to add a toggleable "cache_hit" counter beside it.
//
// Counting keys in vs. panels out is what catches this: a keys() diff can't
// tell "two defs produced the same key" from "one key, as expected", but a
// collision always drops the total panel count below the sum of what each
// def contributes on its own.
func TestRegistry_CustomTimeseriesPanelKeysAreUniquePerService(t *testing.T) {
	for _, name := range serviceOrder {
		custom := serviceRegistry[name].CustomTimeseries
		wantPanels := 0
		for key, def := range custom {
			wantPanels += len(def.panels(key, "5m"))
		}
		gotPanels := len(expandCustomTimeseries(custom, "5m"))
		assert.Equal(t, wantPanels, gotPanels,
			"service %q has two CustomTimeseries entries whose panels collide", name)
	}
}

// A tile's label is its identity across the whole service, not just its
// group: the hub_/golf_/castle_/rummy_/chess_/lobby_ prefixes on games_hub exist for this. Two
// groups sharing a label ship two tiles nobody can tell apart, and every
// byLabel map in these tests would read whichever came last.
func TestRegistry_CustomScalarLabelsAreUniquePerService(t *testing.T) {
	for _, name := range serviceOrder {
		seen := map[string]string{}
		for _, def := range serviceRegistry[name].CustomScalars {
			if prior, dup := seen[def.Label]; dup {
				t.Errorf("%s: label %q is in both %q and %q", name, def.Label, prior, def.Group)
			}
			seen[def.Label] = def.Group
		}
	}
}

// Any reference to a cache metric, with whatever label selector follows it.
//
// Deliberately broader than cache_hits_total|cache_misses_total: a selector
// the pattern does not match is a selector that escapes the label checks
// below entirely, so a half-finished rename (cache_misses, or a
// cache_evictions_total nobody emits) would slip through unexamined rather
// than being flagged.
var cacheSelectorPattern = regexp.MustCompile(`\bcache_[a-z_]+\b(\{[^}]*\})?`)

// The other shape a selector can take: {__name__=~"a|b",labels}. One
// expression covering two metric names has to be written this way, which
// portrait's operations tile now is — a count and a rate form built from one
// selector over both cache counters.
var nameMatcherPattern = regexp.MustCompile(`\{[^}]*__name__=~"([^"]*)"[^}]*\}`)

type cacheSelector struct {
	name   string
	labels string
	raw    string
}

// Every cache_* selector in a query, in either shape. The label block is
// reported the same way for both, because in both it is the same braces —
// only where the metric name sits differs.
//
// The __name__ form is consumed first and blanked out before the bare-name
// pattern runs. Without that the names inside the quoted alternation match as
// if they were bare selectors, and report no labels at all: the check would
// then fail on the one selector that is in fact fully scoped.
func cacheSelectorsIn(query string) []cacheSelector {
	var found []cacheSelector
	remainder := query

	for _, match := range nameMatcherPattern.FindAllStringSubmatch(query, -1) {
		for _, name := range strings.Split(match[1], "|") {
			if !strings.HasPrefix(name, "cache_") {
				continue
			}
			found = append(found, cacheSelector{name: name, labels: match[0], raw: match[0]})
		}
		remainder = strings.Replace(remainder, match[0], "{}", 1)
	}

	for _, loc := range cacheSelectorPattern.FindAllStringSubmatchIndex(remainder, -1) {
		// A cache_* token followed by '=' is a label name, not a metric name:
		// scene complexity is labelled cache_hit="false" (#1287), and matching
		// that would report a selector with no labels and fail every scoping
		// check below. RE2 has no lookahead, so the position is checked here
		// rather than in the pattern.
		//
		// Narrow on purpose. Skipping anything that merely *contains* a label
		// matcher would skip the real selectors too, since cache="trace" sits
		// inside every one of them.
		if end := loc[1]; end < len(remainder) && remainder[end] == '=' {
			continue
		}
		whole := remainder[loc[0]:loc[1]]
		labels := ""
		if loc[2] >= 0 {
			labels = remainder[loc[2]:loc[3]]
		}
		found = append(found, cacheSelector{
			name:   strings.SplitN(whole, "{", 2)[0],
			labels: labels,
			raw:    whole,
		})
	}
	return found
}

// Every expression a service's entry can produce, scalars in both views plus
// the timeseries. Counter-derived tiles keep their expression in Counter
// rather than Query, so a scan of Query alone would silently skip them.
// The flat form of labelledCustomQueries, for callers that treat the
// queries as a set.
func allQueriesFor(entry serviceEntry) []string {
	var queries []string
	for _, labelled := range labelledCustomQueries(entry) {
		queries = append(queries, labelled...)
	}
	return queries
}

// The scoping test below can't tell hit rate from miss rate; the exact
// strings are the contract with Prometheus.
func TestRegistry_CacheHelpersEmitTheExactQueries(t *testing.T) {
	assert.Equal(t,
		`rate(cache_hits_total{service_name="iili",cache="url_cache"}[5m])`+
			`/(rate(cache_hits_total{service_name="iili",cache="url_cache"}[5m])`+
			`+rate(cache_misses_total{service_name="iili",cache="url_cache"}[5m]))*100`,
		cacheHitPercent("iili", "url_cache", "5m"))
	assert.Equal(t,
		`{__name__=~"cache_hits_total|cache_misses_total",`+
			`service_name="iili",cache="url_cache"}`,
		cacheOps("iili", "url_cache"))
}

// Cache queries follow the emitter: aura::Cache emits the standard cache
// family labeled by service and cache, so bespoke series (portrait's old
// trace_cache_*) no longer exist to be queried. A rename on one side only
// leaves the dashboard reading a metric nothing writes — which looks
// exactly like a cache that is never used. One case per emitter.
func TestRegistry_CacheQueriesUseTheStandardFamily(t *testing.T) {
	for _, emitter := range []struct {
		service string
		cache   string
	}{
		{"portrait", "trace"},
		{"iili", "url_cache"},
	} {
		entry := serviceRegistry[emitter.service]

		// The panels the UI actually receives: cache_hit_rate is fixed-form
		// and keeps its def-map key; cache_operations is toggleable, so its
		// def-map key never reaches a response — only its expanded
		// _rate/_count panels do.
		require.Contains(t, entry.CustomTimeseries, "cache_hit_rate", emitter.service)
		panels := expandCustomTimeseries(entry.CustomTimeseries, "5m")
		require.Contains(t, panels, "cache_operations_rate", emitter.service)
		require.Contains(t, panels, "cache_operations_count", emitter.service)

		queries := allQueriesFor(entry)
		require.NotEmpty(t, queries, emitter.service)

		seen := map[string]int{}
		for _, query := range queries {
			assert.NotContains(t, query, "trace_cache_",
				"query still reads the deleted bespoke series: %s", query)

			// Per selector, not per query. A hit-rate query names both
			// counters, so asserting the query as a whole contains the labels
			// passes while either half of it is unscoped — and an unscoped
			// half silently sums every service's caches into this panel.
			for _, selector := range cacheSelectorsIn(query) {
				seen[selector.name]++
				assert.Contains(t, selector.labels,
					fmt.Sprintf(`service_name=%q`, emitter.service),
					"selector %q is not scoped to %s, in %s", selector.raw, emitter.service, query)
				assert.Contains(t, selector.labels, fmt.Sprintf(`cache=%q`, emitter.cache),
					"selector %q does not name which cache, in %s", selector.raw, query)
			}
		}

		// Both halves by name, not a bare count: the hit-rate panel divides
		// one by the sum of both, so a rename that left only the hits
		// selector standing would keep the count non-zero while the panel
		// silently read a series nothing writes.
		assert.NotZero(t, seen["cache_hits_total"], "nothing queries cache_hits_total")
		assert.NotZero(t, seen["cache_misses_total"], "nothing queries cache_misses_total")
		assert.Empty(t, mapKeysExcept(seen, "cache_hits_total", "cache_misses_total"),
			"%s queries a cache series outside the standard family", emitter.service)
	}
}

// Every cache selector in the whole registry has to name a service, not just
// portrait's. registry.go anticipates a second emitter, and an unscoped
// selector added by one sums every service's caches into that service's
// panel.
func TestRegistry_EveryCacheQueryNamesItsService(t *testing.T) {
	for _, name := range serviceOrder {
		for _, query := range allQueriesFor(serviceRegistry[name]) {
			for _, selector := range cacheSelectorsIn(query) {
				assert.Contains(t, selector.labels, "service_name=",
					"service %q has an unscoped cache selector %q", name, selector.raw)
			}
		}
	}
}

func mapKeysExcept(m map[string]int, except ...string) []string {
	skip := map[string]bool{}
	for _, key := range except {
		skip[key] = true
	}
	var rest []string
	for key := range m {
		if !skip[key] {
			rest = append(rest, key)
		}
	}
	return rest
}

// A few standard queries pinned as literal strings, so a typo in the
// shared instrument names can't hide behind the enumeration below. The
// window is the request's range, here a week.
func TestStandardQueries_GoldenStrings(t *testing.T) {
	queries := standardScalarQueries("games_hub", "7d")
	var all []string
	for _, q := range queries {
		all = append(all, q.Query)
	}
	assert.Contains(t, all,
		`sum(rate(http_server_requests_total{service_name="games_hub",route!="/health"}[7d]))`)
	assert.Contains(t, all,
		`histogram_quantile(0.95,sum by (le) (rate(http_server_request_duration_microseconds_bucket{service_name="games_hub",route!="/health"}[7d])))`)
	assert.Contains(t, all,
		`sum(http_server_requests_active_gauge{service_name="games_hub",route!="/health"})`)
}

// --- The Serving chart's count/rate pair --------------------------------

// Both literal pins, the same way TestStandardQueries_GoldenStrings pins the
// scalar block: a typo in the shared instrument name should fail loudly
// rather than hide behind the enumeration in TestRegistry_*.
//
// request_count windows by step (5m here, standing in for whatever
// GetTimeRangeConfig picked) rather than a fixed chartRateWindow — see
// standardTimeseriesQueries for why a fixed window would overlap and
// double-count. request_rate is untouched: unlike the scalar block's
// counter-derived custom tiles, this pair doesn't share a query built by
// switching a function name, precisely so neither series' meaning depends on
// a query parameter — see the same comment for why.
func TestStandardTimeseriesQueries_RequestRateAndCountAreIndependentSeries(t *testing.T) {
	queries := standardTimeseriesQueries("games_hub", "5m")
	assert.Equal(t,
		`sum(rate(http_server_requests_total{service_name="games_hub",route!="/health"}[5m]))`,
		queries["request_rate"])
	assert.Equal(t,
		`sum(increase(http_server_requests_total{service_name="games_hub",route!="/health"}[5m]))`,
		queries["request_count"])

	// A different step changes request_count's window but not request_rate's
	// — that one is fixed at 5m regardless of how far apart the chart's
	// points are.
	withStep := standardTimeseriesQueries("games_hub", "30s")
	assert.Equal(t,
		`sum(increase(http_server_requests_total{service_name="games_hub",route!="/health"}[30s]))`,
		withStep["request_count"])
	assert.Equal(t, queries["request_rate"], withStep["request_rate"])
}

// error_rate_percent is itself a ratio of two rates with no count form of its
// own, but the failure counter it's built from does — error_count is that
// counter's own count/rate pair, the same relationship request_count has to
// request_rate, not "the error rate as a count".
func TestStandardTimeseriesQueries_ErrorCountIsTheFailureCounterNotTheRatio(t *testing.T) {
	queries := standardTimeseriesQueries("games_hub", "5m")
	assert.Equal(t,
		`sum(increase(http_server_requests_failure_total{service_name="games_hub",route!="/health"}[5m]))`,
		queries["error_count"])

	withStep := standardTimeseriesQueries("games_hub", "30s")
	assert.Equal(t,
		`sum(increase(http_server_requests_failure_total{service_name="games_hub",route!="/health"}[30s]))`,
		withStep["error_count"])
	// error_rate_percent itself never changes: it isn't wrapped in rate()/
	// increase() over a counter the way request_rate/error_count are, so
	// there's no window to swap out.
	assert.Equal(t, queries["error_rate_percent"], withStep["error_rate_percent"])
}

// avg/p95 latency and active requests have no counter behind them at all — a
// ratio-of-rates, a quantile, and a gauge — so unlike the two request/error
// pairs they get no count-form sibling.
func TestStandardTimeseriesQueries_LatencyAndActiveHaveNoCountForm(t *testing.T) {
	queries := standardTimeseriesQueries("portrait", "5m")
	for _, key := range []string{"avg_duration_us", "p95_duration_us", "active_requests"} {
		assert.NotContains(t, queries, key+"_count", "%s unexpectedly grew a count-form sibling", key)
	}
}

// At 30m the step (30s) plus one scrape interval (15s) still lands well
// under chartRateWindow, so avg/p95 latency keep exactly the fixed 5m
// window they've always had — the regression guard for the widening below
// staying scoped to ranges wide enough to need it.
func TestStandardTimeseriesQueries_LatencyWindowStaysFixedBelowFiveMinutes(t *testing.T) {
	for _, step := range []string{"30s", "1m"} {
		queries := standardTimeseriesQueries("posterize", step)
		assert.Equal(t,
			`sum(rate(http_server_request_duration_microseconds_sum{service_name="posterize",route!="/health"}[5m]))/sum(rate(http_server_request_duration_microseconds_count{service_name="posterize",route!="/health"}[5m]))`,
			queries["avg_duration_us"], "step %q", step)
		assert.Equal(t,
			`histogram_quantile(0.95,sum by (le) (rate(http_server_request_duration_microseconds_bucket{service_name="posterize",route!="/health"}[5m])))`,
			queries["p95_duration_us"], "step %q", step)
	}
}

// At 1d the step is exactly chartRateWindow (5m) — the case that most
// directly exercises the left-open-range-vector fix: window == step with no
// overlap still leaves the boundary gap latencyWindow's doc comment
// describes, so even here the window must pad past 5m rather than land back
// on it exactly.
func TestStandardTimeseriesQueries_LatencyWindowOverlapsOneScrapeIntervalAtTheFiveMinuteStep(t *testing.T) {
	queries := standardTimeseriesQueries("posterize", "5m")
	assert.Equal(t,
		`sum(rate(http_server_request_duration_microseconds_sum{service_name="posterize",route!="/health"}[5m15s]))/sum(rate(http_server_request_duration_microseconds_count{service_name="posterize",route!="/health"}[5m15s]))`,
		queries["avg_duration_us"])
	assert.Equal(t,
		`histogram_quantile(0.95,sum by (le) (rate(http_server_request_duration_microseconds_bucket{service_name="posterize",route!="/health"}[5m15s])))`,
		queries["p95_duration_us"])
}

// At 7d the step is 1h (models.go's GetTimeRangeConfig) — wider than the
// fixed 5m window avg/p95 latency used to carry unconditionally. A rate()
// evaluated once per hour against a 5m lookback only ever sees the last five
// minutes of each hour, so a service without near-continuous traffic —
// posterize, sampled a handful of times a day — showed a flat 0 across the
// whole chart despite every one of those requests genuinely landing in the
// histogram. The window now tracks the step (plus one scrape interval) past
// 5m, the same fix already applied to request_count/error_count in this
// function and to container restarts in container_handlers.go.
func TestStandardTimeseriesQueries_LatencyWindowWidensPastFiveMinutes(t *testing.T) {
	queries := standardTimeseriesQueries("posterize", "1h")
	assert.Equal(t,
		`sum(rate(http_server_request_duration_microseconds_sum{service_name="posterize",route!="/health"}[1h0m15s]))/sum(rate(http_server_request_duration_microseconds_count{service_name="posterize",route!="/health"}[1h0m15s]))`,
		queries["avg_duration_us"])
	assert.Equal(t,
		`histogram_quantile(0.95,sum by (le) (rate(http_server_request_duration_microseconds_bucket{service_name="posterize",route!="/health"}[1h0m15s])))`,
		queries["p95_duration_us"])
}

// request_rate is deliberately untouched by the widening: it already has a
// count-form sibling (request_count) that tracks the step, and toggling
// between the two is how that chart avoids the blind spot — unlike
// avg/p95 latency, which have no alternate form to fall back on.
func TestStandardTimeseriesQueries_RequestRateStaysFixedWhileLatencyWidens(t *testing.T) {
	queries := standardTimeseriesQueries("posterize", "1h")
	assert.Equal(t,
		`sum(rate(http_server_requests_total{service_name="posterize",route!="/health"}[5m]))`,
		queries["request_rate"])
}

func TestLatencyWindow_PadsStepByOneScrapeIntervalPastFiveMinutes(t *testing.T) {
	assert.Equal(t, "5m", latencyWindow("30s"))
	assert.Equal(t, "5m", latencyWindow("1m"))
	// step + scrapeInterval (5m15s) is the first value that actually exceeds
	// the 5m floor, so this is the boundary: step alone (5m) would not have
	// widened anything, but the left-open range vector gap it leaves is real
	// regardless of how the 5m arrived.
	assert.Equal(t, "5m15s", latencyWindow("5m"))
	assert.Equal(t, "1h0m15s", latencyWindow("1h"))
	// An unparsable step (not one GetTimeRangeConfig produces) must not
	// propagate a broken duration string into a PromQL query.
	assert.Equal(t, "5m", latencyWindow("not-a-duration"))
}

// --- Custom Trends charts, extended with the same count/rate pairing -------

// A toggleable custom chart expands to exactly two panels, keyed off the
// def-map key rather than spelling either suffix in the descriptor — the
// same shape standardRequestRateQuery's sibling gets, so a Trends chart and
// the Serving chart can't drift onto different conventions.
func TestCustomTimeseriesDef_ToggleableExpandsToRateAndCountBucketedByStep(t *testing.T) {
	def := tsCounter(`golf_commands_total`)
	panels := def.panels("command", "30s")
	assert.Equal(t, map[string]string{
		"command_rate":  `sum(rate(golf_commands_total[5m]))`,
		"command_count": `sum(increase(golf_commands_total[30s]))`,
	}, panels)

	// The rate form is fixed at chartRateWindow regardless of step — only
	// the count form windows per point.
	withStep := def.panels("command", "1h")
	assert.Equal(t, panels["command_rate"], withStep["command_rate"])
	assert.NotEqual(t, panels["command_count"], withStep["command_count"])
}

// A fixed custom chart keeps its map key unchanged and ignores step
// entirely — there's no window in it to bucket.
func TestCustomTimeseriesDef_FixedFormKeepsItsOwnKey(t *testing.T) {
	def := tsFixed(`sum(hub_sessions_active_gauge)`)
	panels := def.panels("sessions_active", "30s")
	assert.Equal(t, map[string]string{"sessions_active": `sum(hub_sessions_active_gauge)`}, panels)
}

// microgpt-serve's tokens_per_second baked one form into its name the way
// request_rate used to; "tokens" replaces it so the chart can toggle. No
// other file names the old key (grep confirmed it before the rename), so
// this is the only place a caller could still expect it.
func TestRegistry_MicrogptTokensReplacesTokensPerSecond(t *testing.T) {
	panels := expandCustomTimeseries(serviceRegistry["microgpt-serve"].CustomTimeseries, "5m")
	assert.Contains(t, panels, "tokens_rate")
	assert.Contains(t, panels, "tokens_count")
	assert.NotContains(t, panels, "tokens_per_second")
	assert.Equal(t,
		`sum(rate(microgpt_tokens_generated_total[5m]))`,
		panels["tokens_rate"])
}

// Every custom query a service entry can produce, keyed for failure messages —
// the collection step the per-service instrument audits share. Keyed by group
// AND label: two tiles may share a label across groups, and a map collision
// here would silently drop one of them from whichever audit iterates this.
func labelledCustomQueries(entry serviceEntry) map[string][]string {
	labelled := map[string][]string{}
	for _, def := range entry.CustomScalars {
		labelled["scalar "+def.Group+"/"+def.Label] = def.AllQueries()
	}
	for key, query := range expandCustomTimeseries(entry.CustomTimeseries, "5m") {
		labelled["timeseries "+key] = []string{query}
	}
	return labelled
}

// Any series-shaped token: a name carrying one of the exporter's suffixes.
// The prefix patterns below find the selectors an audit examines closely; this
// one exists for the opposite direction — a token the prefix pattern does NOT
// match (a typo'd or dropped prefix in one factor of a ratio) would otherwise
// pass unexamined as long as some other factor matched.
var promSeriesToken = regexp.MustCompile(`\b[a-z][a-z0-9_]*_(?:total|gauge|sum|count|bucket)\b`)

// What games_hub exports, as the collector's Prometheus exporter names it:
// _total for a counter, _gauge for futility's up-down gauge.
//
// A hand-kept copy, verified against GamesHub::DeclaredCounterSeries() by a
// person, not a test — the roster lives in C++ and this file in Go with no
// shared artifact to pin them together (that is #1308's scope). What these
// audits do close, on their own side: every tile reads only names in this
// set, and every name in this set is read by some tile.
var gamesHubSelectorPattern = regexp.MustCompile(`\b((?:hub_|games_|golf_|chat_|castle_|rummy_|chess_|pong_|spades_|go_|wordchain_|lobby_|quick_)[a-z_]*)(\{[^}]*\})?`)

var gamesHubExportedNames = map[string]bool{
	// The castle envelope (#77), from GamesHub::DeclaredCounterSeries().
	"castle_commands_total":           true,
	"castle_events_total":             true,
	"chat_appends_total":              true,
	"chat_catch_up_drains_total":      true,
	"chat_failures_total":             true,
	"chat_history_replays_total":      true,
	"chat_rows_delivered_total":       true,
	"hub_admissions_refused_total":    true,
	"hub_commands_total":              true,
	"hub_disconnects_total":           true,
	"hub_events_total":                true,
	"hub_rate_limited_total":          true,
	"hub_rejections_total":            true,
	"hub_restored_seats_reaped_total": true,
	"hub_seats_expired_total":         true,
	"hub_sessions_active_gauge":       true,
	"hub_sessions_total":              true,
	"hub_session_mints_total":         true,
	// The tenants' envelopes (#1490): each game's inner cases on its own
	// series.
	"golf_commands_total":      true,
	"golf_events_total":        true,
	"rummy_commands_total":     true,
	"rummy_events_total":       true,
	"chess_commands_total":     true,
	"chess_events_total":       true,
	"pong_commands_total":      true,
	"pong_events_total":        true,
	"spades_commands_total":    true,
	"spades_events_total":      true,
	"go_commands_total":        true,
	"go_events_total":          true,
	"wordchain_commands_total": true,
	"wordchain_events_total":   true,
	"lobby_commands_total":     true,
	"lobby_events_total":       true,
	// Games played (#1670), by game and outcome.
	"games_started_total":  true,
	"games_finished_total": true,
	// Quick-race seeks by how they ended.
	"quick_seeks_total":        true,
	"quick_seek_wait_ms_total": true,
}

// The one_d4 audit's shape (see TestOneD4QueriesNameRealInstrumentsAndScopeThem
// for why a joined-blob Contains pins nothing): each selector matched and
// checked on its own, the name set closed in both directions. No service_name
// scoping here — games_hub's custom names have a single emitter, and none of
// these selectors has ever been scoped.
func TestGamesHubQueriesNameRealInstruments(t *testing.T) {
	entry := serviceRegistry["games_hub"]
	require.NotEmpty(t, entry.CustomScalars)
	require.NotEmpty(t, entry.CustomTimeseries)

	seen := map[string]int{}
	joined := ""
	for what, queries := range labelledCustomQueries(entry) {
		for _, query := range queries {
			joined += query + "\n"
			// Closed over every series-shaped token first, so a factor whose
			// prefix was dropped or typo'd cannot pass on the strength of the
			// factors the prefix pattern does find. http_server_* is the
			// probes tile's standard family.
			for _, name := range promSeriesToken.FindAllString(query, -1) {
				if strings.HasPrefix(name, "http_server_") {
					continue
				}
				assert.True(t, gamesHubExportedNames[name],
					"%s reads %q, which games_hub does not export", what, name)
			}
			// The probes tile reads the standard http_server family on the
			// /health route; everything else must name a hub instrument.
			if strings.Contains(query, `route="/health"`) {
				assert.Contains(t, query, `service_name="games_hub"`,
					"%s reads the standard family unscoped: %s", what, query)
				continue
			}
			matches := gamesHubSelectorPattern.FindAllStringSubmatch(query, -1)
			assert.NotEmpty(t, matches, "%s queries no games_hub instrument: %s", what, query)
			for _, match := range matches {
				seen[match[1]]++
				assert.True(t, gamesHubExportedNames[match[1]],
					"%s reads %q, which games_hub does not export", what, match[1])
			}
		}
	}

	// Closed the other way too: an instrument nothing charts is one the hub
	// pays to declare, emit, and store while nobody reads it.
	for name := range gamesHubExportedNames {
		assert.NotZero(t, seen[name], "nothing in the games_hub entry reads %s", name)
	}

	// Label values are the handler's declared vocabulary. A typo selects
	// nothing rather than erroring, so the tile would read zero forever.
	for _, match := range regexp.MustCompile(`result="([^"]*)"`).FindAllStringSubmatch(joined, -1) {
		assert.Contains(t, []string{"stored", "rejected", "unavailable"}, match[1],
			"games_hub declares no chat_appends result=%q", match[1])
	}
	for _, match := range regexp.MustCompile(`games_finished_total\{outcome="([^"]*)"`).FindAllStringSubmatch(joined, -1) {
		assert.Contains(t, []string{"completed", "abandoned"}, match[1],
			"games_hub declares no games_finished outcome=%q", match[1])
	}
	for _, match := range regexp.MustCompile(`quick_seeks_total\{outcome="([^"]*)"`).FindAllStringSubmatch(joined, -1) {
		assert.Contains(t, []string{"matched", "expired", "withdrawn"}, match[1],
			"games_hub declares no quick_seeks outcome=%q", match[1])
	}
	for _, match := range regexp.MustCompile(`quick_seek_wait_ms_total\{outcome="([^"]*)"`).FindAllStringSubmatch(joined, -1) {
		assert.Contains(t, []string{"matched", "withdrawn"}, match[1],
			"games_hub declares no quick_seek_wait_ms outcome=%q", match[1])
	}
	assert.Equal(t, strings.Count(joined, `outcome="`),
		strings.Count(joined, `games_finished_total{outcome="`)+
			strings.Count(joined, `quick_seeks_total{outcome="`)+
			strings.Count(joined, `quick_seek_wait_ms_total{outcome="`),
		"an outcome label on a series the checks above do not cover")
	for _, match := range regexp.MustCompile(`client="([^"]*)"`).FindAllStringSubmatch(joined, -1) {
		assert.Contains(t, []string{"web", "ios", "other"}, match[1],
			"games_hub declares no hub_session_mints client=%q", match[1])
	}
	for _, match := range regexp.MustCompile(`resumed="([^"]*)"`).FindAllStringSubmatch(joined, -1) {
		assert.Contains(t, []string{"true", "false"}, match[1],
			"games_hub declares no hub_sessions resumed=%q", match[1])
	}
}

// What microgpt-serve exports — counters only, by design: the rail replaced
// its histograms with zero-declarable counters (#1384), so any _sum/_count
// name reappearing here means a query reverted to reading a histogram that no
// longer exists. The emitting end is pinned by AppMetrics' own tests
// (metrics.rs), which sweep the whole export and refuse any non-counter
// aggregation.
var microgptSelectorPattern = regexp.MustCompile(`\b(microgpt_[a-z_]*)(\{[^}]*\})?`)

var microgptExportedNames = map[string]bool{
	"microgpt_conversations_total":    true,
	"microgpt_inference_ms_total":     true,
	"microgpt_requests_total":         true,
	"microgpt_tokens_generated_total": true,
}

// The standard-family series a service entry reads by name: its Probes
// tile and its Callers tiles. Any other http_server_ series there is a typo.
func readsStandardFamily(query string) bool {
	return strings.Contains(query, `route="/health"`) ||
		strings.Contains(query, `http_server_requests_by_caller_total{`)
}

func TestMicrogptQueriesNameRealInstruments(t *testing.T) {
	entry := serviceRegistry["microgpt-serve"]
	require.NotEmpty(t, entry.CustomScalars)
	require.NotEmpty(t, entry.CustomTimeseries)

	seen := map[string]int{}
	joined := ""
	for what, queries := range labelledCustomQueries(entry) {
		for _, query := range queries {
			joined += query + "\n"
			if readsStandardFamily(query) {
				assert.Contains(t, query, `service_name="microgpt-serve"`,
					"%s reads the standard family unscoped: %s", what, query)
				continue
			}
			matches := microgptSelectorPattern.FindAllStringSubmatch(query, -1)
			assert.NotEmpty(t, matches, "%s queries no microgpt instrument: %s", what, query)
			for _, match := range matches {
				seen[match[1]]++
				assert.True(t, microgptExportedNames[match[1]],
					"%s reads %q, which microgpt-serve does not export", what, match[1])
			}
		}
	}
	// Every series-shaped token too — a ratio whose one factor lost the
	// microgpt_ prefix would otherwise pass on the strength of the other.
	for _, name := range promSeriesToken.FindAllString(joined, -1) {
		if strings.HasPrefix(name, "http_server_") {
			continue
		}
		assert.True(t, microgptExportedNames[name],
			"a query reads %q, which microgpt-serve does not export", name)
	}
	for name := range microgptExportedNames {
		assert.NotZero(t, seen[name], "nothing in the microgpt-serve entry reads %s", name)
	}

	// The endpoint label's closed vocabulary, mirrored from ENDPOINTS in
	// metrics.rs.
	for _, match := range regexp.MustCompile(`endpoint="([^"]*)"`).FindAllStringSubmatch(joined, -1) {
		assert.Contains(t, []string{"generate", "chat"}, match[1],
			"microgpt-serve declares no endpoint=%q", match[1])
	}
}

// What deja exports, as the collector names it: _total on the two OTLP
// counters (metrics.rs declares them without the suffix), the two gauges
// as they are. The emitting end is pinned by AppMetrics' own tests, which
// enumerate every series.
var dejaSelectorPattern = regexp.MustCompile(`\b(deja_[a-z_]*)(\{[^}]*\})?`)

var dejaExportedNames = map[string]bool{
	"deja_events_total":   true,
	"deja_surprise_total": true,
	"deja_ewma_loss":      true,
	"deja_vocab_size":     true,
}

func TestDejaQueriesNameRealInstruments(t *testing.T) {
	entry := serviceRegistry["deja"]
	require.NotEmpty(t, entry.CustomScalars)
	require.NotEmpty(t, entry.CustomTimeseries)

	seen := map[string]int{}
	joined := ""
	for what, queries := range labelledCustomQueries(entry) {
		for _, query := range queries {
			joined += query + "\n"
			if readsStandardFamily(query) {
				assert.Contains(t, query, `service_name="deja"`,
					"%s reads the standard family unscoped: %s", what, query)
				continue
			}
			matches := dejaSelectorPattern.FindAllStringSubmatch(query, -1)
			assert.NotEmpty(t, matches, "%s queries no deja instrument: %s", what, query)
			for _, match := range matches {
				seen[match[1]]++
				assert.True(t, dejaExportedNames[match[1]],
					"%s reads %q, which deja does not export", what, match[1])
			}
		}
	}
	for _, name := range promSeriesToken.FindAllString(joined, -1) {
		if strings.HasPrefix(name, "http_server_") {
			continue
		}
		assert.True(t, dejaExportedNames[name],
			"a query reads %q, which deja does not export", name)
	}
	for name := range dejaExportedNames {
		assert.NotZero(t, seen[name], "nothing in the deja entry reads %s", name)
	}

	// The label vocabularies, mirrored from Verdict::ALL and PREDICTORS in
	// deja's score.rs and metrics.rs.
	for _, match := range regexp.MustCompile(`verdict="([^"]*)"`).FindAllStringSubmatch(joined, -1) {
		assert.Contains(t, []string{"warmup", "expected", "anomaly", "novel"}, match[1],
			"deja declares no verdict=%q", match[1])
	}
	for _, match := range regexp.MustCompile(`predictor="([^"]*)"`).FindAllStringSubmatch(joined, -1) {
		assert.Contains(t, []string{"bigram", "net"}, match[1],
			"deja declares no predictor=%q", match[1])
	}
	// Both predictors are on the page, as a mean and as a baseline: the
	// comparison is the point of the control.
	for _, predictor := range []string{"bigram", "net"} {
		assert.Contains(t, joined, `deja_surprise_total{predictor="`+predictor+`"}`)
		assert.Contains(t, joined, `deja_ewma_loss{predictor="`+predictor+`"}`)
	}
}

// What portrait exports: aura's standard cache family plus the scene
// complexity counters #1452 put in place of the two scene histograms. The
// recording end is TracerServiceTest, whose construction test holds the
// declaration roster.
//
// Portrait had no closed-set audit before this — its scene series were pinned
// only by the golden in TestRegistry_WindowedMeansAreCounterRatios, and a
// query and its golden are edited together, so nothing independent checked
// the names. #1452 gave portrait two-factor ratios, which is the shape where
// that matters: a fumbled numerator rides through on a matching denominator.
var portraitExportedNames = map[string]bool{
	"cache_hits_total":    true,
	"cache_misses_total":  true,
	"scene_spheres_total": true,
	"scene_lights_total":  true,
	"trace_scenes_total":  true,
}

func TestPortraitQueriesNameRealInstruments(t *testing.T) {
	entry := serviceRegistry["portrait"]
	require.NotEmpty(t, entry.CustomScalars)
	require.NotEmpty(t, entry.CustomTimeseries)

	seen := map[string]int{}
	joined := ""
	for what, queries := range labelledCustomQueries(entry) {
		for _, query := range queries {
			joined += query + "\n"
			for _, name := range promSeriesToken.FindAllString(query, -1) {
				if strings.HasPrefix(name, "http_server_") {
					continue
				}
				seen[name]++
				assert.True(t, portraitExportedNames[name],
					"%s reads %q, which portrait does not export", what, name)
			}
			if strings.Contains(query, `route="/health"`) {
				assert.Contains(t, query, `service_name="portrait"`,
					"%s reads the standard family unscoped: %s", what, query)
			}
		}
	}
	for name := range portraitExportedNames {
		assert.NotZero(t, seen[name], "nothing in the portrait entry reads %s", name)
	}

	// The cache_hit vocabulary the tracer records, mirrored from
	// recordSceneComplexity. Only "false" is ever selected — rendered cost;
	// requested load sums across the label — so a typo'd value would read
	// zero forever rather than erroring.
	for _, match := range regexp.MustCompile(`cache_hit="([^"]*)"`).FindAllStringSubmatch(joined, -1) {
		assert.Contains(t, []string{"true", "false"}, match[1],
			"portrait records no cache_hit=%q", match[1])
	}
}

// The windowed means and the throughput tile are ratios of counters their
// emitters declare at zero (#1384) — not the _sum/_count halves of a
// histogram, which cannot exist before its first observation and so leave the
// first drain or request after every deploy invisible. Golden, because the
// numerator/denominator pairing is the meaning: rows over every drain (empty
// drains included — dropping them would inflate the average exactly when the
// hub is keeping up), milliseconds over the requests that spent them, tokens
// over the milliseconds that generated them.
func TestRegistry_WindowedMeansAreCounterRatios(t *testing.T) {
	// The tile read over a five-minute window, which is what a mean chart
	// at a sub-5m step floors to — the point at which tile and chart must
	// agree exactly.
	scalarByLabel := func(service string) map[string]string {
		out := map[string]string{}
		for _, def := range serviceRegistry[service].CustomScalars {
			out[def.Label] = def.QueryFor(ViewCount, "5m")
		}
		return out
	}
	chartAt30s := func(service, key string) string {
		return expandCustomTimeseries(serviceRegistry[service].CustomTimeseries, "30s")[key]
	}

	catchUp := `sum(rate(chat_rows_delivered_total[5m]))/sum(rate(chat_catch_up_drains_total[5m]))`
	assert.Equal(t, catchUp, scalarByLabel("games_hub")["catch_up_rows_avg"])
	assert.Equal(t, catchUp, chartAt30s("games_hub", "chat_catch_up_rows"),
		"the tile and the chart must describe the same signal")

	avgDuration := `sum(rate(microgpt_inference_ms_total[5m]))/sum(rate(microgpt_requests_total[5m]))`
	assert.Equal(t, avgDuration, scalarByLabel("microgpt-serve")["avg_duration_ms"])
	assert.Equal(t, avgDuration, chartAt30s("microgpt-serve", "avg_duration_ms"),
		"the tile and the chart must describe the same signal")

	assert.Equal(t,
		`sum(rate(microgpt_tokens_generated_total[5m]))/sum(rate(microgpt_inference_ms_total[5m]))*1000`,
		scalarByLabel("microgpt-serve")["tokens_per_sec"],
		"tokens per second of inference: total tokens over total model milliseconds, times 1000")

	// one_d4 (#1452): run micros over the runs that spent them — completed
	// only, on both factors — and games over the months that measured them.
	assert.Equal(t,
		`sum(rate(index_run_duration_micros_total{service_name=~"one_d4(_worker)?",outcome="completed"}[5m]))/sum(rate(index_runs_total{service_name=~"one_d4(_worker)?",outcome="completed"}[5m]))/1000000`,
		scalarByLabel("one_d4")["avg_run_seconds"])
	assert.Equal(t,
		`sum(rate(games_indexed_total{service_name=~"one_d4(_worker)?"}[5m]))/sum(rate(index_months_total{service_name=~"one_d4(_worker)?",result=~"indexed|degraded"}[5m]))`,
		scalarByLabel("one_d4")["avg_games_per_month"])

	// portrait (#1452): per-scene sums over the trace_scenes denominator —
	// requested sums across cache_hit, rendered selects the misses on both
	// factors, or a hit-heavy hour inflates the render-cost reading.
	assert.Equal(t, `sum(rate(scene_spheres_total[5m]))/sum(rate(trace_scenes_total[5m]))`,
		scalarByLabel("portrait")["avg_spheres_requested"])
	assert.Equal(t,
		`sum(rate(scene_spheres_total{cache_hit="false"}[5m]))/sum(rate(trace_scenes_total{cache_hit="false"}[5m]))`,
		scalarByLabel("portrait")["avg_spheres_rendered"])
	assert.Equal(t, `sum(rate(scene_lights_total[5m]))/sum(rate(trace_scenes_total[5m]))`,
		scalarByLabel("portrait")["avg_lights_requested"])
	assert.Equal(t,
		`sum(rate(scene_lights_total{cache_hit="false"}[5m]))/sum(rate(trace_scenes_total{cache_hit="false"}[5m]))`,
		scalarByLabel("portrait")["avg_lights_rendered"])
}

// The mean charts track the chart's own step the way avg_duration_us does,
// and for the same reason: a fixed 5m rate() window inside a 7d chart's 1h
// step reads five minutes of every hour and draws a confident zero for the
// other fifty-five — the posterize blind spot latencyWindow exists to close.
// Both factors must widen together or the ratio mixes windows.
func TestRegistry_MeanChartsWidenWithTheStep(t *testing.T) {
	widened := expandCustomTimeseries(serviceRegistry["games_hub"].CustomTimeseries, "1h")
	assert.Equal(t,
		`sum(rate(chat_rows_delivered_total[1h0m15s]))/sum(rate(chat_catch_up_drains_total[1h0m15s]))`,
		widened["chat_catch_up_rows"])
	assert.Equal(t,
		`sum(rate(microgpt_inference_ms_total[1h0m15s]))/sum(rate(microgpt_requests_total[1h0m15s]))`,
		expandCustomTimeseries(serviceRegistry["microgpt-serve"].CustomTimeseries, "1h")["avg_duration_ms"])
	// The scaled form widens both factors and keeps its conversion outside
	// the windows.
	assert.Equal(t,
		`sum(rate(index_run_duration_micros_total{service_name=~"one_d4(_worker)?",outcome="completed"}[1h0m15s]))/sum(rate(index_runs_total{service_name=~"one_d4(_worker)?",outcome="completed"}[1h0m15s]))/1000`,
		expandCustomTimeseries(serviceRegistry["one_d4"].CustomTimeseries, "1h")["run_duration_avg_ms"])
	assert.Equal(t,
		`sum(rate(scene_spheres_total{cache_hit="false"}[1h0m15s]))/sum(rate(trace_scenes_total{cache_hit="false"}[1h0m15s]))`,
		expandCustomTimeseries(serviceRegistry["portrait"].CustomTimeseries, "1h")["scene_spheres_rendered"])
}

// Every selector in the one_d4 set, checked one at a time.
//
// The first version of this joined every query into one blob and ran
// strings.Contains over it. That pins almost nothing: a prefix rename of every
// instrument passes (the old name is still a substring of the new one), dropping
// service_name from all seventeen selectors passes, deleting every timeseries
// passes, and pointing games_per_sec at index_runs_total passes — because a union
// of names never says which query uses which. The third of those is the exact
// failure the comment claimed to prevent.
//
// So this borrows the shape TestRegistry_PortraitCacheQueriesUseTheStandardFamily
// already uses: match each selector, assert on that selector, and close the set of
// names so a new instrument has to be declared here too.
var oneD4SelectorPattern = regexp.MustCompile(`\b((?:games_indexed|index_runs|index_months|chess_com_archive_fetches|motif_occurrences|index_run_duration_micros|retention_sweeps|retention_rows_deleted|retention_requests_settled|one_d4_queries)[a-z_]*)(\{[^}]*\})?`)

// What one_d4_worker emits, plus the _total suffix the collector's Prometheus
// exporter appends to a cumulative monotonic sum — counters only, since #1452
// replaced the worker's two histograms with counter ratios. The recording end
// is the worker's own metrics_test.
var oneD4ExportedNames = map[string]bool{
	"games_indexed_total":             true,
	"index_runs_total":                true,
	"index_months_total":              true,
	"chess_com_archive_fetches_total": true,
	"motif_occurrences_total":         true,
	"index_run_duration_micros_total": true,
	// The hourly sweep (#1424). Emitted from the same worker, so the same
	// service_name selector covers them.
	"retention_sweeps_total":           true,
	"retention_rows_deleted_total":     true,
	"retention_requests_settled_total": true,
	// The query events' counter (#1465) is the one name the Java service
	// emits itself (QueryEvents); the recording end is QueryEventTest.
	"one_d4_queries_total": true,
}

func TestOneD4QueriesNameRealInstrumentsAndScopeThem(t *testing.T) {
	entry := serviceRegistry["one_d4"]
	require.NotEmpty(t, entry.CustomScalars)
	require.NotEmpty(t, entry.CustomTimeseries, "the timeseries panels are part of this entry")

	// Both views of a toggleable tile and both panels of a toggleable
	// timeseries entry: they share a selector, so a scope or name error
	// appears in both — but reading them all is what keeps the counter
	// tiles in scope at all.
	labelled := labelledCustomQueries(entry)

	seen := map[string]int{}
	for what, queries := range labelled {
		for _, query := range queries {
			// Closed over every series-shaped token first, the way the
			// games_hub and microgpt audits are: oneD4SelectorPattern only
			// sees names carrying one of its prefixes, so in a ratio a
			// numerator that lost or fumbled its prefix rides through on the
			// denominator that still matches. The golden in
			// TestRegistry_WindowedMeansAreCounterRatios pins today's mean
			// strings, but a query and its golden are edited together — this
			// is the check that does not move with them.
			for _, name := range promSeriesToken.FindAllString(query, -1) {
				if strings.HasPrefix(name, "http_server_") {
					continue
				}
				assert.True(t, oneD4ExportedNames[name],
					"%s reads %q, which one_d4_worker does not export", what, name)
			}
			// The probes tile (#1303) is the one entry that reads the standard
			// http_server family rather than a worker instrument: it
			// shows the /health traffic probeFilter subtracts from every
			// Serving number. Keyed on the route literal, not the instrument,
			// so a future http_server tile on another route writes its own
			// rules instead of inheriting the probe's.
			if strings.Contains(query, `route="/health"`) {
				assert.Contains(t, query, `service_name="one_d4"`,
					"%s reads the standard family unscoped: %s", what, query)
				assert.Contains(t, query, `route="/health"`,
					"%s reads the standard family without naming the probe route,"+
						" so it double-counts serving traffic: %s", what, query)
				continue
			}
			matches := oneD4SelectorPattern.FindAllStringSubmatch(query, -1)
			assert.NotEmpty(t, matches, "%s queries no one_d4 instrument: %s", what, query)
			for _, match := range matches {
				name := match[1]
				seen[name]++
				assert.True(t, oneD4ExportedNames[name],
					"%s reads %q, which one_d4_worker does not export", what, name)
				// Both indexers, and only the two. An unscoped selector sums
				// every service that ever emits the name; one pinned to
				// service_name="one_d4" shows half the indexing the day the
				// C++ worker takes a share of the queue (#1389).
				assert.Contains(t, match[2], `service_name=~"one_d4(_worker)?"`,
					"selector %q in %s does not cover both indexers: %s", match[0], what, query)
			}
		}
	}

	// Closed in the other direction too: an instrument nothing charts is one the
	// service pays to export and nobody reads.
	for name := range oneD4ExportedNames {
		assert.NotZero(t, seen[name], "nothing in the one_d4 entry reads %s", name)
	}

	// Outcome labels are one_d4_worker's vocabulary. A typo selects nothing rather
	// than erroring, so the tiles would read zero forever.
	joined := strings.Join([]string{}, "")
	for _, def := range entry.CustomScalars {
		joined += strings.Join(def.AllQueries(), "\n") + "\n"
	}
	for _, query := range expandCustomTimeseries(entry.CustomTimeseries, "5m") {
		joined += query + "\n"
	}
	for _, label := range []string{`outcome="completed"`, `outcome="failed"`,
		`outcome="interrupted"`, `outcome="lease_lost"`, `result="empty"`, `result="cached"`,
		`outcome="ok"`, `outcome="error"`,
		`arm="released"`, `arm="poisoned"`, `arm="stalled"`} {
		assert.Contains(t, joined, label, "no query selects %s", label)
	}

	// And closed, which is the half that catches the likely mistake. The
	// worker emits arm="released"; the README and these tiles call it
	// "Requeued", because that is what it means to a reader. A selector
	// written in the UI's language matches nothing, errors nowhere, and leaves
	// a tile reading zero for as long as anyone believes it.
	for _, match := range regexp.MustCompile(`arm="([^"]*)"`).FindAllStringSubmatch(joined, -1) {
		assert.Contains(t, []string{"released", "poisoned", "stalled"}, match[1],
			"no worker emits arm=%q, so this tile reads zero forever", match[1])
	}
	for _, match := range regexp.MustCompile(
		`retention_sweeps_total\{[^}]*outcome="([^"]*)"`).FindAllStringSubmatch(joined, -1) {
		assert.Contains(t, []string{"ok", "error"}, match[1],
			"no worker emits a sweep outcome=%q", match[1])
	}

	// The duration counter carries the same outcome label the run counter does, and both
	// averages over it have to say which outcome they mean. Unscoped, a single run cut loose
	// at the six-hour MAX_RUN ceiling swamps every ordinary run in the window — the average
	// reads worst at the moment it is being used to judge how bad things are.
	for what, queries := range labelled {
		for _, query := range queries {
			for _, match := range oneD4SelectorPattern.FindAllStringSubmatch(query, -1) {
				if !strings.HasPrefix(match[1], "index_run_duration_micros") {
					continue
				}
				assert.Contains(t, match[2], `outcome="completed"`,
					"%s averages over every outcome, ceiling-length interrupts included: %s",
					what, query)
			}
		}
	}

	// And selected positively. outcome!="completed" reads as "everything that went wrong",
	// but the worker's fourth outcome is lease_lost — a range changing hands because two
	// pollers overlapped, which is ordinary — so a negation puts a permanent floor under the
	// failure line. It also opts every future outcome in by default: whoever adds a fifth
	// label gets it counted as a failure without deciding that it is one.
	for _, def := range entry.CustomScalars {
		for _, query := range def.AllQueries() {
			assert.NotRegexp(t, `outcome\s*!=|outcome\s*!~`, query,
				"scalar %s selects outcomes by exclusion", def.Label)
		}
	}
	for key, query := range expandCustomTimeseries(entry.CustomTimeseries, "5m") {
		assert.NotRegexp(t, `outcome\s*!=|outcome\s*!~`, query,
			"timeseries %s selects outcomes by exclusion", key)
	}

	// Exclusion is not the only way back to a wrong failure line, and the check above only
	// forbids the one spelling. Reverting to outcome=~"failed|interrupted|lease_lost", or to a
	// bare sum over index_runs_total with no outcome at all, uses no negation and passes it. So
	// the set is pinned positively, the way the duration guard pins outcome="completed".
	runFailure, ok := entry.CustomTimeseries["run_failure"]
	require.True(t, ok, "one_d4 lost its run_failure timeseries")
	require.True(t, runFailure.toggleable(), "run_failure stopped being counter-derived")
	outcomeMatch := regexp.MustCompile(`outcome=~?"([^"]*)"`).FindStringSubmatch(runFailure.Counter)
	require.NotNil(t, outcomeMatch,
		"run_failure names no outcome at all, so every run counts as a failure: %s",
		runFailure.Counter)
	assert.ElementsMatch(t, []string{"failed", "interrupted"},
		strings.Split(outcomeMatch[1], "|"),
		"run_failure must name exactly failed|interrupted — lease_lost is ordinary and puts a"+
			" permanent floor under the line, and anything wider counts healthy runs as"+
			" failures: %s", runFailure.Counter)
}

// The unit a run-duration reader claims and the conversion its query applies have
// to agree, because nothing downstream checks. A scalar tile at least carries a
// Unit field; a Trends series carries no unit in the payload at all — the chart
// title is the registry key title-cased by the dashboard's prettyLabel, so the key
// is the only place the unit is ever stated, and it is stated in a different file
// from the arithmetic that has to match it.
//
// The worker accumulates run microseconds (the unit the stored series carry),
// six orders of magnitude off for an index run — so every reader converts. The
// failure this pins is silent in both directions: a chart titled "Run Duration
// Avg Ms" plotting 120000000 for a two-minute run reads as a broken service
// rather than a missing divisor, and a divisor added without renaming the key
// mislabels a correct number.
func TestOneD4RunDurationQueriesConvertToTheUnitTheyClaim(t *testing.T) {
	entry := serviceRegistry["one_d4"]
	// Divisor taking the recorded microseconds to the named unit.
	perUnit := map[string]int{"us": 1, "ms": 1_000, "s": 1_000_000}
	trailingDivisor := regexp.MustCompile(`/(\d+)$`)

	// query -> the unit it claims, read from wherever that query's unit lives.
	claimed := map[string]string{}
	for _, def := range entry.CustomScalars {
		for _, query := range def.AllQueries() {
			if strings.Contains(query, "index_run_duration_micros") {
				claimed[query] = def.Unit
			}
		}
	}
	for key, query := range expandCustomTimeseries(entry.CustomTimeseries, "5m") {
		if !strings.Contains(query, "index_run_duration_micros") {
			continue
		}
		parts := strings.Split(key, "_")
		claimed[query] = parts[len(parts)-1]
	}
	// Guards the guard: over an empty set the loop below asserts nothing, which is
	// also what deleting both readers looks like.
	require.NotEmpty(t, claimed, "nothing in the one_d4 entry reads the run duration counter")

	for query, unit := range claimed {
		want, known := perUnit[unit]
		if !assert.True(t, known,
			"a run duration reader claims unit %q, which names no time unit — a Trends key's"+
				" last segment and a scalar tile's unit are the whole of what the reader is"+
				" told, so it has to be us, ms or s: %s", unit, query) {
			continue
		}
		got := 1
		if match := trailingDivisor.FindStringSubmatch(query); match != nil {
			parsed, err := strconv.Atoi(match[1])
			require.NoError(t, err, "unparseable divisor in %s", query)
			got = parsed
		}
		assert.Equal(t, want, got,
			"query claims %s but divides the recorded microseconds by %d, not %d: %s",
			unit, got, want, query)
	}
}

// The callee of every compose-internal application call, with the callers
// compose wires to it. The Java one_d4 is absent: it tags its callers in its own
// query events (source=mcp), which stats reports.
var internalCallers = map[string][]string{
	"deja":           {"games_hub"},
	"microgpt-serve": {"games_hub"},
	"mithril":        {"games_hub"},
	"one_d4_v2":      {"mcpserver"},
}

// A callee's page splits its traffic between the gateway and each internal
// caller, the work the access-log rollups cannot see.
func TestInternalCalleesChartEachCaller(t *testing.T) {
	for service, callers := range internalCallers {
		var queries []string
		for _, def := range serviceRegistry[service].CustomScalars {
			queries = append(queries, def.AllQueries()...)
		}
		for _, caller := range append([]string{"edge"}, callers...) {
			want := fmt.Sprintf(`http_server_requests_by_caller_total{service_name=%q,caller=%q}`, service, caller)
			found := false
			for _, query := range queries {
				found = found || strings.Contains(query, want)
			}
			assert.True(t, found, "%s charts no tile for requests from %s", service, caller)
		}
	}
}

// The Probes tile is the visible half of probeFilter's subtraction (#1303), and
// the guards around it are one-sided without this: the per-selector exclusion
// test and the carve-out above both pass with the tile deleted outright — the
// carve-out only fires on queries that already contain the route literal. Pin
// existence, so the subtracted traffic is charted somewhere by construction.
//
// Every registry service, not just one_d4: since #1307 every entry's container
// is probed (deploy's config test pins that side), so every service's Serving
// numbers have probe traffic subtracted, and each needs its own scoped tile
// showing it.
func TestEveryProbedServiceKeepsItsProbesTile(t *testing.T) {
	// Guards the guard: over an empty serviceOrder the loop asserts nothing.
	require.NotEmpty(t, serviceOrder)
	for _, name := range serviceOrder {
		entry := serviceRegistry[name]
		found := false
		for _, def := range entry.CustomScalars {
			for _, query := range def.AllQueries() {
				if strings.Contains(query, `route="/health"`) &&
					strings.Contains(query, fmt.Sprintf("service_name=%q", name)) {
					found = true
				}
			}
		}
		assert.True(t, found,
			"no %s tile reads route=\"/health\" scoped to it: the traffic probeFilter subtracts "+
				"from every Serving number is charted nowhere, and a failing probe looks exactly "+
				"like health", name)
	}
}

// No tile reads a counter cumulatively any more (#1287).
//
// sum(x) over a monotonic counter is its value since the process started, so
// it drops to zero on every deploy and cannot be compared across one. The
// dashboard read twenty-one tiles that way. increase() answers the same
// question and survives a restart.
//
// Gauges are exempt and have to be: sum(http_server_requests_active_gauge) is
// the correct form for a level. The rule is about counters, which is what the
// _total suffix marks.
func TestRegistry_NoTileReadsACounterCumulatively(t *testing.T) {
	bareCounterSum := regexp.MustCompile(`sum\(\s*[a-zA-Z_]*_total`)

	check := func(t *testing.T, what, query string) {
		t.Helper()
		if !strings.Contains(query, "_total") {
			return
		}
		assert.NotRegexp(t, bareCounterSum, query,
			"%s sums a counter directly, so it resets on deploy: %s", what, query)
		assert.True(t,
			strings.Contains(query, "rate(") || strings.Contains(query, "increase("),
			"%s reads a _total counter outside any rate() or increase(): %s", what, query)
	}

	for _, name := range serviceOrder {
		entry := serviceRegistry[name]
		for _, def := range entry.CustomScalars {
			for _, query := range def.AllQueries() {
				check(t, "scalar "+name+"/"+def.Label, query)
			}
		}
		for key, query := range expandCustomTimeseries(entry.CustomTimeseries, "5m") {
			check(t, "timeseries "+name+"/"+key, query)
		}
		for _, q := range standardScalarQueries(name, "1d") {
			check(t, "standard scalar "+name, q.Query)
		}
		for key, query := range standardTimeseriesQueries(name, "5m") {
			check(t, "standard timeseries "+name+"/"+key, query)
		}
	}
}

// The standard block's requests tile, pinned as a literal.
//
// It is the one converted tile whose JSON key could not change: StandardMetrics
// is a fixed struct the UI reads by name, and the UI lives in another repo. So
// requests_total now holds a windowed count under a name that still says total,
// and only this assertion says which of the two it is.
func TestStandardQueries_RequestsIsWindowedNotCumulative(t *testing.T) {
	var requests string
	for _, q := range standardScalarQueries("games_hub", "1d") {
		var probe StandardMetrics
		if q.Field(&probe) == &probe.RequestsTotal {
			requests = q.Query
		}
	}
	require.NotEmpty(t, requests, "no query maps to RequestsTotal")
	assert.Equal(t,
		`sum(increase(http_server_requests_total{service_name="games_hub",route!="/health"}[1d]))`,
		requests)
}

// Every windowed tile reads over the range the request names — the standard
// Serving numbers, both views of every counter, and the windowed means — so
// a tile and the chart beside it describe the same span, and no tile keeps
// a window of its own (#1323 is the tile that did). AllQueries, which the
// audits read, is the same tiles over the default range.
func TestRegistry_EveryWindowedTileReadsOverTheRange(t *testing.T) {
	brackets := regexp.MustCompile(`\[[^\]]*\]`)
	for _, name := range serviceOrder {
		for _, q := range standardScalarQueries(name, "7d") {
			for _, window := range brackets.FindAllString(q.Query, -1) {
				assert.Equal(t, "[7d]", window, "standard tile for %s: %s", name, q.Query)
			}
		}
		for _, def := range serviceRegistry[name].CustomScalars {
			for _, view := range []MetricView{ViewCount, ViewRate} {
				query := def.QueryFor(view, "7d")
				for _, window := range brackets.FindAllString(query, -1) {
					assert.Equal(t, "[7d]", window, "%s/%s in view %s: %s", name, def.Label, view, query)
				}
				if def.Toggleable() {
					assert.Contains(t, query, "[7d]", "%s/%s is a counter and must be windowed", name, def.Label)
					assert.Contains(t, def.AllQueries()[0], "["+DefaultRange.Window()+"]", "%s/%s", name, def.Label)
				}
			}
		}
	}
}

// A chart query windows by its own step or by chartRateWindow, never by the
// request: one that shipped with the tiles' slot unfilled would be invalid
// PromQL and draw nothing, and nothing but this would notice.
func TestRegistry_ChartsCarryNoWindowSlot(t *testing.T) {
	duration := regexp.MustCompile(`^\[[0-9]+[smhdwy]([0-9]+[smhdwy])*\]$`)
	brackets := regexp.MustCompile(`\[[^\]]*\]`)
	for _, name := range serviceOrder {
		for _, step := range []string{"30s", "1h"} {
			charts := expandCustomTimeseries(serviceRegistry[name].CustomTimeseries, step)
			for key, query := range standardTimeseriesQueries(name, step) {
				charts[key] = query
			}
			for key, query := range charts {
				for _, window := range brackets.FindAllString(query, -1) {
					assert.Regexp(t, duration, window, "%s/%s at step %s: %s", name, key, step, query)
				}
			}
		}
	}
}

// A windowed mean's label does not name a window any more, since the window
// is whatever range the page is on. A label like avg_run_seconds_1h over a
// week's numbers is a caption that contradicts the value under it.
func TestRegistry_LabelsNameNoWindow(t *testing.T) {
	suffix := regexp.MustCompile(`_\d+[smhd]$`)
	for _, name := range serviceOrder {
		for _, def := range serviceRegistry[name].CustomScalars {
			assert.False(t, suffix.MatchString(def.Label),
				"%s/%s names a window; the range is the window", name, def.Label)
		}
	}
}

// A toggleable tile's label may not name one of its two forms.
//
// The label is what the dashboard prints beside the number. games_indexed_total
// showing a per-second rate, or commands_per_sec showing a count, is a caption
// that contradicts the value under it — and it is the exact state the registry
// was in before the toggle, when the form was fixed at declaration time.
func TestRegistry_ToggleableLabelsNameNoForm(t *testing.T) {
	for _, name := range serviceOrder {
		for _, def := range serviceRegistry[name].CustomScalars {
			if !def.Toggleable() {
				continue
			}
			assert.NotContains(t, def.Label, "_total",
				"%s/%s names the count form but also has a rate form", name, def.Label)
			assert.NotContains(t, def.Label, "_per_sec",
				"%s/%s names the rate form but also has a count form", name, def.Label)
		}
	}
}

// Every counter tile builds both forms from one selector, and the two differ
// only by the function wrapping it.
//
// Spelling the two expressions out separately in the descriptor is the obvious
// alternative, and the failure it invites is silent: the count and rate tiles
// drift onto different label selectors and the toggle starts switching between
// two different questions rather than two views of one.
func TestRegistry_BothViewsShareOneSelector(t *testing.T) {
	for _, name := range serviceOrder {
		for _, def := range serviceRegistry[name].CustomScalars {
			if !def.Toggleable() {
				assert.Equal(t, def.QueryFor(ViewCount, "1d"), def.QueryFor(ViewRate, "1d"),
					"%s/%s is fixed-form but changed under a view", name, def.Label)
				continue
			}
			count := def.QueryFor(ViewCount, "1d")
			rate := def.QueryFor(ViewRate, "1d")
			assert.NotEqual(t, count, rate)
			assert.Equal(t, strings.Replace(count, "increase(", "rate(", 1), rate,
				"%s/%s builds its two views from different expressions", name, def.Label)
			assert.Contains(t, count, def.Counter)
			assert.Contains(t, rate, def.Counter)
		}
	}
}

// The budget a registry entry spends on Prometheus. Not a record of today's
// worst case — games_hub sits at 53 instant and 38 range — but a ceiling, so
// that adding twenty tiles to an entry fails here rather than quietly costing
// another second on the 7d page, where every query is ~34ms and (measured, see
// maxConcurrentQueries) fanning them out does not make them cheaper.
//
// Raising it is a legitimate change; doing it deliberately, with the latency
// in view, is the point.
const maxQueriesPerServicePage = 56

func TestRegistry_NoServicePageExceedsItsQueryBudget(t *testing.T) {
	// Counts are range-independent — a toggleable chart expands to two keys at
	// every step, and the standard blocks are fixed — while the cost per query
	// is not. One range is enough to count; 7d is where it hurts.
	_, step := GetTimeRangeConfig(LastWeek)
	for _, name := range serviceOrder {
		entry := serviceRegistry[name]
		instant := len(standardScalarQueries(name, LastWeek.Window())) + len(entry.CustomScalars)
		ranged := len(standardTimeseriesQueries(name, step)) + len(expandCustomTimeseries(entry.CustomTimeseries, step))

		assert.LessOrEqual(t, instant, maxQueriesPerServicePage,
			"%s's tiles cost %d instant queries", name, instant)
		assert.LessOrEqual(t, ranged, maxQueriesPerServicePage,
			"%s's charts cost %d range queries", name, ranged)
	}
}

// The budget above is only a budget if something is actually near it: a
// ceiling of 500 would never fail and would read as if it had been considered.
func TestRegistry_TheQueryBudgetIsBinding(t *testing.T) {
	_, step := GetTimeRangeConfig(LastWeek)
	worst := 0
	for _, name := range serviceOrder {
		entry := serviceRegistry[name]
		for _, count := range []int{
			len(standardScalarQueries(name, LastWeek.Window())) + len(entry.CustomScalars),
			len(standardTimeseriesQueries(name, step)) + len(expandCustomTimeseries(entry.CustomTimeseries, step)),
		} {
			if count > worst {
				worst = count
			}
		}
	}
	assert.Greater(t, worst*2, maxQueriesPerServicePage,
		"the budget is more than twice the worst page (%d); it would never catch anything", worst)
}

// The Games group (#1670): started, completed and abandoned games, and the
// share of finished games that were abandoned — a mean like
// chat_catch_up_rows, the tile and the chart one signal.
func TestRegistry_GamesHubCountsGamesPlayed(t *testing.T) {
	entry := serviceRegistry["games_hub"]
	tiles := map[string]customScalarDef{}
	for _, def := range entry.CustomScalars {
		if def.Group == "Games" {
			tiles[def.Label] = def
		}
	}
	assert.Equal(t, `games_started_total`, tiles["games_started"].Counter)
	assert.Equal(t, `games_finished_total{outcome="completed"}`, tiles["games_completed"].Counter)
	assert.Equal(t, `games_finished_total{outcome="abandoned"}`, tiles["games_abandoned"].Counter)
	assert.Len(t, tiles, 4)

	charts := expandCustomTimeseries(entry.CustomTimeseries, "30s")
	assert.Equal(t, `sum(increase(games_started_total[5m]))`, charts["game_started"])
	rate := `sum(rate(games_finished_total{outcome="abandoned"}[5m]))/sum(rate(games_finished_total[5m]))`
	assert.Equal(t, rate, tiles["abandon_rate"].QueryFor(ViewCount, "5m"))
	assert.Equal(t, rate, charts["game_abandon_rate"],
		"the tile and the chart must describe the same signal")
}
