# BoringCards 98

**Standardized Card Arrangement & Tabulation Utility — Revision 98.4 (ISO-9001 Compliant)**

An elaborately, deadpan, hyper-polished 1998 office-utility card program built in pure standard C++20 on **Nuski** (zero bundled third-party C/C++ libraries), designed to showcase and advance Nuski's GPU+CPU SDF rendering, zero-dependency audio engine, analytical spring physics, WAL persistence, vector PDF export, and headless agent auditing.

## Highlights

- **40 Complete Card Procedures** across 6 categories:
  - **Patience & Solitaire (14)**: Klondike (Draw 1 & Draw 3), FreeCell (classic Microsoft LCG Deal #1–#32,000+), Spider (1-Suit, 2-Suit, 4-Suit), Yukon, TriPeaks, Pyramid, Golf, Forty Thieves, Canfield, Aces Up, Clock Patience.
  - **Spatial & Floor Recovery (2)**: Memory (Concentration), 52-Card Pickup (52 arbitrarily rotated cards scattered on the felt).
  - **Casino & Threshold (4)**: Blackjack (21), Video Poker (Jacks or Better), Baccarat (Punto Banco), War.
  - **Trick-Taking vs. Office Colleagues (4)**: Hearts, Spades, Euchre, Oh Hell (against *Gary in Accounting*, *Brenda in Compliance*, and *Carl in Facilities*).
  - **Rummy, Shedding, Fishing & Pegging (4)**: Gin Rummy (exact bitmask DP deadwood solver), Crazy Eights, Go Fish, Cribbage (with 121-hole bakelite pegboard).
  - **World & International Classics (12)**: Durak (Podkidnoy), Preferans (with Bullet/Mountain scoring & Talon), Dou Dizhu (斗地主, 54-card with Small & Big Jokers, Bombs & Rockets), Big Two (鋤大弟), Zheng Shangyou / President (爭上游), Sheng Ji / Tractor (升级), Skat, Belote, Scopa, Briscola, Schnapsen (66), Pinochle.
- **Self-Documenting Interactive Learning**:
  - Live one-line **SOP Directive** coaching strip tailored to every turn and phase.
  - Contextual **Playable Card Highlighting** and hover/drag **Legal Destination** dashed frames with plain-English `"Why"` tooltips.
  - Explained **Supervisor Hint** (`H`) that wiggles the recommended card, highlights source/destination, and explains the rule rationale.
  - Collapsible **SOP Manual Drawer** (`F1`) covering Objective, Card Ranking, Turn Flow, Special Rules, and Controls for all 40 procedures.
- **Elaborately Boring Customization (100% Procedural 2x High-DPI RGBA8)**:
  - **16 Boring Card Backs**: Manila Folder Tab, 5mm Graph Paper, ISO 216 Plain Gray, Tax Form 1040-EZ, Drywall Eggshell, Drop Ceiling Tile, Beige PC Case 98, Chain-Link Mesh, Inventory Barcode, Yellow Legal Pad, Green-Bar Tractor Paper, Corrugated Box, DMV Ticket Stub, Cubicle Tweed, Plain Arial `"CARD BACK"`, Spreadsheet A1:D12 (`#N/A`).
  - **10 Boring Card Face Styles** (with Small & Big Jokers): Standard 1998 Utility, Plain Text Memo, Accounting Ledger, Office Photocopy, Dot-Matrix Printout, ISO-7010 Technical, 3x5 Index Card, DMV Microfiche, Four-Color Binder, Large-Print Audit.
  - **14 Seamless Periodic Boring Felt Tables**: Regulation Felt `#005832`, Cubicle Partition Gray, DMV Waiting Linoleum, Conference Laminate, Municipal Concrete, 1998 Desktop Teal, Office Carpet Tile, Cafeteria Tray Beige, Folding Table Steel, Tax Audit Blotter, Empty Cork Board, Faded Manila Mat, Drafting Vellum, Drywall Primer Gray.
- **16 Original 48 kHz Stereo Boring Office/Card Foley Clips** (`assets/audio/*.wav`) mixed in real time via `Nuski::audio` with stereo panning, subtle pitch variation, combo chimes, cascade bounce throttling, and optional fluorescent-hum Office Ambience.
- **AAA Tactile Polish + Deadpan Utility Features**:
  - Analytical `Spring2D` card motion, hover lift, velocity-coupled drag tilt, rotated Gaussian SDF shadows, 3D cosine card flips, damped illegal-move wiggle, and classic Solitaire-98 bouncing victory cascade + angled `FORM 52-B` rubber stamp.
  - **Boss Key (`Ctrl+Shift+B` or `Pause`)**: Instant swap to *VisiLedger 98 — Q4 Regional Stationery & Binder Reconciliation* with instant audio mute.
  - **Durable WAL Compliance Ledger** (`Nuski::store`) & **Form 52-B Vector PDF 1.4 Certificate Export** (`Nuski::pdf`).
  - **Command Palette (`Ctrl+K`)**, **Live F12 DevTools Inspector** (`Nuski::devtools`), and full headless `--headless-audit` / `--agent-stdio` automation (`Nuski::agent`).

## Build & Run

```sh
cmake -S . -B build/release -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build/release --parallel
ctest --test-dir build/release --output-on-failure

# Launch interactive desktop utility
./build/release/boringcards98

# Headless WCAG/layout audit, gallery export, or Form 52-B PDF export
./build/release/boringcards98 --headless-audit
./build/release/boringcards98 --showcase-gallery ./out-gallery
./build/release/boringcards98 --export-pdf ./form52b.pdf
```

## License

Licensed under `GPL-3.0-only` (matching the open-source track of Nuski).
