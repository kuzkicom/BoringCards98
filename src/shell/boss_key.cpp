// SPDX-License-Identifier: GPL-3.0-only
#include "shell/boss_key.h"
#include "shell/desktop.h"

#include <nuski/ui/controls.h>
#include <nuski/ui/data_views.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace bc98 {
namespace {

using nuski::Color;
using nuski::gfx::Painter;
using nuski::gfx::RectF;
using nuski::gfx::SizeF;
using nuski::ui::Align;
using nuski::ui::Button;
using nuski::ui::ButtonSize;
using nuski::ui::ButtonVariant;
using nuski::ui::Direction;
using nuski::ui::FlexBox;
using nuski::ui::Label;
using nuski::ui::SemanticRole;
using nuski::ui::SortOrder;
using nuski::ui::TableView;
using nuski::ui::UiContext;
using nuski::ui::Widget;
using nuski::window::Key;
using nuski::window::KeyEvent;
using nuski::window::ModAlt;
using nuski::window::ModCtrl;
using nuski::window::ModNone;
using nuski::window::ModSuper;

constexpr std::size_t kIndustryCount = static_cast<std::size_t>(BossIndustry::Count);

struct PresetRowSeed {
    const char* code;
    const char* item;
    const char* group;
    int qty;
    std::int64_t unitRateCents;
    std::int64_t budgetCents;
    std::uint8_t statusIdx;
};

struct IndustryPreset {
    BossIndustry id;
    const char* tabName;
    const char* tabCaption;
    const char* filename;
    const char* subtitle;
    const char* budgetSummaryLabel;
    std::array<const char*, 9> headers;
    std::array<const char*, 4> statuses;
    std::span<const PresetRowSeed> seeds;
};

struct SheetRow {
    std::size_t originalIndex{0};
    const char* code{};
    const char* item{};
    const char* group{};
    int qty{0};
    std::int64_t unitRateCents{0};
    std::int64_t budgetCents{0};
    std::uint8_t statusIdx{0};
};

struct SheetTotals {
    std::int64_t subtotalCents{0};
    std::int64_t budgetCents{0};
    std::int64_t varianceCents{0};
    std::size_t approvedCount{0};
};

constexpr std::array<PresetRowSeed, 15> kFinanceSeeds{{
    {"GL-4100", "Regional Payroll Tax Accrual", "Treasury", 12, 425000, 5200000, 2},
    {"GL-4115", "Commercial Property Lease", "Facilities", 3, 1850000, 5550000, 3},
    {"GL-4204", "General Liability Policy Q4", "Risk Mgmt", 4, 312500, 1280000, 2},
    {"GL-4230", "ERP Maintenance Renewal", "Finance IT", 18, 84000, 1550000, 1},
    {"GL-4310", "External Financial Review", "Controller", 42, 24500, 1050000, 1},
    {"GL-4355", "Bank Wire & Clearing Fees", "Treasury", 65, 3250, 225000, 3},
    {"GL-4402", "Fixed Asset Depreciation", "Accounting", 14, 165000, 2350000, 2},
    {"GL-4418", "Regional Utility Allocation", "Facilities", 9, 98500, 920000, 2},
    {"GL-4470", "Quarterly Travel Settlement", "Operations", 24, 41200, 1000000, 0},
    {"GL-4505", "Telecom & T1 Line Service", "Network", 16, 54000, 880000, 3},
    {"GL-4540", "Print & Postage Statements", "Billing", 88, 1850, 170000, 2},
    {"GL-4612", "Payroll Processing Service", "HR Ops", 12, 62000, 750000, 3},
    {"GL-4680", "Equipment Lease Schedules", "Procurement", 15, 73500, 1125000, 1},
    {"GL-4725", "Contingency Reserve Fund", "Executive", 6, 250000, 1500000, 0},
    {"GL-4790", "Tax Filing Software License", "Tax", 10, 48500, 500000, 2},
}};

constexpr std::array<PresetRowSeed, 15> kTechSeeds{{
    {"ENG-201", "PostgreSQL Read Replica Failover", "Core Infra", 34, 14500, 520000, 2},
    {"ENG-204", "Auth Token Rotation Service", "Security", 28, 15500, 450000, 3},
    {"ENG-209", "Checkout Latency Profiling", "Payments", 22, 15000, 360000, 1},
    {"ENG-214", "Build Cache Partitioning", "DevProd", 19, 13500, 280000, 2},
    {"ENG-218", "TLS Certificate Auto-Renewal", "NetOps", 16, 14000, 240000, 3},
    {"ENG-221", "Queue Backpressure Metrics", "Platform", 26, 14500, 390000, 1},
    {"ENG-227", "Nightly Snapshot Verification", "Storage", 14, 13000, 200000, 2},
    {"ENG-232", "Rate Limiter Shard Migration", "Edge API", 31, 15000, 480000, 0},
    {"ENG-236", "Log Retention Tiering Policy", "Observability", 18, 13500, 250000, 2},
    {"ENG-240", "Billing Webhook Retry Worker", "Payments", 24, 15000, 375000, 1},
    {"ENG-244", "Linux Kernel Patch Rollout", "SRE", 20, 14500, 300000, 3},
    {"ENG-249", "CI Runner Autoscaler Tuning", "DevProd", 15, 13500, 210000, 2},
    {"ENG-253", "Search Index Compaction Job", "Data Eng", 29, 14500, 435000, 0},
    {"ENG-258", "DNS Healthcheck Failover Drill", "NetOps", 12, 14000, 180000, 3},
    {"ENG-262", "API Schema Compatibility Suite", "Platform", 21, 14000, 310000, 2},
}};

constexpr std::array<PresetRowSeed, 15> kSalesSeeds{{
    {"OPP-801", "Midwest Regional Health Group", "Central", 140, 28500, 4200000, 2},
    {"OPP-804", "Pacific Freight Holdings", "West", 95, 31000, 3000000, 3},
    {"OPP-809", "Tri-State Utility Partners", "Northeast", 120, 27500, 3400000, 1},
    {"OPP-812", "Great Lakes Manufacturing Co", "Central", 85, 29000, 2500000, 2},
    {"OPP-817", "Sunbelt Logistics Corp", "South", 110, 26500, 2950000, 1},
    {"OPP-821", "Cascade Timber & Millworks", "West", 64, 30000, 1950000, 3},
    {"OPP-825", "Atlantic Marine Supply", "Northeast", 72, 28000, 2100000, 0},
    {"OPP-830", "Heartland Grain Cooperative", "Central", 130, 25000, 3300000, 2},
    {"OPP-834", "Piedmont Commercial Bank", "South", 150, 32000, 4900000, 2},
    {"OPP-839", "Sierra Medical Diagnostics", "West", 80, 31500, 2550000, 1},
    {"OPP-842", "Bay State Insurance Group", "Northeast", 105, 29500, 3150000, 3},
    {"OPP-847", "Gulf Coast Refining Services", "South", 90, 30500, 2800000, 0},
    {"OPP-851", "Northern Rail Equipment", "Central", 75, 27000, 2050000, 2},
    {"OPP-855", "Redwood Wholesale Foods", "West", 68, 26000, 1800000, 1},
    {"OPP-860", "Chesapeake Packaging Inc", "Northeast", 88, 28500, 2550000, 2},
}};

constexpr std::array<PresetRowSeed, 15> kEducationSeeds{{
    {"CS-101", "Intro to Computer Science", "Hall A", 124, 48000, 6000000, 3},
    {"MA-204", "Linear Algebra & Matrices", "Science 202", 86, 46000, 4000000, 2},
    {"PH-110", "Classical Mechanics & Lab", "Physics 105", 74, 52000, 3900000, 2},
    {"EC-215", "Intermediate Microeconomics", "Founders 18", 92, 44000, 4100000, 3},
    {"BI-120", "Cell Biology & Microscopy", "Bio Wing 3", 68, 54000, 3700000, 1},
    {"HI-208", "Modern European History", "Liberal 114", 62, 42000, 2650000, 2},
    {"CH-112", "General Chemistry II", "Chem Lab B", 78, 53500, 4200000, 2},
    {"EN-105", "Technical Writing Workshop", "Humanities 4", 44, 41000, 1850000, 3},
    {"ST-301", "Applied Probability & Stats", "Science 310", 71, 47000, 3400000, 1},
    {"EE-240", "Digital Logic & Circuits", "Eng Hall 12", 58, 55000, 3250000, 2},
    {"PS-102", "Cognitive Psychology", "Social 220", 96, 43000, 4150000, 3},
    {"AC-210", "Financial Accounting I", "Business 101", 88, 45500, 4050000, 2},
    {"CS-320", "Operating Systems Design", "Hall C", 54, 51000, 2800000, 0},
    {"GE-140", "Earth Systems & Geology", "Earth 108", 66, 46500, 3100000, 1},
    {"MU-118", "Music Theory & Harmony", "Fine Arts 9", 38, 40500, 1550000, 2},
}};

constexpr std::array<PresetRowSeed, 15> kAutomotiveSeeds{{
    {"RO-4102", "Ford E-350 Brake Rotor & Pads", "Bay 1", 4, 14500, 62000, 3},
    {"RO-4105", "Sprinter 2500 60k Service Kit", "Bay 2", 5, 16500, 85000, 2},
    {"RO-4109", "Isuzu NPR Alternator Replace", "Bay 4", 3, 19500, 60000, 1},
    {"RO-4112", "Transit 350 Four-Wheel Align", "Bay 3", 2, 13500, 28000, 3},
    {"RO-4116", "F-450 Diesel Fuel Filter Set", "Bay 1", 3, 15500, 48000, 2},
    {"RO-4120", "Chevy Express Radiator Flush", "Bay 5", 2, 14000, 30000, 2},
    {"RO-4124", "Ram ProMaster Tire Set (4x)", "Bay 3", 4, 21500, 88000, 1},
    {"RO-4129", "Freightliner M2 Air Dryer", "Bay 6", 4, 22500, 92000, 0},
    {"RO-4133", "Ford F-250 Ball Joint Pair", "Bay 2", 5, 16000, 82000, 2},
    {"RO-4137", "Hino 268 DPF Sensor Service", "Bay 6", 4, 20500, 84000, 1},
    {"RO-4141", "Sprinter 3500 Battery Bank", "Bay 4", 2, 24000, 50000, 3},
    {"RO-4145", "Transit Connect A/C Recharge", "Bay 5", 2, 12500, 26000, 2},
    {"RO-4148", "F-550 Hydraulic Liftgate Hose", "Bay 6", 3, 18500, 58000, 0},
    {"RO-4152", "GMC Savana Transmission Fluid", "Bay 2", 3, 15000, 46000, 2},
    {"RO-4156", "DOT Annual Safety Inspection", "Bay 1", 6, 9500, 60000, 3},
}};

constexpr std::array<PresetRowSeed, 15> kLogisticsSeeds{{
    {"BOL-701", "Palletized HVAC Filters (48x40)", "Dock A1", 22, 14500, 325000, 3},
    {"BOL-704", "Industrial Fastener Cartons", "Dock A3", 18, 13200, 245000, 2},
    {"BOL-708", "Cold-Chain Produce Crates", "Dock C2", 14, 22500, 320000, 1},
    {"BOL-712", "Corrugated Shipping Boxes", "Dock B1", 32, 9800, 320000, 3},
    {"BOL-715", "Commercial Paint Drums (55g)", "Dock D1", 12, 21000, 260000, 2},
    {"BOL-719", "Copper Conduit Bundles", "Dock A2", 16, 18500, 300000, 1},
    {"BOL-723", "Retail Beverage Cases", "Dock B4", 28, 11500, 330000, 2},
    {"BOL-727", "Backup UPS Battery Packs", "Dock D2", 10, 24500, 250000, 0},
    {"BOL-731", "Hospital Linen Rolls", "Dock C1", 20, 12800, 260000, 3},
    {"BOL-735", "Steel Shelving Uprights", "Dock A4", 15, 17500, 270000, 2},
    {"BOL-739", "Laboratory Glassware Cases", "Dock C3", 11, 19800, 225000, 1},
    {"BOL-743", "Solar Inverter Crates", "Dock D3", 13, 23000, 305000, 2},
    {"BOL-747", "Thermal Label Stock Pallets", "Dock B2", 24, 10600, 260000, 3},
    {"BOL-751", "Hydraulic Valve Assemblies", "Dock A1", 9, 21500, 200000, 0},
    {"BOL-755", "Regional Cross-Dock Assorted", "Dock B3", 19, 13800, 270000, 2},
}};

constexpr std::array<IndustryPreset, kIndustryCount> kIndustryPresets{{
    {BossIndustry::Finance, "Finance", "[ Finance ]", "Q4_Budget.xls",
     "Department Operating Budget", "BUDGET",
     {"Acct", "Budget Line Item", "Dept", "Units", "Unit Rate", "Actual", "Budget", "Variance", "Status"},
     {"Open", "In Review", "Approved", "Complete"},
     kFinanceSeeds},
    {BossIndustry::Tech, "Tech", "[ Tech ]", "Sprint_Ops.xls",
     "Engineering Sprint & Infra Tracker", "CAP",
     {"Ticket", "Service / Deliverable", "Team", "Hours", "Rate/Hr", "Cost", "Cap", "Delta", "Status"},
     {"Backlog", "In Review", "Approved", "Deployed"},
     kTechSeeds},
    {BossIndustry::Sales, "Sales", "[ Sales ]", "Q4_Pipeline.xls",
     "Regional Account Pipeline", "QUOTA",
     {"Deal", "Account", "Region", "Seats", "ACV/Seat", "Pipeline", "Quota", "Gap", "Stage"},
     {"Qualified", "Proposal", "Approved", "Closed Won"},
     kSalesSeeds},
    {BossIndustry::Education, "Education", "[ Education ]", "Enrollment.xls",
     "Term Course Roster & Capacity", "TARGET",
     {"Course", "Course Title", "Hall", "Enrolled", "Fee/Stu", "Tuition", "Target", "Delta", "Status"},
     {"Planned", "Waitlist", "Approved", "Confirmed"},
     kEducationSeeds},
    {BossIndustry::Automotive, "Automotive", "[ Automotive ]", "Service_Bay.xls",
     "Fleet Maintenance & Service Orders", "ESTIMATE",
     {"RO #", "Vehicle / Service Item", "Bay", "Qty/Hrs", "Rate", "Total", "Estimate", "Variance", "Status"},
     {"Queued", "In Bay", "Approved", "Released"},
     kAutomotiveSeeds},
    {BossIndustry::Logistics, "Logistics", "[ Logistics ]", "Freight_Log.xls",
     "Warehouse Manifest & Dock Schedule", "BUDGET",
     {"BOL #", "SKU / Shipment", "Dock", "Pallets", "Rate/Pal", "Freight", "Budget", "Variance", "Status"},
     {"Scheduled", "Loading", "Approved", "Dispatched"},
     kLogisticsSeeds},
}};

const IndustryPreset& presetFor(BossIndustry industry) noexcept {
    const auto idx = static_cast<std::size_t>(industry);
    return kIndustryPresets[idx < kIndustryCount ? idx : 0u];
}

std::int64_t lineTotalCents(const SheetRow& row) noexcept {
    return static_cast<std::int64_t>(row.qty) * row.unitRateCents;
}

std::int64_t lineVarianceCents(const SheetRow& row) noexcept {
    return lineTotalCents(row) - row.budgetCents;
}

std::string insertThousandsCommas(const std::string& digits) {
    if (digits.size() <= 3u) return digits;
    std::string out;
    out.reserve(digits.size() + digits.size() / 3u);
    const std::size_t firstGroup = digits.size() % 3u;
    std::size_t pos = 0u;
    if (firstGroup > 0u) {
        out.append(digits, 0u, firstGroup);
        pos = firstGroup;
    }
    while (pos < digits.size()) {
        if (!out.empty()) out.push_back(',');
        out.append(digits, pos, 3u);
        pos += 3u;
    }
    return out;
}

std::string formatCents(std::int64_t cents) {
    const bool negative = cents < 0;
    const std::uint64_t absVal =
        negative ? static_cast<std::uint64_t>(-(cents + 1)) + 1ull : static_cast<std::uint64_t>(cents);
    const std::uint64_t dollars = absVal / 100ull;
    const std::uint64_t rem = absVal % 100ull;
    std::string out = negative ? "-$" : "$";
    out += insertThousandsCommas(std::to_string(dollars));
    out.push_back('.');
    if (rem < 10ull) out.push_back('0');
    out += std::to_string(rem);
    return out;
}

int compareCaseInsensitive(std::string_view a, std::string_view b) noexcept {
    const std::size_t n = std::min(a.size(), b.size());
    for (std::size_t i = 0; i < n; ++i) {
        const auto ca = static_cast<unsigned char>(std::tolower(static_cast<unsigned char>(a[i])));
        const auto cb = static_cast<unsigned char>(std::tolower(static_cast<unsigned char>(b[i])));
        if (ca != cb) return (ca < cb) ? -1 : 1;
    }
    if (a.size() != b.size()) return (a.size() < b.size()) ? -1 : 1;
    return 0;
}

std::int64_t numericSortValue(const SheetRow& row, std::size_t col) noexcept {
    switch (col) {
    case 0u: return static_cast<std::int64_t>(row.originalIndex);
    case 4u: return static_cast<std::int64_t>(row.qty);
    case 5u: return row.unitRateCents;
    case 6u: return lineTotalCents(row);
    case 7u: return row.budgetCents;
    case 8u: return lineVarianceCents(row);
    default: return static_cast<std::int64_t>(row.originalIndex);
    }
}

std::string_view textSortValue(const SheetRow& row, std::size_t col,
                               const IndustryPreset& preset) noexcept {
    switch (col) {
    case 1u: return row.code;
    case 2u: return row.item;
    case 3u: return row.group;
    case 9u: return preset.statuses[row.statusIdx % 4u];
    default: return row.code;
    }
}

bool isNumericColumn(std::size_t col) noexcept {
    return col == 0u || (col >= 4u && col <= 8u);
}

int compareRowsByColumn(const SheetRow& a, const SheetRow& b, std::size_t col,
                        const IndustryPreset& preset) noexcept {
    if (isNumericColumn(col)) {
        const std::int64_t va = numericSortValue(a, col);
        const std::int64_t vb = numericSortValue(b, col);
        if (va != vb) return (va < vb) ? -1 : 1;
    } else {
        const int cmp = compareCaseInsensitive(textSortValue(a, col, preset),
                                               textSortValue(b, col, preset));
        if (cmp != 0) return cmp;
    }
    if (a.originalIndex != b.originalIndex) return (a.originalIndex < b.originalIndex) ? -1 : 1;
    return 0;
}

void sortSheetRows(std::vector<SheetRow>& rows, std::size_t col, SortOrder order,
                   const IndustryPreset& preset) {
    if (order == SortOrder::None || col == TableView::kNone) {
        std::sort(rows.begin(), rows.end(), [](const SheetRow& a, const SheetRow& b) {
            return a.originalIndex < b.originalIndex;
        });
        return;
    }
    const bool descending = (order == SortOrder::Descending);
    std::sort(rows.begin(), rows.end(),
              [col, descending, &preset](const SheetRow& a, const SheetRow& b) {
                  const int cmp = compareRowsByColumn(a, b, col, preset);
                  return descending ? (cmp > 0) : (cmp < 0);
              });
}

std::vector<SheetRow> makeInitialRows(const IndustryPreset& preset) {
    std::vector<SheetRow> rows;
    rows.reserve(preset.seeds.size());
    for (std::size_t i = 0; i < preset.seeds.size(); ++i) {
        const auto& s = preset.seeds[i];
        rows.push_back({i, s.code, s.item, s.group, s.qty, s.unitRateCents, s.budgetCents, s.statusIdx});
    }
    return rows;
}

std::vector<TableView::Column> buildColumnsForPreset(const IndustryPreset& preset) {
    const auto& h = preset.headers;
    return {
        {"row", "#", 40.0f, 36.0f, true, false, true, {}, true},
        {"code", h[0], 92.0f, 74.0f, true, true, true, {}, false},
        {"item", h[1], 256.0f, 160.0f, true, true, true, {}, false},
        {"group", h[2], 112.0f, 84.0f, true, true, true, {}, false},
        {"qty", h[3], 76.0f, 58.0f, true, true, true, {}, true},
        {"rate", h[4], 96.0f, 74.0f, true, true, true, {}, false},
        {"total", h[5], 114.0f, 86.0f, true, true, true, {}, false},
        {"budget", h[6], 114.0f, 86.0f, true, true, true, {}, false},
        {"variance", h[7], 114.0f, 86.0f, true, true, true, {}, false},
        {"status", h[8], 112.0f, 84.0f, true, true, true, {}, false},
    };
}

std::vector<std::vector<std::string>> buildCellMatrix(const std::vector<SheetRow>& rows,
                                                      const IndustryPreset& preset) {
    std::vector<std::vector<std::string>> out;
    out.reserve(rows.size());
    for (std::size_t i = 0; i < rows.size(); ++i) {
        const auto& r = rows[i];
        out.push_back({
            std::to_string(i + 2u),
            r.code,
            r.item,
            r.group,
            std::to_string(r.qty),
            formatCents(r.unitRateCents),
            formatCents(lineTotalCents(r)),
            formatCents(r.budgetCents),
            formatCents(lineVarianceCents(r)),
            preset.statuses[r.statusIdx % 4u],
        });
    }
    return out;
}

SheetTotals computeSheetTotals(const std::vector<SheetRow>& rows) noexcept {
    SheetTotals t{};
    for (const auto& r : rows) {
        const std::int64_t line = lineTotalCents(r);
        t.subtotalCents += line;
        t.budgetCents += r.budgetCents;
        if (r.statusIdx >= 2u) ++t.approvedCount;
    }
    t.varianceCents = t.subtotalCents - t.budgetCents;
    return t;
}

std::string buildFormulaLeft(const std::vector<SheetRow>& rows, std::size_t selRow) {
    if (rows.empty() || selRow >= rows.size()) {
        return "Cell F2  |  fx: =SUM(F2:F16)";
    }
    const auto& r = rows[selRow];
    const std::string rowNum = std::to_string(selRow + 2u);
    return "Cell F" + rowNum + "  |  fx: =D" + rowNum + "*E" + rowNum +
           "  (\"" + std::string(r.item) + "\" -> " + formatCents(lineTotalCents(r)) + ")";
}

std::string buildSummaryText(const std::vector<SheetRow>& rows, const IndustryPreset& preset) {
    const SheetTotals t = computeSheetTotals(rows);
    return "SUBTOTAL: " + formatCents(t.subtotalCents) +
           "  |  " + std::string(preset.budgetSummaryLabel) + ": " + formatCents(t.budgetCents) +
           "  |  VARIANCE: " + formatCents(t.varianceCents) +
           "  |  APPROVED: " + std::to_string(t.approvedCount) + "/" + std::to_string(rows.size());
}

std::string buildSortLabelText(const IndustryPreset& preset, std::size_t sortCol, SortOrder order) {
    if (order == SortOrder::None || sortCol == TableView::kNone || sortCol > 9u) {
        return "Sort: Default Order";
    }
    const std::string_view colName = (sortCol == 0u) ? "#" : preset.headers[sortCol - 1u];
    const std::string_view dirName = (order == SortOrder::Ascending) ? "Asc" : "Desc";
    return "Sort: " + std::string(colName) + " (" + std::string(dirName) + ")";
}

std::optional<BossIndustry> industryForDigitKey(Key key) noexcept {
    constexpr std::array<std::pair<Key, BossIndustry>, 12> kMap{{
        {Key::Digit1, BossIndustry::Finance},
        {Key::Kp1, BossIndustry::Finance},
        {Key::Digit2, BossIndustry::Tech},
        {Key::Kp2, BossIndustry::Tech},
        {Key::Digit3, BossIndustry::Sales},
        {Key::Kp3, BossIndustry::Sales},
        {Key::Digit4, BossIndustry::Education},
        {Key::Kp4, BossIndustry::Education},
        {Key::Digit5, BossIndustry::Automotive},
        {Key::Kp5, BossIndustry::Automotive},
        {Key::Digit6, BossIndustry::Logistics},
        {Key::Kp6, BossIndustry::Logistics},
    }};
    for (const auto& [k, industry] : kMap) {
        if (k == key) return industry;
    }
    return std::nullopt;
}

std::optional<BossIndustry> resolveTabSwitchKey(const KeyEvent& e, BossIndustry active) noexcept {
    const bool ctrlOnly = (e.mods & ModCtrl) != 0u && (e.mods & (ModAlt | ModSuper)) == 0u;
    if (ctrlOnly && (e.key == Key::PageUp || e.key == Key::PageDown)) {
        const auto cur = static_cast<std::size_t>(active);
        const std::size_t step = (e.key == Key::PageDown) ? 1u : (kIndustryCount - 1u);
        return static_cast<BossIndustry>((cur + step) % kIndustryCount);
    }
    if (e.mods == ModNone) return industryForDigitKey(e.key);
    return std::nullopt;
}

bool isIncrementKey(const KeyEvent& e) noexcept {
    return e.key == Key::Equal || e.key == Key::KpAdd || e.text == "+";
}

bool isDecrementKey(const KeyEvent& e) noexcept {
    return e.key == Key::Minus || e.key == Key::KpSubtract || e.text == "-";
}

bool isStatusCycleKey(const KeyEvent& e) noexcept {
    return e.key == Key::Space || e.key == Key::Return || e.key == Key::KpEnter;
}

class StyledBannerBar final : public Widget {
public:
    StyledBannerBar(std::string left, std::string right, Color bg, Color fg, Color border,
                    float height, std::string semId)
        : Widget(SemanticRole::Panel, left),
          left_(std::move(left)),
          right_(std::move(right)),
          bg_(bg),
          fg_(fg),
          border_(border),
          height_(height) {
        semanticId = std::move(semId);
        preferred = {400.0f, height_};
        minSize = {200.0f, height_};
        flexShrink = 0.0f;
    }

    void setText(std::string left, std::string right) {
        left_ = std::move(left);
        right_ = std::move(right);
        accessibleName = left_;
        requestFrame();
    }

    SizeF measure(float availW, float) override {
        const float w = std::isfinite(availW) && availW > 0.0f ? availW : 800.0f;
        return sized({w, height_});
    }

    void paint(Painter& p, UiContext& c) override {
        const bool title = semanticId == "boss/titlebar";
        if (title) {
            desktop::titleBand(p,c,bounds,desktop::styleOf(*this),desktop::Icon::Sheet,left_,{},right_);
            return;
        }
        const bool dark=desktop::isDark(c);
        const auto ink=dark ? c.theme.text : fg_;
        c.fill(p,bounds,!dark && desktop::styleOf(*this)==DesktopStyle::Win98 ? bg_ : c.theme.surfaceRaised);
        desktop::bevel(p,c,bounds,true);
        c.fill(p, {bounds.x, bounds.bottom() - 1.0f, bounds.width, 1.0f}, dark ? c.theme.border : border_);
        const float rightW = right_.empty() ? 0.0f : c.width(right_, 11.5f) + 20.0f;
        const float pad = title ? 30.f : 10.f;
        const RectF leftBox{bounds.x + pad, bounds.y,
                            std::max(60.0f, bounds.width - rightW - pad - 10.0f), bounds.height};
        c.text(p, leftBox, left_, ink, title ? 14.f : 13.f, false, true, 700);
        if (!right_.empty() && bounds.width > rightW + 120.0f) {
            const RectF rightBox{bounds.right() - rightW, bounds.y, rightW - 10.0f, bounds.height};
            c.text(p, rightBox, right_, ink, 11.5f, false, true, 400);
        }
    }

private:
    std::string left_;
    std::string right_;
    Color bg_;
    Color fg_;
    Color border_;
    float height_;
};

class SheetStrip final : public FlexBox {
public:
    SheetStrip(bool topBorder, float height, std::string semId)
        : FlexBox(Direction::Row, 4.0f, 4.0f),
          topBorder_(topBorder),
          height_(height) {
        semanticId = std::move(semId);
        align = Align::Center;
        preferred = {400.0f, height_};
        minSize = {200.0f, height_};
        flexShrink = 0.0f;
    }

    void paint(Painter& p, UiContext& c) override {
        c.fill(p,bounds,c.theme.surface);
        const float lineY = topBorder_ ? bounds.y : (bounds.bottom() - 1.0f);
        c.fill(p, {bounds.x, lineY, bounds.width, 1.0f}, c.theme.border);
    }

private:
    bool topBorder_;
    float height_;
};

Button& addToolbarButton(FlexBox& bar, std::string caption, std::string semId, float minW,
                         std::function<void()> onClick) {
    auto& btn = bar.emplace<desktop::PushButton>(std::move(caption), ButtonVariant::Tonal);
    btn.semanticId = std::move(semId);
    btn.buttonSize = ButtonSize::Compact;
    btn.minSize = {minW, 24.0f};
    btn.flexShrink = 0.0f;
    btn.keep(btn.clicked.connect(std::move(onClick)));
    return btn;
}

} // namespace

struct BossKeyView::Impl {
    struct SheetState {
        std::vector<SheetRow> rows;
        std::size_t selectedRow{0u};
        std::size_t sortCol{TableView::kNone};
        SortOrder sortOrder{SortOrder::None};
    };

    BossKeyView* owner{nullptr};
    BossIndustry active{BossIndustry::Finance};
    std::array<SheetState, kIndustryCount> sheets{};

    StyledBannerBar* titleBar{nullptr};
    StyledBannerBar* formulaBar{nullptr};
    Label* sortLabel{nullptr};
    TableView* table{nullptr};
    std::array<Button*, kIndustryCount> tabButtons{};
    Label* summaryLabel{nullptr};
    bool syncingTable{false};

    SheetState& currentSheet() noexcept {
        return sheets[static_cast<std::size_t>(active)];
    }

    const SheetState& currentSheet() const noexcept {
        return sheets[static_cast<std::size_t>(active)];
    }

    void initAllSheets() {
        for (std::size_t i = 0; i < kIndustryCount; ++i) {
            sheets[i].rows = makeInitialRows(kIndustryPresets[i]);
            sheets[i].selectedRow = 0u;
            sheets[i].sortCol = TableView::kNone;
            sheets[i].sortOrder = SortOrder::None;
        }
    }

    std::size_t resolvedSelectedRow() const noexcept {
        const auto& st = currentSheet();
        if (st.rows.empty()) return 0u;
        if (table) {
            const std::size_t sel = table->selectedRow();
            if (sel < st.rows.size()) return sel;
        }
        return std::min(st.selectedRow, st.rows.size() - 1u);
    }

    void refreshChromeOnly() {
        const auto& preset = presetFor(active);
        const auto& st = currentSheet();
        const std::size_t sel = resolvedSelectedRow();

        if (titleBar) {
            titleBar->setText(
                "SheetLedger 98 - " + std::string(preset.filename) + " (" + preset.subtitle + ")",
                "Ctrl+Shift+B or Pause to Resume");
        }
        if (formulaBar) {
            formulaBar->setText(
                buildFormulaLeft(st.rows, sel),
                "Sheet: " + std::string(preset.tabName) + "  |  1-6 Tabs  |  +/- Qty  |  Space Status");
        }
        if (sortLabel) {
            sortLabel->accessibleName = buildSortLabelText(preset, st.sortCol, st.sortOrder);
            sortLabel->requestFrame();
        }
        if (summaryLabel) {
            summaryLabel->accessibleName = buildSummaryText(st.rows, preset);
            summaryLabel->requestFrame();
        }
        for (std::size_t i = 0; i < kIndustryCount; ++i) {
            if (!tabButtons[i]) continue;
            const bool isCur = (i == static_cast<std::size_t>(active));
            tabButtons[i]->variant = isCur ? ButtonVariant::Primary : ButtonVariant::Tonal;
            tabButtons[i]->states.selected = isCur;
            tabButtons[i]->requestFrame();
        }
    }

    void syncTableModel(bool rebuildColumns) {
        if (!table) return;
        const auto& preset = presetFor(active);
        auto& st = currentSheet();
        syncingTable = true;
        if (rebuildColumns) {
            table->setColumns(buildColumnsForPreset(preset));
        }
        table->setSort(st.sortCol, st.sortOrder);
        table->setRows(buildCellMatrix(st.rows, preset));
        if (!st.rows.empty()) {
            st.selectedRow = std::min(st.selectedRow, st.rows.size() - 1u);
            table->selectRow(st.selectedRow);
        }
        syncingTable = false;
        refreshChromeOnly();
    }

    void applySort(std::size_t col, SortOrder order) {
        if (syncingTable) return;
        const auto& preset = presetFor(active);
        auto& st = currentSheet();
        const std::size_t prevSel = resolvedSelectedRow();
        const std::size_t trackedOrig =
            prevSel < st.rows.size() ? st.rows[prevSel].originalIndex : 0u;
        st.sortCol = col;
        st.sortOrder = order;
        sortSheetRows(st.rows, col, order, preset);
        st.selectedRow = 0u;
        for (std::size_t i = 0; i < st.rows.size(); ++i) {
            if (st.rows[i].originalIndex == trackedOrig) {
                st.selectedRow = i;
                break;
            }
        }
        syncTableModel(false);
    }

    void syncHostTitle() const {
        if (!owner || !owner->visible) return;
        auto* ctx = owner->contextPtr();
        if (!ctx || !ctx->window) return;
        ctx->window->setTitle("SheetLedger 98 - " + std::string(presetFor(active).filename));
    }
};

BossKeyView::BossKeyView()
    : FlexBox(Direction::Column, 0.0f, 0.0f),
      impl_(std::make_unique<Impl>()) {
    impl_->owner = this;
    impl_->initAllSheets();

    semanticId = "boss/root";
    accessibleName = "SheetLedger 98 Multi-Industry Spreadsheet";

    impl_->titleBar = &emplace<StyledBannerBar>(
        "SheetLedger 98",
        "Ctrl+Shift+B or Pause to Resume",
        Color{0, 0, 128, 255},
        Color{255, 255, 255, 255},
        Color{0, 0, 80, 255},
        28.0f,
        "boss/titlebar");

    impl_->formulaBar = &emplace<StyledBannerBar>(
        "Cell F2",
        "Sheet: Finance",
        Color{244, 243, 238, 255},
        Color{16, 18, 22, 255},
        Color{152, 150, 142, 255},
        28.0f,
        "boss/formulabar");

    auto& toolbar = emplace<SheetStrip>(
        false, 32.0f, "boss/toolbar");
    addToolbarButton(toolbar, "Qty -1", "boss/btn_dec1", 62.0f, [this]() { adjustSelectedValue(-1); });
    addToolbarButton(toolbar, "Qty +1", "boss/btn_inc1", 62.0f, [this]() { adjustSelectedValue(1); });
    addToolbarButton(toolbar, "Qty +5", "boss/btn_inc5", 62.0f, [this]() { adjustSelectedValue(5); });
    addToolbarButton(toolbar, "Cycle Status", "boss/btn_status", 98.0f, [this]() { cycleSelectedStatus(); });
    addToolbarButton(toolbar, "Reset Sheet", "boss/btn_reset", 94.0f, [this]() { resetActiveSheet(); });

    auto& tbSpacer = toolbar.emplace<Widget>();
    tbSpacer.flexGrow = 1.0f;
    tbSpacer.minSize = {8.0f, 1.0f};

    impl_->sortLabel = &toolbar.emplace<Label>("Sort: Default Order", 11.5f, true);
    impl_->sortLabel->semanticId = "boss/sort_status";
    impl_->sortLabel->flexShrink = 0.0f;

    auto& sheet = emplace<TableView>();
    impl_->table = &sheet;
    sheet.semanticId = "boss/sheet";
    sheet.accessibleName = "SheetLedger 98 Worksheet";
    sheet.flexGrow = 1.0f;
    sheet.setHeaderHeight(26.0f);
    sheet.setRowHeight(23.0f);
    sheet.keep(sheet.selectionChanged.connect([this](std::size_t row) {
        if (impl_->syncingTable) return;
        impl_->currentSheet().selectedRow = row;
        impl_->refreshChromeOnly();
    }));
    sheet.keep(sheet.rowActivated.connect([this](std::size_t row) {
        impl_->currentSheet().selectedRow = row;
        cycleSelectedStatus();
    }));
    sheet.keep(sheet.sortChanged.connect([this](std::size_t col, SortOrder order) {
        impl_->applySort(col, order);
    }));

    auto& bottom = emplace<SheetStrip>(
        true, 32.0f, "boss/totalsbar");
    for (std::size_t i = 0; i < kIndustryCount; ++i) {
        const auto industry = static_cast<BossIndustry>(i);
        auto& tab = bottom.emplace<desktop::PushButton>(kIndustryPresets[i].tabCaption, ButtonVariant::Tonal);
        tab.semanticId = "boss/tab_" + std::to_string(i);
        tab.buttonSize = ButtonSize::Compact;
        tab.minSize = {54.0f, 24.0f};
        tab.flexShrink = 0.0f;
        tab.keep(tab.clicked.connect([this, industry]() { selectIndustry(industry); }));
        impl_->tabButtons[i] = &tab;
    }

    auto& bottomSpacer = bottom.emplace<Widget>();
    bottomSpacer.flexGrow = 1.0f;
    bottomSpacer.minSize = {8.0f, 1.0f};

    impl_->summaryLabel = &bottom.emplace<Label>("", 11.5f, false);
    impl_->summaryLabel->semanticId = "boss/summary";
    impl_->summaryLabel->allowElide = true;
    impl_->summaryLabel->flexShrink = 1.0f;

    impl_->syncTableModel(true);
}

BossKeyView::~BossKeyView() = default;

void BossKeyView::selectIndustry(BossIndustry industry) {
    const auto idx = static_cast<std::size_t>(industry);
    if (idx >= kIndustryCount) return;
    impl_->active = industry;
    impl_->syncTableModel(true);
    impl_->syncHostTitle();
}

BossIndustry BossKeyView::activeIndustry() const noexcept {
    return impl_->active;
}

void BossKeyView::adjustSelectedValue(int delta) {
    auto& st = impl_->currentSheet();
    if (st.rows.empty()) return;
    const std::size_t sel = impl_->resolvedSelectedRow();
    st.selectedRow = sel;
    auto& row = st.rows[sel];
    const int nextQty = std::clamp(row.qty + delta, 0, 999999);
    if (nextQty == row.qty) return;
    row.qty = nextQty;
    if (st.sortOrder != SortOrder::None &&
        (st.sortCol == 4u || st.sortCol == 6u || st.sortCol == 8u)) {
        impl_->applySort(st.sortCol, st.sortOrder);
        return;
    }
    impl_->syncTableModel(false);
}

void BossKeyView::cycleSelectedStatus() {
    auto& st = impl_->currentSheet();
    if (st.rows.empty()) return;
    const std::size_t sel = impl_->resolvedSelectedRow();
    st.selectedRow = sel;
    st.rows[sel].statusIdx = static_cast<std::uint8_t>((st.rows[sel].statusIdx + 1u) % 4u);
    if (st.sortOrder != SortOrder::None && st.sortCol == 9u) {
        impl_->applySort(st.sortCol, st.sortOrder);
        return;
    }
    impl_->syncTableModel(false);
}

void BossKeyView::resetActiveSheet() {
    auto& st = impl_->currentSheet();
    st.rows = makeInitialRows(presetFor(impl_->active));
    st.selectedRow = 0u;
    st.sortCol = TableView::kNone;
    st.sortOrder = SortOrder::None;
    impl_->syncTableModel(false);
}

std::size_t BossKeyView::activeRowCount() const noexcept {
    return impl_->currentSheet().rows.size();
}

std::int64_t BossKeyView::activeGrandTotalCents() const noexcept {
    return computeSheetTotals(impl_->currentSheet().rows).subtotalCents;
}

bool BossKeyView::onKey(const KeyEvent& e, UiContext&) {
    if (!e.pressed) return false;
    if (const auto nextTab = resolveTabSwitchKey(e, impl_->active)) {
        selectIndustry(*nextTab);
        return true;
    }
    if ((e.mods & (ModCtrl | ModAlt | ModSuper)) != 0u) return false;
    if (isIncrementKey(e)) {
        adjustSelectedValue(1);
        return true;
    }
    if (isDecrementKey(e)) {
        adjustSelectedValue(-1);
        return true;
    }
    if (isStatusCycleKey(e)) {
        cycleSelectedStatus();
        return true;
    }
    return false;
}

} // namespace bc98
