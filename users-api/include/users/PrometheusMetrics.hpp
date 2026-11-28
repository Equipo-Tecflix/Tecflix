#pragma once

#include "users/Interfaces.hpp"

#include <map>
#include <mutex>
#include <vector>

namespace tecflix::users {

// This D21 text exposition is a Prometheus adapter, not an OpenTelemetry SDK.
// Until the project approves and supplies an OTel SDK/exporter, it must not be
// treated as satisfying the PDF's cross-component OpenTelemetry requirement.
class PrometheusMetrics final : public IMetrics {
public:
    void increment(const std::string& name, const MetricLabels& labels = {},
                   double amount = 1.0) override;
    void gauge(const std::string& name, double value,
               const MetricLabels& labels = {}) override;
    void observe(const std::string& name, double value,
                 const MetricLabels& labels = {}) override;
    std::string renderPrometheus() const override;

private:
    struct Histogram {
        std::vector<std::uint64_t> buckets;
        std::uint64_t count = 0;
        double sum = 0;
    };

    mutable std::mutex mutex_;
    std::map<std::string, std::map<MetricLabels, double>> counters_;
    std::map<std::string, std::map<MetricLabels, double>> gauges_;
    std::map<std::string, std::map<MetricLabels, Histogram>> histograms_;
};

}  // namespace tecflix::users
