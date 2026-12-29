// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace bc98 {

enum class Suit : std::uint8_t {
    Spades = 0,
    Hearts = 1,
    Clubs = 2,
    Diamonds = 3,
};

enum class Rank : std::uint8_t {
    Ace = 1,
    Two = 2,
    Three = 3,
    Four = 4,
    Five = 5,
    Six = 6,
    Seven = 7,
    Eight = 8,
    Nine = 9,
    Ten = 10,
    Jack = 11,
    Queen = 12,
    King = 13,
    SmallJoker = 14,
    BigJoker = 15,
};

// Packed face and deck:
//   bits 0..3: rank (1..13)
//   bits 4..5: suit (0..3)
//   bit 6:     deck copy (0..1)
//   bit 7:     faceUp (0=down, 1=up)
struct Card {
    std::uint8_t raw{0};
    // Reduced-suit Spider has up to eight copies of the same printed face.
    // Preserve the physical card across moves, flips and undo.
    std::uint8_t serial{255};

    static constexpr Card make(Suit s, Rank r, bool up = false, std::uint8_t deckCopy = 0) noexcept {
        return {static_cast<std::uint8_t>(
            (static_cast<std::uint8_t>(r) & 0x0Fu) |
            ((static_cast<std::uint8_t>(s) & 0x03u) << 4u) |
            ((deckCopy & 0x01u) << 6u) |
            (up ? 0x80u : 0x00u))};
    }

    constexpr bool valid() const noexcept { return rankValue() >= 1 && rankValue() <= 15; }
    constexpr bool isJoker() const noexcept { return rankValue() == 14 || rankValue() == 15; }
    constexpr std::uint8_t rankValue() const noexcept { return static_cast<std::uint8_t>(raw & 0x0Fu); }
    constexpr Rank rank() const noexcept { return static_cast<Rank>(rankValue()); }
    constexpr Suit suit() const noexcept { return static_cast<Suit>((raw >> 4u) & 0x03u); }
    constexpr std::uint8_t deck() const noexcept { return static_cast<std::uint8_t>((raw >> 6u) & 0x01u); }
    constexpr bool faceUp() const noexcept { return (raw & 0x80u) != 0; }
    constexpr bool isRed() const noexcept {
        if (rankValue() == 15) return true;
        if (rankValue() == 14) return false;
        const Suit s = suit();
        return s == Suit::Hearts || s == Suit::Diamonds;
    }
    constexpr bool isBlack() const noexcept { return !isRed(); }
    constexpr std::uint8_t uid() const noexcept {
        if (serial != 255u) return serial;
        if (rankValue() == 14) return static_cast<std::uint8_t>(104u + deck());
        if (rankValue() == 15) return static_cast<std::uint8_t>(106u + deck());
        return static_cast<std::uint8_t>(
            deck() * 52u + static_cast<std::uint8_t>(suit()) * 13u + (rankValue() > 0 ? rankValue() - 1u : 0u));
    }
    constexpr std::uint8_t faceId() const noexcept {
        return make(suit(), rank()).uid();
    }
    constexpr Card flipped(bool up) const noexcept {
        return {static_cast<std::uint8_t>(up ? (raw | 0x80u) : (raw & 0x7Fu)), serial};
    }
    constexpr void setFaceUp(bool up) noexcept { raw = flipped(up).raw; }
    constexpr bool sameIdentity(Card other) const noexcept { return serial == other.serial && (raw & 0x7Fu) == (other.raw & 0x7Fu); }
    constexpr bool operator==(const Card&) const noexcept = default;

    std::string shortName() const {
        if (rankValue() == 14) return "SJ";
        if (rankValue() == 15) return "BJ";
        static constexpr std::array<const char*, 14> kRanks{
            "?", "A", "2", "3", "4", "5", "6", "7", "8", "9", "10", "J", "Q", "K"};
        static constexpr std::array<const char*, 4> kSuits{"S", "H", "C", "D"};
        return std::string(kRanks[rankValue() <= 13 ? rankValue() : 0]) +
               kSuits[static_cast<std::uint8_t>(suit())];
    }

    std::string formalName() const {
        if (rankValue() == 14) return "Small Joker";
        if (rankValue() == 15) return "Big Joker";
        static constexpr std::array<const char*, 14> kRanks{
            "Invalid", "Ace", "Two", "Three", "Four", "Five", "Six",
            "Seven", "Eight", "Nine", "Ten", "Jack", "Queen", "King"};
        static constexpr std::array<const char*, 4> kSuits{"Spades", "Hearts", "Clubs", "Diamonds"};
        return std::string(kRanks[rankValue() <= 13 ? rankValue() : 0]) + " of " +
               kSuits[static_cast<std::uint8_t>(suit())];
    }
};

struct Rng {
    std::uint64_t state{0x9E3779B97F4A7C15ull};

    explicit constexpr Rng(std::uint64_t seed = 1) noexcept : state(seed ? seed : 1ull) {}

    constexpr std::uint64_t nextU64() noexcept {
        std::uint64_t z = (state += 0x9E3779B97F4A7C15ull);
        z = (z ^ (z >> 30u)) * 0xBF58476D1CE4E5B9ull;
        z = (z ^ (z >> 27u)) * 0x94D049BB133111EBull;
        return z ^ (z >> 31u);
    }

    constexpr std::uint32_t nextU32() noexcept { return static_cast<std::uint32_t>(nextU64() >> 32u); }

    // Unbiased bounded integer in [0, bound).
    constexpr std::uint32_t uniform(std::uint32_t bound) noexcept {
        if (bound <= 1u) return 0u;
        const std::uint32_t threshold = static_cast<std::uint32_t>(-bound) % bound;
        for (;;) {
            const std::uint32_t r = nextU32();
            if (r >= threshold) return r % bound;
        }
    }

    template <class T>
    void shuffle(std::vector<T>& items) noexcept {
        if (items.size() < 2) return;
        for (std::size_t i = items.size() - 1; i > 0; --i) {
            const std::size_t j = uniform(static_cast<std::uint32_t>(i + 1));
            std::swap(items[i], items[j]);
        }
    }
};

inline std::vector<Card> makeStandardDeck(bool faceUp = false, std::uint8_t deckCopy = 0) {
    std::vector<Card> deck;
    deck.reserve(52);
    for (std::uint8_t s = 0; s < 4; ++s) {
        for (std::uint8_t r = 1; r <= 13; ++r) {
            deck.push_back(Card::make(static_cast<Suit>(s), static_cast<Rank>(r), faceUp, deckCopy));
        }
    }
    return deck;
}

inline std::vector<Card> makeDeckWithJokers(bool faceUp = false, std::uint8_t deckCopy = 0) {
    auto deck = makeStandardDeck(faceUp, deckCopy);
    deck.push_back(Card::make(Suit::Spades, Rank::SmallJoker, faceUp, deckCopy));
    deck.push_back(Card::make(Suit::Hearts, Rank::BigJoker, faceUp, deckCopy));
    return deck;
}

inline std::vector<Card> makeStrippedDeck(std::uint8_t minRank, bool includeAce,
                                          bool faceUp = false, std::uint8_t deckCopy = 0) {
    std::vector<Card> deck;
    for (std::uint8_t s = 0; s < 4; ++s) {
        if (includeAce) deck.push_back(Card::make(static_cast<Suit>(s), Rank::Ace, faceUp, deckCopy));
        for (std::uint8_t r = minRank; r <= 13; ++r) {
            deck.push_back(Card::make(static_cast<Suit>(s), static_cast<Rank>(r), faceUp, deckCopy));
        }
    }
    return deck;
}

inline std::vector<Card> makeItalian40Deck(bool faceUp = false) {
    std::vector<Card> deck;
    deck.reserve(40);
    for (std::uint8_t s = 0; s < 4; ++s) {
        for (std::uint8_t r : {1u, 2u, 3u, 4u, 5u, 6u, 7u, 11u, 12u, 13u}) {
            deck.push_back(Card::make(static_cast<Suit>(s), static_cast<Rank>(r), faceUp, 0));
        }
    }
    return deck;
}

// Classic Microsoft FreeCell LCG deal (Deals #1..#32000+ match historical ordering).
inline std::vector<Card> dealFreeCellClassic(std::uint32_t dealNumber) {
    static constexpr std::array<Suit, 4> kMsOrder{Suit::Clubs, Suit::Diamonds, Suit::Hearts, Suit::Spades};
    std::vector<Card> deck;
    deck.reserve(52);
    for (std::uint8_t r = 1; r <= 13; ++r) {
        for (Suit s : kMsOrder) deck.push_back(Card::make(s, static_cast<Rank>(r), true, 0));
    }
    std::vector<Card> out;
    out.reserve(52);
    std::uint32_t hold = dealNumber;
    while (!deck.empty()) {
        hold = hold * 214013u + 2531011u;
        const std::size_t idx = static_cast<std::size_t>((hold >> 16u) & 0x7FFFu) % deck.size();
        out.push_back(deck[idx]);
        deck[idx] = deck.back();
        deck.pop_back();
    }
    return out;
}

} // namespace bc98
