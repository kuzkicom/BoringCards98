# BoringCards 98

**A thoroughly ordinary desktop card utility — made by [Kuzki.com](https://kuzki.com), powered by Nuski.**

BoringCards 98 is an elaborately plain, authentic Windows 98–style desktop card program built in pure standard C++20 on **Nuski** (zero bundled third-party C/C++ libraries). It showcases Nuski's GPU+CPU SDF rendering (`PrimFlag::Rotated`, `TileRepeat`, `RoundedSprite`), zero-dependency 32-voice `Nuski::audio` mixer, analytical `Spring2D` physics, WAL persistence, vector PDF 1.4 export, and headless layout/accessibility auditing.

## Highlights

- **40 Complete Card Games** across 6 categories:
  - **Patience & Solitaire (14)**: Klondike (Draw 1 & Draw 3), FreeCell (classic Microsoft LCG Deal #1–#32,000+), Spider (1-Suit, 2-Suit, 4-Suit), Yukon, TriPeaks, Pyramid, Golf, Forty Thieves, Canfield, Aces Up, Clock Patience.
  - **Spatial & Floor Recovery (2)**: Memory (Concentration), 52-Card Pickup (52 arbitrarily rotated cards scattered across the table).
  - **Casino & Threshold (4)**: Blackjack (21), Video Poker (Jacks or Better), Baccarat (Punto Banco), War.
  - **Trick-Taking vs. Office Colleagues (4)**: Hearts, Spades, Euchre, Oh Hell (against *Gary in Accounting*, *Brenda in Compliance*, and *Carl in Facilities*).
  - **Rummy, Shedding, Fishing & Pegging (4)**: Gin Rummy (exact bitmask DP deadwood solver), Crazy Eights, Go Fish, Cribbage (with 121-hole pegboard).
  - **World & International Classics (12)**: Durak (Podkidnoy), Preferans (with Bullet/Mountain scoring & Talon), Dou Dizhu (斗地主, 54-card with Small & Big Jokers, Bombs & Rockets), Big Two (鋤大弟), Zheng Shangyou / President (爭上游), Sheng Ji / Tractor (升级), Skat, Belote, Scopa, Briscola, Schnapsen (66), Pinochle.
- **Self-Documenting Interactive Learning (Pure 1998 Chrome)**:
  - Live one-line **Turn Directive** strip tailored to the current game and phase.
  - Subtle Win98 playable-card ticks, `#000080` navy selection frames, 1px dotted legal-destination focus frames, and classic `#FFFFE1` 1px-black-bordered tooltips explaining each valid move.
  - Explained **Hint (`H`)** that wiggles the recommended card, frames source and destination, and states why the move is legal.
  - Collapsible **Rules Manual (`F1`)** documenting Objective, Card Ranking, Turn Flow, Special Rules, and Controls for all 40 games.
- **Generic Card Art, Cheap Backs & Mundane Felt Tables**:
  - **16 Boring Card Backs**: 6 mundane office-object backs (*Manila Folder*, *Drywall Eggshell*, *Beige PC Case 98*, *Yellow Legal Pad*, *DMV Ticket Stub*, *Plain White Back*) plus 10 generic budget playing-card backs (*Budget Blue Plaid*, *Budget Red Plaid*, *Dollar Blue Diamond*, *Dollar Red Diamond*, *Motel Green Lattice*, *Generic Navy Filigree*, *Generic Burgundy Filigree*, *Store-Brand Gray Checker*, *Motel Teal Geometric*, *Budget Brown Herringbone*) rendered from `assets/cards/backs/*.png`.
  - **10 Plain Card Face Styles** (with Small & Big Jokers): *Standard Generic*, *Plain Text Memo*, *Accounting Ledger*, *Monochrome Photocopy*, *Newsprint Dither*, *Budget Motel Cream*, *3x5 Index Card*, *Archival Negative*, *Four-Color Utility*, and *Large-Print Deck* — compositing traditional suit pips (`assets/cards/suits/*.png`) and double-headed Jack/Queen/King, Ace of Spades, and Joker illustrations (`assets/cards/courts/*.png`).
  - **14 Seamless Periodic Boring Felt Tables**: Regulation Felt `#005832`, Cubicle Partition Gray, DMV Waiting Linoleum, Conference Laminate, Municipal Concrete, 1998 Desktop Teal, Office Carpet Tile, Cafeteria Tray Beige, Folding Table Steel, Tax Audit Blotter, Empty Cork Board, Faded Manila Mat, Drafting Vellum, Drywall Primer Gray.
- **21 Original 48 kHz Stereo Boring Audio Clips** (`assets/audio/*.wav`) mixed in real time via `Nuski::audio`:
  - **16 Card & Office Foley Clips**: card slide, deal flick, flip, snap, foundation chime, shuffle riffle, gentle illegal-move thud, hint beep, victory fanfare, waterfall bounce, subtle mouse click, boss-key mute, peg click, chair squeak, stapler, and paper rustle.
  - **6 Toggleable & Simultaneously Layerable Office Ambience Tracks** (under `Audio` menu & `Ctrl+K` Command Palette): *Quiet HVAC Room Tone*, *Fluorescent Tube Buzz*, *Office Fly*, *Mosquito*, *Water Cooler Chiller* (cycling on, humming, and clicking off), and *Distant Call Center*.
- **Tactile Polish + Practical 1998 Features**:
  - Analytical `Spring2D` card motion, hover lift, velocity-coupled drag tilt, rotated Gaussian SDF shadows, 3D cosine card flips, damped illegal-move wiggle, and classic Solitaire-98 bouncing victory waterfall with an authentic Windows 98 `Deal completed.` modal dialog.
  - **Boss Key (`Ctrl+Shift+B` or `Pause`)**: Instant swap to *VisiLedger 98 — Q4 Regional Stationery & Binder Reconciliation* with instant audio mute.
  - **Durable WAL Ledger** (`Nuski::store`) & plain black-and-white **Session Summary Report PDF 1.4 Export** (`Nuski::pdf`, `Reports -> Save Report (PDF)`).
  - **About Dialog (`Help -> About BoringCards 98...` or `--about`)**: Credits **Kuzki.com** as maker and **Nuski** as the runtime framework.
  - **Command Palette (`Ctrl+K`)**, **Live F12 DevTools Inspector** (`Nuski::devtools`), and full headless `--headless-audit` / `--agent-stdio` automation (`Nuski::agent`).

## Build & Run

```sh
cmake -S . -B build/release -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build/release --parallel
ctest --test-dir build/release --output-on-failure

# Launch interactive desktop utility
./build/release/boringcards98

# Headless audit, gallery export, About preview, or Session Summary PDF export
./build/release/boringcards98 --headless-audit
./build/release/boringcards98 --about
./build/release/boringcards98 --showcase-gallery ./out-gallery
./build/release/boringcards98 --export-pdf ./session_summary.pdf
```

## License

Licensed under `GPL-3.0-only` (matching the open-source track of Nuski).
