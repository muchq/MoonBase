package prom_proxy

import (
	"encoding/json"
	"errors"
	"net/http"
	"net/http/httptest"
	"testing"

	"github.com/stretchr/testify/assert"
	"github.com/stretchr/testify/require"
)

func vector(results ...Result) *QueryResponse {
	resp := &QueryResponse{Status: "success"}
	resp.Data.ResultType = "vector"
	resp.Data.Result = results
	return resp
}

func firing(name string) Result {
	return Result{
		Metric: map[string]string{"__name__": "ALERTS", "alertname": name, "alertstate": "firing"},
		Value:  []interface{}{float64(0), "1"},
	}
}

func rulesLoaded(n string) *QueryResponse {
	return vector(Result{Metric: map[string]string{}, Value: []interface{}{float64(0), n}})
}

func getAlerts(t *testing.T, mock *mockPrometheusClient) (int, AlertsResponse) {
	t.Helper()
	w := httptest.NewRecorder()
	NewMetricsHandler(mock).GetAlerts(w, httptest.NewRequest(http.MethodGet, "/metrics/v1/alerts", nil))
	var body AlertsResponse
	if w.Code == http.StatusOK {
		require.NoError(t, json.Unmarshal(w.Body.Bytes(), &body))
	}
	return w.Code, body
}

func TestAlertsNamesEachFiringAlertOnceInOrder(t *testing.T) {
	// One alert can fire as several series, one per label set.
	mock := &mockPrometheusClient{queryResponses: map[string]*QueryResponse{
		firingAlertsQuery: vector(firing("GamesHubNotServing"), firing("HostDiskFilling"), firing("GamesHubNotServing")),
		rulesLoadedQuery:  rulesLoaded("9"),
	}}
	code, body := getAlerts(t, mock)
	require.Equal(t, http.StatusOK, code)
	assert.Equal(t, []string{"GamesHubNotServing", "HostDiskFilling"}, body.Firing)
	assert.Equal(t, 9, body.Rules)
	assert.Empty(t, mock.misses)
}

func TestAlertsWithNothingFiringIsAnEmptyListNotNull(t *testing.T) {
	mock := &mockPrometheusClient{queryResponses: map[string]*QueryResponse{
		firingAlertsQuery: vector(),
		rulesLoadedQuery:  rulesLoaded("9"),
	}}
	w := httptest.NewRecorder()
	NewMetricsHandler(mock).GetAlerts(w, httptest.NewRequest(http.MethodGet, "/metrics/v1/alerts", nil))
	require.Equal(t, http.StatusOK, w.Code)
	assert.JSONEq(t, `{"firing":[],"rules":9}`, w.Body.String())
}

// No rules loaded reads as zero, so a probe can tell "nothing is wrong" from
// "nothing is watching".
func TestAlertsReportsZeroRulesWhenNoneAreLoaded(t *testing.T) {
	mock := &mockPrometheusClient{queryResponses: map[string]*QueryResponse{
		firingAlertsQuery: vector(),
		rulesLoadedQuery:  vector(),
	}}
	code, body := getAlerts(t, mock)
	require.Equal(t, http.StatusOK, code)
	assert.Equal(t, 0, body.Rules)
}

// Unlike the dashboard routes, alerts never degrade to an empty 200: an
// unreachable Prometheus would read as all clear.
func TestAlertsFailsWhenPrometheusDoes(t *testing.T) {
	mock := &mockPrometheusClient{queryError: errors.New("connection refused")}
	code, _ := getAlerts(t, mock)
	assert.Equal(t, http.StatusBadGateway, code)
}
