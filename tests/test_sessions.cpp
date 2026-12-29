// SPDX-License-Identifier: GPL-3.0-only
#include "persist/form52b_pdf.h"
#include "render/table_widget.h"
#include <nuski/gfx/font.h>
#include <nuski/ui/ui_context.h>
#include <algorithm>
#include <chrono>
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace {
using namespace bc98;
namespace fs=std::filesystem;
using nuski::window::Key;
int game=-1;
void check(bool ok,const char* what,int line) {
    if (!ok) throw std::runtime_error("game "+std::to_string(game)+", line "+std::to_string(line)+": "+what);
}
#define CHECK(x) check(bool(x),#x,__LINE__)

void compare(const DealRecord& d,const CardEngine& original) {
    CardEngine copy;
    CHECK(d.restore(copy));
    CHECK(copy.journal()==original.journal());
    CHECK(copy.undoDepth()==original.undoDepth());
    CHECK(copy.canRedo()==original.canRedo());
    CHECK(copy.legalMoves()==original.legalMoves());
    CHECK(copy.state().selected==original.state().selected);
    CHECK(copy.state().rng.state==original.state().rng.state);
    CHECK(copy.state().phaseLabel==original.state().phaseLabel);
    CHECK(copy.state().statusNote==original.state().statusNote);
    CHECK(copy.state().scatterX==original.state().scatterX);
}

void sessions(const fs::path& wal) {
    std::array<CardEngine,static_cast<unsigned>(GameId::Count)> engines{};
    Preferences prefs;
    prefs.favorites={GameId::GoFish,GameId::Blackjack};
    prefs.recent={GameId::BigTwo,GameId::CrazyEights,GameId::Pyramid};
    prefs.desktopStyle=DesktopStyle::Solaris;
    prefs.darkMode=true;
    int computerTurns=0;
    {
        ComplianceLedger ledger(wal);
        ledger.savePreferences(prefs);
        for (auto g:allGames()) {
            game=int(g.id);
            auto& engine=engines[game];
            engine.startGame(g.id,518+game);
            std::vector<GameEvent> events;
            for (int i=0;i<12 && engine.state().outcome==GameOutcome::InProgress;++i) {
                if (engine.state().aiTurnPending) {
                    CHECK(engine.stepAi(events));
                    ++computerTurns;
                } else {
                    auto moves=engine.legalMoves();
                    if (moves.empty()) break;
                    CHECK(engine.applyMove(moves[i%moves.size()],events));
                }
                compare(DealRecord::capture(engine,1,false),engine);
            }
            CHECK(engine.canUndo());
            CHECK(engine.undo(events));
            CHECK(engine.redo(events));
            CHECK(engine.undo(events));
            CHECK(engine.state().outcome==GameOutcome::InProgress);
            CHECK(ledger.saveDeal(DealRecord::capture(engine,73.25,false)));
        }
        CHECK(computerTurns>0);
        ledger.checkpoint();
    }
    {
        // A power failure may leave an incomplete record after a good transaction.
        std::ofstream(wal,std::ios::binary|std::ios::app).write("abc",3);
        ComplianceLedger ledger(wal);
        CHECK(ledger.loadPreferences().favorites==prefs.favorites);
        CHECK(ledger.loadPreferences().recent==prefs.recent);
        CHECK(ledger.loadPreferences().desktopStyle==prefs.desktopStyle);
        CHECK(ledger.loadPreferences().darkMode);
        for (auto g:allGames()) {
            game=int(g.id);
            auto d=ledger.unfinished(g.id);
            CHECK(d && d->progressed() && d->elapsedMs==73250 && !d->counted);
            compare(*d,engines[game]);
            CardEngine live;
            live.startGame(GameId::Pyramid,42);
            d->signature^=1;
            CHECK(!d->restore(live));
            CHECK(live.state().id==GameId::Pyramid && live.state().seed==42);
            CHECK(ledger.loadStats(g.id).played==0);
        }
    }
    {
        nuski::store::Store store(wal);
        nuski::store::Transaction tx;
        tx.putJson("unfinished/0",nuski::core::JsonValue::Object{{"version",99}});
        tx.put("tape/unfinished/1","broken");
        store.commit(tx);
    }
    ComplianceLedger ledger(wal);
    for (auto id:{GameId::KlondikeDraw1,GameId::KlondikeDraw3}) {
        CHECK(ledger.hasSlot(id) && !ledger.unfinished(id));
        CHECK(ledger.preserveUnreadable(id) && !ledger.hasSlot(id));
    }
    CHECK(ledger.unfinished(GameId::FreeCell));
    CHECK(ledger.loadPreferences().recent==prefs.recent);
}

void completed(const fs::path& wal) {
    constexpr auto id=GameId::FiftyTwoPickup;
    game=int(id);
    CardEngine e;
    e.startGame(id,456);
    std::vector<GameEvent> events;
    {
        ComplianceLedger ledger(wal);
        for (int i=0;i<52;++i) {
            const auto legal=e.legalMoves();
            CHECK(!legal.empty() && e.applyMove(legal.front(),events));
            if (i==15) {
                CHECK(e.undo(events) && e.redo(events));
                CHECK(ledger.saveDeal(DealRecord::capture(e,15,false)));
            }
        }
        CHECK(e.state().outcome==GameOutcome::Won);
        CHECK(ledger.saveDeal(DealRecord::capture(e,95.375,false)));
        CHECK(!ledger.hasSlot(id));
        // Undo after winning, then redo and close. Count the completed deal once.
        CHECK(e.undo(events) && ledger.saveDeal(DealRecord::capture(e,96,true)));
        CHECK(ledger.unfinished(id)->counted);
        CHECK(e.redo(events) && ledger.saveDeal(DealRecord::capture(e,97,true)));
        CHECK(!ledger.hasSlot(id));
    }
    ComplianceLedger ledger(wal);
    auto stats=ledger.loadStats(id);
    CHECK(stats.played==1 && stats.won==1 && stats.bestStreak==1 && stats.currentStreak==1);
    CHECK(stats.bestMoves==52 && stats.bestTimeMs==95375 && stats.bestScore==520);
    auto rows=ledger.results();
    CHECK(rows.size()==1 && rows[0].turns.empty());
    auto& d=rows[0];
    CHECK(ledger.loadReplay(d));
    CardEngine playback;
    CHECK(d.restore(playback) && playback.journal().size()==54);
    CHECK(playback.state().score==e.state().score);
    CHECK(playback.restore(id,d.seed,std::span<const Turn>(d.turns).first(17)));
    CHECK(playback.state().moves==15 && playback.canRedo());
    CHECK(playback.replayTurn(d.turns[17]) && playback.state().moves==16);
    ledger.recordCompletion(id,false,20,5,16);
    CHECK(ledger.loadStats(id).currentStreak==0 && ledger.loadStats(id).bestMoves==52);
}

void forms(const fs::path& dir) {
    CardEngine e;
    for (const auto& g:allGames()) {
        game=int(g.id);
        e.startGame(g.id,47);
        auto rules=makeSheet(PrintKind::Rules,e.state(),{},0,2024,2);
        for (const auto& f:rules.fields) CHECK(f.y==744 || f.y+f.height<744);
    }
    auto seed=dailySeed(e.state().id,2024,2,29);
    CHECK(seed>=1 && seed<=32000 && seed!=dailySeed(e.state().id,2024,3,1));
    for (int i=0;i<int(printNames.size());++i) {
        auto sheet=makeSheet(PrintKind(i),e.state(),{},61,2024,2);
        if (PrintKind(i)==PrintKind::Calendar) {
            CHECK(std::count_if(sheet.fields.begin(),sheet.fields.end(),[](auto& f){return f.text.starts_with("#");})==29);
            CHECK(std::any_of(sheet.fields.begin(),sheet.fields.end(),[seed](auto& f){return f.text=="#"+std::to_string(seed);}));
        }
        auto path=dir/(sheet.title+".pdf");
        std::string error;
        CHECK(exportSheet(sheet,path,BC98_FALLBACK_FONT,&error));
        std::string header;
        std::ifstream(path)>>header;
        CHECK(header=="%PDF-1.4");
    }
}

void keyboard() {
    auto face=nuski::gfx::FontFace::loadFile(BC98_FALLBACK_FONT);
    CHECK(face);
    nuski::ui::UiContext ctx(std::move(*face));
    for (auto g:allGames()) {
        game=int(g.id);
        CardEngine e;
        e.startGame(g.id,1);
        std::vector<GameEvent> events;
        for (int i=0;i<50 && e.state().aiTurnPending;++i) CHECK(e.stepAi(events));
        CHECK(!e.legalMoves().empty());
        CardTableWidget table;
        table.setEngine(&e);
        table.setReducedMotion(true);
        table.arrange({0,0,1024,666});
        table.syncState({},true);
        auto key=[&](Key k) {
            nuski::window::KeyEvent event{};
            event.key=k; event.pressed=true;
            return table.onKey(event,ctx);
        };
        CHECK(key(Key::Right) && !table.value.empty());
        CHECK(key(Key::End) && key(Key::Home));
        CHECK(key(Key::Escape) && table.value.empty());
        const auto initial=e.journal().size();
        CHECK(key(Key::Home) && key(Key::Return));
        if (e.journal().size()==initial) CHECK(key(Key::Return));
        CHECK(e.journal().size()>initial);
        table.setReadOnly(true);
        CHECK(!key(Key::Home) && !key(Key::Return));
    }
}
} // namespace

int main() {
    const auto path=fs::temp_directory_path()/("bc98-session-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    try {
        fs::create_directories(path);
        sessions(path/"game.wal");
        completed(path/"game.wal");
        forms(path);
        keyboard();
        fs::remove_all(path);
        std::cout<<"All 40 games passed save, restore, replay and keyboard checks.\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr<<e.what()<<"\nTest data at "<<path<<'\n';
        return 1;
    }
}
