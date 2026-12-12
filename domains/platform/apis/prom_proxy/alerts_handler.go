package prom_proxy

import (
	"context"
	"net/http"
	"sort"

	"github.com/muchq/moonbase/domains/platform/libs/mucks"
)

// What the off-host probe (.github/workflows/uptime.yml) reads: the alerts
// firing now. Watchdog always fires, so its absence means the rules are not
// being evaluated.
const firingAlertsQuery = `ALERTS{alertstate="firing"}`

type AlertsResponse struct {
	Firing []string `json:"firing"`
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
	mucks.JsonOk(w, AlertsResponse{Firing: firing})
}

func badGateway(w http.ResponseWriter, detail string) {
	problem := mucks.NewServerError(http.StatusBadGateway)
	problem.StatusCode = http.StatusBadGateway
	problem.Message = "Bad Gateway"
	problem.Detail = detail
	mucks.JsonError(w, problem)
}
