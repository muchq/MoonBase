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
		firingAlertsQuery: vector(firing("Watchdog"), firing("HostDiskFilling"), firing("HostDiskFilling")),
	}}
	code, body := getAlerts(t, mock)
	require.Equal(t, http.StatusOK, code)
	assert.Equal(t, []string{"HostDiskFilling", "Watchdog"}, body.Firing)
	assert.Empty(t, mock.misses)
}

// Nothing firing at all, not even the watchdog, is an empty list rather
// than null: the probe tells it from all clear by the watchdog's absence.
func TestAlertsWithNothingFiringIsAnEmptyListNotNull(t *testing.T) {
	mock := &mockPrometheusClient{queryResponses: map[string]*QueryResponse{
		firingAlertsQuery: vector(),
	}}
	w := httptest.NewRecorder()
	NewMetricsHandler(mock).GetAlerts(w, httptest.NewRequest(http.MethodGet, "/metrics/v1/alerts", nil))
	require.Equal(t, http.StatusOK, w.Code)
	assert.JSONEq(t, `{"firing":[]}`, w.Body.String())
}

// Unlike the dashboard routes, alerts never degrade to an empty 200: an
// unreachable Prometheus would read as all clear.
func TestAlertsFailsWhenPrometheusDoes(t *testing.T) {
	mock := &mockPrometheusClient{queryError: errors.New("connection refused")}
	code, _ := getAlerts(t, mock)
	assert.Equal(t, http.StatusBadGateway, code)
}
