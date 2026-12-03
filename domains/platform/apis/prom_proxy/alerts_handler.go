package prom_proxy

import (
	"context"
	"net/http"
	"sort"

	"github.com/muchq/moonbase/domains/platform/libs/mucks"
)

// What the off-host probe (.github/workflows/uptime.yml) reads: the alerts
// firing now, and how many rules Prometheus has loaded, so "nothing firing"
// and "nothing watching" read differently.
const (
	firingAlertsQuery = `ALERTS{alertstate="firing"}`
	rulesLoadedQuery  = `sum(prometheus_rule_group_rules)`
)

type AlertsResponse struct {
	Firing []string `json:"firing"`
	Rules  int      `json:"rules"`
}

// GetAlerts answers 502 when Prometheus does not, rather than the dashboard
// routes' empty 200: an empty answer here would read as all clear.
func (h *MetricsHandler) GetAlerts(w http.ResponseWriter, r *http.Request) {
	ctx, cancel := context.WithTimeout(r.Context(), h.timeout())
	defer cancel()

	alerts, err := h.promClient.Query(ctx, firingAlertsQuery)
	if err != nil {
		badGateway(w, "Failed to read alerts: "+err.Error())
		return
	}
	rules, err := h.promClient.Query(ctx, rulesLoadedQuery)
	if err != nil {
		badGateway(w, "Failed to read rules: "+err.Error())
		return
	}

	seen := map[string]bool{}
	firing := []string{}
	for _, series := range alerts.Data.Result {
		name := series.Metric["alertname"]
		if name != "" && !seen[name] {
			seen[name] = true
			firing = append(firing, name)
		}
	}
	sort.Strings(firing)

	loaded := 0
	if len(rules.Data.Result) > 0 {
		if v, err := extractFloatValue(&rules.Data.Result[0]); err == nil {
			loaded = int(v)
		}
	}
	mucks.JsonOk(w, AlertsResponse{Firing: firing, Rules: loaded})
}

func badGateway(w http.ResponseWriter, detail string) {
	problem := mucks.NewServerError(http.StatusBadGateway)
	problem.StatusCode = http.StatusBadGateway
	problem.Message = "Bad Gateway"
	problem.Detail = detail
	mucks.JsonError(w, problem)
}
