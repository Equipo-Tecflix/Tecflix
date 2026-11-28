#include "users/PrometheusMetrics.hpp"

#include <iomanip>
#include <sstream>

namespace tecflix::users {
namespace {

const std::vector<double>& bounds() {
    static const std::vector<double> values{0.001, 0.005, 0.01, 0.025, 0.05,
                                            0.1,   0.25,  0.5,  1.0,   2.5, 5.0};
    return values;
}

std::string escapeLabel(const std::string& value) {
    std::string result;
    for (const char ch : value) {
        if (ch == '\\') result += "\\\\";
        else if (ch == '"') result += "\\\"";
        else if (ch == '\n') result += "\\n";
        else result.push_back(ch);
    }
    return result;
}

std::string renderLabels(const MetricLabels& labels, const std::string& extra = {}) {
    std::ostringstream out;
    bool first = true;
    out << '{';
    for (const auto& pair : labels) {
        if (!first) out << ',';
        first = false;
        out << pair.first << "=\"" << escapeLabel(pair.second) << '"';
    }
    if (!extra.empty()) {
        if (!first) out << ',';
        out << extra;
    }
    out << '}';
    return first && extra.empty() ? "" : out.str();
}

}  // namespace

void PrometheusMetrics::increment(const std::string& name, const MetricLabels& labels,
                                  double amount) {
    std::lock_guard<std::mutex> lock(mutex_);
    counters_[name][labels] += amount;
}

void PrometheusMetrics::gauge(const std::string& name, double value,
                              const MetricLabels& labels) {
    std::lock_guard<std::mutex> lock(mutex_);
    gauges_[name][labels] = value;
}

void PrometheusMetrics::observe(const std::string& name, double value,
                                const MetricLabels& labels) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto& histogram = histograms_[name][labels];
    if (histogram.buckets.empty()) histogram.buckets.resize(bounds().size() + 1, 0);
    std::size_t bucket = 0;
    while (bucket < bounds().size() && value > bounds()[bucket]) ++bucket;
    ++histogram.buckets[bucket];
    ++histogram.count;
    histogram.sum += value;
}

std::string PrometheusMetrics::renderPrometheus() const {
    std::lock_guard<std::mutex> lock(mutex_);
    std::ostringstream out;
    out << std::setprecision(12);
    for (const auto& metric : counters_) {
        out << "# TYPE " << metric.first << " counter\n";
        for (const auto& series : metric.second)
            out << metric.first << renderLabels(series.first) << ' ' << series.second << '\n';
    }
    for (const auto& metric : gauges_) {
        out << "# TYPE " << metric.first << " gauge\n";
        for (const auto& series : metric.second)
            out << metric.first << renderLabels(series.first) << ' ' << series.second << '\n';
    }
    for (const auto& metric : histograms_) {
        out << "# TYPE " << metric.first << " histogram\n";
        for (const auto& series : metric.second) {
            std::uint64_t cumulative = 0;
            for (std::size_t i = 0; i < series.second.buckets.size(); ++i) {
                cumulative += series.second.buckets[i];
                std::string bound;
                if (i == bounds().size()) {
                    bound = "+Inf";
                } else {
                    std::ostringstream value;
                    value << bounds()[i];
                    bound = value.str();
                }
                out << metric.first << "_bucket"
                    << renderLabels(series.first, "le=\"" + bound + "\"") << ' '
                    << cumulative << '\n';
            }
            out << metric.first << "_sum" << renderLabels(series.first) << ' '
                << series.second.sum << '\n';
            out << metric.first << "_count" << renderLabels(series.first) << ' '
                << series.second.count << '\n';
        }
    }
    return out.str();
}

}  // namespace tecflix::users
