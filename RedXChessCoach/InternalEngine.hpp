#pragma once
#include "Types.hpp"
#include <string>
#include <vector>
#include <array>
#include <atomic>
#include <cstdint>

namespace RedX {

// High-IQ Multi-Threaded (Lazy SMP) 64-bit Bitboard Chess Engine with up to 512 MB lockless
// transposition table, incremental make/unmake & PeSTO/mobility/king-safety/threat eval,
// expanded GM opening book, repetition contempt, SEE, aspiration windows, and check quiescence.
class InternalEngine {
public:
    InternalEngine();

    struct BoardState {
        std::array<char, 64> sq{};
        Color stm = Color::White;
        int castling = 15; // 1=K, 2=Q, 4=k, 8=q
        int epSq = -1;
        int halfmove = 0;
        int fullmove = 1;
        uint64_t hash = 0;
    };

    struct NodeMove {
        int from = -1, to = -1, promo = 0;
        bool isCastle = false;
        bool isEp = false;
        int score = 0;

        int encode() const {
            return (from & 63) | ((to & 63) << 6) | ((promo & 7) << 12);
        }
        bool operator==(const NodeMove& o) const {
            return from == o.from && to == o.to && promo == o.promo;
        }
    };

    struct MoveList {
        NodeMove m[256];
        int count = 0;
        void push(const NodeMove& mv) {
            if (count < 256) m[count++] = mv;
        }
    };

    AnalysisResult analyze(const std::string& fen,
                           Color userColor,
                           int maxDepth = 14,
                           int multipv = 1,
                           int movetimeMs = 650,
                           const std::vector<uint64_t>* gameHistory = nullptr);

    void requestAbort() { abortFlag_.store(true, std::memory_order_relaxed); }

    std::string version() const { return "RedX-Grandmaster 5.0"; }
    bool isReady() const { return true; }
    std::string lastError() const { return lastError_; }
    static size_t ttSizeMB();
    static uint64_t perft(const std::string& fen, int depth);

    // Shared legality helpers (used by GameTracker too)
    static bool parseFenState(const std::string& fen, BoardState& st);
    static uint64_t computeHash(const BoardState& st);
    static bool hasBothKings(const std::array<char, 64>& sq);
    static bool hasAdjacentKings(const std::array<char, 64>& sq);
    static bool squareAttacked(const std::array<char, 64>& sq, int target, Color by);
    static bool isSideInCheck(const std::array<char, 64>& sq, Color side);
    static void generateLegalMoves(const BoardState& st, std::vector<NodeMove>& out);
    static void applyMove(BoardState& st, const NodeMove& m);

private:
    static constexpr int MATE_SCORE = 30000;
    static constexpr int MATE_BOUND = 29000;

    std::atomic<bool> abortFlag_{false};
    std::string lastError_;

    static void initTables();
    static uint64_t nowTick();
};

} // namespace RedX
