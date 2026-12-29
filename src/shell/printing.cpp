// SPDX-License-Identifier: GPL-3.0-only
#include "shell/app_shell.h"
#include "persist/form52b_pdf.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <ctime>

namespace bc98 {
namespace {
using namespace nuski::ui;
using desktop::PushButton;
using nuski::WeakRef;

class LetterPage final : public Widget {
public:
    PrintSheet sheet;
    LetterPage() {
        semanticId="print/page";
        minSize={632,812};
        flexShrink=0;
    }
    nuski::gfx::SizeF measure(float,float) override {return minSize;}
    void paint(Painter& p,UiContext& c) override {
        c.fill(p,bounds,{103,105,107,255});
        const float x=bounds.x+std::floor((bounds.width-612)/2),y=bounds.y+9;
        c.fill(p,{x+3,y+3,612,792},{49,49,49,255});
        c.fill(p,{x,y,612,792},{255,255,255,255});
        for (const auto& f:sheet.fields) {
            RectF box{x+f.x,y+f.y,f.width,f.height};
            if (box.bottom()<clippedBounds.y || box.y>clippedBounds.bottom()) continue;
            if (f.shaded) c.fill(p,box,{238,238,238,255});
            if (f.border) c.outline(p,box,{124,124,124,255},0,1);
            if (!f.text.empty()) c.text(p,inset(box,5,0),f.text,{12,12,12,255},f.fontSize);
        }
    }
};

struct PreviewState {
    PrintKind kind;
    Summary summary{};
    std::chrono::year_month month;
    std::array<WeakRef<PushButton>,printNames.size()> tabs{};
};
} // namespace

void BoringCardsApp::openPrintPreview(int kind) {
    if (!session_ || !overlayRoot_ || bossKeyActive_) return;
    refreshStatusBar();
    auto preview=std::make_shared<PreviewState>();
    preview->kind=static_cast<PrintKind>(std::clamp(kind,0,int(printNames.size())-1));
    if (ledger_) for (auto g:allGames()) preview->summary[int(g.id)]=ledger_->loadStats(g.id);
    const auto now=std::time(nullptr);
    const auto* date=std::localtime(&now);
    if (!date) return;
    preview->month=std::chrono::year(1900+date->tm_year)/std::chrono::month(1+date->tm_mon);
    auto dialog=std::make_unique<desktop::Dialog>("Print Preview",desktop::Icon::Sheet);
    dialog->semanticId="modal/print";
    dialog->preferred={716,950};
    auto& tabs=dialog->body.emplace<FlexBox>(Direction::Row,5);
    tabs.flexShrink=0;
    auto& paper=dialog->body.emplace<desktop::Paper>();
    paper.semanticId="print/paper";
    paper.flexGrow=1;
    paper.horizontalPolicy=ScrollArea::ScrollPolicy::Auto;
    auto& page=paper.emplace<LetterPage>();
    auto& bar=dialog->buttonBar;
    auto& prev=bar.emplace<PushButton>("< Previous");
    auto& next=bar.emplace<PushButton>("Next >");
    prev.semanticId="print/previous";
    next.semanticId="print/next";
    bar.emplace<Widget>().flexGrow=1;
    auto& save=bar.emplace<PushButton>("Save PDF",ButtonVariant::Primary);
    save.semanticId="print/save";
    save.minSize={98,28};
    save.isDefault=true;
    auto& close=bar.emplace<PushButton>("Close");
    close.semanticId="print/close";
    close.minSize={86,28};
    close.keep(close.clicked.connect(WeakRef<ModalDialog>(*dialog),&ModalDialog::reject));

    auto refresh=[this,preview,&paper,&page,&prev,&next] {
        const auto month=preview->month;
        page.sheet=makeSheet(preview->kind,engine_.state(),preview->summary,shiftSeconds_,
                             int(month.year()),unsigned(month.month()));
        page.accessibleName=page.sheet.title;
        prev.visible=next.visible=preview->kind==PrintKind::Calendar;
        for (unsigned i=0;i<preview->tabs.size();++i) {
            preview->tabs[i].invoke([&](PushButton& b) {
                b.states.selected=PrintKind(i)==preview->kind;
                b.variant=b.states.selected ? ButtonVariant::Primary : ButtonVariant::Tonal;
            });
        }
        paper.scrollTo(0);
        paper.scrollToX(0);
        session_->requestFrame();
    };
    for (unsigned i=0;i<printNames.size();++i) {
        auto& b=tabs.emplace<PushButton>(std::string(printNames[i]));
        b.semanticId="print/"+std::string(printNames[i]);
        b.flexGrow=1;
        b.minSize={108,28};
        preview->tabs[i]=WeakRef<PushButton>(b);
        b.keep(b.clicked.connect([refresh,preview,i]{preview->kind=PrintKind(i);refresh();}));
    }
    prev.keep(prev.clicked.connect([preview,refresh]{preview->month-=std::chrono::months(1);refresh();}));
    next.keep(next.clicked.connect([preview,refresh]{preview->month+=std::chrono::months(1);refresh();}));
    save.keep(save.clicked.connect([this,&page,preview] {
        const auto& state=engine_.state();
        auto filename=std::string(printNames[int(preview->kind)])+"_"+std::to_string(int(state.id))+"_";
        if (preview->kind==PrintKind::Calendar)
            filename+=std::to_string(int(preview->month.year()))+"-"+std::to_string(unsigned(preview->month.month()));
        else filename+=std::to_string(state.seed)+"_"+localDate();
        auto path=ComplianceLedger::defaultWalPath().parent_path()/"exports"/(filename+".pdf");
        std::string error;
        if (exportSheet(page.sheet,path,fontPath_,&error)) notice("Saved PDF to\n"+path.string());
        else notice("Unable to save PDF. "+error);
    }));
    refresh();
    overlayRoot_->push(std::move(dialog),session_->context());
    session_->requestFrame();
}
} // namespace bc98
