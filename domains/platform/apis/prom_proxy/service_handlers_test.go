package prom_proxy

import (
	"context"
	"encoding/json"
	"fmt"
	"net/http"
	"net/http/httptest"
	"sort"
	"strings"
	"sync"
	"testing"
	"time"

	"github.com/stretchr/testify/assert"
	"github.com/stretchr/testify/require"
)

func rangeResponse(metricName string) *QueryResponse {
	return &QueryResponse{
		Status: "success",
		Data: struct {
			ResultType string   `json:"resultType"`
			Result     []Result `json:"result"`
		}{
			ResultType: "matrix",
			Result: []Result{
				{
					Metric: map[string]string{"__name__": metricName},
					Values: [][]interface{}{
						{1609459200.0, "25.5"},
						{1609459230.0, "26.1"},
					},
				},
			},
		},
	}
}

func TestMetricsHandler_GetServiceCatalog(t *testing.T) {
	handler := &MetricsHandler{}

	req := httptest.NewRequest("GET", "/metrics/v1/services", nil)
	w := httptest.NewRecorder()

	handler.GetServiceCatalog(w, req)

	assert.Equal(t, http.StatusOK, w.Code)

	var catalog ServiceCatalog
	require.NoError(t, json.Unmarshal(w.Body.Bytes(), &catalog))

	// Every service has a custom set now: at minimum the standard Probes tile
	// that charts the /health traffic probeFilter subtracts (#1307).
	wantCustom := []struct {
		name      string
		hasCustom bool
	}{
		{"games_hub", true},
		{"mcpserver", true},
		{"microgpt-serve", true},
		{"mithril", true},
		{"mithril_v2", true},
		{"one_d4", true},
		{"one_d4_v2", true},
		{"portrait", true},
		{"posterize", true},
		{"iili", true},
		{"deja", true},
	}
	require.Len(t, catalog.Services, len(wantCustom))
	for i, want := range wantCustom {
		assert.Equal(t, want.name, catalog.Services[i].Name)
		assert.Equal(t, want.hasCustom, catalog.Services[i].HasCustom, want.name)
	}

	// The wire field names are the UI contract.
	assert.Contains(t, w.Body.String(), `"has_custom"`)
}

func TestMetricsHandler_GetServiceMetrics_MapsEveryFieldDistinctly(t *testing.T) {
	// Distinct value per query: a query wired to the wrong standard field
	// or custom descriptor fails loudly. One custom query is deliberately
	// omitted from the mock — its descriptor must still appear, zeroed.
	responses := map[string]*QueryResponse{}
	standard := standardScalarQueries("games_hub", DefaultRange.Window())
	for i, q := range standard {
		responses[q.Query] = scalarResponse(fmt.Sprintf("%d", 100+i))
	}
	entry := serviceRegistry["games_hub"]
	omitted := entry.CustomScalars[len(entry.CustomScalars)-1]
	for i, def := range entry.CustomScalars {
		if def == omitted {
			continue
		}
		responses[def.QueryFor(DefaultView, DefaultRange.Window())] = scalarResponse(fmt.Sprintf("%d", 200+i))
	}

	handler := &MetricsHandler{promClient: &mockPrometheusClient{queryResponses: responses}}

	req := httptest.NewRequest("GET", "/metrics/v1/service/games_hub", nil)
	req.SetPathValue("name", "games_hub")
	w := httptest.NewRecorder()

	handler.GetServiceMetrics(w, req)

	assert.Equal(t, http.StatusOK, w.Code)

	var response ServiceMetricsResponse
	require.NoError(t, json.Unmarshal(w.Body.Bytes(), &response))
	assert.Equal(t, "games_hub", response.Service)
	assert.WithinDuration(t, time.Now(), response.Timestamp, 5*time.Second)

	// Standard fields in declaration order of standardScalarQueries.
	assert.Equal(t, 100.0, response.Standard.RequestsTotal)
	assert.Equal(t, 101.0, response.Standard.RatePerSec)
	assert.Equal(t, 102.0, response.Standard.SuccessCount)
	assert.Equal(t, 103.0, response.Standard.FailureCount)
	assert.Equal(t, 104.0, response.Standard.ErrorRatePercent)
	assert.Equal(t, 105.0, response.Standard.AvgDurationMicros)
	assert.Equal(t, 106.0, response.Standard.P95DurationMicros)
	assert.Equal(t, 107.0, response.Standard.ActiveRequests)

	// An unasked-for view is the default, and it is stated rather than left
	// for the client to assume. The range likewise: a day, echoed as the
	// window every tile above was read over.
	assert.Equal(t, string(DefaultView), response.View)
	assert.Equal(t, "1d", response.Window)

	// Custom groups keep registry order and every descriptor is present.
	require.Len(t, response.Custom, 15)
	assert.Equal(t, "Probes", response.Custom[0].Title)
	assert.Equal(t, "Sessions", response.Custom[1].Title)
	assert.Equal(t, "Room layer", response.Custom[2].Title)
	assert.Equal(t, "Chat", response.Custom[3].Title)
	assert.Equal(t, "Golf", response.Custom[4].Title)
	assert.Equal(t, "Castle", response.Custom[5].Title)
	assert.Equal(t, "Rummy", response.Custom[6].Title)
	assert.Equal(t, "Chess", response.Custom[7].Title)
	assert.Equal(t, "Pong", response.Custom[8].Title)
	assert.Equal(t, "Spades", response.Custom[9].Title)
	assert.Equal(t, "Go", response.Custom[10].Title)
	assert.Equal(t, "Wordchain", response.Custom[11].Title)
	assert.Equal(t, "Lobby", response.Custom[12].Title)
	assert.Equal(t, "Games", response.Custom[13].Title)
	assert.Equal(t, "Quick race", response.Custom[14].Title)
	assert.Len(t, response.Custom[0].Metrics, 1)
	assert.Len(t, response.Custom[1].Metrics, 8)
	assert.Len(t, response.Custom[2].Metrics, 4)
	assert.Len(t, response.Custom[3].Metrics, 5)
	require.Len(t, response.Custom[4].Metrics, 2)
	require.Len(t, response.Custom[5].Metrics, 2)
	require.Len(t, response.Custom[6].Metrics, 2)
	require.Len(t, response.Custom[7].Metrics, 2)
	require.Len(t, response.Custom[8].Metrics, 2)
	require.Len(t, response.Custom[9].Metrics, 2)
	require.Len(t, response.Custom[10].Metrics, 2)
	require.Len(t, response.Custom[11].Metrics, 2)
	require.Len(t, response.Custom[12].Metrics, 2)
	require.Len(t, response.Custom[13].Metrics, 4)
	require.Len(t, response.Custom[14].Metrics, 5)

	assert.Equal(t, CustomMetricValue{Label: "health_checks", Value: 200.0, Toggleable: true},
		response.Custom[0].Metrics[0])
	// A gauge: one form, so no toggle offered.
	assert.Equal(t, CustomMetricValue{Label: "hub_active", Value: 201.0, Unit: "sessions"},
		response.Custom[1].Metrics[0])
	assert.Equal(t, CustomMetricValue{Label: "hub_commands", Value: 209.0, Toggleable: true},
		response.Custom[2].Metrics[0])
	assert.Equal(t, CustomMetricValue{Label: "hub_rejections", Value: 211.0, Toggleable: true},
		response.Custom[2].Metrics[2])
	// Chat starts at CustomScalars index 13, so its first value is 200+13.
	assert.Equal(t, CustomMetricValue{Label: "messages", Value: 213.0, Toggleable: true},
		response.Custom[3].Metrics[0])
	// The tenants' envelopes from index 18 (#1490): golf, castle, rummy,
	// chess, pong, spades, go, wordchain, the lobby.
	// Labels carry the game prefix so a tile's label names it across the
	// whole service, not just its group.
	assert.Equal(t, CustomMetricValue{Label: "golf_commands", Value: 218.0, Toggleable: true},
		response.Custom[4].Metrics[0])
	assert.Equal(t, CustomMetricValue{Label: "castle_commands", Value: 220.0, Toggleable: true},
		response.Custom[5].Metrics[0])
	assert.Equal(t, CustomMetricValue{Label: "rummy_commands", Value: 222.0, Toggleable: true},
		response.Custom[6].Metrics[0])
	assert.Equal(t, CustomMetricValue{Label: "chess_commands", Value: 224.0, Toggleable: true},
		response.Custom[7].Metrics[0])
	assert.Equal(t, CustomMetricValue{Label: "pong_commands", Value: 226.0, Toggleable: true},
		response.Custom[8].Metrics[0])
	assert.Equal(t, CustomMetricValue{Label: "spades_commands", Value: 228.0, Toggleable: true},
		response.Custom[9].Metrics[0])
	assert.Equal(t, CustomMetricValue{Label: "go_commands", Value: 230.0, Toggleable: true},
		response.Custom[10].Metrics[0])
	assert.Equal(t, CustomMetricValue{Label: "wordchain_commands", Value: 232.0, Toggleable: true},
		response.Custom[11].Metrics[0])
	assert.Equal(t, CustomMetricValue{Label: "lobby_commands", Value: 234.0, Toggleable: true},
		response.Custom[12].Metrics[0])
	assert.Equal(t, CustomMetricValue{Label: "games_started", Value: 236.0, Toggleable: true},
		response.Custom[13].Metrics[0])
	assert.Equal(t, CustomMetricValue{Label: "abandon_rate", Value: 239.0},
		response.Custom[13].Metrics[3])
	assert.Equal(t, CustomMetricValue{Label: "seeks_matched", Value: 240.0, Toggleable: true},
		response.Custom[14].Metrics[0])
	// The omitted query's descriptor survives with a zero value.
	last := response.Custom[14].Metrics[4]
	assert.Equal(t, omitted.Label, last.Label)
	assert.Equal(t, 0.0, last.Value)
}

func TestMetricsHandler_GetServiceMetrics_NoCustomServiceKeepsEmptyArray(t *testing.T) {
	// Every real registry entry now carries at least the standard Probes tile
	// (#1307), so the no-custom-tiles wire shape needs a fixture entry. The
	// contract it pins is unchanged: a service with nothing custom answers
	// `[]`, never null.
	serviceRegistry["fixture_svc"] = serviceEntry{}
	defer delete(serviceRegistry, "fixture_svc")

	mockClient := &mockPrometheusClient{
		queryResponses: map[string]*QueryResponse{
			`sum(rate(http_server_requests_total{service_name="fixture_svc",route!="/health"}[1d]))`: scalarResponse("2.5"),
		},
	}

	handler := &MetricsHandler{promClient: mockClient}

	req := httptest.NewRequest("GET", "/metrics/v1/service/fixture_svc", nil)
	req.SetPathValue("name", "fixture_svc")
	w := httptest.NewRecorder()

	handler.GetServiceMetrics(w, req)

	assert.Equal(t, http.StatusOK, w.Code)

	// The UI iterates custom unconditionally: the wire value must be [],
	// never null. Assert on the raw body — unmarshalling erases the
	// distinction.
	assert.Contains(t, w.Body.String(), `"custom":[]`)

	var response ServiceMetricsResponse
	require.NoError(t, json.Unmarshal(w.Body.Bytes(), &response))
	assert.Equal(t, 2.5, response.Standard.RatePerSec)
}

func TestMetricsHandler_GetServiceMetrics_PrometheusError(t *testing.T) {
	handler := &MetricsHandler{promClient: &mockPrometheusClient{queryError: assert.AnError}}

	req := httptest.NewRequest("GET", "/metrics/v1/service/portrait", nil)
	req.SetPathValue("name", "portrait")
	w := httptest.NewRecorder()

	handler.GetServiceMetrics(w, req)

	// Outage contract: zeroed values behind a stable page shape, never 500.
	assert.Equal(t, http.StatusOK, w.Code)

	var response ServiceMetricsResponse
	require.NoError(t, json.Unmarshal(w.Body.Bytes(), &response))
	assert.Equal(t, 0.0, response.Standard.RatePerSec)
	require.Len(t, response.Custom, 3)
	assert.Equal(t, "Probes", response.Custom[0].Title)
	assert.Equal(t, "Render cache", response.Custom[1].Title)
	assert.Equal(t, "Scene complexity", response.Custom[2].Title)
	for _, group := range response.Custom {
		for _, metric := range group.Metrics {
			assert.Equal(t, 0.0, metric.Value, metric.Label)
		}
	}
}

// ?range= is the window every tile reads over, standard and custom alike,
// and the response says which one it used.
func TestMetricsHandler_GetServiceMetrics_RangeWindowsEveryTile(t *testing.T) {
	responses := map[string]*QueryResponse{}
	for i, q := range standardScalarQueries("games_hub", "7d") {
		responses[q.Query] = scalarResponse(fmt.Sprintf("%d", 100+i))
	}
	entry := serviceRegistry["games_hub"]
	for i, def := range entry.CustomScalars {
		responses[def.QueryFor(ViewRate, "7d")] = scalarResponse(fmt.Sprintf("%d", 200+i))
	}
	handler := &MetricsHandler{promClient: &mockPrometheusClient{queryResponses: responses}}

	req := httptest.NewRequest("GET", "/metrics/v1/service/games_hub?view=rate&range=7d", nil)
	req.SetPathValue("name", "games_hub")
	w := httptest.NewRecorder()
	handler.GetServiceMetrics(w, req)
	assert.Equal(t, http.StatusOK, w.Code)

	var response ServiceMetricsResponse
	require.NoError(t, json.Unmarshal(w.Body.Bytes(), &response))
	assert.Equal(t, "7d", response.Window)
	assert.Equal(t, 100.0, response.Standard.RequestsTotal)
	assert.Equal(t, 107.0, response.Standard.ActiveRequests)
	// Every custom tile answered from a 7d query: none fell back to zero.
	i := 0
	for _, group := range response.Custom {
		for _, metric := range group.Metrics {
			assert.Equal(t, float64(200+i), metric.Value, metric.Label)
			i++
		}
	}
	assert.Equal(t, len(entry.CustomScalars), i)
}

func TestMetricsHandler_GetServiceMetrics_InvalidRange(t *testing.T) {
	handler := &MetricsHandler{promClient: &mockPrometheusClient{}}

	req := httptest.NewRequest("GET", "/metrics/v1/service/games_hub?range=2h", nil)
	req.SetPathValue("name", "games_hub")
	w := httptest.NewRecorder()
	handler.GetServiceMetrics(w, req)

	assert.Equal(t, http.StatusBadRequest, w.Code)
	var response map[string]interface{}
	require.NoError(t, json.Unmarshal(w.Body.Bytes(), &response))
	assert.Contains(t, response["detail"], "Invalid time range")
}

func TestMetricsHandler_GetServiceMetrics_UnknownService(t *testing.T) {
	handler := &MetricsHandler{}

	req := httptest.NewRequest("GET", "/metrics/v1/service/nonesuch", nil)
	req.SetPathValue("name", "nonesuch")
	w := httptest.NewRecorder()

	handler.GetServiceMetrics(w, req)
	assert.Equal(t, http.StatusNotFound, w.Code)

	// Unknown service outranks an invalid range on the timeseries route.
	req = httptest.NewRequest("GET", "/metrics/v1/service/nonesuch/timeseries/bogus", nil)
	req.SetPathValue("name", "nonesuch")
	req.SetPathValue("range", "bogus")
	w = httptest.NewRecorder()

	handler.GetServiceMetricsTimeSeries(w, req)
	assert.Equal(t, http.StatusNotFound, w.Code)
}

func TestMetricsHandler_GetServiceMetricsTimeSeries_InvalidRange(t *testing.T) {
	handler := &MetricsHandler{}

	req := httptest.NewRequest("GET", "/metrics/v1/service/games_hub/timeseries/bogus", nil)
	req.SetPathValue("name", "games_hub")
	req.SetPathValue("range", "bogus")
	w := httptest.NewRecorder()

	handler.GetServiceMetricsTimeSeries(w, req)

	assert.Equal(t, http.StatusBadRequest, w.Code)

	var response map[string]interface{}
	require.NoError(t, json.Unmarshal(w.Body.Bytes(), &response))
	assert.Contains(t, response["detail"], "Invalid time range")
}

func TestMetricsHandler_GetServiceMetricsTimeSeries_StandardPlusCustom(t *testing.T) {
	handler := &MetricsHandler{
		promClient: &mockPrometheusClient{queryRangeResponse: rangeResponse("series")},
	}

	req := httptest.NewRequest("GET", "/metrics/v1/service/games_hub/timeseries/30m", nil)
	req.SetPathValue("name", "games_hub")
	req.SetPathValue("range", "30m")
	w := httptest.NewRecorder()

	handler.GetServiceMetricsTimeSeries(w, req)

	assert.Equal(t, http.StatusOK, w.Code)

	var response TimeSeriesResponse
	require.NoError(t, json.Unmarshal(w.Body.Bytes(), &response))
	assert.Equal(t, "30m", response.TimeRange)

	names := map[string]bool{}
	previous := ""
	for _, series := range response.Series {
		names[series.MetricName] = true
		// Deterministic payload order: the UI renders custom series in
		// payload order, so a map-iteration shuffle would reshuffle its
		// charts on every refresh.
		assert.GreaterOrEqual(t, series.MetricName, previous)
		previous = series.MetricName
	}
	// The seven standard series plus the hub's thirty-one custom panels:
	// three fixed-form charts, and fourteen toggleable ones each expanding
	// to a _rate/_count pair (the room layer bare, one prefix per tenant).
	expected := []string{
		"request_rate", "request_count", "error_rate_percent", "error_count",
		"avg_duration_us", "p95_duration_us", "active_requests",
		"sessions_active", "session_starts", "chat_catch_up_rows",
		"command_rate", "command_count",
		"event_rate", "event_count",
		"rejection_rate", "rejection_count",
		"disconnect_rate", "disconnect_count",
		"rate_limited_rate", "rate_limited_count",
		"chat_message_rate", "chat_message_count",
		"chat_delivery_rate", "chat_delivery_count",
		"chat_failure_rate", "chat_failure_count",
		"golf_command_rate", "golf_command_count",
		"golf_event_rate", "golf_event_count",
		"castle_command_rate", "castle_command_count",
		"castle_event_rate", "castle_event_count",
		"rummy_command_rate", "rummy_command_count",
		"rummy_event_rate", "rummy_event_count",
		"chess_command_rate", "chess_command_count",
		"chess_event_rate", "chess_event_count",
		"lobby_command_rate", "lobby_command_count",
		"lobby_event_rate", "lobby_event_count",
		"game_started", "game_abandon_rate",
	}
	assert.Len(t, names, len(expected))
	for _, name := range expected {
		assert.True(t, names[name], name)
	}
}

// End to end through the handler: the 7d range's avg/p95 latency queries
// carry the widened 1h0m15s window, and the mock only answers that exact
// query string — a window that stayed hardcoded at 5m, or that widened to
// bare step without the scrape-interval overlap, would miss the mock's
// fixture and the series would come back empty.
func TestMetricsHandler_GetServiceMetricsTimeSeries_P95LatencyWidensWithTheRangesStep(t *testing.T) {
	p95Query := `histogram_quantile(0.95,sum by (le) (rate(http_server_request_duration_microseconds_bucket{service_name="posterize",route!="/health"}[1h0m15s])))`
	handler := &MetricsHandler{
		promClient: &mockPrometheusClient{
			queryRangeResponses: map[string]*QueryResponse{
				p95Query: rangeResponse("p95_duration_us"),
			},
		},
	}

	req := httptest.NewRequest("GET", "/metrics/v1/service/posterize/timeseries/7d", nil)
	req.SetPathValue("name", "posterize")
	req.SetPathValue("range", "7d")
	w := httptest.NewRecorder()

	handler.GetServiceMetricsTimeSeries(w, req)
	assert.Equal(t, http.StatusOK, w.Code)

	var response TimeSeriesResponse
	require.NoError(t, json.Unmarshal(w.Body.Bytes(), &response))

	var p95 *TimeSeries
	for i := range response.Series {
		if response.Series[i].MetricName == "p95_duration_us" {
			p95 = &response.Series[i]
		}
	}
	require.NotNil(t, p95, "p95_duration_us missing from the response")
	require.Len(t, p95.Values, 2, "the mock's fixture didn't answer — the handler built a different query than expected")
}

func TestMetricsHandler_GetServiceMetricsTimeSeries_RequestCountBucketsByTheRangesStep(t *testing.T) {
	countQuery := `sum(increase(http_server_requests_total{service_name="games_hub",route!="/health"}[1h]))`
	handler := &MetricsHandler{
		promClient: &mockPrometheusClient{
			queryRangeResponses: map[string]*QueryResponse{
				countQuery: rangeResponse("request_count"),
			},
		},
	}

	// The 7d range steps at 1h (models.go's GetTimeRangeConfig), which
	// request_count's window has to match — a mismatch here means the mock's
	// exact-string lookup misses and the series comes back empty, catching a
	// step that was hardcoded instead of threaded through.
	req := httptest.NewRequest("GET", "/metrics/v1/service/games_hub/timeseries/7d", nil)
	req.SetPathValue("name", "games_hub")
	req.SetPathValue("range", "7d")
	w := httptest.NewRecorder()

	handler.GetServiceMetricsTimeSeries(w, req)
	assert.Equal(t, http.StatusOK, w.Code)

	var response TimeSeriesResponse
	require.NoError(t, json.Unmarshal(w.Body.Bytes(), &response))

	var requestCount *TimeSeries
	for i := range response.Series {
		if response.Series[i].MetricName == "request_count" {
			requestCount = &response.Series[i]
		}
	}
	require.NotNil(t, requestCount, "request_count missing from the response")
	require.Len(t, requestCount.Values, 2, "the mock's fixture didn't answer — the handler built a different query than expected")
}

// The failure-counter analogue of the request_count test above: error_count
// windows by the range's own step too, and it's a different selector
// (http_server_requests_failure_total, not _total) from request_count, so
// a copy-paste that left it reading the wrong counter would still pass a
// test that only checked the window.
func TestMetricsHandler_GetServiceMetricsTimeSeries_ErrorCountBucketsByTheRangesStep(t *testing.T) {
	countQuery := `sum(increase(http_server_requests_failure_total{service_name="games_hub",route!="/health"}[1h]))`
	handler := &MetricsHandler{
		promClient: &mockPrometheusClient{
			queryRangeResponses: map[string]*QueryResponse{
				countQuery: rangeResponse("error_count"),
			},
		},
	}

	req := httptest.NewRequest("GET", "/metrics/v1/service/games_hub/timeseries/7d", nil)
	req.SetPathValue("name", "games_hub")
	req.SetPathValue("range", "7d")
	w := httptest.NewRecorder()

	handler.GetServiceMetricsTimeSeries(w, req)
	assert.Equal(t, http.StatusOK, w.Code)

	var response TimeSeriesResponse
	require.NoError(t, json.Unmarshal(w.Body.Bytes(), &response))

	var errorCount *TimeSeries
	for i := range response.Series {
		if response.Series[i].MetricName == "error_count" {
			errorCount = &response.Series[i]
		}
	}
	require.NotNil(t, errorCount, "error_count missing from the response")
	require.Len(t, errorCount.Values, 2, "the mock's fixture didn't answer — the handler built a different query than expected")
}

// No ?view= on this route at all: request_rate and request_count both come
// back on every request, unconditionally, regardless of query parameters —
// there is nothing here to reject as invalid.
func TestMetricsHandler_GetServiceMetricsTimeSeries_IgnoresViewParam(t *testing.T) {
	handler := &MetricsHandler{
		promClient: &mockPrometheusClient{queryRangeResponse: rangeResponse("series")},
	}

	req := httptest.NewRequest("GET", "/metrics/v1/service/games_hub/timeseries/1d?view=cumulative", nil)
	req.SetPathValue("name", "games_hub")
	req.SetPathValue("range", "1d")
	w := httptest.NewRecorder()

	handler.GetServiceMetricsTimeSeries(w, req)
	assert.Equal(t, http.StatusOK, w.Code)

	var response TimeSeriesResponse
	require.NoError(t, json.Unmarshal(w.Body.Bytes(), &response))
	names := map[string]bool{}
	for _, series := range response.Series {
		names[series.MetricName] = true
	}
	assert.True(t, names["request_rate"])
	assert.True(t, names["request_count"])
}

// End to end through the handler: a toggleable custom chart's two panels
// both land in the response, and the count form is bucketed by the range's
// own step exactly like request_count.
func TestMetricsHandler_GetServiceMetricsTimeSeries_CustomCounterPanelBucketsByStep(t *testing.T) {
	countQuery := `sum(increase(hub_commands_total[1h]))`
	handler := &MetricsHandler{
		promClient: &mockPrometheusClient{
			queryRangeResponses: map[string]*QueryResponse{
				countQuery: rangeResponse("command_count"),
			},
		},
	}

	req := httptest.NewRequest("GET", "/metrics/v1/service/games_hub/timeseries/7d", nil)
	req.SetPathValue("name", "games_hub")
	req.SetPathValue("range", "7d")
	w := httptest.NewRecorder()

	handler.GetServiceMetricsTimeSeries(w, req)
	assert.Equal(t, http.StatusOK, w.Code)

	var response TimeSeriesResponse
	require.NoError(t, json.Unmarshal(w.Body.Bytes(), &response))

	var commandCount *TimeSeries
	for i := range response.Series {
		if response.Series[i].MetricName == "command_count" {
			commandCount = &response.Series[i]
		}
	}
	require.NotNil(t, commandCount, "command_count missing from the response")
	require.Len(t, commandCount.Values, 2, "the mock's fixture didn't answer — the handler built a different query than expected")
}

func TestMetricsHandler_GetHostMetrics_Success(t *testing.T) {
	// One constant scalar response everywhere: the container-list query
	// yields a "caddy" row, and every follow-up scalar reads 42.5.
	handler := &MetricsHandler{
		promClient: &mockPrometheusClient{
			queryResponse: &QueryResponse{
				Status: "success",
				Data: struct {
					ResultType string   `json:"resultType"`
					Result     []Result `json:"result"`
				}{
					ResultType: "vector",
					Result: []Result{
						{
							Metric: map[string]string{"name": "caddy"},
							Value:  []interface{}{1609459200.0, "42.5"},
						},
					},
				},
			},
		},
	}

	req := httptest.NewRequest("GET", "/metrics/v1/host", nil)
	w := httptest.NewRecorder()

	handler.GetHostMetrics(w, req)

	assert.Equal(t, http.StatusOK, w.Code)

	var response HostMetricsResponse
	require.NoError(t, json.Unmarshal(w.Body.Bytes(), &response))
	require.NotNil(t, response.System)
	assert.Equal(t, 42.5, response.System.CPU.Utilization)
	assert.Equal(t, 42.5, response.System.Memory.OOMKillsLastHour)
	require.Len(t, response.Containers, 1)
	assert.Equal(t, "caddy", response.Containers[0].Name)
	assert.Equal(t, 42.5, response.Containers[0].CPUUsagePercent)
	assert.WithinDuration(t, time.Now(), response.Timestamp, 5*time.Second)
}

// Host-global OOM kills come from node_vmstat_oom_kill, not cAdvisor. A
// wrong PromQL here would leave the Host page flat for the failure mode
// that killed Stockfish inside chess_engine.
func TestHostMetrics_OOMKillsLastHourFromVmstat(t *testing.T) {
	const oomQuery = `increase(node_vmstat_oom_kill[1h])`
	mock := &mockPrometheusClient{queryResponses: map[string]*QueryResponse{
		oomQuery: scalarResponse("11"),
		// Minimal fixtures so the host page still builds a system block.
		`system_memory_usage_bytes{state="used"}`:   scalarResponse("1"),
		`system_memory_usage_bytes{state="free"}`:   scalarResponse("1"),
		`system_memory_usage_bytes{state="cached"}`: scalarResponse("1"),
	}}
	handler := &MetricsHandler{promClient: mock}

	req := httptest.NewRequest("GET", "/metrics/v1/host", nil)
	w := httptest.NewRecorder()
	handler.GetHostMetrics(w, req)

	assert.Equal(t, http.StatusOK, w.Code)
	var response HostMetricsResponse
	require.NoError(t, json.Unmarshal(w.Body.Bytes(), &response))
	require.NotNil(t, response.System)
	assert.Equal(t, 11.0, response.System.Memory.OOMKillsLastHour)
	assert.Contains(t, mock.instantQueries, oomQuery)
}

func TestMetricsHandler_GetHostMetrics_PrometheusError(t *testing.T) {
	handler := &MetricsHandler{promClient: &mockPrometheusClient{queryError: assert.AnError}}

	req := httptest.NewRequest("GET", "/metrics/v1/host", nil)
	w := httptest.NewRecorder()

	handler.GetHostMetrics(w, req)

	// Zeroed system, empty containers, 200 — the host page renders.
	assert.Equal(t, http.StatusOK, w.Code)

	var response HostMetricsResponse
	require.NoError(t, json.Unmarshal(w.Body.Bytes(), &response))
	require.NotNil(t, response.System)
	assert.Equal(t, 0.0, response.System.CPU.Utilization)
	assert.Empty(t, response.Containers)
}

func TestMetricsHandler_GetHostMetricsTimeSeries(t *testing.T) {
	req := httptest.NewRequest("GET", "/metrics/v1/host/timeseries/bogus", nil)
	req.SetPathValue("range", "bogus")
	w := httptest.NewRecorder()

	handler := &MetricsHandler{}
	handler.GetHostMetricsTimeSeries(w, req)
	assert.Equal(t, http.StatusBadRequest, w.Code)

	handler = &MetricsHandler{
		promClient: &mockPrometheusClient{queryRangeResponse: rangeResponse("series")},
	}
	req = httptest.NewRequest("GET", "/metrics/v1/host/timeseries/30m", nil)
	req.SetPathValue("range", "30m")
	w = httptest.NewRecorder()

	handler.GetHostMetricsTimeSeries(w, req)
	assert.Equal(t, http.StatusOK, w.Code)

	var response TimeSeriesResponse
	require.NoError(t, json.Unmarshal(w.Body.Bytes(), &response))

	hostSeries, containerSeries := 0, 0
	names := map[string]bool{}
	for _, series := range response.Series {
		names[series.MetricName] = true
		if strings.HasPrefix(series.MetricName, "container_") {
			containerSeries++
		} else {
			hostSeries++
		}
	}
	// Host series keep their names; container series are namespaced so
	// the merged payload can't collide.
	assert.True(t, names["cpu_utilization"])
	assert.True(t, names["oom_kills"])
	assert.True(t, names["container_cpu_usage"])
	// Restart history is what makes a crash loop visible after the fact.
	assert.True(t, names["container_restarts"])
	assert.Equal(t, 6, hostSeries)
	assert.Equal(t, 7, containerSeries)
}

// --- The count/rate toggle (#1287) ------------------------------------------

func TestMetricsHandler_GetServiceMetrics_RateViewSelectsTheRateForm(t *testing.T) {
	entry := serviceRegistry["games_hub"]
	responses := map[string]*QueryResponse{}
	for i, def := range entry.CustomScalars {
		responses[def.QueryFor(ViewRate, DefaultRange.Window())] = scalarResponse(fmt.Sprintf("%d", 300+i))
	}

	handler := &MetricsHandler{promClient: &mockPrometheusClient{queryResponses: responses}}
	req := httptest.NewRequest("GET", "/metrics/v1/service/games_hub?view=rate", nil)
	req.SetPathValue("name", "games_hub")
	w := httptest.NewRecorder()

	handler.GetServiceMetrics(w, req)
	assert.Equal(t, http.StatusOK, w.Code)

	var response ServiceMetricsResponse
	require.NoError(t, json.Unmarshal(w.Body.Bytes(), &response))
	assert.Equal(t, "rate", response.View)

	byLabel := map[string]CustomMetricValue{}
	for _, group := range response.Custom {
		for _, metric := range group.Metrics {
			byLabel[metric.Label] = metric
		}
	}

	// A unitless counter reads per-second; one with a unit keeps it and gains
	// the suffix. Both come from the same descriptor, which in the count view
	// answers "" and "rows".
	assert.Equal(t, "/s", byLabel["hub_commands"].Unit)
	assert.Equal(t, "rows/s", byLabel["delivered_rows"].Unit)
	assert.Equal(t, 309.0, byLabel["hub_commands"].Value)

	// The fixed-form tiles are untouched by the view: a gauge has no rate, and
	// the windowed mean is already a ratio of two rates.
	assert.Equal(t, "sessions", byLabel["hub_active"].Unit)
	assert.False(t, byLabel["hub_active"].Toggleable)
	assert.Equal(t, "rows", byLabel["catch_up_rows_avg"].Unit)
	assert.False(t, byLabel["catch_up_rows_avg"].Toggleable)
}

func TestMetricsHandler_GetServiceMetrics_InvalidViewIsRejected(t *testing.T) {
	handler := &MetricsHandler{}

	req := httptest.NewRequest("GET", "/metrics/v1/service/games_hub?view=cumulative", nil)
	req.SetPathValue("name", "games_hub")
	w := httptest.NewRecorder()

	handler.GetServiceMetrics(w, req)

	// Rejected rather than quietly defaulted. "cumulative" is the specific
	// wrong answer someone will reach for, and defaulting would hand them a
	// windowed count while they believed they were reading a lifetime total.
	assert.Equal(t, http.StatusBadRequest, w.Code)

	var response map[string]interface{}
	require.NoError(t, json.Unmarshal(w.Body.Bytes(), &response))
	assert.Contains(t, response["detail"], "Invalid view")
}

// The two new JSON keys, asserted on the raw payload rather than through the
// struct.
//
// Every other handler test unmarshals into ServiceMetricsResponse, which means
// it reads the keys back through the same tags it wrote them with — renaming
// `json:"view"` to `json:"metric_view"` would keep all of them green while the
// UI, which lives in another repo and reads by name, silently loses the field.
// The same reasoning already covers requests_total's *value*; these are the
// keys it applies to.
func TestMetricsHandler_GetServiceMetrics_JsonKeysAreStable(t *testing.T) {
	entry := serviceRegistry["games_hub"]
	responses := map[string]*QueryResponse{}
	for i, def := range entry.CustomScalars {
		responses[def.QueryFor(DefaultView, DefaultRange.Window())] = scalarResponse(fmt.Sprintf("%d", 400+i))
	}

	handler := &MetricsHandler{promClient: &mockPrometheusClient{queryResponses: responses}}
	req := httptest.NewRequest("GET", "/metrics/v1/service/games_hub", nil)
	req.SetPathValue("name", "games_hub")
	w := httptest.NewRecorder()

	handler.GetServiceMetrics(w, req)
	require.Equal(t, http.StatusOK, w.Code)

	var raw map[string]interface{}
	require.NoError(t, json.Unmarshal(w.Body.Bytes(), &raw))
	assert.Equal(t, "count", raw["view"], `the response must carry a top-level "view" key`)

	groups, ok := raw["custom"].([]interface{})
	require.True(t, ok, "custom is not an array")
	require.NotEmpty(t, groups)

	tiles := map[string]map[string]interface{}{}
	for _, group := range groups {
		for _, tile := range group.(map[string]interface{})["metrics"].([]interface{}) {
			metric := tile.(map[string]interface{})
			tiles[metric["label"].(string)] = metric
		}
	}

	counter, ok := tiles["hub_commands"]
	require.True(t, ok, "games_hub lost its commands tile")
	assert.Equal(t, true, counter["toggleable"],
		`a counter tile must carry "toggleable": true for the UI to offer the switch`)

	// And the negative half: omitempty means a fixed-form tile has no key at
	// all, which is what tells the UI not to draw a toggle it cannot honour.
	gauge, ok := tiles["hub_active"]
	require.True(t, ok, "games_hub lost its active tile")
	_, present := gauge["toggleable"]
	assert.False(t, present,
		"a fixed-form tile must omit the key entirely, not send false: %v", gauge)
}

// --- Fan-out and caching (#1556) ----------------------------------------
//
// A service page costs games_hub 31 instant and 38 range queries, and at 7d
// each one scans a week. What keeps that off the page's latency is that the
// queries overlap and that a repeat read does not run them — so these pin
// those two properties, rather than a wall-clock number CI cannot hold
// steady.

// Records how many queries were in flight at once, and blocks each one until
// every caller has had a chance to arrive, so a serial handler is caught by
// max == 1 rather than by timing luck.
type concurrencyProbeClient struct {
	mu       sync.Mutex
	inFlight int
	maxSeen  int
	total    int
	// Each query sleeps this long while holding its slot; long enough that
	// a concurrent handler overlaps and short enough to keep the suite fast.
	hold time.Duration
}

func (c *concurrencyProbeClient) enter() {
	c.mu.Lock()
	c.inFlight++
	c.total++
	if c.inFlight > c.maxSeen {
		c.maxSeen = c.inFlight
	}
	c.mu.Unlock()
	time.Sleep(c.hold)
	c.mu.Lock()
	c.inFlight--
	c.mu.Unlock()
}

func (c *concurrencyProbeClient) Query(_ context.Context, _ string) (*QueryResponse, error) {
	c.enter()
	return &QueryResponse{}, nil
}

func (c *concurrencyProbeClient) QueryRange(_ context.Context, _ string, _, _ time.Time, _ string) (*QueryResponse, error) {
	c.enter()
	return &QueryResponse{}, nil
}

func (c *concurrencyProbeClient) peak() (peak, total int) {
	c.mu.Lock()
	defer c.mu.Unlock()
	return c.maxSeen, c.total
}

func TestMetricsHandler_GetServiceMetrics_FansOutConcurrently(t *testing.T) {
	probe := &concurrencyProbeClient{hold: 5 * time.Millisecond}
	handler := NewMetricsHandler(probe)

	logged := captureLog(t, func() {
		req := httptest.NewRequest("GET", "/metrics/v1/service/games_hub", nil)
		req.SetPathValue("name", "games_hub")
		handler.GetServiceMetrics(httptest.NewRecorder(), req)
	})
	// runBounded swallows a panic so one bad query cannot take the process
	// down, which also means a panicking query is otherwise indistinguishable
	// from a healthy idle service: zero tiles, green suite. This is the only
	// thing that tells them apart.
	assert.NotContains(t, logged, "panicked", "a query panicked: %s", logged)

	peak, total := probe.peak()
	assert.Greater(t, peak, 1, "the scalar fan-out ran one query at a time")
	assert.LessOrEqual(t, peak, maxConcurrentQueries,
		"the fan-out is unbounded; this is one small Prometheus, not a fleet")
	// Nothing dropped on the way to concurrency: every tile still asks.
	entry := serviceRegistry["games_hub"]
	assert.Equal(t, len(standardScalarQueries("games_hub", DefaultRange.Window()))+len(entry.CustomScalars),
		total)
}

func TestMetricsHandler_GetServiceMetricsTimeSeries_FansOutConcurrently(t *testing.T) {
	probe := &concurrencyProbeClient{hold: 5 * time.Millisecond}
	handler := NewMetricsHandler(probe)

	logged := captureLog(t, func() {
		req := httptest.NewRequest("GET", "/metrics/v1/service/games_hub/timeseries/7d", nil)
		req.SetPathValue("name", "games_hub")
		req.SetPathValue("range", "7d")
		handler.GetServiceMetricsTimeSeries(httptest.NewRecorder(), req)
	})
	assert.NotContains(t, logged, "panicked", "a query panicked: %s", logged)

	peak, total := probe.peak()
	assert.Greater(t, peak, 1, "the range fan-out ran one query at a time")
	assert.LessOrEqual(t, peak, maxConcurrentQueries, "the fan-out is unbounded")
	_, step := GetTimeRangeConfig("7d")
	entry := serviceRegistry["games_hub"]
	assert.Equal(t, len(standardTimeseriesQueries("games_hub", step))+
		len(expandCustomTimeseries(entry.CustomTimeseries, step)), total)
}

// A second identical request inside the TTL would re-derive numbers no fresher
// than one scrape interval — the floor on how current any of them can be. The
// dashboard polls every 30s per open tab, which is what made that worth
// spending.
func TestMetricsHandler_GetServiceMetrics_CachesWithinTheScrapeInterval(t *testing.T) {
	probe := &concurrencyProbeClient{}
	handler := NewMetricsHandler(probe)

	get := func() {
		req := httptest.NewRequest("GET", "/metrics/v1/service/games_hub", nil)
		req.SetPathValue("name", "games_hub")
		handler.GetServiceMetrics(httptest.NewRecorder(), req)
	}
	get()
	_, afterFirst := probe.peak()
	require.NotZero(t, afterFirst, "the first request queried nothing")

	get()
	_, afterSecond := probe.peak()
	assert.Equal(t, afterFirst, afterSecond,
		"the second identical request re-queried Prometheus inside the scrape interval")
}

// The negative half: a cache that ignored any of these would serve one
// service's numbers for another, or a 30m window's numbers on the 7d page.
func TestMetricsHandler_GetServiceMetrics_CacheSeparatesServiceViewAndRange(t *testing.T) {
	probe := &concurrencyProbeClient{}
	handler := NewMetricsHandler(probe)

	get := func(target, name string) {
		req := httptest.NewRequest("GET", target, nil)
		req.SetPathValue("name", name)
		handler.GetServiceMetrics(httptest.NewRecorder(), req)
	}
	get("/metrics/v1/service/games_hub", "games_hub")
	_, base := probe.peak()

	for _, next := range []struct{ target, name, what string }{
		{"/metrics/v1/service/one_d4", "one_d4", "a different service"},
		{"/metrics/v1/service/games_hub?view=rate", "games_hub", "a different view"},
		{"/metrics/v1/service/games_hub?range=7d", "games_hub", "a different range"},
	} {
		before := func() int { _, n := probe.peak(); return n }()
		get(next.target, next.name)
		after := func() int { _, n := probe.peak(); return n }()
		assert.Greater(t, after, before, "%s was served from another key's cache entry", next.what)
	}
	_, total := probe.peak()
	assert.Greater(t, total, base, "nothing after the first request queried at all")
}

func TestMetricsHandler_GetServiceMetrics_CacheExpires(t *testing.T) {
	probe := &concurrencyProbeClient{}
	handler := NewMetricsHandler(probe)
	now := time.Now()
	handler.cache.now = func() time.Time { return now }

	get := func() {
		req := httptest.NewRequest("GET", "/metrics/v1/service/games_hub", nil)
		req.SetPathValue("name", "games_hub")
		handler.GetServiceMetrics(httptest.NewRecorder(), req)
	}
	get()
	_, first := probe.peak()

	// Still inside the TTL: no new queries.
	now = now.Add(cacheTTL - time.Millisecond)
	get()
	_, warm := probe.peak()
	require.Equal(t, first, warm, "the entry expired early")

	// Past it: the data can have moved, so the queries run again.
	now = now.Add(2 * time.Millisecond)
	get()
	_, cold := probe.peak()
	assert.Greater(t, cold, warm, "the entry never expired")
}

// The UI's generic Trends grid renders custom series in payload order with
// position-indexed colors, so an order that varies between requests makes
// charts swap places and recolor on every 30s poll. Map iteration is random,
// and a concurrent fan-out appending to one slice would order by whichever
// query answered first — two independent ways to lose this, which is why it
// is asserted rather than commented.
func TestMetricsHandler_GetServiceMetricsTimeSeries_SeriesOrderIsStable(t *testing.T) {
	order := func() []string {
		handler := &MetricsHandler{
			promClient: &mockPrometheusClient{queryRangeResponse: rangeResponse("series")},
		}
		req := httptest.NewRequest("GET", "/metrics/v1/service/games_hub/timeseries/30m", nil)
		req.SetPathValue("name", "games_hub")
		req.SetPathValue("range", "30m")
		w := httptest.NewRecorder()
		handler.GetServiceMetricsTimeSeries(w, req)
		require.Equal(t, http.StatusOK, w.Code)

		var response TimeSeriesResponse
		require.NoError(t, json.Unmarshal(w.Body.Bytes(), &response))
		require.NotEmpty(t, response.Series, "no series to order")
		names := make([]string, 0, len(response.Series))
		for _, series := range response.Series {
			names = append(names, series.MetricName)
		}
		return names
	}

	first := order()
	assert.True(t, sort.StringsAreSorted(first), "series are not in name order: %v", first)
	// Ten requests, because a random order can agree with a sorted one by
	// chance on any single one of them.
	for i := 0; i < 10; i++ {
		assert.Equal(t, first, order(), "the series order changed between requests")
	}
}

// The charts route caches on its own key, and the 7d chart call is the second
// most expensive request the dashboard makes — so it gets the same three
// assertions the tiles route does, rather than inheriting them by proximity.
func TestMetricsHandler_GetServiceMetricsTimeSeries_CachesWithinTheScrapeInterval(t *testing.T) {
	probe := &concurrencyProbeClient{}
	handler := NewMetricsHandler(probe)

	get := func(name, timeRange string) {
		req := httptest.NewRequest("GET", "/metrics/v1/service/"+name+"/timeseries/"+timeRange, nil)
		req.SetPathValue("name", name)
		req.SetPathValue("range", timeRange)
		handler.GetServiceMetricsTimeSeries(httptest.NewRecorder(), req)
	}

	get("games_hub", "7d")
	_, afterFirst := probe.peak()
	require.NotZero(t, afterFirst, "the first request queried nothing")

	get("games_hub", "7d")
	_, afterSecond := probe.peak()
	assert.Equal(t, afterFirst, afterSecond,
		"the second identical request re-queried Prometheus inside the scrape interval")

	// The negative half: neither of the two inputs may be collapsed.
	get("one_d4", "7d")
	_, afterService := probe.peak()
	assert.Greater(t, afterService, afterSecond, "a different service hit the same cache entry")

	get("games_hub", "30m")
	_, afterRange := probe.peak()
	assert.Greater(t, afterRange, afterService, "a different range hit the same cache entry")
}

// The two routes answer different shapes over the same (service, range). A
// shared key would hand a tiles request a payload of charts — 200 with a body
// the UI cannot read, which is the one cache bug that would not look like a
// cache bug.
func TestMetricsHandler_ServiceRoutesDoNotShareCacheEntries(t *testing.T) {
	handler := NewMetricsHandler(&mockPrometheusClient{
		queryResponse:      scalarResponse("7"),
		queryRangeResponse: rangeResponse("series"),
	})

	series := httptest.NewRequest("GET", "/metrics/v1/service/games_hub/timeseries/1d", nil)
	series.SetPathValue("name", "games_hub")
	series.SetPathValue("range", "1d")
	w := httptest.NewRecorder()
	handler.GetServiceMetricsTimeSeries(w, series)
	require.Equal(t, http.StatusOK, w.Code)

	// Same service, and 1d is what a scalar request with no ?range= reads.
	scalars := httptest.NewRequest("GET", "/metrics/v1/service/games_hub", nil)
	scalars.SetPathValue("name", "games_hub")
	w = httptest.NewRecorder()
	handler.GetServiceMetrics(w, scalars)
	require.Equal(t, http.StatusOK, w.Code)

	var response ServiceMetricsResponse
	require.NoError(t, json.Unmarshal(w.Body.Bytes(), &response))
	assert.Equal(t, "games_hub", response.Service, "the tiles route was served the charts payload")
	assert.Equal(t, string(DefaultRange), response.Window)
	assert.NotEmpty(t, response.Custom, "no tiles came back")
}

// Fails every query while the request's context is done, the way the real
// client does — prometheus_client.go threads ctx into the HTTP request — and
// answers normally otherwise.
type contextAwareClient struct {
	mu      sync.Mutex
	queries int
}

func (c *contextAwareClient) seen() int {
	c.mu.Lock()
	defer c.mu.Unlock()
	return c.queries
}

func (c *contextAwareClient) enter(ctx context.Context) error {
	c.mu.Lock()
	c.queries++
	c.mu.Unlock()
	return ctx.Err()
}

func (c *contextAwareClient) Query(ctx context.Context, _ string) (*QueryResponse, error) {
	if err := c.enter(ctx); err != nil {
		return nil, err
	}
	return scalarResponse("42"), nil
}

func (c *contextAwareClient) QueryRange(ctx context.Context, _ string, _, _ time.Time, _ string) (*QueryResponse, error) {
	if err := c.enter(ctx); err != nil {
		return nil, err
	}
	return rangeResponse("series"), nil
}

// A viewer who switches service tabs mid-load, reloads, or closes the tab
// cancels the request's context, and every query in flight and every one not
// yet started fails. That assembles a page of zeros — which is the outage
// contract, and was that one request's problem until the cache made it
// everyone's. Caching it would serve a dead-looking service to the next
// viewer for a full TTL, with a fresh Timestamp attached, and the 30s
// deadline does the same thing with no client involved at all.
func TestMetricsHandler_GetServiceMetrics_DoesNotCacheAnAbandonedRequest(t *testing.T) {
	client := &contextAwareClient{}
	handler := NewMetricsHandler(client)

	ctx, cancel := context.WithCancel(context.Background())
	cancel()
	req := httptest.NewRequest("GET", "/metrics/v1/service/games_hub", nil).WithContext(ctx)
	req.SetPathValue("name", "games_hub")
	handler.GetServiceMetrics(httptest.NewRecorder(), req)
	abandoned := client.seen()
	require.NotZero(t, abandoned, "the abandoned request issued no queries at all")

	req = httptest.NewRequest("GET", "/metrics/v1/service/games_hub", nil)
	req.SetPathValue("name", "games_hub")
	w := httptest.NewRecorder()
	handler.GetServiceMetrics(w, req)

	assert.Greater(t, client.seen(), abandoned,
		"the next viewer was served the abandoned request's zeros instead of querying")
	var response ServiceMetricsResponse
	require.NoError(t, json.Unmarshal(w.Body.Bytes(), &response))
	assert.NotZero(t, response.Standard.RequestsTotal, "the tiles came back zeroed")
}

func TestMetricsHandler_GetServiceMetricsTimeSeries_DoesNotCacheAnAbandonedRequest(t *testing.T) {
	client := &contextAwareClient{}
	handler := NewMetricsHandler(client)

	ctx, cancel := context.WithCancel(context.Background())
	cancel()
	req := httptest.NewRequest("GET", "/metrics/v1/service/games_hub/timeseries/7d", nil).WithContext(ctx)
	req.SetPathValue("name", "games_hub")
	req.SetPathValue("range", "7d")
	handler.GetServiceMetricsTimeSeries(httptest.NewRecorder(), req)
	abandoned := client.seen()
	require.NotZero(t, abandoned, "the abandoned request issued no queries at all")

	req = httptest.NewRequest("GET", "/metrics/v1/service/games_hub/timeseries/7d", nil)
	req.SetPathValue("name", "games_hub")
	req.SetPathValue("range", "7d")
	w := httptest.NewRecorder()
	handler.GetServiceMetricsTimeSeries(w, req)

	assert.Greater(t, client.seen(), abandoned,
		"the next viewer was served the abandoned request's empty charts")
	var response TimeSeriesResponse
	require.NoError(t, json.Unmarshal(w.Body.Bytes(), &response))
	assert.NotEmpty(t, response.Series, "the charts came back with no series")
}

// Every other cache test counts queries and throws the recorder away, which
// leaves the hit path — the one most requests take, once the cache is doing
// its job — asserting nothing about what it serves. A hit that writes an empty
// body, or hands back the wrong object, is a 200 the UI cannot read for a
// whole TTL while the first request still looks fine.
func TestMetricsHandler_GetServiceMetrics_ServesTheCachedBody(t *testing.T) {
	mock := &mockPrometheusClient{queryResponse: scalarResponse("7")}
	handler := NewMetricsHandler(mock)

	get := func() *httptest.ResponseRecorder {
		req := httptest.NewRequest("GET", "/metrics/v1/service/games_hub", nil)
		req.SetPathValue("name", "games_hub")
		w := httptest.NewRecorder()
		handler.GetServiceMetrics(w, req)
		require.Equal(t, http.StatusOK, w.Code)
		return w
	}

	first := get()
	queried := len(mock.instantQueries)
	require.NotZero(t, queried)

	second := get()
	require.Len(t, mock.instantQueries, queried, "the second request was not a hit")
	assert.Equal(t, first.Body.String(), second.Body.String(),
		"the hit served a different body than the request that filled the cache")

	var response ServiceMetricsResponse
	require.NoError(t, json.Unmarshal(second.Body.Bytes(), &response))
	assert.Equal(t, "games_hub", response.Service)
	assert.Equal(t, 7.0, response.Standard.RequestsTotal, "the hit served an empty payload")
}

func TestMetricsHandler_GetServiceMetricsTimeSeries_ServesTheCachedBody(t *testing.T) {
	mock := &mockPrometheusClient{queryRangeResponse: rangeResponse("series")}
	handler := NewMetricsHandler(mock)

	get := func() *httptest.ResponseRecorder {
		req := httptest.NewRequest("GET", "/metrics/v1/service/games_hub/timeseries/30m", nil)
		req.SetPathValue("name", "games_hub")
		req.SetPathValue("range", "30m")
		w := httptest.NewRecorder()
		handler.GetServiceMetricsTimeSeries(w, req)
		require.Equal(t, http.StatusOK, w.Code)
		return w
	}

	first := get()
	second := get()
	assert.Equal(t, first.Body.String(), second.Body.String(),
		"the hit served a different body than the request that filled the cache")

	var response TimeSeriesResponse
	require.NoError(t, json.Unmarshal(second.Body.Bytes(), &response))
	assert.NotEmpty(t, response.Series, "the hit served an empty payload")
}

// The cancellation twin above covers a viewer who walks away. This is the
// other half cacheIfComplete exists for, and the one with no client involved:
// a wedged Prometheus that outlasts the handler's own deadline assembles the
// same page of zeros. Distinguishing ctx from r.Context() at the put is the
// only thing either test turns on.
func TestMetricsHandler_GetServiceMetrics_DoesNotCacheAfterItsDeadline(t *testing.T) {
	client := &contextAwareClient{}
	handler := NewMetricsHandler(client)

	// The client is never cancelled here; only the handler's own budget runs
	// out. That is what separates ctx from r.Context() at the put — with the
	// request's context still live, gating on the wrong one caches the zeros.
	handler.queryTimeout = time.Nanosecond
	req := httptest.NewRequest("GET", "/metrics/v1/service/games_hub", nil)
	req.SetPathValue("name", "games_hub")
	handler.GetServiceMetrics(httptest.NewRecorder(), req)
	expiredRun := client.seen()
	require.NotZero(t, expiredRun)

	handler.queryTimeout = 0
	req = httptest.NewRequest("GET", "/metrics/v1/service/games_hub", nil)
	req.SetPathValue("name", "games_hub")
	w := httptest.NewRecorder()
	handler.GetServiceMetrics(w, req)

	assert.Greater(t, client.seen(), expiredRun,
		"a request that outlived its deadline was cached and served on")
	var response ServiceMetricsResponse
	require.NoError(t, json.Unmarshal(w.Body.Bytes(), &response))
	assert.NotZero(t, response.Standard.RequestsTotal)
}

// One query, several series: cacheHitPercent is a ratio of two rates with no
// aggregation wrapper (iili and portrait chart it), so a service running two
// containers through a rolling deploy answers it with one series per instance.
// Keeping only the last would drop a line off the chart exactly when someone
// is watching a deploy.
func TestMetricsHandler_GetServiceMetricsTimeSeries_KeepsEverySeriesForOneQuery(t *testing.T) {
	multi := &QueryResponse{
		Status: "success",
		Data: struct {
			ResultType string   `json:"resultType"`
			Result     []Result `json:"result"`
		}{
			ResultType: "matrix",
			Result: []Result{
				{Metric: map[string]string{"instance": "a"}, Values: [][]interface{}{{1609459200.0, "1"}}},
				{Metric: map[string]string{"instance": "b"}, Values: [][]interface{}{{1609459200.0, "2"}}},
			},
		},
	}
	handler := &MetricsHandler{promClient: &mockPrometheusClient{queryRangeResponse: multi}}

	req := httptest.NewRequest("GET", "/metrics/v1/service/iili/timeseries/30m", nil)
	req.SetPathValue("name", "iili")
	req.SetPathValue("range", "30m")
	w := httptest.NewRecorder()
	handler.GetServiceMetricsTimeSeries(w, req)
	require.Equal(t, http.StatusOK, w.Code)

	var response TimeSeriesResponse
	require.NoError(t, json.Unmarshal(w.Body.Bytes(), &response))

	perName := map[string][]string{}
	for _, series := range response.Series {
		perName[series.MetricName] = append(perName[series.MetricName], series.Labels["instance"])
	}
	require.NotEmpty(t, perName)
	for name, instances := range perName {
		assert.Equal(t, []string{"a", "b"}, instances,
			"%s dropped a series, or reordered the ones the query returned", name)
	}
}

// A tile's query is unreadable PromQL; its label is the only thing that says
// which tile went quiet. That is what scalarJob.subject carries, and a zero
// tile is indistinguishable from a real zero without it.
func TestMetricsHandler_GetServiceMetrics_NamesTheFailingTile(t *testing.T) {
	handler := &MetricsHandler{promClient: &mockPrometheusClient{queryError: assert.AnError}}
	label := serviceRegistry["games_hub"].CustomScalars[0].Label

	logged := captureLog(t, func() {
		req := httptest.NewRequest("GET", "/metrics/v1/service/games_hub", nil)
		req.SetPathValue("name", "games_hub")
		handler.GetServiceMetrics(httptest.NewRecorder(), req)
	})

	assert.Contains(t, logged, "tile "+label,
		"a failing tile logged its query instead of its name")
	assert.Contains(t, logged, "service games_hub")
}
