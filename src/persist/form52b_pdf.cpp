// SPDX-License-Identifier: GPL-3.0-only
#include "persist/form52b_pdf.h"

#include "bc98/catalog.h"
#include "bc98/guidance.h"
#include <chrono>

#include <nuski/pdf/pdf_writer.h>

#include <algorithm>
#include <iomanip>
#include <sstream>
#include <system_error>

namespace bc98 {
namespace {

using nuski::gfx::PaintKind;
using nuski::gfx::RectF;
using nuski::gfx::Rgba8;
using nuski::gfx::VectorCmdKind;
using nuski::gfx::VectorCommand;
using nuski::gfx::VectorRecording;

constexpr float kPageW = 612.0f;
constexpr float kPageH = 792.0f;
constexpr float kMarginX = 50.0f;
constexpr float kContentW = kPageW - kMarginX * 2.0f;

constexpr Rgba8 kPaper{255, 255, 255, 255};
constexpr Rgba8 kBlack{0, 0, 0, 255};
constexpr Rgba8 kDarkGray{48, 48, 48, 255};
constexpr Rgba8 kRuleGray{112, 112, 112, 255};
constexpr Rgba8 kShadeLight{238, 238, 238, 255};
constexpr Rgba8 kHeaderShade{226, 226, 226, 255};

void addFillRect(VectorRecording& rec, RectF rect, Rgba8 color) {
    VectorCommand cmd{};
    cmd.kind = VectorCmdKind::FillRect;
    cmd.rect = rect;
    cmd.paint.kind = PaintKind::Solid;
    cmd.paint.color = color;
    rec.onCommand(cmd);
}

void addStrokeRect(VectorRecording& rec, RectF rect, Rgba8 color, float width) {
    VectorCommand cmd{};
    cmd.kind = VectorCmdKind::StrokePath;
    cmd.stroke.width = width;
    cmd.paint.kind = PaintKind::Solid;
    cmd.paint.color = color;
    cmd.path.moveTo(rect.x, rect.y);
    cmd.path.lineTo(rect.right(), rect.y);
    cmd.path.lineTo(rect.right(), rect.bottom());
    cmd.path.lineTo(rect.x, rect.bottom());
    cmd.path.close();
    rec.onCommand(cmd);
}

void addLine(VectorRecording& rec, float x0, float y0, float x1, float y1,
             Rgba8 color, float width) {
    VectorCommand cmd{};
    cmd.kind = VectorCmdKind::StrokePath;
    cmd.stroke.width = width;
    cmd.paint.kind = PaintKind::Solid;
    cmd.paint.color = color;
    cmd.path.moveTo(x0, y0);
    cmd.path.lineTo(x1, y1);
    rec.onCommand(cmd);
}

void addText(VectorRecording& rec, float x, float y, const std::string& text,
             float size, const std::string& fontName, Rgba8 color) {
    VectorCommand cmd{};
    cmd.kind = VectorCmdKind::DrawTextRun;
    cmd.rect = {x, y, kContentW, size * 1.4f};
    cmd.fontName = fontName;
    cmd.fontSize = size;
    cmd.utf8Text = text;
    cmd.paint.kind = PaintKind::Solid;
    cmd.paint.color = color;
    rec.onCommand(cmd);
}

std::string formatDuration(double seconds) {
    const auto total = static_cast<std::uint64_t>(std::max(0.0, seconds));
    const auto hrs = total / 3600u;
    const auto mins = (total % 3600u) / 60u;
    const auto secs = total % 60u;
    std::ostringstream oss;
    if (hrs > 0u) {
        oss << std::setw(2) << std::setfill('0') << hrs << ':';
    }
    oss << std::setw(2) << std::setfill('0') << mins << ':'
        << std::setw(2) << std::setfill('0') << secs;
    return oss.str();
}

std::string outcomeLabel(GameOutcome outcome) {
    switch (outcome) {
    case GameOutcome::Won: return "Completed (Won)";
    case GameOutcome::Lost: return "Completed (Lost)";
    case GameOutcome::Draw: return "Completed (Draw)";
    case GameOutcome::InProgress: return "In Progress";
    }
    return "In Progress";
}

std::string winRateString(const GameStats& stats) {
    if (stats.played == 0u) return "0.0% (0 / 0)";
    const double pct = 100.0 * static_cast<double>(stats.won) / static_cast<double>(stats.played);
    std::ostringstream oss;
    oss << std::fixed << std::setprecision(1) << pct << "% ("
        << stats.won << " / " << stats.played << ")";
    return oss.str();
}

void drawSectionHeader(VectorRecording& rec, float y, const std::string& title,
                       const std::string& fontName) {
    addFillRect(rec, {kMarginX, y, kContentW, 24.0f}, kHeaderShade);
    addStrokeRect(rec, {kMarginX, y, kContentW, 24.0f}, kBlack, 1.0f);
    addText(rec, kMarginX + 10.0f, y + 16.0f, title, 10.5f, fontName, kBlack);
}

void drawTableRow(VectorRecording& rec, float y, const std::string& label,
                  const std::string& val, bool shaded, const std::string& fontName) {
    constexpr float kRowH = 26.0f;
    constexpr float kSplitX = kMarginX + 200.0f;
    if (shaded) {
        addFillRect(rec, {kMarginX, y, kContentW, kRowH}, kShadeLight);
    }
    addStrokeRect(rec, {kMarginX, y, kContentW, kRowH}, kBlack, 0.7f);
    addLine(rec, kSplitX, y, kSplitX, y + kRowH, kRuleGray, 0.7f);
    addText(rec, kMarginX + 10.0f, y + 17.0f, label, 10.0f, fontName, kDarkGray);
    addText(rec, kSplitX + 12.0f, y + 17.0f, val, 10.5f, fontName, kBlack);
}

void drawHeaderBlock(VectorRecording& rec, const std::string& fontName) {
    addStrokeRect(rec, {34.0f, 34.0f, kPageW - 68.0f, kPageH - 68.0f}, kBlack, 1.2f);
    addStrokeRect(rec, {kMarginX, 54.0f, kContentW, 64.0f}, kBlack, 1.2f);
    addText(rec, kMarginX + 12.0f, 80.0f,
            "BoringCards 98 - Session Summary Report",
            15.5f, fontName, kBlack);
    addLine(rec, kMarginX + 10.0f, 92.0f, kMarginX + kContentW - 10.0f, 92.0f, kRuleGray, 0.7f);
    addText(rec, kMarginX + 12.0f, 109.0f,
            "Made by Kuzki.com | Powered by Nuski",
            10.0f, fontName, kDarkGray);
}

void drawSessionTable(VectorRecording& rec, const GameState& state,
                      double elapsedSeconds, const std::string& fontName) {
    const GameInfo& info = gameInfo(state.id);
    float y = 142.0f;
    drawSectionHeader(rec, y, "CURRENT GAME SESSION", fontName);
    y += 24.0f;

    const std::string catLine =
        std::string(categoryName(info.category)) + " (" +
        std::to_string(info.decks) + " deck, " + std::to_string(info.seats) + " player)";

    drawTableRow(rec, y, "Game Name", std::string(info.name), false, fontName);
    y += 26.0f;
    drawTableRow(rec, y, "Category", catLine, true, fontName);
    y += 26.0f;
    drawTableRow(rec, y, "Deal Seed", "#" + std::to_string(state.seed), false, fontName);
    y += 26.0f;
    drawTableRow(rec, y, "Status", outcomeLabel(state.outcome), true, fontName);
    y += 26.0f;
    drawTableRow(rec, y, "Moves", std::to_string(state.moves), false, fontName);
    y += 26.0f;
    drawTableRow(rec, y, "Score", std::to_string(state.score), true, fontName);
    y += 26.0f;
    drawTableRow(rec, y, "Elapsed Time", formatDuration(elapsedSeconds), false, fontName);
}

void drawStatsTable(VectorRecording& rec, const GameStats& stats,
                    const std::string& fontName) {
    float y = 376.0f;
    drawSectionHeader(rec, y, "CUMULATIVE STATISTICS", fontName);
    y += 24.0f;

    const std::string streaks =
        std::to_string(stats.bestStreak) +
        " (Current Streak: " + std::to_string(stats.currentStreak) + ")";
    const std::string bestMoves =
        stats.bestMoves > 0u ? std::to_string(stats.bestMoves) : "None recorded";

    drawTableRow(rec, y, "Cumulative Wins", std::to_string(stats.won), false, fontName);
    y += 26.0f;
    drawTableRow(rec, y, "Games Played", std::to_string(stats.played), true, fontName);
    y += 26.0f;
    drawTableRow(rec, y, "Win Rate", winRateString(stats), false, fontName);
    y += 26.0f;
    drawTableRow(rec, y, "Best Streak", streaks, true, fontName);
    y += 26.0f;
    drawTableRow(rec, y, "Best Moves", bestMoves, false, fontName);
    y += 26.0f;
    drawTableRow(rec, y, "Best Score", std::to_string(stats.bestScore), true, fontName);
    y += 26.0f;
    drawTableRow(rec, y, "Total Time Played",
                 formatDuration(static_cast<double>(stats.totalSeconds)), false, fontName);
}

void drawFooterBlock(VectorRecording& rec, const std::string& fontName) {
    addLine(rec, kMarginX, 696.0f, kMarginX + kContentW, 696.0f, kBlack, 0.9f);
    addText(rec, kMarginX, 716.0f,
            "Printed from BoringCards 98 (Kuzki.com)",
            9.5f, fontName, kBlack);
    addText(rec, kMarginX, 732.0f,
            "Powered by Nuski - Plain desktop session printout",
            8.5f, fontName, kDarkGray);
}

std::string tryRegisterSansFont(nuski::pdf::PdfDocument& doc,
                                const std::filesystem::path& fontPath) {
    if (fontPath.empty()) return {};
    std::error_code ec;
    if (!std::filesystem::exists(fontPath, ec) || ec) return {};
    std::string fontErr;
    return doc.registerTrueTypeFontFile("Sans", fontPath, &fontErr) ? "Sans" : "";
}

} // namespace

bool exportForm52BPdf(const std::filesystem::path& outPath,
                      const GameState& state,
                      const GameStats& stats,
                      double elapsedSeconds,
                      const std::filesystem::path& fontPath,
                      std::string* error) {
    if (outPath.empty()) {
        if (error) *error = "Output path is empty.";
        return false;
    }

    std::error_code ec;
    const auto parent = outPath.parent_path();
    if (!parent.empty()) {
        std::filesystem::create_directories(parent, ec);
    }

    const GameInfo& info = gameInfo(state.id);
    nuski::pdf::PdfOptions opts{};
    opts.compressStreams = true;
    opts.metadata.title = "BoringCards 98 - Session Summary Report";
    opts.metadata.author = "Kuzki.com";
    opts.metadata.subject = std::string(info.name);
    opts.metadata.creator = "BoringCards 98 (Kuzki.com)";
    opts.metadata.producer = "Nuski PDF 1.4";

    nuski::pdf::PdfDocument doc(opts);
    const std::string fontName = tryRegisterSansFont(doc, fontPath);

    VectorRecording rec;
    rec.width = kPageW;
    rec.height = kPageH;
    rec.background = kPaper;

    drawHeaderBlock(rec, fontName);
    drawSessionTable(rec, state, elapsedSeconds, fontName);
    drawStatsTable(rec, stats, fontName);
    drawFooterBlock(rec, fontName);

    doc.addPage(rec);
    return doc.writeToFile(outPath, error);
}

} // namespace bc98
namespace bc98 {

PrintSheet makeSheet(PrintKind kind, const GameState& state, const Summary& totals,
                     double elapsedSeconds, int year, unsigned month) {
    using std::to_string;
    PrintSheet sheet;
    const auto name=std::string(gameInfo(state.id).name);
    const auto& stats=totals[static_cast<unsigned>(state.id)];
    const auto field=[&sheet](float x,float y,float w,float h,std::string label,
                             float pt=11,bool border=true,bool shade=false) {
        sheet.fields.push_back({x,y,w,h,std::move(label),pt,border,shade});
    };
    const auto line=[&](float y, std::string text,float pt=12) {
        field(33,y,546,pt+7,std::move(text),pt,false);
    };
    sheet.title=std::string(printNames[int(kind)]);
    const auto deal="Deal #"+to_string(state.seed);
    const auto date=localDate();
    auto subject=name+"     /     "+deal+"     /     "+date;
    if (kind==PrintKind::Statistics) subject="Personal records     /     All 40 games     /     "+date;
    if (kind==PrintKind::Rules) subject=name+"     /     Rules of play";
    if (kind==PrintKind::Calendar) {
        constexpr const char* months[]{"January","February","March","April","May","June","July",
                                       "August","September","October","November","December"};
        month=std::clamp(month,1u,12u);
        sheet.title=std::string(months[month-1])+" "+to_string(year);
        subject="Daily deals     /     "+name;
    }
    line(24,"B O R I N G C A R D S    9 8                                     OFFICE COPY     /     FORM 52-"+to_string(1+int(kind)),10);
    line(46,sheet.title,24);
    line(81,subject,13);

    auto record=[](auto n){return n ? std::to_string(n) : "-";};
    auto fastest=[](const GameStats& s){return s.bestTimeMs ? formatDuration(double(s.bestTimeMs)/1000) : "-";};
    switch (kind) {
    case PrintKind::Scorecard: {
        auto row=[&](float y,std::string a,std::string b,std::string c,std::string d) {
            field(33,y,128,37,a,11,true,true);
            field(161,y,145,37,b,13);
            field(306,y,128,37,c,11,true,true);
            field(434,y,145,37,d,13);
        };
        row(122,"Result",resultName(state.outcome),"Elapsed time",formatDuration(elapsedSeconds));
        const bool casino=gameInfo(state.id).category==GameCategory::Casino;
        row(159,"Moves",to_string(state.moves),casino ? "Bankroll":"Score",to_string(casino ? state.bankroll : state.score));
        line(228,"Personal records",15);
        row(260,"Games played",to_string(stats.played),"Games won",to_string(stats.won));
        row(297,"Fastest win",fastest(stats),"Fewest moves",record(stats.bestMoves));
        row(334,"Current streak",to_string(stats.currentStreak),"Longest streak",to_string(stats.bestStreak));
        line(405,"Remarks",15);
        for (int i=0;i<6;++i) field(33,437+34*i,546,34,"");
        line(677,"Player  _____________________________       Verified by  _____________________________",11);
        break;
    }
    case PrintKind::Statistics: {
        auto row=[&](float y,std::array<std::string,8> labels,bool shade) {
            constexpr float widths[]{171,48,42,55,60,55,54,61};
            float x=33;
            for (int i=0;i<8;++i) {
                field(x,y,widths[i],15,labels[i],9.5f,true,shade);
                x+=widths[i];
            }
        };
        row(110,{"Game","Played","Won","Score","Fastest","Moves","Streak","Longest"},true);
        int i=0;
        for (const auto& game:allGames()) {
            const auto& s=totals[static_cast<unsigned>(game.id)];
            row(125+15*i,{std::string(game.name),to_string(s.played),to_string(s.won),
                s.played ? to_string(s.bestScore) : "-",fastest(s),record(s.bestMoves),
                to_string(s.currentStreak),to_string(s.bestStreak)},(i%2)==1);
            ++i;
        }
        break;
    }
    case PrintKind::Rules: {
        const auto manual=gameManual(state.id);
        float y=120;
        auto section=[&](const std::string& heading,const std::string& prose) {
            field(33,y,546,24,heading,12,true,true);
            y+=29;
            std::istringstream words(prose);
            std::string word,buf;
            while (words>>word) {
                if (buf.size()+word.size()>80) {
                    line(y,buf); y+=17;
                    buf.clear();
                }
                if (!buf.empty()) buf+=" ";
                buf+=word;
            }
            if (!buf.empty()) line(y,buf);
            y+=32;
        };
        section("Objective",manual.objective);
        section("Card ranking",manual.cardRanking);
        section("How to play",manual.turnFlow);
        section("Special rules",manual.specialRules);
        section("Controls",manual.controls+"  Use the arrow keys to choose a card or action. Press Enter to select or play. Escape cancels a selection.");
        break;
    }
    case PrintKind::Calendar: {
        using namespace std::chrono;
        auto ym=std::chrono::year(year)/std::chrono::month(month);
        const int first=weekday(sys_days(ym/1)).c_encoding();
        const int days=unsigned((ym/last).day());
        constexpr const char* weekdayNames[]{"Sun","Mon","Tue","Wed","Thu","Fri","Sat"};
        for (int i=0;i<7;++i) field(33+i*78,121,78,25,weekdayNames[i],11,true,true);
        for (int i=0;i<42;++i) {
            const int day=i-first+1;
            const float x=33+78*(i%7),y=146+84*(i/7);
            const bool valid=day>=1 && day<=days;
            field(x,y,78,84,"",11,true,!valid);
            if (!valid) continue;
            field(x+2,y+4,74,21,to_string(day),14,false);
            field(x+2,y+27,74,18,"#"+to_string(dailySeed(state.id,year,month,day)),11,false);
            field(x+7,y+60,11,11,"");
        }
        line(674,"Use F3 to enter a deal number. Check off each day when you finish.",12);
        break;
    }
    case PrintKind::Tournament: {
        line(119,"Location  _____________________________       Organiser  ___________________________",11);
        for (int i=0;i<=12;++i) {
            const float y=161+i*38;
            field(33,y,166,38,i ? to_string(i)+".":"Player",11,true,!i);
            for (int r=0;r<4;++r) field(199+72*r,y,72,38,i ? "":"Round "+to_string(r+1),11,true,!i);
            field(487,y,92,38,i ? "":"Total",11,true,!i);
        }
        line(678,"Winner   _____________________________       Signed  _____________________________",11);
        break;
    }
    }
    field(33,744,546,21,"BoringCards 98     /     Kuzki.com                                                                                     1 of 1",10,true,true);
    return sheet;
}

bool exportSheet(const PrintSheet& sheet,const std::filesystem::path& path,
                 const std::filesystem::path& fontPath,std::string* error) {
    std::error_code ec;
    if (path.has_parent_path()) std::filesystem::create_directories(path.parent_path(),ec);
    if (ec || path.empty()) {
        if (error) *error=ec ? ec.message() : "Empty file name.";
        return false;
    }
    nuski::pdf::PdfOptions opts{};
    opts.compressStreams=true;
    opts.metadata.title="BoringCards 98 - "+sheet.title;
    opts.metadata.author="Kuzki.com";
    nuski::pdf::PdfDocument doc(opts);
    const auto font=tryRegisterSansFont(doc,fontPath);
    VectorRecording rec;
    rec.width=kPageW;
    rec.height=kPageH;
    rec.background=kPaper;
    for (const auto& f:sheet.fields) {
        RectF r{f.x,f.y,f.width,f.height};
        if (f.shaded) addFillRect(rec,r,kShadeLight);
        if (f.border) addStrokeRect(rec,r,kRuleGray,.55f);
        if (!f.text.empty()) addText(rec,f.x+5,f.y+f.height*.5f+f.fontSize*.35f,f.text,f.fontSize,font,kBlack);
    }
    doc.addPage(rec);
    return doc.writeToFile(path,error);
}
} // namespace bc98
