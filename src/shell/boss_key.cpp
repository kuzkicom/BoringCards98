// SPDX-License-Identifier: GPL-3.0-only
#include "shell/boss_key.h"

#include <nuski/ui/controls.h>
#include <nuski/ui/data_views.h>

#include <array>
#include <iomanip>
#include <sstream>
#include <string>
#include <vector>

namespace bc98 {
namespace {

using nuski::Color;
using nuski::gfx::Painter;
using nuski::gfx::RectF;
using nuski::gfx::SizeF;
using nuski::ui::Direction;
using nuski::ui::SemanticRole;
using nuski::ui::TableView;
using nuski::ui::UiContext;
using nuski::ui::Widget;

struct LedgerLineItem {
    const char* sku;
    const char* description;
    const char* dept;
    int qty;
    double unitCost;
    double budget;
};

constexpr std::array<LedgerLineItem, 30> kLedgerItems{{
    {"STN-1001", "#1 Paperclips (Box 100)", "Accounting", 48, 0.85, 45.00},
    {"STN-1004", "Manila Folders (Letter, 1/3 Cut)", "Compliance", 35, 6.40, 230.00},
    {"PRT-4022", "Toner Cartridge HP LaserJet 4L", "Operations", 6, 68.50, 420.00},
    {"FAC-0848", "Fluorescent Tube 48\" T8 Cool White", "Facilities", 40, 4.15, 180.00},
    {"STN-1135", "3x5 Index Cards (Ruled, Pack 100)", "Records", 60, 1.25, 80.00},
    {"STN-1290", "Rubber Stamp Ink Pad (Red)", "Compliance", 14, 3.75, 55.00},
    {"PPR-9801", "Tractor-Feed Green Bar Paper (Case)", "Mainframe", 8, 34.50, 290.00},
    {"STN-1019", "Yellow Legal Pads (8.5x11, Dozen)", "Legal", 24, 9.80, 240.00},
    {"BND-2040", "3-Ring View Binders (2\" Gray)", "Compliance", 42, 4.95, 220.00},
    {"STN-1052", "Standard Staples #26/6 (Box 5000)", "Accounting", 30, 2.30, 75.00},
    {"STN-1077", "Correction Fluid (White, 20ml)", "Clerical", 28, 1.95, 60.00},
    {"STN-1088", "Ballpoint Pens Medium Black (Box 12)", "General", 55, 2.40, 140.00},
    {"FIL-3011", "Hanging File Folders (Letter, Box 25)", "Records", 26, 11.20, 300.00},
    {"ACT-4410", "Adding Machine Paper Rolls (2-1/4\")", "Accounting", 72, 0.90, 70.00},
    {"ITD-1440", "3.5\" Floppy Diskettes 1.44MB (Box 10)", "Systems", 32, 6.25, 210.00},
    {"ENV-5102", "Interoffice Routing Envelopes (10x13)", "Mailroom", 20, 8.90, 185.00},
    {"STN-1998", "Desk Calendar Refill 1998 Daily", "Executive", 18, 7.60, 145.00},
    {"FAC-0211", "Cork Bulletin Pushpins (Box 100)", "Facilities", 15, 1.75, 30.00},
    {"STN-1404", "Heavy-Duty Stapler (Putty Gray)", "Mailroom", 9, 14.50, 135.00},
    {"STN-1412", "Binder Clips Medium 1-1/4\" (Box 12)", "Accounting", 44, 1.65, 80.00},
    {"LBL-5160", "Self-Adhesive Mailing Labels (5160)", "Mailroom", 16, 12.80, 210.00},
    {"PPR-2011", "Copy Paper 20lb 8.5x11 (Ream)", "General", 120, 3.85, 475.00},
    {"REC-3302", "Rolodex Replacement Cards (Pack 100)", "Reception", 12, 4.10, 55.00},
    {"FAX-8598", "Thermal Fax Paper Roll (8.5x98')", "Mailroom", 22, 3.95, 95.00},
    {"BND-2088", "Plastic Sheet Protectors (Box 50)", "Compliance", 25, 6.75, 175.00},
    {"AVP-7701", "Overhead Transparency Film (Box 50)", "Training", 10, 16.40, 170.00},
    {"AVP-7715", "Dry-Erase Markers Chisel (4-Pack)", "Training", 18, 4.85, 90.00},
    {"STN-1520", "Post-It Notes 3x3 Canary (12-Pack)", "General", 34, 7.45, 260.00},
    {"ACT-4490", "Rubber Finger Tips Size 12 (Dozen)", "Accounting", 16, 2.60, 45.00},
    {"FAC-0907", "Metal Wastebasket Liner 7-Gal (Case)", "Facilities", 12, 18.25, 235.00},
}};

std::string formatCurrency(double amount) {
    std::ostringstream oss;
    if (amount < 0.0) {
        oss << "-$";
        amount = -amount;
    } else {
        oss << '$';
    }
    oss << std::fixed << std::setprecision(2) << amount;
    return oss.str();
}

struct TotalsSummary {
    double actual{0.0};
    double budget{0.0};
    double variance{0.0};
};

TotalsSummary computeTotals() noexcept {
    TotalsSummary t{};
    for (const auto& item : kLedgerItems) {
        t.actual += static_cast<double>(item.qty) * item.unitCost;
        t.budget += item.budget;
    }
    t.variance = t.actual - t.budget;
    return t;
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

    SizeF measure(float availW, float) override {
        const float w = std::isfinite(availW) && availW > 0.0f ? availW : 800.0f;
        return sized({w, height_});
    }

    void paint(Painter& p, UiContext& c) override {
        c.fill(p, bounds, bg_);
        c.fill(p, {bounds.x, bounds.bottom() - 1.0f, bounds.width, 1.0f}, border_);
        const float rightW = right_.empty() ? 0.0f : c.width(right_, 12.0f) + 20.0f;
        const RectF leftBox{bounds.x + 10.0f, bounds.y,
                            std::max(60.0f, bounds.width - rightW - 20.0f), bounds.height};
        c.text(p, leftBox, left_, fg_, 12.5f, false, true, 600);
        if (!right_.empty() && bounds.width > rightW + 120.0f) {
            const RectF rightBox{bounds.right() - rightW, bounds.y, rightW - 10.0f, bounds.height};
            c.text(p, rightBox, right_, fg_, 12.0f, false, true, 400);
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

std::vector<TableView::Column> buildSheetColumns() {
    return {
        {"row", "#", 44.0f, 36.0f, false, false, true, {}, true},
        {"sku", "SKU", 104.0f, 80.0f, true, true, true, {}, false},
        {"item", "Stationery & Binder Line Item", 290.0f, 180.0f, true, true, true, {}, false},
        {"dept", "Cost Center", 120.0f, 90.0f, true, true, true, {}, false},
        {"qty", "Qty", 64.0f, 52.0f, true, true, true, {}, true},
        {"unit", "Unit Cost", 96.0f, 76.0f, true, true, true, {}, false},
        {"actual", "Q4 Actual", 108.0f, 84.0f, true, true, true, {}, false},
        {"budget", "Q4 Budget", 108.0f, 84.0f, true, true, true, {}, false},
        {"variance", "Variance", 110.0f, 84.0f, true, true, true, {}, false},
    };
}

std::vector<std::vector<std::string>> buildSheetRows() {
    std::vector<std::vector<std::string>> rows;
    rows.reserve(kLedgerItems.size());
    for (std::size_t i = 0; i < kLedgerItems.size(); ++i) {
        const auto& item = kLedgerItems[i];
        const double actual = static_cast<double>(item.qty) * item.unitCost;
        const double variance = actual - item.budget;
        rows.push_back({
            std::to_string(i + 2u),
            item.sku,
            item.description,
            item.dept,
            std::to_string(item.qty),
            formatCurrency(item.unitCost),
            formatCurrency(actual),
            formatCurrency(item.budget),
            formatCurrency(variance),
        });
    }
    return rows;
}

} // namespace

BossKeyView::BossKeyView() : FlexBox(Direction::Column, 0.0f, 0.0f) {
    semanticId = "boss/root";
    accessibleName = "VisiLedger 98 Stationery Reconciliation";

    const TotalsSummary totals = computeTotals();

    emplace<StyledBannerBar>(
        "VisiLedger 98 - Q4 Regional Stationery & Binder Reconciliation (CONFIDENTIAL)",
        "Sheet1: Q4_RECON  |  Press Ctrl+Shift+B or Pause to Resume",
        Color{14, 46, 102, 255},
        Color{255, 255, 255, 255},
        Color{8, 28, 66, 255},
        30.0f,
        "boss/titlebar");

    emplace<StyledBannerBar>(
        "Cell G32   |   fx: =SUM(G2:G31) - BUDGET_CAP(\"Q4-ADMIN\")",
        "AUTO-RECALC: ON  |  LOCKED: READ-ONLY",
        Color{234, 230, 216, 255},
        Color{20, 24, 30, 255},
        Color{160, 156, 144, 255},
        28.0f,
        "boss/formulabar");

    auto& sheet = emplace<TableView>();
    sheet.semanticId = "boss/sheet";
    sheet.accessibleName = "Q4 Regional Stationery Reconciliation Table";
    sheet.flexGrow = 1.0f;
    sheet.setHeaderHeight(28.0f);
    sheet.setRowHeight(24.0f);
    sheet.setColumns(buildSheetColumns());
    sheet.setRows(buildSheetRows());
    sheet.selectRow(0);

    const std::string totalsText =
        "SUBTOTAL ACTUAL: " + formatCurrency(totals.actual) +
        "   |   Q4 BUDGET CAP: " + formatCurrency(totals.budget) +
        "   |   NET VARIANCE: " + formatCurrency(totals.variance) +
        " (COMPLIANT)";

    emplace<StyledBannerBar>(
        "[ Q4_Stationery ]   [ Binder_Audit ]   [ Copier_Toner_Log ]",
        totalsText,
        Color{216, 214, 206, 255},
        Color{20, 24, 30, 255},
        Color{146, 144, 136, 255},
        28.0f,
        "boss/totalsbar");
}

} // namespace bc98
