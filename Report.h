#ifndef REPORT_H
#define REPORT_H

#include "Workload.h"

#include <filesystem>
#include <fstream>
#include <map>
#include <set>

const int MAX_SWEEP_POINTS = 50;
const int MAX_SWEEP_CAPACITY = 1000000;
const int MAX_BAR_CHART_ITEMS = 12;
const std::string CHART_DIR = "cache_charts";
const std::string CSV_HEADER =
    "algorithm,capacity,requests,hits,misses,hit_rate_percent,miss_rate_percent,"
    "evictions,policy_switches,experiment_id,source,workload,parameters,seed";

// ---------- CSV ----------

inline std::string csvField(const std::string& text) {
    if (text.find_first_of(",\"\r\n") == std::string::npos) {
        return text;
    }
    std::string quoted = "\"";
    for (char c : text) {
        if (c == '"') {
            quoted += '"';
        }
        quoted += c;
    }
    return quoted + "\"";
}

inline std::string percentText(int part, int total) {
    if (total == 0) {
        return "";
    }
    std::ostringstream out;
    out << std::fixed << std::setprecision(2) << (100.0 * part / total);
    return out.str();
}

inline std::string historyToCsv(const ExperimentHistory& history) {
    std::ostringstream out;
    out << CSV_HEADER << "\n";
    for (const ExperimentRecord& r : history.records()) {
        int gets = r.hits + r.misses;
        out << r.algorithm << "," << r.capacity << "," << r.requests << ","
            << r.hits << "," << r.misses << ","
            << percentText(r.hits, gets) << "," << percentText(r.misses, gets) << ","
            << r.evictions << "," << r.switches << "," << r.id << ","
            << csvField(r.source) << "," << csvField(r.workload) << ","
            << csvField(r.params) << "," << r.seed << "\n";
    }
    return out.str();
}

inline bool validCsvName(const std::string& name) {
    if (name.size() <= 4) {
        return false;
    }
    std::string ending = upper(name.substr(name.size() - 4));
    if (ending != ".CSV") {
        return false;
    }
    for (char c : name) {
        if (static_cast<unsigned char>(c) < 32) {
            return false;
        }
    }
    return true;
}

inline bool writeTextFile(const std::string& path, const std::string& text) {
    std::ofstream file(path, std::ios::out | std::ios::trunc);
    if (!file) {
        return false;
    }
    file << text;
    file.flush();
    return static_cast<bool>(file);
}

inline bool exportCommand(std::istringstream& in, const ExperimentHistory& history,
                          std::ostream& out) {
    std::string name;
    in >> name;
    if (name.empty() || hasExtra(in)) {
        out << "Usage: EXPORT filename.csv\n";
        return false;
    }
    if (!validCsvName(name)) {
        out << "Error: the file name must end with .csv (for example results.csv).\n";
        return false;
    }
    if (history.records().empty()) {
        out << "Error: no experiment results yet. Use COMPARE or SWEEP first.\n";
        return false;
    }
    if (!writeTextFile(name, historyToCsv(history))) {
        out << "Error: could not write '" << name
            << "'. Check that the folder exists and that you may write there.\n";
        return false;
    }
    out << "Exported " << history.records().size() << " rows ("
        << history.experiments() << " experiments) to " << name << "\n";
    return true;
}

// ---------- SWEEP ----------

inline bool sweepCommand(std::istringstream& in, const Workload& work,
                         ExperimentHistory& history, std::ostream& out) {
    const std::string usage = "Usage: SWEEP minCapacity maxCapacity step\n";
    std::string texts[3];
    if (!(in >> texts[0] >> texts[1] >> texts[2]) || hasExtra(in)) {
        out << usage;
        return false;
    }
    const char* names[3] = {"minCapacity", "maxCapacity", "step"};
    int numbers[3] = {0, 0, 0};
    for (int i = 0; i < 3; i++) {
        if (!parseInt(texts[i], numbers[i]) || numbers[i] <= 0) {
            out << "Error: " << names[i] << " must be a positive integer up to 2147483647.\n";
            return false;
        }
    }
    int low = numbers[0];
    int high = numbers[1];
    int step = numbers[2];
    if (low > high) {
        out << "Error: minCapacity cannot be larger than maxCapacity.\n";
        return false;
    }
    if (high > MAX_SWEEP_CAPACITY) {
        out << "Error: maxCapacity cannot be larger than " << MAX_SWEEP_CAPACITY << ".\n";
        return false;
    }
    int points = (high - low) / step + 1;
    if (points > MAX_SWEEP_POINTS) {
        out << "Error: this sweep has " << points << " capacities. The limit is "
            << MAX_SWEEP_POINTS << ".\n";
        return false;
    }
    if (work.requests.empty()) {
        out << "Error: no workload generated yet. Use WORKLOAD first.\n";
        return false;
    }
    if (!history.hasRoom(static_cast<size_t>(points) * 3)) {
        out << "Error: experiment history is full (limit " << MAX_HISTORY << " rows).\n";
        return false;
    }
    out << "CAPACITY SWEEP\n";
    out << "Workload: " << work.type << " (" << work.params << ", seed=" << work.seed << ")\n";
    out << "Requests: " << work.requests.size() << "\n";
    out << "Capacities: " << points << " (" << low << " to " << high << ", step " << step << ")\n\n";
    out << std::left << std::setw(10) << "Capacity" << std::setw(12) << "FIFO"
        << std::setw(12) << "LRU" << std::setw(12) << "ADAPTIVE" << "Switches\n";
    for (int capacity = low; capacity <= high; capacity += step) {
        CompareResult result = compareWorkload(capacity, work.requests);
        history.add("SWEEP", work.type, work.params, work.seed, capacity, result);
        out << std::left << std::setw(10) << capacity
            << std::setw(12) << rateText(result.fifo.hits, result.fifo.misses)
            << std::setw(12) << rateText(result.lru.hits, result.lru.misses)
            << std::setw(12) << rateText(result.adaptive.hits, result.adaptive.misses)
            << result.switches << "\n";
        if (capacity > high - step) {
            break;
        }
    }
    out << "\nSaved " << points << " experiments (" << points * 3 << " rows). "
        << history.experiments() << " experiments recorded in total.\n";
    out << "Your main cache was not changed.\n";
    return true;
}

// ---------- SVG charts ----------

const char* const COLOR_FIFO = "#4e79a7";
const char* const COLOR_LRU = "#f28e2b";
const char* const COLOR_ADAPTIVE = "#59a14f";

struct ChartSeries {
    std::string name;
    std::string color;
    std::vector<double> values;
};

inline std::string xmlEscape(const std::string& text) {
    std::string out;
    for (char c : text) {
        if (c == '&') {
            out += "&amp;";
        } else if (c == '<') {
            out += "&lt;";
        } else if (c == '>') {
            out += "&gt;";
        } else if (c == '"') {
            out += "&quot;";
        } else {
            out += c;
        }
    }
    return out;
}

inline std::string num(double value, int decimals) {
    std::ostringstream out;
    out << std::fixed << std::setprecision(decimals) << value;
    return out.str();
}

const int CHART_W = 900;
const int CHART_H = 560;
const int CHART_LEFT = 80;
const int CHART_RIGHT = 30;
const int CHART_TOP = 95;
const int CHART_BOTTOM = 135;

inline std::string svgStart(const std::string& title, const std::string& xLabel,
                            const std::string& yLabel, const std::vector<ChartSeries>& series) {
    std::ostringstream s;
    s << "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"" << CHART_W << "\" height=\""
      << CHART_H << "\" viewBox=\"0 0 " << CHART_W << " " << CHART_H << "\" "
      << "font-family=\"Arial, sans-serif\">\n";
    s << "<rect width=\"100%\" height=\"100%\" fill=\"white\"/>\n";
    s << "<text x=\"" << CHART_W / 2 << "\" y=\"30\" font-size=\"18\" font-weight=\"bold\" "
      << "text-anchor=\"middle\">" << xmlEscape(title) << "</text>\n";
    int legendX = CHART_LEFT;
    for (const ChartSeries& item : series) {
        s << "<rect x=\"" << legendX << "\" y=\"55\" width=\"14\" height=\"14\" fill=\""
          << item.color << "\"/>\n";
        s << "<text x=\"" << legendX + 20 << "\" y=\"67\" font-size=\"13\">"
          << xmlEscape(item.name) << "</text>\n";
        legendX += 40 + static_cast<int>(item.name.size()) * 8;
    }
    s << "<text x=\"" << (CHART_LEFT + (CHART_W - CHART_RIGHT)) / 2 << "\" y=\""
      << CHART_H - 12 << "\" font-size=\"14\" text-anchor=\"middle\">" << xmlEscape(xLabel)
      << "</text>\n";
    s << "<text x=\"22\" y=\"" << (CHART_TOP + CHART_H - CHART_BOTTOM) / 2
      << "\" font-size=\"14\" text-anchor=\"middle\" transform=\"rotate(-90 22 "
      << (CHART_TOP + CHART_H - CHART_BOTTOM) / 2 << ")\">" << xmlEscape(yLabel) << "</text>\n";
    return s.str();
}

inline std::string svgAxes(double yMax, int yDecimals) {
    std::ostringstream s;
    int plotH = CHART_H - CHART_TOP - CHART_BOTTOM;
    for (int i = 0; i <= 5; i++) {
        double value = yMax * i / 5.0;
        double y = CHART_TOP + plotH - plotH * i / 5.0;
        s << "<line x1=\"" << CHART_LEFT << "\" y1=\"" << num(y, 1) << "\" x2=\""
          << CHART_W - CHART_RIGHT << "\" y2=\"" << num(y, 1)
          << "\" stroke=\"#dddddd\"/>\n";
        s << "<text x=\"" << CHART_LEFT - 8 << "\" y=\"" << num(y + 4, 1)
          << "\" font-size=\"12\" text-anchor=\"end\">" << num(value, yDecimals) << "</text>\n";
    }
    s << "<line x1=\"" << CHART_LEFT << "\" y1=\"" << CHART_TOP << "\" x2=\"" << CHART_LEFT
      << "\" y2=\"" << CHART_TOP + plotH << "\" stroke=\"black\"/>\n";
    s << "<line x1=\"" << CHART_LEFT << "\" y1=\"" << CHART_TOP + plotH << "\" x2=\""
      << CHART_W - CHART_RIGHT << "\" y2=\"" << CHART_TOP + plotH << "\" stroke=\"black\"/>\n";
    return s.str();
}

inline std::string barChartSvg(const std::string& title, const std::string& xLabel,
                               const std::string& yLabel,
                               const std::vector<std::string>& categories,
                               const std::vector<ChartSeries>& series, double yMax,
                               int decimals) {
    std::ostringstream s;
    s << svgStart(title, xLabel, yLabel, series);
    s << svgAxes(yMax, yMax >= 5 ? 0 : 1);
    int plotW = CHART_W - CHART_LEFT - CHART_RIGHT;
    int plotH = CHART_H - CHART_TOP - CHART_BOTTOM;
    double groupW = static_cast<double>(plotW) / categories.size();
    double barW = groupW * 0.8 / series.size();
    bool rotate = categories.size() > 5;
    for (size_t c = 0; c < categories.size(); c++) {
        double groupX = CHART_LEFT + groupW * c + groupW * 0.1;
        for (size_t k = 0; k < series.size(); k++) {
            double value = series[k].values[c];
            double height = plotH * value / yMax;
            double x = groupX + barW * k;
            double y = CHART_TOP + plotH - height;
            s << "<rect x=\"" << num(x, 1) << "\" y=\"" << num(y, 1) << "\" width=\""
              << num(barW, 1) << "\" height=\"" << num(height, 1) << "\" fill=\""
              << series[k].color << "\"><title>" << xmlEscape(series[k].name) << ": "
              << num(value, decimals) << "</title></rect>\n";
            s << "<text x=\"" << num(x + barW / 2, 1) << "\" y=\"" << num(y - 4, 1)
              << "\" font-size=\"11\" text-anchor=\"middle\">" << num(value, decimals)
              << "</text>\n";
        }
        if (categories.size() == 1 && series.size() > 1) {
            for (size_t k = 0; k < series.size(); k++) {
                s << "<text x=\"" << num(groupX + barW * k + barW / 2, 1) << "\" y=\""
                  << CHART_TOP + plotH + 18 << "\" font-size=\"13\" text-anchor=\"middle\">"
                  << xmlEscape(series[k].name) << "</text>\n";
            }
            continue;
        }
        double labelX = CHART_LEFT + groupW * c + groupW / 2;
        double labelY = CHART_TOP + plotH + 18;
        s << "<text x=\"" << num(labelX, 1) << "\" y=\"" << num(labelY, 1)
          << "\" font-size=\"12\" ";
        if (rotate) {
            s << "text-anchor=\"end\" transform=\"rotate(-35 " << num(labelX, 1) << " "
              << num(labelY, 1) << ")\">";
        } else {
            s << "text-anchor=\"middle\">";
        }
        s << xmlEscape(categories[c]) << "</text>\n";
    }
    s << "</svg>\n";
    return s.str();
}

inline std::string lineChartSvg(const std::string& title, const std::string& xLabel,
                                const std::string& yLabel, const std::vector<int>& xs,
                                const std::vector<ChartSeries>& series) {
    std::ostringstream s;
    s << svgStart(title, xLabel, yLabel, series);
    s << svgAxes(100.0, 0);
    int plotW = CHART_W - CHART_LEFT - CHART_RIGHT;
    int plotH = CHART_H - CHART_TOP - CHART_BOTTOM;
    double xMin = xs.front();
    double xMax = xs.back();
    auto px = [&](int x) { return CHART_LEFT + plotW * (x - xMin) / (xMax - xMin); };
    auto py = [&](double v) { return CHART_TOP + plotH - plotH * v / 100.0; };
    size_t tickStep = (xs.size() + 9) / 10;
    for (size_t i = 0; i < xs.size(); i += tickStep) {
        s << "<line x1=\"" << num(px(xs[i]), 1) << "\" y1=\"" << CHART_TOP + plotH
          << "\" x2=\"" << num(px(xs[i]), 1) << "\" y2=\"" << CHART_TOP + plotH + 5
          << "\" stroke=\"black\"/>\n";
        s << "<text x=\"" << num(px(xs[i]), 1) << "\" y=\"" << CHART_TOP + plotH + 20
          << "\" font-size=\"12\" text-anchor=\"middle\">" << xs[i] << "</text>\n";
    }
    for (size_t k = 0; k < series.size(); k++) {
        std::string points;
        for (size_t i = 0; i < xs.size(); i++) {
            points += num(px(xs[i]), 1) + "," + num(py(series[k].values[i]), 1) + " ";
        }
        s << "<polyline fill=\"none\" stroke=\"" << series[k].color
          << "\" stroke-width=\"2\" points=\"" << points << "\"/>\n";
        for (size_t i = 0; i < xs.size(); i++) {
            s << "<circle cx=\"" << num(px(xs[i]), 1) << "\" cy=\"" << num(py(series[k].values[i]), 1)
              << "\" r=\"4\" fill=\"" << series[k].color << "\"><title>" << series[k].name
              << ", capacity " << xs[i] << ": " << num(series[k].values[i], 1)
              << "%</title></circle>\n";
            if (xs.size() <= 6) {
                s << "<text x=\"" << num(px(xs[i]), 1) << "\" y=\""
                  << num(py(series[k].values[i]) - 8 - 13.0 * k, 1)
                  << "\" font-size=\"11\" fill=\"" << series[k].color
                  << "\" text-anchor=\"middle\">" << num(series[k].values[i], 1) << "</text>\n";
            }
        }
    }
    s << "</svg>\n";
    return s.str();
}

struct ExperimentRows {
    const ExperimentRecord* fifo = nullptr;
    const ExperimentRecord* lru = nullptr;
    const ExperimentRecord* adaptive = nullptr;
};

inline double hitPercent(const ExperimentRecord& r) {
    return 100.0 * r.hits / (r.hits + r.misses);
}

inline ExperimentRows rowsOf(const ExperimentHistory& history, int id) {
    ExperimentRows rows;
    for (const ExperimentRecord& r : history.records()) {
        if (r.id != id) {
            continue;
        }
        if (r.algorithm == "FIFO") {
            rows.fifo = &r;
        } else if (r.algorithm == "LRU") {
            rows.lru = &r;
        } else {
            rows.adaptive = &r;
        }
    }
    return rows;
}

inline bool usable(const ExperimentRows& rows) {
    return rows.fifo && rows.lru && rows.adaptive && rows.fifo->hits + rows.fifo->misses > 0;
}

inline std::string workloadKey(const ExperimentRecord& r) {
    return r.workload + "|" + r.params + "|" + std::to_string(r.seed);
}

inline std::string describe(const ExperimentRecord& r) {
    return r.workload + " (" + r.params + ", seed=" + std::to_string(r.seed) + ")";
}

inline std::vector<ChartSeries> policySeries() {
    return {{"FIFO", COLOR_FIFO, {}}, {"LRU", COLOR_LRU, {}}, {"Adaptive", COLOR_ADAPTIVE, {}}};
}

inline void addRows(std::vector<ChartSeries>& series, const ExperimentRows& rows) {
    series[0].values.push_back(hitPercent(*rows.fifo));
    series[1].values.push_back(hitPercent(*rows.lru));
    series[2].values.push_back(hitPercent(*rows.adaptive));
}

inline bool chartPolicies(const ExperimentHistory& history, std::string& svg, std::string& why) {
    const ExperimentRecord& last = history.records().back();
    ExperimentRows rows = rowsOf(history, last.id);
    if (!usable(rows)) {
        why = "the latest experiment has no GET requests";
        return false;
    }
    std::vector<ChartSeries> series = policySeries();
    addRows(series, rows);
    svg = barChartSvg("Hit rate by policy: " + describe(last) + ", capacity " +
                          std::to_string(last.capacity),
                      "Replacement policy", "Hit rate (%)", {"Latest experiment"}, series,
                      100.0, 1);
    return true;
}

inline bool chartCapacity(const ExperimentHistory& history, std::string& svg, std::string& why) {
    const std::vector<ExperimentRecord>& all = history.records();
    for (size_t i = all.size(); i-- > 0;) {
        std::string key = workloadKey(all[i]);
        std::map<int, int> latestId;
        for (const ExperimentRecord& r : all) {
            if (workloadKey(r) == key) {
                latestId[r.capacity] = r.id;
            }
        }
        if (latestId.size() < 2) {
            continue;
        }
        std::vector<int> capacities;
        std::vector<ChartSeries> series = policySeries();
        bool ok = true;
        for (const auto& item : latestId) {
            ExperimentRows rows = rowsOf(history, item.second);
            if (!usable(rows)) {
                ok = false;
                break;
            }
            capacities.push_back(item.first);
            addRows(series, rows);
        }
        if (!ok) {
            continue;
        }
        svg = lineChartSvg("Hit rate vs cache capacity: " + describe(all[i]),
                           "Cache capacity (entries)", "Hit rate (%)", capacities, series);
        return true;
    }
    why = "it needs results for at least 2 different capacities on the same workload (use SWEEP)";
    return false;
}

inline bool chartSwitches(const ExperimentHistory& history, std::string& svg, std::string& why) {
    std::vector<const ExperimentRecord*> adaptive;
    for (const ExperimentRecord& r : history.records()) {
        if (r.algorithm == "ADAPTIVE") {
            adaptive.push_back(&r);
        }
    }
    if (adaptive.empty()) {
        why = "there is no Adaptive result yet";
        return false;
    }
    size_t first = adaptive.size() > static_cast<size_t>(MAX_BAR_CHART_ITEMS)
                       ? adaptive.size() - MAX_BAR_CHART_ITEMS : 0;
    std::vector<std::string> labels;
    ChartSeries series{"Adaptive policy switches", COLOR_ADAPTIVE, {}};
    double biggest = 0;
    for (size_t i = first; i < adaptive.size(); i++) {
        labels.push_back(adaptive[i]->workload + " cap " + std::to_string(adaptive[i]->capacity));
        series.values.push_back(adaptive[i]->switches);
        biggest = std::max(biggest, static_cast<double>(adaptive[i]->switches));
    }
    double yMax = std::max(5.0, std::ceil(biggest / 5.0) * 5.0);
    std::string title = "Adaptive policy switches per experiment";
    if (first > 0) {
        title += " (latest " + std::to_string(labels.size()) + " of " +
                 std::to_string(adaptive.size()) + ")";
    }
    svg = barChartSvg(title, "Workload and cache capacity", "Policy switches", labels,
                      {series}, yMax, 0);
    return true;
}

inline bool chartWorkloads(const ExperimentHistory& history, std::string& svg, std::string& why) {
    std::map<int, std::map<std::string, int>> byCapacity;
    std::map<int, int> lastSeen;
    for (const ExperimentRecord& r : history.records()) {
        byCapacity[r.capacity][r.workload] = r.id;
        lastSeen[r.capacity] = r.id;
    }
    int bestCapacity = 0;
    for (const auto& item : byCapacity) {
        bool better = item.second.size() > byCapacity[bestCapacity].size() ||
                      (item.second.size() == byCapacity[bestCapacity].size() &&
                       lastSeen[item.first] > lastSeen[bestCapacity]);
        if (bestCapacity == 0 || better) {
            bestCapacity = item.first;
        }
    }
    std::vector<std::string> labels;
    std::vector<ChartSeries> series = policySeries();
    for (const auto& item : byCapacity[bestCapacity]) {
        ExperimentRows rows = rowsOf(history, item.second);
        if (usable(rows)) {
            labels.push_back(item.first);
            addRows(series, rows);
        }
    }
    if (labels.size() < 2) {
        why = "it needs at least 2 different workload types tested at the same capacity";
        return false;
    }
    svg = barChartSvg("Hit rate by workload type at capacity " + std::to_string(bestCapacity) +
                          " (latest experiment of each type)",
                      "Workload type", "Hit rate (%)", labels, series, 100.0, 1);
    return true;
}

inline int generateCharts(const ExperimentHistory& history, const std::string& dir,
                          std::ostream& out) {
    if (history.records().empty()) {
        out << "No experiment results yet. Use COMPARE or SWEEP first.\n";
        return 0;
    }
    std::error_code error;
    std::filesystem::create_directories(dir, error);
    if (error || !std::filesystem::is_directory(dir)) {
        out << "Error: could not create the folder '" << dir << "'.\n";
        return 0;
    }
    struct ChartJob {
        const char* file;
        const char* name;
        bool (*build)(const ExperimentHistory&, std::string&, std::string&);
    };
    const ChartJob jobs[4] = {
        {"chart1_policy_hit_rates.svg", "Policy hit-rate comparison", chartPolicies},
        {"chart2_hit_rate_vs_capacity.svg", "Hit rate vs capacity", chartCapacity},
        {"chart3_adaptive_switches.svg", "Adaptive policy switches", chartSwitches},
        {"chart4_workload_types.svg", "Workload type comparison", chartWorkloads}};
    int created = 0;
    for (const ChartJob& job : jobs) {
        std::string svg, why;
        std::string path = (std::filesystem::path(dir) / job.file).string();
        if (!job.build(history, svg, why)) {
            out << "Skipped " << job.name << ": " << why << ".\n";
        } else if (!writeTextFile(path, svg)) {
            out << "Error: could not write " << path << ".\n";
        } else {
            out << "Created " << path << "\n";
            created++;
        }
    }
    out << created << " of 4 charts created in " << dir << "/\n";
    return created;
}

inline bool chartsCommand(std::istringstream& in, const ExperimentHistory& history,
                          std::ostream& out) {
    if (hasExtra(in)) {
        out << "Usage: CHARTS\n";
        return false;
    }
    return generateCharts(history, CHART_DIR, out) > 0;
}

#endif
