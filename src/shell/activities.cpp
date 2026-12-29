// SPDX-License-Identifier: GPL-3.0-only
#include "shell/app_shell.h"
#include "render/print_cache.h"

#include <nuski/core/event_loop.h>
#include <nuski/ui/data_views.h>
#include <nuski/ui/desktop_controls.h>
#include <cctype>
#include <nuski/ui/text_controls.h>

#include <algorithm>
#include <cmath>
#include <ctime>
#include <iomanip>
#include <sstream>

namespace bc98 {
namespace {
using namespace nuski::ui;
using nuski::WeakRef;
using desktop::PushButton;
using desktop::Dialog;
using desktop::Heading;

std::string durationText(std::int64_t ms) {
    std::ostringstream s;
    s << std::setfill('0') << std::setw(2) << ms/60000 << ':' << std::setw(2) << (ms/1000)%60;
    return s.str();
}

PushButton& action(FlexBox& row, std::string id, std::string label, std::function<void()> fn,
                   bool primary=false, float w=84) {
    auto& b=row.emplace<PushButton>(std::move(label),primary ? ButtonVariant::Primary : ButtonVariant::Tonal);
    b.semanticId=id;
    b.minSize={w,28};
    b.isDefault=primary;
    b.keep(b.clicked.connect(std::move(fn)));
    return b;
}

void closeButton(Dialog& dlg) {
    action(dlg.buttonBar,dlg.semanticId+"/done","Close",[ref=WeakRef<Dialog>(dlg)]{
        ref.invoke([](Dialog& d) { d.reject(); });
    });
}

// A reduced view of the saved piles. Reconstruct only on first visible paint.
// Use the normal card printer and respect face-down cards even in previews.
class SavedRow final : public Button {
public:
    SavedRow(DealRecord record, const Preferences& prefs)
        : Button(std::string(gameInfo(record.game).name)), record_(std::move(record)), prefs_(prefs) {
        semanticId="picker/resume_"+std::to_string(int(record_.game));
        value="Deal #"+std::to_string(record_.seed)+"    "+std::to_string(record_.moves)+(record_.moves==1 ? " move    ":" moves    ")+
              durationText(record_.elapsedMs);
        minSize={300,102};
        flexShrink=0;
    }
    nuski::gfx::SizeF measure(float,float) override { return minSize; }
    void paint(Painter& p,UiContext& c) override {
        if (clippedBounds.empty()) return;
        if (!tried_) {
            tried_=true;
            CardEngine copy;
            if (record_.restore(copy)) view_=copy.state();
        }
        const auto bg=states.pressed ? c.theme.surfacePressed : hovered ? c.theme.surfaceHover : c.theme.surfaceSunken;
        c.fill(p,bounds,bg);
        const auto bx=bounds.x, by=bounds.y;
        const RectF tray{bx+9,by+7,152,88};
        const auto [r,g,b]=feltSwatch(prefs_.feltStyle);
        const auto tint=desktop::feltTint(c,prefs_.feltStyle);
        c.fill(p,tray,{std::uint8_t(r*tint.r/255),std::uint8_t(g*tint.g/255),std::uint8_t(b*tint.b/255),255});
        desktop::bevel(p,c,tray,true);
        if (view_) {
            p.pushClip(c.physical(inset(tray,2,2)));
            p.setSpriteAtlas(&c.sprites.atlas);
            for (const auto& pile : view_->piles) {
                float x=tray.x+4+pile.normX*130, y=tray.y+4+pile.normY*59;
                const float rows=std::max(1.f,float(pile.cards.size())-1);
                const auto down=pile.fan==PileFan::Down || pile.fan==PileFan::FanVertical;
                for (auto card : pile.cards) {
                    if (pile.role==PileRole::ScatterFloor) {
                        x=tray.x+5+view_->scatterX[card.uid()]*128;
                        y=tray.y+4+view_->scatterY[card.uid()]*58;
                    }
                    auto region=cardSprite(c,card.faceUp()?card:Card{},prefs_.faceStyle,prefs_.backStyle,
                                           std::round(13*c.scale),std::round(18*c.scale));
                    if (region) p.drawSprite(c.physical({x,y,13,18}),*region,{255,255,255,255},nuski::gfx::Bilinear);
                    if (down) y+=std::min(3.f,(tray.bottom()-y-20)/rows);
                    if (pile.fan==PileFan::Right || pile.fan==PileFan::FanHorizontal) x+=std::min(6.f,(tray.right()-x-16)/rows);
                }
            }
            p.popClip();
        }
        c.text(p,{bx+178,by+10,bounds.width-200,24},accessibleName,c.theme.accent,15,false,true,700);
        c.text(p,{bx+178,by+38,bounds.width-200,22},value,c.theme.text,13);
        c.text(p,{bx+178,by+62,bounds.width-200,22},view_ ? "Last played  "+localDate(record_.updated) :
               "Unable to reopen this deal",c.theme.textMuted,13);
        if (bounds.width>620)
            c.text(p,{bounds.right()-111,by+36,92,28},"Resume  >",c.theme.accent,13,true,true,700);
        c.fill(p,{bx+8,bounds.bottom()-1,bounds.width-16,1},c.theme.divider);
    }
private:
    DealRecord record_;
    const Preferences& prefs_;
    bool tried_{};
    std::optional<GameState> view_;
};

} // namespace

void BoringCardsApp::notice(std::string message) {
    if (!session_ || !overlayRoot_) return;
    sound_->playNotice();
    auto dlg=std::make_unique<Dialog>("BoringCards 98",desktop::Icon::Info);
    dlg->semanticId="modal/notice";
    dlg->preferred={480,178};
    dlg->body.emplace<Label>(std::move(message),13).wordWrap=true;
    closeButton(*dlg);
    overlayRoot_->push(std::move(dlg),session_->context());
    session_->requestFrame();
}

void BoringCardsApp::saveCurrent(bool force) {
    if (!tableReady_ || (!force && savedTurns_==engine_.journal().size())) return;
    if (force && clockRunning_) refreshStatusBar();
    const auto& state=engine_.state();
    savedTurns_=engine_.journal().size();
    auto record=DealRecord::capture(engine_,shiftSeconds_,recordedThisDeal_);
    auto& slot=slots_[static_cast<unsigned>(state.id)];
    if (state.outcome==GameOutcome::InProgress) slot=record;
    else {
        slot.reset();
        if (!recordedThisDeal_ && !ledger_) sessionResults_.insert(sessionResults_.begin(),record);
    }
    // Headless tables keep the same behavior in memory. They never open a personal store.
    if (ledger_ && !ledger_->saveDeal(record)) {
        if (!writeWarning_) {
            writeWarning_=true;
            notice("Unable to save progress to disk. You can continue playing in this window.");
        }
        return;
    }
    if (state.outcome!=GameOutcome::InProgress) recordedThisDeal_=true;
}

void BoringCardsApp::requestDeal(GameId id, std::uint32_t seed, bool resume) {
    if (id>=GameId::Count || bossKeyActive_) return;
    auto& slot=slots_[static_cast<unsigned>(id)];
    if (resume && slot) {
        if (tableReady_ && engine_.state().id==id) return;
        CardEngine next;
        if (slot->restore(next)) {
            saveCurrent(true);
            engine_=std::move(next);
            shiftSeconds_=double(slot->elapsedMs)/1000;
            recordedThisDeal_=slot->counted;
            activateTable(true);
            return;
        }
        if (tableReady_) {
            notice("This saved deal could not be restored. Your current table is unchanged.");
            return;
        }
        if (ledger_) ledger_->preserveUnreadable(id);
        slot.reset();
        writeWarning_=true;
    }
    if (!slot || !slot->progressed()) {
        startProcedure(id,seed);
        return;
    }
    auto dlg=std::make_unique<Dialog>("Replace Unfinished Game?",desktop::Icon::Cards);
    dlg->semanticId="modal/replace";
    dlg->preferred={495,181};
    dlg->body.emplace<Heading>(std::string(gameInfo(id).name)+"     /     Deal #"+std::to_string(slot->seed));
    dlg->body.emplace<Label>("Dealing again will discard your saved hand and its undo history.",13).wordWrap=true;
    const auto ref=WeakRef<Dialog>(*dlg);
    auto& cancel=action(dlg->buttonBar,"replace/cancel","Cancel",[ref]{ ref.invoke([](Dialog& d){d.reject();}); });
    dlg->initialFocus=WeakRef<Widget>(cancel);
    action(dlg->buttonBar,"replace/confirm","Replace Deal",[this,ref,id,seed]{
        ref.invoke([](Dialog& d){ d.accept(); });
        startProcedure(id,seed);
    },true,116);
    overlayRoot_->push(std::move(dlg),session_->context());
    session_->requestFrame();
}

void BoringCardsApp::populateUnfinished(desktop::Paper& page,Dialog& dlg) {
    auto& list=page.emplace<FlexBox>(Direction::Column,0,4);
    std::vector<const DealRecord*> order;
    for (const auto& slot : slots_) if (slot && slot->progressed()) order.push_back(&*slot);
    std::stable_sort(order.begin(),order.end(),[](auto* a,auto* b) {return a->updated>b->updated;});
    if (order.empty()) {
        list.insets={18,18,18,18};
        list.emplace<Heading>("No unfinished games",true);
        list.emplace<Label>("Play a hand, then switch games or close the window. Your progress will appear here.",13).wordWrap=true;
    }
    for (const auto* slot : order) {
        auto& row=list.emplace<SavedRow>(*slot,prefs_);
        row.keep(row.clicked.connect([this,ref=WeakRef<Dialog>(dlg),id=slot->game] {
            ref.invoke([](Dialog& d){ d.accept(); });
            requestDeal(id,1,true);
        }));
    }
}

void BoringCardsApp::toggleFavorite() {
    auto id=engine_.state().id;
    bool pin=std::erase(prefs_.favorites,id)==0;
    if (pin) prefs_.favorites.push_back(id);
    actions_.setChecked("game.favorite",pin);
    if (ledger_) ledger_->savePreferences(prefs_);
    sound_->playUiClick();
}

void BoringCardsApp::dailyDeal() {
    const auto now=std::time(nullptr);
    const auto* local=std::localtime(&now);
    if (!local) return;
    const auto id=engine_.state().id;
    const auto seed=dailySeed(id,local->tm_year+1900,local->tm_mon+1,local->tm_mday);
    requestDeal(id,seed,false);
}
} // namespace bc98
namespace bc98 {
namespace {
std::string folded(std::string s) {
    for (char& ch:s) ch=static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    return s;
}

struct Results {
    std::vector<DealRecord> records;
    std::vector<std::size_t> shown;
};

struct Playback {
    CardEngine engine;
    DealRecord record;
    std::size_t step{};
    bool playing{};

    bool seek(std::size_t pos) {
        bool ok=true;
        if (pos<step) {
            ok=engine.restore(record.game,record.seed,std::span<const Turn>(record.turns).first(pos));
        } else {
            for (auto i=step;i<pos && ok;++i) ok=engine.replayTurn(record.turns[i]);
        }
        if (ok) step=pos;
        if (!ok || pos==record.turns.size()) playing=false;
        return ok;
    }

    std::string caption() const {
        std::string turn="Opening deal";
        if (step) {
            switch(record.turns[step-1].kind) {
                case Turn::Kind::Play: turn="Player"; break;
                case Turn::Kind::Computer: turn="Computer"; break;
                case Turn::Kind::Complete: turn="Auto-complete"; break;
                case Turn::Kind::Undo: turn="Undo"; break;
                case Turn::Kind::Redo: turn="Redo"; break;
            }
        }
        return "Step "+std::to_string(step)+" of "+std::to_string(record.turns.size())+
               "     /     "+turn+"     /     Moves  "+std::to_string(engine.state().moves)+
               "     /     Score  "+std::to_string(engine.state().score);
    }
};
} // namespace

void BoringCardsApp::openResults() {
    if (!session_ || !overlayRoot_ || bossKeyActive_) return;
    auto dialog=std::make_unique<Dialog>("Results and Replays",desktop::Icon::Chart);
    dialog->semanticId="modal/results";
    dialog->preferred={910,568};
    dialog->body.flexGrow=1;
    auto results=std::make_shared<Results>();
    results->records=ledger_ ? ledger_->results() : sessionResults_;
    auto& search=dialog->body.emplace<LineEdit>();
    search.semanticId="results/filter";
    search.accessibleName="Find a result";
    search.placeholder="Search by game, deal number, date or result";
    search.clearable=true;
    search.compact=true;
    dialog->initialFocus=WeakRef<Widget>(search);
    auto& table=dialog->body.emplace<TableView>();
    table.semanticId="results/table";
    table.flexGrow=1;
    table.preferred={720,370};
    table.setHeaderHeight(28);
    table.setRowHeight(25);
    table.setColumns({{"date","Date",110,90,false},{"game","Game",230,128,false},
                      {"deal","Deal",94,64,false},{"result","Result",98,64,false},
                      {"moves","Moves",82,55,false},{"score","Score",85,55,false},
                      {"time","Time",94,68,false}});
    auto& note=dialog->body.emplace<Label>("",13);
    const auto replay=[this,results](std::size_t row) {
        if (row<results->shown.size()) openReplay(results->records[results->shown[row]]);
    };
    table.keep(table.rowActivated.connect(replay));
    auto& play=action(dialog->buttonBar,"results/replay","Replay...",[&table,replay]{ replay(table.selectedRow()); },true,104);
    closeButton(*dialog);
    auto filter=[results,&table,&note,&play](std::string query) {
        query=folded(std::move(query));
        std::vector<std::vector<std::string>> rows;
        results->shown.clear();
        for (std::size_t i=0;i<results->records.size();++i) {
            const auto& d=results->records[i];
            auto name=std::string(gameInfo(d.game).name);
            auto date=localDate(d.updated);
            auto number="#"+std::to_string(d.seed);
            auto result=resultName(d.outcome);
            if (!query.empty() && folded(name+" "+date+" "+number+" "+result).find(query)==std::string::npos) continue;
            rows.push_back({date,name,number,result,std::to_string(d.moves),std::to_string(d.score),durationText(d.elapsedMs)});
            results->shown.push_back(i);
        }
        table.setRows(std::move(rows));
        play.states.enabled=!results->shown.empty();
        if (!results->shown.empty()) table.selectRow(0);
        note.accessibleName=results->records.empty() ? "Finish a game to record your first result." :
            results->shown.empty() ? "No matching results." : std::to_string(results->shown.size())+
            " recorded     /     Double-click a result to review the deal.";
        note.requestFrame();
    };
    search.keep(search.changed.connect(filter));
    filter("");
    overlayRoot_->push(std::move(dialog),session_->context());
    session_->requestFrame();
}

void BoringCardsApp::openReplay(DealRecord record) {
    auto player=std::make_shared<Playback>();
    if ((ledger_ && !ledger_->loadReplay(record)) || !record.restore(player->engine)) {
        notice("The recorded moves could not be verified. Your current table is unchanged.");
        return;
    }
    player->engine.startGame(record.game,record.seed);
    player->record=std::move(record);
    const auto& d=player->record;
    auto dialog=std::make_unique<Dialog>("Replay   /   "+std::string(gameInfo(d.game).name)+
                        "    #"+std::to_string(d.seed)+"    /    "+resultName(d.outcome)+"    "+durationText(d.elapsedMs),
                        desktop::Icon::Cards);
    dialog->semanticId="modal/replay";
    dialog->preferred={1110,730};
    auto& table=dialog->body.emplace<CardTableWidget>();
    table.semanticId="replay/table";
    table.setReadOnly(true);
    table.setEngine(&player->engine);
    table.setStyles(prefs_.backStyle,prefs_.faceStyle,prefs_.feltStyle);
    table.setReducedMotion(true);
    table.syncState({},true);
    auto& row=dialog->body.emplace<FlexBox>(Direction::Row,12);
    auto& caption=row.emplace<Heading>(player->caption());
    caption.minSize={405,22};
    auto& progress=row.emplace<ProgressBar>();
    progress.flexGrow=1;
    progress.reducedMotion=true;
    auto& bar=dialog->buttonBar;
    auto& first=bar.emplace<PushButton>("First");
    auto& prev=bar.emplace<PushButton>("Previous");
    auto& play=bar.emplace<PushButton>("Play",ButtonVariant::Primary);
    auto& next=bar.emplace<PushButton>("Next");
    auto& last=bar.emplace<PushButton>("Last");
    dialog->initialFocus=WeakRef<Widget>(play);
    auto update=[this,player,&table,&caption,&progress,&first,&prev,&play,&next,&last](std::size_t position) {
        const auto total=player->record.turns.size();
        if (!player->seek(std::min(position,total))) {
            notice("Replay stopped. This step is no longer available.");
            return;
        }
        caption.accessibleName=player->caption();
        progress.setProgress(total ? float(player->step)/float(total) : 0);
        first.states.enabled=prev.states.enabled=player->step!=0;
        next.states.enabled=last.states.enabled=player->step!=total;
        play.accessibleName=player->playing ? "Pause" : "Play";
        table.syncState({},true);
        session_->requestFrame();
    };
    auto bind=[player,update](PushButton& b,std::string id,int delta) {
        b.minSize={80,28};
        b.semanticId="replay/"+id;
        b.keep(b.clicked.connect([player,update,delta] {
            auto pos=player->step;
            player->playing=delta==0 && !player->playing;
            if (delta==-2 || (player->playing && pos==player->record.turns.size())) pos=0;
            if (delta==-1 && pos) --pos;
            if (delta==1) ++pos;
            if (delta==2) pos=player->record.turns.size();
            update(pos);
        }));
    };
    bind(first,"first",-2); bind(prev,"previous",-1); bind(play,"play",0);
    bind(next,"next",1); bind(last,"last",2);
    bar.emplace<Widget>().flexGrow=1;
    closeButton(*dialog);
    update(0);
    if (auto* loop=session_->context().loop) {
        auto timer=loop->addTimer(650,true,[player,update,ref=WeakRef<Dialog>(*dialog)] {
            if (player->playing) ref.invoke([&](Dialog&){ update(player->step+1); });
        });
        dialog->keep(dialog->finished.connect([loop,timer](bool){loop->cancelTimer(timer);}));
    }
    overlayRoot_->push(std::move(dialog),session_->context());
    session_->requestFrame();
}
} // namespace bc98
namespace bc98 {
void BoringCardsApp::openPreferences() {
    if (!session_ || !overlayRoot_ || bossKeyActive_) return;
    auto dialog=std::make_unique<Dialog>("Preferences",desktop::Icon::Monitor);
    dialog->semanticId="modal/preferences";
    dialog->preferred={812,546};
    auto draft=std::make_shared<Preferences>(prefs_);
    auto& columns=dialog->body.emplace<FlexBox>(Direction::Row,16);
    columns.flexGrow=1;
    auto& looks=columns.emplace<FlexBox>(Direction::Column,6);
    looks.preferred={222,408};
    looks.flexShrink=0;
    looks.emplace<Heading>("Desktop",true);
    auto& paper=looks.emplace<desktop::Paper>();
    paper.flexGrow=1;
    auto& list=paper.emplace<FlexBox>(Direction::Column,0,4);
    auto& dark=looks.emplace<CheckBox>("Dark mode",draft->darkMode);
    dark.semanticId="preferences/dark";
    auto& match=looks.emplace<CheckBox>("Match back and table",draft->matchDesktop);
    match.semanticId="preferences/match";
    auto& settings=columns.emplace<FlexBox>(Direction::Column,6);
    settings.flexGrow=1;
    settings.emplace<Heading>("Card table",true);
    desktop::addSample(settings,*draft);
    auto& options=settings.emplace<FlexBox>(Direction::Row,16);
    auto& guide=options.emplace<CheckBox>("Guided hints",draft->guidedMode);
    auto& motion=options.emplace<CheckBox>("Reduced motion",draft->reducedMotion);
    guide.semanticId="preferences/guided";
    motion.semanticId="preferences/reduced";
    settings.emplace<Heading>("Sound",true);
    auto previewSound=[this,draft] {
        sound_->setMuted(draft->muted);
        sound_->setMasterVolume(draft->masterVolume);
        sound_->setSfxVolume(draft->sfxVolume);
        sound_->setAmbienceVolume(draft->ambienceVolume);
        sound_->setAmbienceMask(draft->ambienceMask);
    };
    auto slider=[&](std::string name,std::string id,float Preferences::*member) -> Slider& {
        auto& row=settings.emplace<FlexBox>(Direction::Row,10);
        row.emplace<Label>(name,13).minSize={85,24};
        auto& control=row.emplace<Slider>(0.f,std::max(1.f,(*draft).*member),(*draft).*member,.05f);
        control.semanticId="preferences/"+id;
        control.accessibleName=name;
        control.flexGrow=1;
        auto& amount=row.emplace<Label>("",13);
        amount.minSize={44,24};
        auto change=[draft,member,&amount,previewSound](float v) {
            (*draft).*member=v;
            amount.accessibleName=std::to_string(std::lround(v*100))+"%";
            amount.requestFrame();
            previewSound();
        };
        control.keep(control.valueChanged.connect(change));
        change(control.value());
        return control;
    };
    auto& master=slider("Master","master",&Preferences::masterVolume);
    auto& effects=slider("Effects","effects",&Preferences::sfxVolume);
    auto& ambience=slider("Ambience","ambience",&Preferences::ambienceVolume);
    auto& audio=settings.emplace<FlexBox>(Direction::Row,12);
    auto& mute=audio.emplace<CheckBox>("Mute all sound",draft->muted);
    mute.semanticId="preferences/mute";
    audio.emplace<Widget>().flexGrow=1;
    action(audio,"preferences/test","Test Sound",[this]{sound_->playNotice();},false,105);

    using Choices=std::array<WeakRef<desktop::Choice>,desktops.size()>;
    auto choices=std::make_shared<Choices>();
    auto refresh=[this,draft,choices] {
        previewDesktop(draft->desktopStyle,draft->backStyle,draft->feltStyle,draft->darkMode);
        table_->setStyles(draft->backStyle,draft->faceStyle,draft->feltStyle);
        for (const auto& look:desktops) {
            (*choices)[int(look.style)].invoke([&](desktop::Choice& b) {
                b.states.selected=draft->desktopStyle==look.style;
                b.variant=b.states.selected ? ButtonVariant::Primary : ButtonVariant::Tonal;
                b.requestFrame();
            });
        }
    };
    auto choose=[this,draft,refresh](DesktopStyle style) {
        const auto& look=desktopInfo(style);
        draft->desktopStyle=style;
        draft->backStyle=draft->matchDesktop ? look.back : prefs_.backStyle;
        draft->feltStyle=draft->matchDesktop ? look.felt : prefs_.feltStyle;
        refresh();
        sound_->playUiClick();
    };
    for (const auto& look:desktops) {
        const bool selected=draft->desktopStyle==look.style;
        auto& b=list.emplace<desktop::Choice>(std::string(look.name),selected,'T',std::uint8_t(look.felt));
        b.minSize={176,27};
        b.semanticId="preferences/"+std::string(look.code);
        (*choices)[int(look.style)]=WeakRef<desktop::Choice>(b);
        if (selected) paper.initialSelection=dialog->initialFocus=WeakRef<Widget>(b);
        b.keep(b.clicked.connect([choose,style=look.style]{choose(style);}));
    }
    dark.keep(dark.toggled.connect([draft,refresh](bool on){draft->darkMode=on;refresh();}));
    match.keep(match.toggled.connect([draft,choose](bool on){draft->matchDesktop=on;choose(draft->desktopStyle);}));
    guide.keep(guide.toggled.connect([draft](bool on){draft->guidedMode=on;}));
    motion.keep(motion.toggled.connect([draft](bool on){draft->reducedMotion=on;}));
    mute.keep(mute.toggled.connect([draft,previewSound](bool on){draft->muted=on;previewSound();}));

    auto& bar=dialog->buttonBar;
    action(bar,"preferences/reset","Restore Defaults",
        [draft,refresh,previewSound,&guide,&motion,&match,&dark,&mute,&master,&effects,&ambience] {
            Preferences defaults;
            defaults.lastGame=draft->lastGame;
            defaults.favorites=draft->favorites;
            defaults.recent=draft->recent;
            *draft=std::move(defaults);
            guide.states.checked=draft->guidedMode;
            motion.states.checked=draft->reducedMotion;
            match.states.checked=draft->matchDesktop;
            dark.states.checked=draft->darkMode;
            mute.states.checked=draft->muted;
            master.setValue(draft->masterVolume);
            effects.setValue(draft->sfxVolume);
            ambience.setValue(draft->ambienceVolume);
            previewSound();
            refresh();
        },false,137);
    bar.emplace<Widget>().flexGrow=1;
    auto ref=WeakRef<Dialog>(*dialog);
    action(bar,"preferences/cancel","Cancel",[ref]{ref.invoke([](Dialog& d){d.reject();});});
    action(bar,"preferences/ok","OK",[ref]{ref.invoke([](Dialog& d){d.accept();});},true);
    dialog->keep(dialog->finished.connect([this,draft,previewSound](bool commit) {
        if (!commit) {
            *draft=prefs_;
            previewSound();
            previewDesktop(prefs_.desktopStyle,prefs_.backStyle,prefs_.feltStyle,prefs_.darkMode);
            return;
        }
        prefs_=*draft;
        table_->setReducedMotion(prefs_.reducedMotion);
        table_->setGuidedMode(prefs_.guidedMode);
        actions_.setChecked("audio.mute",prefs_.muted);
        for (int i=0;i<int(AmbienceTrack::Count);++i)
            actions_.setChecked("audio.ambience."+std::to_string(i),(prefs_.ambienceMask & (1u<<i))!=0);
        actions_.setChecked("view.guided",prefs_.guidedMode);
        actions_.setChecked("view.reduced_motion",prefs_.reducedMotion);
        actions_.setChecked("desktop.match",prefs_.matchDesktop);
        actions_.setChecked("desktop.dark",prefs_.darkMode);
        for (const auto& look:desktops)
            actions_.setChecked("desktop."+std::string(look.code),look.style==prefs_.desktopStyle);
        applyCursorStyle(prefs_.cursorStyle);
        applyVisualStyles(prefs_.backStyle,prefs_.faceStyle,prefs_.feltStyle);
    }));
    overlayRoot_->push(std::move(dialog),session_->context());
    session_->requestFrame();
}
} // namespace bc98
