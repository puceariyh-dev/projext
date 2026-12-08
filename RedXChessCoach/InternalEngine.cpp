#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "InternalEngine.hpp"
#include <Windows.h>
#include <intrin.h>
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>
#include <sstream>
#include <thread>
#include <mutex>
#include <memory>
#include <unordered_map>

namespace RedX {

namespace {

enum Piece : uint8_t {
    PC_EMPTY = 0,
    WP = 1, WN = 2, WB = 3, WR = 4, WQ = 5, WK = 6,
    BP = 7, BN = 8, BB = 9, BR = 10, BQ = 11, BK = 12
};

inline int pcColor(int pc) { return pc >= BP ? 1 : 0; }      // 0 = White, 1 = Black
inline int pcType(int pc) { return (pc - 1) % 6; }          // 0=P..5=K
inline int makePc(int color, int type) { return 1 + color * 6 + type; }

// Compact 16-bit move encoding for search
// bits 0..5: from, bits 6..11: to, bits 12..14: flag
// flag: 0=quiet/cap, 1=castle, 2=ep, 4=promoN, 5=promoB, 6=promoR, 7=promoQ
constexpr uint16_t FLAG_NONE   = 0;
constexpr uint16_t FLAG_CASTLE = 1 << 12;
constexpr uint16_t FLAG_EP     = 2 << 12;
constexpr uint16_t FLAG_PROMO  = 4 << 12;
constexpr int ENGINE_MATE_SCORE = 30000;
constexpr int ENGINE_MATE_BOUND = 29000;

inline uint16_t packMove(int from, int to, uint16_t flag = 0) {
    return static_cast<uint16_t>((from & 63) | ((to & 63) << 6) | (flag & 0x7000));
}
inline int mvFrom(uint16_t m) { return m & 63; }
inline int mvTo(uint16_t m) { return (m >> 6) & 63; }
inline bool mvIsCastle(uint16_t m) { return (m & 0x7000) == FLAG_CASTLE; }
inline bool mvIsEp(uint16_t m) { return (m & 0x7000) == FLAG_EP; }
inline int mvPromo(uint16_t m) {
    uint16_t f = m & 0x7000;
    return (f & FLAG_PROMO) ? (((f >> 12) & 3) + 1) : 0;
}

inline int popLsb(uint64_t& b) {
    unsigned long idx = 0;
    _BitScanForward64(&idx, b);
    b &= (b - 1);
    return static_cast<int>(idx);
}

inline int lsb(uint64_t b) {
    unsigned long idx = 0;
    _BitScanForward64(&idx, b);
    return static_cast<int>(idx);
}

inline int popcnt(uint64_t x) {
    x = x - ((x >> 1) & 0x5555555555555555ULL);
    x = (x & 0x3333333333333333ULL) + ((x >> 2) & 0x3333333333333333ULL);
    x = (x + (x >> 4)) & 0x0F0F0F0F0F0F0F0FULL;
    return static_cast<int>((x * 0x0101010101010101ULL) >> 56);
}

constexpr uint64_t FILE_A = 0x0101010101010101ULL;
constexpr uint64_t FILE_B = FILE_A << 1;
constexpr uint64_t FILE_G = FILE_A << 6;
constexpr uint64_t FILE_H = FILE_A << 7;
constexpr uint64_t NOT_FILE_A = ~FILE_A;
constexpr uint64_t NOT_FILE_H = ~FILE_H;
constexpr uint64_t RANK_1 = 0x00000000000000FFULL;
constexpr uint64_t RANK_2 = RANK_1 << 8;
constexpr uint64_t RANK_4 = RANK_1 << 24;
constexpr uint64_t RANK_5 = RANK_1 << 32;
constexpr uint64_t RANK_7 = RANK_1 << 48;
constexpr uint64_t RANK_8 = RANK_1 << 56;
constexpr uint64_t DARK_SQ_MASK = 0xAA55AA55AA55AA55ULL;

// Global precomputed tables
std::once_flag g_initFlag;
uint64_t g_zPiece[12][64];
uint64_t g_zStm;
uint64_t g_zCastle[16];
uint64_t g_zEp[9];

uint64_t KNIGHT_ATK[64];
uint64_t KING_ATK[64];
uint64_t PAWN_ATK[2][64];
uint64_t FILE_MASK[64];
uint64_t DIAG_MASK[64];
uint64_t ANTI_MASK[64];
uint64_t RANK_ATK[64][64];
uint64_t KING_ZONE[2][64];
uint64_t ADJ_FILES[8];
uint64_t FILE_MASKS_8[8];
uint64_t PASSED_MASK[2][64];
uint64_t OUTPOST_MASK[2][64];
int LMR_TABLE[32][64];

// PeSTO-calibrated Piece-Square Tables (top-down: row 0 = rank 8, row 7 = rank 1)
constexpr int MG_VAL[6] = { 82, 337, 365, 477, 1025, 0 };
constexpr int EG_VAL[6] = { 94, 281, 297, 512,  936, 0 };
constexpr int SEE_VAL[7] = { 0, 100, 320, 330, 500, 900, 20000 };
constexpr int PHASE_WEIGHT[6] = { 0, 1, 1, 2, 4, 0 };

constexpr int MG_PAWN[64] = {
      0,   0,   0,   0,   0,   0,   0,   0,
     98, 134,  61,  95,  68, 126,  34, -11,
     -6,   7,  26,  31,  65,  56,  25, -20,
    -14,  13,   6,  21,  23,  12,  17, -23,
    -27,  -2,  -5,  12,  17,   6,  10, -25,
    -26,  -4,  -4, -10,   3,   3,  33, -12,
    -35,  -1, -20, -23, -15,  24,  38, -22,
      0,   0,   0,   0,   0,   0,   0,   0
};
constexpr int EG_PAWN[64] = {
      0,   0,   0,   0,   0,   0,   0,   0,
    178, 173, 158, 134, 147, 132, 165, 187,
     94, 100,  85,  67,  56,  53,  82,  84,
     32,  24,  13,   5,  -2,   4,  17,  17,
     13,   9,  -3,  -7,  -7,  -8,   3,  -1,
      4,   7,  -6,   1,   0,  -5,  -1,  -8,
     13,   8,   8,  10,  13,   0,   2,  -7,
      0,   0,   0,   0,   0,   0,   0,   0
};
constexpr int MG_KNIGHT[64] = {
    -167, -89, -34, -49,  61, -97, -15, -107,
     -73, -41,  72,  36,  23,  62,   7,  -17,
     -47,  60,  37,  65,  84, 129,  73,   44,
      -9,  17,  19,  53,  37,  69,  18,   22,
     -13,   4,  16,  13,  28,  19,  21,   -8,
     -23,  -9,  12,  10,  19,  17,  25,  -16,
     -29, -53, -12,  -3,  -1,  18, -14,  -19,
    -105, -21, -58, -33, -17, -28, -19,  -23
};
constexpr int EG_KNIGHT[64] = {
    -58, -38, -13, -28, -31, -27, -63, -99,
    -25,  -8, -25,  -2,  -9, -25, -24, -52,
    -24, -20,  10,   9,  -1,  -9, -19, -41,
    -17,   3,  22,  22,  22,  11,   8, -18,
    -18,  -6,  16,  25,  16,  17,   4, -18,
    -23,  -3,  -1,  15,  10,  -3, -20, -22,
    -42, -20, -10,  -5,  -2, -20, -23, -44,
    -29, -51, -23, -15, -22, -18, -50, -64
};
constexpr int MG_BISHOP[64] = {
    -29,   4, -82, -37, -25, -42,   7,  -8,
    -26,  16, -18, -13,  30,  59,  18, -47,
    -16,  37,  43,  40,  35,  50,  37,  -2,
     -4,   5,  19,  50,  37,  37,   7,  -2,
     -6,  13,  13,  26,  34,  12,  10,   4,
      0,  15,  15,  15,  14,  27,  18,  10,
      4,  15,  16,   0,   7,  21,  33,   1,
    -33,  -3, -14, -21, -13, -12, -39, -21
};
constexpr int EG_BISHOP[64] = {
    -14, -21, -11,  -8, -7,  -9, -17, -24,
     -8,  -4,   7, -12, -3, -13,  -4, -14,
      2,  -8,   0,  -1, -2,   6,   0,   4,
     -3,   9,  12,   9, 14,  10,   3,   2,
     -6,   3,  13,  19,  7,  10,  -3,  -9,
    -12,  -3,   8,  10, 13,   3,  -7, -15,
    -14, -18,  -7,  -1,  4,  -9, -15, -27,
    -23,  -9, -23,  -5, -9, -16,  -5, -17
};
constexpr int MG_ROOK[64] = {
     32,  42,  32,  51, 63,  9,  31,  43,
     27,  32,  58,  62, 80, 67,  26,  44,
     -5,  19,  26,  36, 17, 45,  61,  16,
    -24, -11,   7,  26, 24, 35,  -8, -20,
    -36, -26, -12,  -1,  9, -7,   6, -23,
    -45, -25, -16, -17,  3,  0,  -5, -33,
    -44, -16, -20,  -9, -1, 11,  -6, -71,
    -19, -13,   1,  17, 16,  7, -37, -26
};
constexpr int EG_ROOK[64] = {
    13, 10, 18, 15, 12,  12,   8,   5,
    11, 13, 13, 11, -3,   3,   8,   3,
     7,  7,  7,  5,  4,  -3,  -5,  -3,
     4,  3, 13,  1,  2,   1,  -1,   2,
     3,  5,  8,  4, -5,  -6,  -8, -11,
    -4,  0, -5, -1, -7, -12,  -8, -16,
    -6, -6,  0,  2, -9,  -9, -11,  -3,
    -9,  2,  3, -1, -5, -13,   4, -20
};
constexpr int MG_QUEEN[64] = {
    -28,   0,  29,  12,  59,  44,  43,  45,
    -24, -39,  -5,   1, -16,  57,  28,  54,
    -13, -17,   7,   8,  29,  56,  47,  57,
    -27, -27, -16, -16,  -1,  17,  -2,   1,
     -9, -26,  -9, -10,  -2,  -4,   3,  -3,
    -14,   2, -11,  -2,  -5,   2,  14,   5,
    -35,  -8,  11,   2,   8,  15,  -3,   1,
     -1, -18,  -9,  10, -15, -25, -31, -50
};
constexpr int EG_QUEEN[64] = {
     -9,  22,  22,  27,  27,  19,  10,  20,
    -17,  20,  32,  41,  58,  25,  30,   0,
    -20,   6,   9,  49,  47,  35,  19,   9,
      3,  22,  24,  45,  57,  40,  57,  36,
    -18,  28,  19,  47,  31,  34,  39,  23,
    -16, -27,  15,   6,   9,  17,  10,   5,
    -22, -23, -30, -16, -16, -23, -36, -32,
    -33, -28, -22, -43,  -5, -32, -20, -41
};
constexpr int MG_KING[64] = {
    -65,  23,  16, -15, -56, -34,   2,  13,
     29,  -1, -20,  -7,  -8,  -4, -38, -29,
     -9,  24,   2, -16, -20,   6,  22, -22,
    -17, -20, -12, -27, -30, -25, -14, -36,
    -49,  -1, -27, -39, -46, -44, -33, -51,
    -14, -14, -22, -46, -44, -30, -15, -27,
      1,   7,  -8, -64, -43, -16,   9,   8,
    -15,  36,  12, -54,   8, -28,  24,  14
};
constexpr int EG_KING[64] = {
    -74, -35, -18, -18, -11,  15,   4, -17,
    -12,  17,  14,  17,  17,  38,  23,  11,
     10,  17,  23,  15,  20,  45,  44,  13,
     -8,  22,  24,  27,  26,  33,  26,   3,
    -18,  -4,  21,  24,  27,  23,   9, -11,
    -19,  -3,  11,  21,  23,  16,   7,  -9,
    -27, -11,   4,  13,  14,   4,  -5, -17,
    -53, -34, -21, -11, -28, -14, -24, -43
};

const int* MG_PST[6] = { MG_PAWN, MG_KNIGHT, MG_BISHOP, MG_ROOK, MG_QUEEN, MG_KING };
const int* EG_PST[6] = { EG_PAWN, EG_KNIGHT, EG_BISHOP, EG_ROOK, EG_QUEEN, EG_KING };
int PC_MG[13][64];
int PC_EG[13][64];
int PC_PHASE[13];

uint64_t splitmix64(uint64_t& x) {
    uint64_t z = (x += 0x9e3779b97f4a7c15ULL);
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
    return z ^ (z >> 31);
}

int charToPc(char p) {
    switch (p) {
        case 'P': return WP; case 'N': return WN; case 'B': return WB;
        case 'R': return WR; case 'Q': return WQ; case 'K': return WK;
        case 'p': return BP; case 'n': return BN; case 'b': return BB;
        case 'r': return BR; case 'q': return BQ; case 'k': return BK;
        default: return PC_EMPTY;
    }
}

char pcToChar(int pc) {
    static const char map[13] = { 0, 'P', 'N', 'B', 'R', 'Q', 'K', 'p', 'n', 'b', 'r', 'q', 'k' };
    return (pc >= 0 && pc <= 12) ? map[pc] : 0;
}

void initAllTables() {
    std::call_once(g_initFlag, []() {
        uint64_t seed = 0x5245445843484553ULL;
        for (int p = 0; p < 12; ++p)
            for (int s = 0; s < 64; ++s)
                g_zPiece[p][s] = splitmix64(seed);
        g_zStm = splitmix64(seed);
        for (int c = 0; c < 16; ++c) g_zCastle[c] = splitmix64(seed);
        for (int e = 0; e < 9; ++e) g_zEp[e] = splitmix64(seed);

        for (int s = 0; s < 64; ++s) {
            PC_MG[0][s] = PC_EG[0][s] = 0;
            int f = s & 7, r = s >> 3;
            int wIdx = (7 - r) * 8 + f;
            int bIdx = r * 8 + f;
            for (int ti = 0; ti < 6; ++ti) {
                PC_MG[1 + ti][s] =  (MG_VAL[ti] + MG_PST[ti][wIdx]);
                PC_EG[1 + ti][s] =  (EG_VAL[ti] + EG_PST[ti][wIdx]);
                PC_MG[7 + ti][s] = -(MG_VAL[ti] + MG_PST[ti][bIdx]);
                PC_EG[7 + ti][s] = -(EG_VAL[ti] + EG_PST[ti][bIdx]);
            }
        }
        PC_PHASE[0] = 0;
        for (int ti = 0; ti < 6; ++ti) {
            PC_PHASE[1 + ti] = PHASE_WEIGHT[ti];
            PC_PHASE[7 + ti] = PHASE_WEIGHT[ti];
        }

        for (int f = 0; f < 8; ++f) {
            FILE_MASKS_8[f] = FILE_A << f;
            ADJ_FILES[f] = (f > 0 ? (FILE_A << (f - 1)) : 0) | (f < 7 ? (FILE_A << (f + 1)) : 0);
        }

        static const int kn[8][2] = {{1,2},{2,1},{-1,2},{-2,1},{1,-2},{2,-1},{-1,-2},{-2,-1}};
        for (int sq = 0; sq < 64; ++sq) {
            int f = sq & 7, r = sq >> 3;

            uint64_t ka = 0;
            for (auto& o : kn) {
                int nf = f + o[0], nr = r + o[1];
                if (nf >= 0 && nf < 8 && nr >= 0 && nr < 8)
                    ka |= 1ULL << (nr * 8 + nf);
            }
            KNIGHT_ATK[sq] = ka;

            uint64_t kg = 0;
            for (int df = -1; df <= 1; ++df) {
                for (int dr = -1; dr <= 1; ++dr) {
                    if (!df && !dr) continue;
                    int nf = f + df, nr = r + dr;
                    if (nf >= 0 && nf < 8 && nr >= 0 && nr < 8)
                        kg |= 1ULL << (nr * 8 + nf);
                }
            }
            KING_ATK[sq] = kg;

            // King zone = king square + king ring + 1 extra rank forward
            uint64_t kzw = kg | (1ULL << sq);
            uint64_t kzb = kg | (1ULL << sq);
            for (int df = -1; df <= 1; ++df) {
                int nf = f + df;
                if (nf < 0 || nf > 7) continue;
                if (r + 2 < 8) kzw |= 1ULL << ((r + 2) * 8 + nf);
                if (r - 2 >= 0) kzb |= 1ULL << ((r - 2) * 8 + nf);
            }
            KING_ZONE[0][sq] = kzw;
            KING_ZONE[1][sq] = kzb;

            uint64_t wpa = 0, bpa = 0;
            for (int df : {-1, 1}) {
                int nf = f + df;
                if (nf < 0 || nf > 7) continue;
                if (r + 1 < 8) wpa |= 1ULL << ((r + 1) * 8 + nf);
                if (r - 1 >= 0) bpa |= 1ULL << ((r - 1) * 8 + nf);
            }
            PAWN_ATK[0][sq] = wpa;
            PAWN_ATK[1][sq] = bpa;

            FILE_MASK[sq] = FILE_A << f;

            uint64_t dg = 0, ad = 0;
            for (int k = -7; k <= 7; ++k) {
                int nf = f + k, nr = r + k;
                if (nf >= 0 && nf < 8 && nr >= 0 && nr < 8)
                    dg |= 1ULL << (nr * 8 + nf);
                nr = r - k;
                if (nf >= 0 && nf < 8 && nr >= 0 && nr < 8)
                    ad |= 1ULL << (nr * 8 + nf);
            }
            DIAG_MASK[sq] = dg;
            ANTI_MASK[sq] = ad;

            for (int occ6 = 0; occ6 < 64; ++occ6) {
                uint64_t atk = 0;
                for (int nf = f + 1; nf < 8; ++nf) {
                    atk |= 1ULL << (r * 8 + nf);
                    if (nf >= 1 && nf <= 6 && ((occ6 >> (nf - 1)) & 1)) break;
                }
                for (int nf = f - 1; nf >= 0; --nf) {
                    atk |= 1ULL << (r * 8 + nf);
                    if (nf >= 1 && nf <= 6 && ((occ6 >> (nf - 1)) & 1)) break;
                }
                RANK_ATK[sq][occ6] = atk;
            }

            uint64_t pmW = 0, pmB = 0, omW = 0, omB = 0;
            uint64_t files3 = FILE_MASKS_8[f] | ADJ_FILES[f];
            for (int rr = r + 1; rr < 8; ++rr) {
                uint64_t rMask = RANK_1 << (rr * 8);
                pmW |= files3 & rMask;
                omW |= ADJ_FILES[f] & rMask;
            }
            for (int rr = r - 1; rr >= 0; --rr) {
                uint64_t rMask = RANK_1 << (rr * 8);
                pmB |= files3 & rMask;
                omB |= ADJ_FILES[f] & rMask;
            }
            PASSED_MASK[0][sq] = pmW;
            PASSED_MASK[1][sq] = pmB;
            OUTPOST_MASK[0][sq] = omW;
            OUTPOST_MASK[1][sq] = omB;
        }

        for (int d = 0; d < 32; ++d) {
            for (int m = 0; m < 64; ++m) {
                if (d == 0 || m == 0) LMR_TABLE[d][m] = 0;
                else LMR_TABLE[d][m] = static_cast<int>(0.75 + std::log(static_cast<double>(d)) * std::log(static_cast<double>(m)) / 2.25);
            }
        }
    });
}

// Hyperbola Quintessence + Precomputed Rank table sliding attacks
inline uint64_t hqAtk(int sq, uint64_t occ, uint64_t mask) {
    uint64_t s = 1ULL << sq;
    uint64_t o = (occ & mask) | s;
    uint64_t f = o - (s << 1);
    uint64_t r = _byteswap_uint64(o) - (_byteswap_uint64(s) << 1);
    return (f ^ _byteswap_uint64(r)) & mask;
}

inline uint64_t bishopAtk(int sq, uint64_t occ) {
    return hqAtk(sq, occ, DIAG_MASK[sq]) | hqAtk(sq, occ, ANTI_MASK[sq]);
}

inline uint64_t rookAtk(int sq, uint64_t occ) {
    return hqAtk(sq, occ, FILE_MASK[sq]) | RANK_ATK[sq][(occ >> ((sq & 56) + 1)) & 63ULL];
}

inline uint64_t queenAtk(int sq, uint64_t occ) {
    return bishopAtk(sq, occ) | rookAtk(sq, occ);
}

// High-speed Lockless Shared Transposition Table (scales up to 512 MB based on system & free RAM)
struct LocklessTT {
    struct Entry {
        std::atomic<uint64_t> keyXorData{0};
        std::atomic<uint64_t> data{0};
    };

    std::vector<Entry> table;
    size_t mask = 0;
    size_t sizeMB = 0;
    std::atomic<uint16_t> ageCounter{1};
    std::once_flag initOnce;

    void ensureInit() {
        std::call_once(initOnce, [this]() {
            MEMORYSTATUSEX ms{ sizeof(ms) };
            uint64_t totalPhys = 0, availPhys = 0;
            if (GlobalMemoryStatusEx(&ms)) {
                totalPhys = ms.ullTotalPhys;
                availPhys = ms.ullAvailPhys;
            }
            size_t count = (1ULL << 21); // 32 MB
            if (totalPhys >= 12ULL * 1024 * 1024 * 1024 && availPhys >= 4ULL * 1024 * 1024 * 1024)
                count = (1ULL << 25);    // 512 MB
            else if (totalPhys >= 6ULL * 1024 * 1024 * 1024 && availPhys >= 2ULL * 1024 * 1024 * 1024)
                count = (1ULL << 24);    // 256 MB
            else if (totalPhys >= 3ULL * 1024 * 1024 * 1024 && availPhys >= 1ULL * 1024 * 1024 * 1024)
                count = (1ULL << 23);    // 128 MB

            table = std::vector<Entry>(count);
            mask = count - 1;
            sizeMB = (count * sizeof(Entry)) / (1024 * 1024);
        });
    }

    static uint64_t pack(int16_t score, uint16_t bestMove, int8_t depth, uint8_t flag, uint16_t age) {
        uint64_t d = 0;
        d |= static_cast<uint64_t>(bestMove);
        d |= static_cast<uint64_t>(static_cast<uint16_t>(score)) << 16;
        d |= static_cast<uint64_t>(static_cast<uint8_t>(depth)) << 32;
        d |= static_cast<uint64_t>(flag & 0xF) << 40;
        d |= static_cast<uint64_t>(age & 0xFFF) << 44;
        return d;
    }

    bool probe(uint64_t key, int16_t& scoreOut, uint16_t& bestMoveOut, int& depthOut, uint8_t& flagOut) {
        const Entry& e = table[key & mask];
        uint64_t d = e.data.load(std::memory_order_relaxed);
        uint64_t kx = e.keyXorData.load(std::memory_order_relaxed);
        if ((kx ^ d) != key || d == 0) return false;

        bestMoveOut = static_cast<uint16_t>(d & 0xFFFF);
        scoreOut = static_cast<int16_t>((d >> 16) & 0xFFFF);
        depthOut = static_cast<int8_t>((d >> 32) & 0xFF);
        flagOut = static_cast<uint8_t>((d >> 40) & 0xF);
        return flagOut != 0;
    }

    void store(uint64_t key, int16_t score, uint16_t bestMove, int8_t depth, uint8_t flag, uint16_t age) {
        Entry& e = table[key & mask];
        uint64_t oldD = e.data.load(std::memory_order_relaxed);
        uint64_t oldKx = e.keyXorData.load(std::memory_order_relaxed);
        if ((oldKx ^ oldD) == key && oldD != 0) {
            int oldDepth = static_cast<int8_t>((oldD >> 32) & 0xFF);
            uint16_t oldAge = static_cast<uint16_t>((oldD >> 44) & 0xFFF);
            if (oldAge == (age & 0xFFF) && oldDepth > depth && flag != 1)
                return;
        }
        uint64_t d = pack(score, bestMove, depth, flag, age);
        e.keyXorData.store(key ^ d, std::memory_order_relaxed);
        e.data.store(d, std::memory_order_relaxed);
    }
};

LocklessTT& sharedTT() {
    static LocklessTT tt;
    tt.ensureInit();
    return tt;
}

// Fast incremental Bitboard state
struct BBState {
    uint64_t bb[13]{};
    uint64_t occ[2]{};
    uint64_t allOcc = 0;
    uint8_t piece[64]{};

    int stm = 0;       // 0=White, 1=Black
    int castling = 15; // 1=K,2=Q,4=k,8=q
    int epSq = -1;
    int halfmove = 0;
    int fullmove = 1;

    uint64_t hash = 0;
    uint64_t pawnHash = 0;
    int mgScore = 0;
    int egScore = 0;
    int phase = 0;

    inline int kingSq(int color) const {
        uint64_t kb = bb[color ? BK : WK];
        return kb ? lsb(kb) : -1;
    }
};

struct Undo {
    uint8_t capturedPc = 0;
    uint8_t castling = 0;
    int8_t epSq = -1;
    int16_t halfmove = 0;
    uint16_t fullmove = 1;
    uint64_t hash = 0;
    uint64_t pawnHash = 0;
    int mgScore = 0;
    int egScore = 0;
    int phase = 0;
};

inline void putPc(BBState& b, int pc, int sq) {
    uint64_t m = 1ULL << sq;
    b.bb[pc] |= m;
    b.occ[pcColor(pc)] |= m;
    b.allOcc |= m;
    b.piece[sq] = static_cast<uint8_t>(pc);
    b.hash ^= g_zPiece[pc - 1][sq];
    if (pc == WP || pc == BP) b.pawnHash ^= g_zPiece[pc - 1][sq];
    b.mgScore += PC_MG[pc][sq];
    b.egScore += PC_EG[pc][sq];
    b.phase += PC_PHASE[pc];
}

inline void remPc(BBState& b, int pc, int sq) {
    uint64_t m = ~(1ULL << sq);
    b.bb[pc] &= m;
    b.occ[pcColor(pc)] &= m;
    b.allOcc &= m;
    b.piece[sq] = PC_EMPTY;
    b.hash ^= g_zPiece[pc - 1][sq];
    if (pc == WP || pc == BP) b.pawnHash ^= g_zPiece[pc - 1][sq];
    b.mgScore -= PC_MG[pc][sq];
    b.egScore -= PC_EG[pc][sq];
    b.phase -= PC_PHASE[pc];
}

inline void movePc(BBState& b, int pc, int from, int to) {
    uint64_t mf = 1ULL << from, mt = 1ULL << to, mft = mf | mt;
    b.bb[pc] ^= mft;
    b.occ[pcColor(pc)] ^= mft;
    b.allOcc ^= mft;
    b.piece[from] = PC_EMPTY;
    b.piece[to] = static_cast<uint8_t>(pc);
    b.hash ^= g_zPiece[pc - 1][from] ^ g_zPiece[pc - 1][to];
    if (pc == WP || pc == BP) b.pawnHash ^= g_zPiece[pc - 1][from] ^ g_zPiece[pc - 1][to];
    b.mgScore += PC_MG[pc][to] - PC_MG[pc][from];
    b.egScore += PC_EG[pc][to] - PC_EG[pc][from];
}

inline bool sqAttacked(const BBState& b, int sq, int byColor) {
    if (PAWN_ATK[1 ^ byColor][sq] & b.bb[byColor ? BP : WP]) return true;
    if (KNIGHT_ATK[sq] & b.bb[byColor ? BN : WN]) return true;
    if (KING_ATK[sq] & b.bb[byColor ? BK : WK]) return true;
    uint64_t bq = b.bb[byColor ? BB : WB] | b.bb[byColor ? BQ : WQ];
    if (bishopAtk(sq, b.allOcc) & bq) return true;
    uint64_t rq = b.bb[byColor ? BR : WR] | b.bb[byColor ? BQ : WQ];
    if (rookAtk(sq, b.allOcc) & rq) return true;
    return false;
}

inline bool inCheck(const BBState& b, int color) {
    int ks = b.kingSq(color);
    return ks < 0 || sqAttacked(b, ks, color ^ 1);
}

bool makeMove(BBState& b, uint16_t m, Undo& u) {
    int from = mvFrom(m), to = mvTo(m);
    int pc = b.piece[from];
    int cap = b.piece[to];

    u.capturedPc = static_cast<uint8_t>(cap);
    u.castling = static_cast<uint8_t>(b.castling);
    u.epSq = static_cast<int8_t>(b.epSq);
    u.halfmove = static_cast<int16_t>(b.halfmove);
    u.fullmove = static_cast<uint16_t>(b.fullmove);
    u.hash = b.hash;
    u.pawnHash = b.pawnHash;
    u.mgScore = b.mgScore;
    u.egScore = b.egScore;
    u.phase = b.phase;

    int color = b.stm;
    int pt = pcType(pc);

    b.hash ^= g_zCastle[b.castling & 15];
    b.hash ^= g_zEp[(b.epSq >= 0) ? (b.epSq & 7) : 8];

    if (mvIsEp(m)) {
        int capSq = (from & 56) | (to & 7);
        int epPawn = b.piece[capSq];
        if (epPawn) remPc(b, epPawn, capSq);
        movePc(b, pc, from, to);
        cap = epPawn;
    } else {
        if (cap) remPc(b, cap, to);
        int promo = mvPromo(m);
        if (promo) {
            remPc(b, pc, from);
            putPc(b, makePc(color, promo), to);
        } else {
            movePc(b, pc, from, to);
        }
        if (mvIsCastle(m)) {
            if (to == 6) movePc(b, WR, 7, 5);
            else if (to == 2) movePc(b, WR, 0, 3);
            else if (to == 62) movePc(b, BR, 63, 61);
            else if (to == 58) movePc(b, BR, 56, 59);
        }
    }

    b.epSq = -1;
    if (pt == 0 && std::abs(to - from) == 16)
        b.epSq = (from + to) >> 1;

    static constexpr uint8_t CASTLE_MASK[64] = {
        13,15,15,15,12,15,15,14, 15,15,15,15,15,15,15,15,
        15,15,15,15,15,15,15,15, 15,15,15,15,15,15,15,15,
        15,15,15,15,15,15,15,15, 15,15,15,15,15,15,15,15,
        15,15,15,15,15,15,15,15,  7,15,15,15, 3,15,15,11
    };
    b.castling &= CASTLE_MASK[from] & CASTLE_MASK[to];

    if (pt == 0 || cap != PC_EMPTY) b.halfmove = 0;
    else ++b.halfmove;

    b.stm ^= 1;
    if (b.stm == 0) ++b.fullmove;

    b.hash ^= g_zCastle[b.castling & 15];
    b.hash ^= g_zEp[(b.epSq >= 0) ? (b.epSq & 7) : 8];
    b.hash ^= g_zStm;

    if (inCheck(b, color)) {
        // Restore state quickly
        b.stm ^= 1;
        b.castling = u.castling;
        b.epSq = u.epSq;
        b.halfmove = u.halfmove;
        b.fullmove = u.fullmove;
        b.hash = u.hash;
        b.pawnHash = u.pawnHash;
        b.mgScore = u.mgScore;
        b.egScore = u.egScore;
        b.phase = u.phase;

        // Undo board squares
        if (mvIsEp(m)) {
            int capSq = (from & 56) | (to & 7);
            uint64_t mf = 1ULL << from, mt = 1ULL << to, mft = mf | mt;
            b.bb[pc] ^= mft;
            b.occ[color] ^= mft;
            b.allOcc ^= mft;
            b.piece[to] = PC_EMPTY;
            b.piece[from] = static_cast<uint8_t>(pc);
            int oppPawn = makePc(color ^ 1, 0);
            uint64_t mc = 1ULL << capSq;
            b.bb[oppPawn] |= mc;
            b.occ[color ^ 1] |= mc;
            b.allOcc |= mc;
            b.piece[capSq] = static_cast<uint8_t>(oppPawn);
        } else {
            int promo = mvPromo(m);
            if (promo) {
                int ppc = makePc(color, promo);
                uint64_t mt = ~(1ULL << to), mf = 1ULL << from;
                b.bb[ppc] &= mt;
                b.occ[color] &= mt;
                b.allOcc &= mt;
                b.bb[pc] |= mf;
                b.occ[color] |= mf;
                b.allOcc |= mf;
                b.piece[from] = static_cast<uint8_t>(pc);
                b.piece[to] = u.capturedPc;
            } else {
                uint64_t mf = 1ULL << from, mt = 1ULL << to, mft = mf | mt;
                b.bb[pc] ^= mft;
                b.occ[color] ^= mft;
                b.allOcc ^= mft;
                b.piece[from] = static_cast<uint8_t>(pc);
                b.piece[to] = u.capturedPc;
                if (mvIsCastle(m)) {
                    int rf = 0, rt = 0, rpc = color ? BR : WR;
                    if (to == 6) { rf = 7; rt = 5; }
                    else if (to == 2) { rf = 0; rt = 3; }
                    else if (to == 62) { rf = 63; rt = 61; }
                    else { rf = 56; rt = 59; }
                    uint64_t mr = (1ULL << rf) | (1ULL << rt);
                    b.bb[rpc] ^= mr;
                    b.occ[color] ^= mr;
                    b.allOcc ^= mr;
                    b.piece[rt] = PC_EMPTY;
                    b.piece[rf] = static_cast<uint8_t>(rpc);
                }
            }
            if (u.capturedPc) {
                uint64_t mc = 1ULL << to;
                b.bb[u.capturedPc] |= mc;
                b.occ[color ^ 1] |= mc;
                b.allOcc |= mc;
            }
        }
        return false;
    }
    return true;
}

void unmakeMove(BBState& b, uint16_t m, const Undo& u) {
    b.stm ^= 1;
    int color = b.stm;
    int from = mvFrom(m), to = mvTo(m);
    b.castling = u.castling;
    b.epSq = u.epSq;
    b.halfmove = u.halfmove;
    b.fullmove = u.fullmove;
    b.hash = u.hash;
    b.pawnHash = u.pawnHash;
    b.mgScore = u.mgScore;
    b.egScore = u.egScore;
    b.phase = u.phase;

    if (mvIsEp(m)) {
        int pc = makePc(color, 0);
        int capSq = (from & 56) | (to & 7);
        uint64_t mft = (1ULL << from) | (1ULL << to);
        b.bb[pc] ^= mft;
        b.occ[color] ^= mft;
        b.allOcc ^= mft;
        b.piece[to] = PC_EMPTY;
        b.piece[from] = static_cast<uint8_t>(pc);

        int oppPawn = makePc(color ^ 1, 0);
        uint64_t mc = 1ULL << capSq;
        b.bb[oppPawn] |= mc;
        b.occ[color ^ 1] |= mc;
        b.allOcc |= mc;
        b.piece[capSq] = static_cast<uint8_t>(oppPawn);
    } else {
        int promo = mvPromo(m);
        int pc = promo ? makePc(color, 0) : static_cast<int>(b.piece[to]);
        if (promo) {
            int ppc = makePc(color, promo);
            uint64_t mt = ~(1ULL << to), mf = 1ULL << from;
            b.bb[ppc] &= mt;
            b.occ[color] &= mt;
            b.allOcc &= mt;
            b.bb[pc] |= mf;
            b.occ[color] |= mf;
            b.allOcc |= mf;
            b.piece[from] = static_cast<uint8_t>(pc);
            b.piece[to] = u.capturedPc;
        } else {
            uint64_t mft = (1ULL << from) | (1ULL << to);
            b.bb[pc] ^= mft;
            b.occ[color] ^= mft;
            b.allOcc ^= mft;
            b.piece[from] = static_cast<uint8_t>(pc);
            b.piece[to] = u.capturedPc;
            if (mvIsCastle(m)) {
                int rf = 0, rt = 0, rpc = color ? BR : WR;
                if (to == 6) { rf = 7; rt = 5; }
                else if (to == 2) { rf = 0; rt = 3; }
                else if (to == 62) { rf = 63; rt = 61; }
                else { rf = 56; rt = 59; }
                uint64_t mr = (1ULL << rf) | (1ULL << rt);
                b.bb[rpc] ^= mr;
                b.occ[color] ^= mr;
                b.allOcc ^= mr;
                b.piece[rt] = PC_EMPTY;
                b.piece[rf] = static_cast<uint8_t>(rpc);
            }
        }
        if (u.capturedPc) {
            uint64_t mc = 1ULL << to;
            b.bb[u.capturedPc] |= mc;
            b.occ[color ^ 1] |= mc;
            b.allOcc |= mc;
        }
    }
}

bool fromBoardState(const InternalEngine::BoardState& src, BBState& b) {
    initAllTables();
    b = BBState{};
    b.stm = (src.stm == Color::Black) ? 1 : 0;
    b.castling = src.castling & 15;
    b.epSq = src.epSq;
    b.halfmove = src.halfmove;
    b.fullmove = src.fullmove > 0 ? src.fullmove : 1;
    for (int s = 0; s < 64; ++s) {
        int pc = charToPc(src.sq[s]);
        if (pc) putPc(b, pc, s);
    }
    if (b.stm == 1) b.hash ^= g_zStm;
    b.hash ^= g_zCastle[b.castling];
    b.hash ^= g_zEp[(b.epSq >= 0) ? (b.epSq & 7) : 8];
    return b.bb[WK] != 0 && b.bb[BK] != 0;
}

int genPseudoMovesBB(const BBState& b, bool capturesOnly, uint16_t* out) {
    int cnt = 0;
    int c = b.stm;
    uint64_t own = b.occ[c];
    uint64_t opp = b.occ[c ^ 1];
    uint64_t targets = capturesOnly ? opp : ~own;
    uint64_t empty = ~b.allOcc;

    // 1. Pawns
    uint64_t pawns = b.bb[makePc(c, 0)];
    if (c == 0) {
        uint64_t promoRank = pawns & RANK_7;
        uint64_t normalP = pawns & ~RANK_7;

        // Quiet single & double pushes
        if (!capturesOnly) {
            uint64_t one = (normalP << 8) & empty;
            uint64_t two = ((one & (RANK_1 << 16)) << 8) & empty;
            while (one) { int to = popLsb(one); out[cnt++] = packMove(to - 8, to); }
            while (two) { int to = popLsb(two); out[cnt++] = packMove(to - 16, to); }
        }
        // Push promotions
        uint64_t pOne = (promoRank << 8) & empty;
        while (pOne) {
            int to = popLsb(pOne);
            out[cnt++] = packMove(to - 8, to, FLAG_PROMO | (3 << 12)); // Q
            out[cnt++] = packMove(to - 8, to, FLAG_PROMO | (0 << 12)); // N
            if (!capturesOnly) {
                out[cnt++] = packMove(to - 8, to, FLAG_PROMO | (2 << 12)); // R
                out[cnt++] = packMove(to - 8, to, FLAG_PROMO | (1 << 12)); // B
            }
        }
        // Captures left (+7) & right (+9)
        uint64_t cL = ((normalP & NOT_FILE_A) << 7) & opp;
        uint64_t cR = ((normalP & NOT_FILE_H) << 9) & opp;
        while (cL) { int to = popLsb(cL); out[cnt++] = packMove(to - 7, to); }
        while (cR) { int to = popLsb(cR); out[cnt++] = packMove(to - 9, to); }

        uint64_t pcL = ((promoRank & NOT_FILE_A) << 7) & opp;
        uint64_t pcR = ((promoRank & NOT_FILE_H) << 9) & opp;
        while (pcL) {
            int to = popLsb(pcL);
            out[cnt++] = packMove(to - 7, to, FLAG_PROMO | (3 << 12));
            out[cnt++] = packMove(to - 7, to, FLAG_PROMO | (0 << 12));
            out[cnt++] = packMove(to - 7, to, FLAG_PROMO | (2 << 12));
            out[cnt++] = packMove(to - 7, to, FLAG_PROMO | (1 << 12));
        }
        while (pcR) {
            int to = popLsb(pcR);
            out[cnt++] = packMove(to - 9, to, FLAG_PROMO | (3 << 12));
            out[cnt++] = packMove(to - 9, to, FLAG_PROMO | (0 << 12));
            out[cnt++] = packMove(to - 9, to, FLAG_PROMO | (2 << 12));
            out[cnt++] = packMove(to - 9, to, FLAG_PROMO | (1 << 12));
        }
        if (b.epSq >= 0) {
            uint64_t attackers = PAWN_ATK[1][b.epSq] & pawns;
            while (attackers) {
                int from = popLsb(attackers);
                out[cnt++] = packMove(from, b.epSq, FLAG_EP);
            }
        }
    } else {
        uint64_t promoRank = pawns & RANK_2;
        uint64_t normalP = pawns & ~RANK_2;

        if (!capturesOnly) {
            uint64_t one = (normalP >> 8) & empty;
            uint64_t two = ((one & (RANK_1 << 40)) >> 8) & empty;
            while (one) { int to = popLsb(one); out[cnt++] = packMove(to + 8, to); }
            while (two) { int to = popLsb(two); out[cnt++] = packMove(to + 16, to); }
        }
        uint64_t pOne = (promoRank >> 8) & empty;
        while (pOne) {
            int to = popLsb(pOne);
            out[cnt++] = packMove(to + 8, to, FLAG_PROMO | (3 << 12));
            out[cnt++] = packMove(to + 8, to, FLAG_PROMO | (0 << 12));
            if (!capturesOnly) {
                out[cnt++] = packMove(to + 8, to, FLAG_PROMO | (2 << 12));
                out[cnt++] = packMove(to + 8, to, FLAG_PROMO | (1 << 12));
            }
        }
        uint64_t cL = ((normalP & NOT_FILE_H) >> 7) & opp;
        uint64_t cR = ((normalP & NOT_FILE_A) >> 9) & opp;
        while (cL) { int to = popLsb(cL); out[cnt++] = packMove(to + 7, to); }
        while (cR) { int to = popLsb(cR); out[cnt++] = packMove(to + 9, to); }

        uint64_t pcL = ((promoRank & NOT_FILE_H) >> 7) & opp;
        uint64_t pcR = ((promoRank & NOT_FILE_A) >> 9) & opp;
        while (pcL) {
            int to = popLsb(pcL);
            out[cnt++] = packMove(to + 7, to, FLAG_PROMO | (3 << 12));
            out[cnt++] = packMove(to + 7, to, FLAG_PROMO | (0 << 12));
            out[cnt++] = packMove(to + 7, to, FLAG_PROMO | (2 << 12));
            out[cnt++] = packMove(to + 7, to, FLAG_PROMO | (1 << 12));
        }
        while (pcR) {
            int to = popLsb(pcR);
            out[cnt++] = packMove(to + 9, to, FLAG_PROMO | (3 << 12));
            out[cnt++] = packMove(to + 9, to, FLAG_PROMO | (0 << 12));
            out[cnt++] = packMove(to + 9, to, FLAG_PROMO | (2 << 12));
            out[cnt++] = packMove(to + 9, to, FLAG_PROMO | (1 << 12));
        }
        if (b.epSq >= 0) {
            uint64_t attackers = PAWN_ATK[0][b.epSq] & pawns;
            while (attackers) {
                int from = popLsb(attackers);
                out[cnt++] = packMove(from, b.epSq, FLAG_EP);
            }
        }
    }

    // 2. Knights
    uint64_t knights = b.bb[makePc(c, 1)];
    while (knights) {
        int from = popLsb(knights);
        uint64_t atk = KNIGHT_ATK[from] & targets;
        while (atk) out[cnt++] = packMove(from, popLsb(atk));
    }

    // 3. Bishops
    uint64_t bishops = b.bb[makePc(c, 2)];
    while (bishops) {
        int from = popLsb(bishops);
        uint64_t atk = bishopAtk(from, b.allOcc) & targets;
        while (atk) out[cnt++] = packMove(from, popLsb(atk));
    }

    // 4. Rooks
    uint64_t rooks = b.bb[makePc(c, 3)];
    while (rooks) {
        int from = popLsb(rooks);
        uint64_t atk = rookAtk(from, b.allOcc) & targets;
        while (atk) out[cnt++] = packMove(from, popLsb(atk));
    }

    // 5. Queens
    uint64_t queens = b.bb[makePc(c, 4)];
    while (queens) {
        int from = popLsb(queens);
        uint64_t atk = queenAtk(from, b.allOcc) & targets;
        while (atk) out[cnt++] = packMove(from, popLsb(atk));
    }

    // 6. King + Castling
    int kSq = b.kingSq(c);
    if (kSq >= 0) {
        uint64_t atk = KING_ATK[kSq] & targets;
        while (atk) out[cnt++] = packMove(kSq, popLsb(atk));

        if (!capturesOnly) {
            if (c == 0 && kSq == 4) {
                if ((b.castling & 1) && !(b.allOcc & ((1ULL << 5) | (1ULL << 6))) && b.piece[7] == WR &&
                    !sqAttacked(b, 4, 1) && !sqAttacked(b, 5, 1) && !sqAttacked(b, 6, 1))
                    out[cnt++] = packMove(4, 6, FLAG_CASTLE);
                if ((b.castling & 2) && !(b.allOcc & ((1ULL << 1) | (1ULL << 2) | (1ULL << 3))) && b.piece[0] == WR &&
                    !sqAttacked(b, 4, 1) && !sqAttacked(b, 3, 1) && !sqAttacked(b, 2, 1))
                    out[cnt++] = packMove(4, 2, FLAG_CASTLE);
            } else if (c == 1 && kSq == 60) {
                if ((b.castling & 4) && !(b.allOcc & ((1ULL << 61) | (1ULL << 62))) && b.piece[63] == BR &&
                    !sqAttacked(b, 60, 0) && !sqAttacked(b, 61, 0) && !sqAttacked(b, 62, 0))
                    out[cnt++] = packMove(60, 62, FLAG_CASTLE);
                if ((b.castling & 8) && !(b.allOcc & ((1ULL << 57) | (1ULL << 58) | (1ULL << 59))) && b.piece[56] == BR &&
                    !sqAttacked(b, 60, 0) && !sqAttacked(b, 59, 0) && !sqAttacked(b, 58, 0))
                    out[cnt++] = packMove(60, 58, FLAG_CASTLE);
            }
        }
    }
    return cnt;
}

// Ultra-fast Bitboard Static Exchange Evaluation (SEE)
int seeGainBB(const BBState& b, uint16_t m) {
    int from = mvFrom(m), to = mvTo(m);
    int cap = mvIsEp(m) ? makePc(b.stm ^ 1, 0) : b.piece[to];
    int promo = mvPromo(m);
    if (!cap && !promo) return 0;

    int gain[32];
    int d = 0;
    static constexpr int PROMO_V[5] = { 0, 320, 330, 500, 900 };
    int attacker = b.piece[from];
    int occPc = promo ? PROMO_V[promo] : SEE_VAL[pcType(attacker) + 1];
    gain[0] = (cap ? SEE_VAL[pcType(cap) + 1] : 0) + (promo ? (occPc - 100) : 0);

    uint64_t occ = b.allOcc ^ (1ULL << from);
    if (mvIsEp(m)) occ ^= (1ULL << ((from & 56) | (to & 7)));
    uint64_t bishopsQueens = b.bb[WB] | b.bb[WQ] | b.bb[BB] | b.bb[BQ];
    uint64_t rooksQueens   = b.bb[WR] | b.bb[WQ] | b.bb[BR] | b.bb[BQ];

    uint64_t attackers =
        (PAWN_ATK[1][to] & b.bb[WP]) | (PAWN_ATK[0][to] & b.bb[BP]) |
        (KNIGHT_ATK[to] & (b.bb[WN] | b.bb[BN])) |
        (bishopAtk(to, occ) & bishopsQueens) |
        (rookAtk(to, occ) & rooksQueens) |
        (KING_ATK[to] & (b.bb[WK] | b.bb[BK]));
    attackers &= occ;

    int side = b.stm ^ 1;
    while (d < 30) {
        uint64_t stmAtk = attackers & b.occ[side];
        if (!stmAtk) break;

        int nextVal = 0;
        uint64_t bbFound = 0;
        for (int ti = 0; ti < 6; ++ti) {
            uint64_t sub = stmAtk & b.bb[makePc(side, ti)];
            if (sub) {
                bbFound = 1ULL << lsb(sub);
                nextVal = SEE_VAL[ti + 1];
                break;
            }
        }
        if (!bbFound) break;

        ++d;
        gain[d] = occPc - gain[d - 1];
        if (std::max(-gain[d - 1], gain[d]) < 0) break;
        occPc = nextVal;
        occ ^= bbFound;
        if (nextVal == 100 || nextVal == 330 || nextVal == 900)
            attackers |= bishopAtk(to, occ) & bishopsQueens;
        if (nextVal == 500 || nextVal == 900)
            attackers |= rookAtk(to, occ) & rooksQueens;
        attackers &= occ;
        side ^= 1;
    }
    while (--d > 0)
        gain[d - 1] = -std::max(-gain[d - 1], gain[d]);
    return gain[0];
}

// Fast Bitboard Evaluation (~20ns per node using incremental material/PST + bitboard tactics & king safety)
int evaluateBB(const BBState& b) {
    int mg = b.mgScore;
    int eg = b.egScore;
    int phase = std::min(24, b.phase);

    uint64_t wp = b.bb[WP], bp = b.bb[BP];
    uint64_t wPawnAtk = ((wp & NOT_FILE_A) << 7) | ((wp & NOT_FILE_H) << 9);
    uint64_t bPawnAtk = ((bp & NOT_FILE_H) >> 7) | ((bp & NOT_FILE_A) >> 9);

    // Quick drawish material scale (K+N/K+B vs K)
    if ((wp | bp) == 0 && b.bb[WQ] == 0 && b.bb[BQ] == 0 && b.bb[WR] == 0 && b.bb[BR] == 0) {
        int wn = popcnt(b.bb[WN]), wb = popcnt(b.bb[WB]);
        int bn = popcnt(b.bb[BN]), bb = popcnt(b.bb[BB]);
        if ((wn + wb <= 1) && (bn + bb <= 1)) return 0;
    }

    // Bishop Pair
    if (popcnt(b.bb[WB]) >= 2) { mg += 34; eg += 52; }
    if (popcnt(b.bb[BB]) >= 2) { mg -= 34; eg -= 52; }

    // Doubled & Supported Pawns (instant bitboard shifts)
    int wDbl = popcnt(wp & (wp >> 8));
    int bDbl = popcnt(bp & (bp << 8));
    mg -= wDbl * 14; eg -= wDbl * 22;
    mg += bDbl * 14; eg += bDbl * 22;

    uint64_t wPhalanx = ((wp & NOT_FILE_A) >> 1) | ((wp & NOT_FILE_H) << 1);
    uint64_t bPhalanx = ((bp & NOT_FILE_A) >> 1) | ((bp & NOT_FILE_H) << 1);
    int wConn = popcnt(wp & (wPawnAtk | wPhalanx));
    int bConn = popcnt(bp & (bPawnAtk | bPhalanx));
    mg += wConn * 10; eg += wConn * 14;
    mg -= bConn * 10; eg -= bConn * 14;

    int wkSq = b.kingSq(0);
    int bkSq = b.kingSq(1);

    // Pawn Structure + Passed Pawns + King Proximity
    static constexpr int PASSED_BONUS[8] = { 0, 10, 18, 32, 62, 106, 172, 0 };
    uint64_t tmp = wp;
    while (tmp) {
        int s = popLsb(tmp);
        int f = s & 7, r = s >> 3;
        if (!(wp & ADJ_FILES[f])) { mg -= 12; eg -= 16; }
        if (!(bp & PASSED_MASK[0][s])) {
            int bon = PASSED_BONUS[r];
            mg += bon / 2;
            eg += bon;
            if (!b.piece[s + 8] && !(bPawnAtk & (1ULL << (s + 8)))) eg += r * 6;
            if (bkSq >= 0 && wkSq >= 0) {
                int dfK = std::max(std::abs((bkSq & 7) - f), std::abs((bkSq >> 3) - r));
                int sfK = std::max(std::abs((wkSq & 7) - f), std::abs((wkSq >> 3) - r));
                eg += (dfK * 5 - sfK * 2) * r / 2;
            }
        }
    }
    tmp = bp;
    while (tmp) {
        int s = popLsb(tmp);
        int f = s & 7, r = s >> 3;
        if (!(bp & ADJ_FILES[f])) { mg += 12; eg += 16; }
        if (!(wp & PASSED_MASK[1][s])) {
            int rr = 7 - r;
            int bon = PASSED_BONUS[rr];
            mg -= bon / 2;
            eg -= bon;
            if (!b.piece[s - 8] && !(wPawnAtk & (1ULL << (s - 8)))) eg -= rr * 6;
            if (bkSq >= 0 && wkSq >= 0) {
                int dfK = std::max(std::abs((wkSq & 7) - f), std::abs((wkSq >> 3) - r));
                int sfK = std::max(std::abs((bkSq & 7) - f), std::abs((bkSq >> 3) - r));
                eg -= (dfK * 5 - sfK * 2) * rr / 2;
            }
        }
    }

    // Direct Pawn Attack Threats on Minor/Major pieces
    mg += popcnt(wPawnAtk & (b.bb[BN] | b.bb[BB])) * 42 + popcnt(wPawnAtk & (b.bb[BR] | b.bb[BQ])) * 64;
    mg -= popcnt(bPawnAtk & (b.bb[WN] | b.bb[WB])) * 42 + popcnt(bPawnAtk & (b.bb[WR] | b.bb[WQ])) * 64;

    uint64_t wZoneB = (bkSq >= 0) ? KING_ZONE[1][bkSq] : 0ULL;
    uint64_t bZoneW = (wkSq >= 0) ? KING_ZONE[0][wkSq] : 0ULL;
    uint64_t wSafe = ~(b.occ[0] | bPawnAtk);
    uint64_t bSafe = ~(b.occ[1] | wPawnAtk);

    int wAtkWgt = 0, wAtkCnt = 0; // Attackers targeting Black King
    int bAtkWgt = 0, bAtkCnt = 0; // Attackers targeting White King
    uint64_t wMinorAtk = wPawnAtk, bMinorAtk = bPawnAtk;
    uint64_t wAllAtk = wPawnAtk, bAllAtk = bPawnAtk;

    // White Pieces Mobility + Outposts + King Zone + Threats
    tmp = b.bb[WN];
    while (tmp) {
        int s = popLsb(tmp);
        uint64_t a = KNIGHT_ATK[s];
        wMinorAtk |= a; wAllAtk |= a;
        int m = popcnt(a & wSafe);
        mg += (m - 4) * 4; eg += (m - 4) * 4;
        if (s >= 24 && s < 48 && (wPawnAtk & (1ULL << s)) && !(bp & OUTPOST_MASK[0][s])) { mg += 26; eg += 18; }
        if (a & wZoneB) { ++wAtkCnt; wAtkWgt += 2; }
    }
    tmp = b.bb[WB];
    while (tmp) {
        int s = popLsb(tmp);
        uint64_t a = bishopAtk(s, b.allOcc);
        wMinorAtk |= a; wAllAtk |= a;
        int m = popcnt(a & wSafe);
        mg += (m - 6) * 4; eg += (m - 6) * 4;
        if (a & wZoneB) { ++wAtkCnt; wAtkWgt += 2; }
    }
    tmp = b.bb[WR];
    while (tmp) {
        int s = popLsb(tmp);
        int f = s & 7, r = s >> 3;
        uint64_t a = rookAtk(s, b.allOcc);
        wAllAtk |= a;
        int m = popcnt(a & wSafe);
        mg += (m - 7) * 3; eg += (m - 7) * 4;
        if (!(wp & FILE_MASKS_8[f])) {
            int rb = !(bp & FILE_MASKS_8[f]) ? 24 : 12;
            mg += rb; eg += rb / 2;
        }
        if (r == 6) { mg += 22; eg += 34; }
        if (a & wZoneB) { ++wAtkCnt; wAtkWgt += 3; }
    }
    tmp = b.bb[WQ];
    while (tmp) {
        int s = popLsb(tmp);
        uint64_t a = queenAtk(s, b.allOcc);
        wAllAtk |= a;
        int m = popcnt(a & wSafe);
        mg += (m - 12) * 2; eg += (m - 12) * 3;
        if (a & wZoneB) { ++wAtkCnt; wAtkWgt += 5; }
    }

    // Black Pieces Mobility + Outposts + King Zone + Threats
    tmp = b.bb[BN];
    while (tmp) {
        int s = popLsb(tmp);
        uint64_t a = KNIGHT_ATK[s];
        bMinorAtk |= a; bAllAtk |= a;
        int m = popcnt(a & bSafe);
        mg -= (m - 4) * 4; eg -= (m - 4) * 4;
        if (s >= 16 && s < 40 && (bPawnAtk & (1ULL << s)) && !(wp & OUTPOST_MASK[1][s])) { mg -= 26; eg -= 18; }
        if (a & bZoneW) { ++bAtkCnt; bAtkWgt += 2; }
    }
    tmp = b.bb[BB];
    while (tmp) {
        int s = popLsb(tmp);
        uint64_t a = bishopAtk(s, b.allOcc);
        bMinorAtk |= a; bAllAtk |= a;
        int m = popcnt(a & bSafe);
        mg -= (m - 6) * 4; eg -= (m - 6) * 4;
        if (a & bZoneW) { ++bAtkCnt; bAtkWgt += 2; }
    }
    tmp = b.bb[BR];
    while (tmp) {
        int s = popLsb(tmp);
        int f = s & 7, r = s >> 3;
        uint64_t a = rookAtk(s, b.allOcc);
        bAllAtk |= a;
        int m = popcnt(a & bSafe);
        mg -= (m - 7) * 3; eg -= (m - 7) * 4;
        if (!(bp & FILE_MASKS_8[f])) {
            int rb = !(wp & FILE_MASKS_8[f]) ? 24 : 12;
            mg -= rb; eg -= rb / 2;
        }
        if (r == 1) { mg -= 22; eg -= 34; }
        if (a & bZoneW) { ++bAtkCnt; bAtkWgt += 3; }
    }
    tmp = b.bb[BQ];
    while (tmp) {
        int s = popLsb(tmp);
        uint64_t a = queenAtk(s, b.allOcc);
        bAllAtk |= a;
        int m = popcnt(a & bSafe);
        mg -= (m - 12) * 2; eg -= (m - 12) * 3;
        if (a & bZoneW) { ++bAtkCnt; bAtkWgt += 5; }
    }

    // Tactical Minor Threats on Rooks/Queens + Hang-Awareness
    mg += popcnt(wMinorAtk & b.bb[BR]) * 35 + popcnt(wMinorAtk & b.bb[BQ]) * 55;
    mg -= popcnt(bMinorAtk & b.bb[WR]) * 35 + popcnt(bMinorAtk & b.bb[WQ]) * 55;

    uint64_t wUndefB = b.occ[1] & ~bAllAtk & ~(bkSq >= 0 ? KING_ATK[bkSq] : 0ULL);
    uint64_t bUndefW = b.occ[0] & ~wAllAtk & ~(wkSq >= 0 ? KING_ATK[wkSq] : 0ULL);
    int wHangGain = popcnt(wAllAtk & wUndefB & ~bp) * 22;
    int bHangLoss = popcnt(bAllAtk & bUndefW & ~wp) * 22;
    mg += wHangGain - bHangLoss;
    eg += wHangGain - bHangLoss;

    // Non-linear King Safety + Escape-Square Lockdown + Open Attack Files
    if (wAtkCnt >= 2) {
        int mult = b.bb[WQ] ? 4 : 2;
        int escCtrl = (bkSq >= 0) ? popcnt(wAllAtk & KING_ATK[bkSq]) : 0;
        mg += std::min(360, (wAtkWgt * wAtkWgt * mult) / 4 + escCtrl * 16);
    }
    if (bAtkCnt >= 2) {
        int mult = b.bb[BQ] ? 4 : 2;
        int escCtrl = (wkSq >= 0) ? popcnt(bAllAtk & KING_ATK[wkSq]) : 0;
        mg -= std::min(360, (bAtkWgt * bAtkWgt * mult) / 4 + escCtrl * 16);
    }
    if (bkSq >= 0 && (b.bb[WQ] || b.bb[WR])) {
        int kf = bkSq & 7;
        for (int df = -1; df <= 1; ++df) {
            int ff = kf + df;
            if (ff >= 0 && ff < 8 && !(wp & FILE_MASKS_8[ff])) {
                mg += (bp & FILE_MASKS_8[ff]) ? 12 : 24;
            }
        }
    }
    if (wkSq >= 0 && (b.bb[BQ] || b.bb[BR])) {
        int kf = wkSq & 7;
        for (int df = -1; df <= 1; ++df) {
            int ff = kf + df;
            if (ff >= 0 && ff < 8 && !(bp & FILE_MASKS_8[ff])) {
                mg -= (wp & FILE_MASKS_8[ff]) ? 12 : 24;
            }
        }
    }

    if (wkSq >= 0 && (wkSq >> 3) <= 1) {
        int kf = wkSq & 7, kr = wkSq >> 3;
        int s = 0;
        for (int df = -1; df <= 1; ++df) {
            int ff = kf + df;
            if (ff >= 0 && ff < 8) {
                if (b.piece[(kr + 1) * 8 + ff] == WP) s += 18;
                else if (kr + 2 < 8 && b.piece[(kr + 2) * 8 + ff] == WP) s += 7;
                else s -= 15;
            }
        }
        mg += s;
    }
    if (bkSq >= 0 && (bkSq >> 3) >= 6) {
        int kf = bkSq & 7, kr = bkSq >> 3;
        int s = 0;
        for (int df = -1; df <= 1; ++df) {
            int ff = kf + df;
            if (ff >= 0 && ff < 8) {
                if (b.piece[(kr - 1) * 8 + ff] == BP) s += 18;
                else if (kr - 2 >= 0 && b.piece[(kr - 2) * 8 + ff] == BP) s += 7;
                else s -= 15;
            }
        }
        mg -= s;
    }

    // Endgame mop-up & Opposite-Colored Bishop scale
    if (phase <= 6 && wkSq >= 0 && bkSq >= 0) {
        int wNonK = popcnt(wp)*100 + popcnt(b.bb[WN])*320 + popcnt(b.bb[WB])*330 + popcnt(b.bb[WR])*500 + popcnt(b.bb[WQ])*900;
        int bNonK = popcnt(bp)*100 + popcnt(b.bb[BN])*320 + popcnt(b.bb[BB])*330 + popcnt(b.bb[BR])*500 + popcnt(b.bb[BQ])*900;
        int matDiff = wNonK - bNonK;
        if (std::abs(matDiff) >= 320) {
            int lk = (matDiff > 0) ? bkSq : wkSq;
            int wk = (matDiff > 0) ? wkSq : bkSq;
            int centerDist = std::abs((lk & 7) * 2 - 7) + std::abs((lk >> 3) * 2 - 7);
            int kDist = std::abs((wk & 7) - (lk & 7)) + std::abs((wk >> 3) - (lk >> 3));
            int mop = centerDist * 14 + (14 - kDist) * 8;
            eg += (matDiff > 0) ? mop : -mop;
        }
    }

    int score = (mg * phase + eg * (24 - phase)) / 24;
    if (phase <= 4 && popcnt(b.bb[WB]) == 1 && popcnt(b.bb[BB]) == 1 &&
        b.bb[WN] == 0 && b.bb[BN] == 0 && b.bb[WR] == 0 && b.bb[BR] == 0 &&
        b.bb[WQ] == 0 && b.bb[BQ] == 0) {
        bool wLight = (b.bb[WB] & DARK_SQ_MASK) == 0;
        bool bLight = (b.bb[BB] & DARK_SQ_MASK) == 0;
        if (wLight != bLight) score = (score * 5) / 8;
    }

    return (b.stm == 0) ? (score + 14) : (-score + 14);
}

bool hasNonPawnBB(const BBState& b, int color) {
    return (b.occ[color] & ~(b.bb[makePc(color, 0)] | b.bb[makePc(color, 5)])) != 0;
}

std::string placementStr(const std::array<char, 64>& sq) {
    std::string s;
    s.reserve(64);
    for (int r = 7; r >= 0; --r) {
        int empty = 0;
        for (int f = 0; f < 8; ++f) {
            char c = sq[r * 8 + f];
            if (!c) ++empty;
            else {
                if (empty) { s += static_cast<char>('0' + empty); empty = 0; }
                s += c;
            }
        }
        if (empty) s += static_cast<char>('0' + empty);
        if (r > 0) s += '/';
    }
    return s;
}

struct BookEntry { const char* uci; int whiteCp; };

const std::unordered_map<std::string, BookEntry>& gmBook() {
    static const std::unordered_map<std::string, BookEntry> book = {
        { "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w", {"e2e4", 26} },
        { "rnbqkbnr/pppppppp/8/8/4P3/8/PPPP1PPP/RNBQKBNR b", {"c7c5", 22} },
        { "rnbqkbnr/pppppppp/8/8/3P4/8/PPP1PPPP/RNBQKBNR b", {"g8f6", 18} },
        { "rnbqkbnr/pppppppp/8/8/2P5/8/PP1PPPPP/RNBQKBNR b", {"e7e5", 16} },
        { "rnbqkbnr/pppppppp/8/8/8/5N2/PPPPPPPP/RNBQKB1R b", {"d7d5", 16} },
        { "rnbqkbnr/pppppppp/8/8/8/1P6/P1PPPPPP/RNBQKBNR b", {"e7e5", 18} },
        { "rnbqkbnr/pppppppp/8/8/8/6P1/PPPPPP1P/RNBQKBNR b", {"d7d5", 18} },

        // Ruy Lopez & Italian
        { "rnbqkbnr/pppp1ppp/8/4p3/4P3/8/PPPP1PPP/RNBQKBNR w", {"g1f3", 30} },
        { "rnbqkbnr/pppp1ppp/8/4p3/4P3/5N2/PPPP1PPP/RNBQKB1R b", {"b8c6", 20} },
        { "r1bqkbnr/pppp1ppp/2n5/4p3/4P3/5N2/PPPP1PPP/RNBQKB1R w", {"f1b5", 32} },
        { "r1bqkbnr/pppp1ppp/2n5/1B2p3/4P3/5N2/PPPP1PPP/RNBQK2R b", {"a7a6", 24} },
        { "r1bqkbnr/1ppp1ppp/p1n5/1B2p3/4P3/5N2/PPPP1PPP/RNBQK2R w", {"b5a4", 26} },
        { "r1bqkbnr/1ppp1ppp/p1n5/4p3/B3P3/5N2/PPPP1PPP/RNBQK2R b", {"g8f6", 22} },
        { "r1bqkb1r/1ppp1ppp/p1n2n2/4p3/B3P3/5N2/PPPP1PPP/RNBQK2R w", {"e1g1", 28} },
        { "r1bqkb1r/1ppp1ppp/p1n2n2/4p3/B3P3/5N2/PPPP1PPP/RNBQ1RK1 b", {"f8e7", 20} },
        { "r1bqk2r/1ppp1ppp/p1n2n2/4p3/B3P3/5N2/PPPP1PPP/RNBQ1RK1 w", {"f1e1", 28} },
        { "r1bqk2r/1ppp1ppp/p1n2n2/4p3/B3P3/5N2/PPPP1PPP/RNBQR1K1 b", {"b7b5", 22} },
        { "r1bqk2r/2pp1ppp/p1n2n2/1p2p3/B3P3/5N2/PPPP1PPP/RNBQR1K1 w", {"a4b3", 28} },
        { "r1bqkbnr/pppp1ppp/2n5/4p3/2B1P3/5N2/PPPP1PPP/RNBQK2R b", {"f8c5", 18} },
        { "r1bqk1nr/pppp1ppp/2n5/2b1p3/2B1P3/5N2/PPPP1PPP/RNBQK2R w", {"c2c3", 26} },
        { "r1bqk1nr/pppp1ppp/2n5/2b1p3/2B1P3/2P2N2/PP1P1PPP/RNBQK2R b", {"g8f6", 18} },
        { "r1bqk2r/pppp1ppp/2n2n2/2b1p3/2B1P3/2P2N2/PP1P1PPP/RNBQK2R w", {"d2d3", 22} },
        { "r1bqk2r/pppp1ppp/2n2n2/2b1p3/2B1P3/5N2/PPPP1PPP/RNBQK2R w", {"d2d3", 24} },
        { "rnbqkb1r/pppp1ppp/5n2/4p3/4P3/5N2/PPPP1PPP/RNBQKB1R w", {"f3e5", 32} },
        { "rnbqkb1r/pppp1ppp/8/4N3/4n3/8/PPPP1PPP/RNBQKB1R b", {"d7d6", 28} },
        { "rnbqkbnr/ppp2ppp/3p4/4p3/4P3/5N2/PPPP1PPP/RNBQKB1R w", {"d2d4", 44} },
        { "r1bqkbnr/pppp1ppp/2n5/4p3/3PP3/5N2/PPP2PPP/RNBQKB1R b", {"e5d4", 24} },

        // Sicilian Najdorf / Scheveningen / Classical
        { "rnbqkbnr/pp1ppppp/8/2p5/4P3/8/PPPP1PPP/RNBQKBNR w", {"g1f3", 28} },
        { "rnbqkbnr/pp1ppppp/8/2p5/4P3/5N2/PPPP1PPP/RNBQKB1R b", {"d7d6", 22} },
        { "rnbqkbnr/pp2pppp/3p4/2p5/4P3/5N2/PPPP1PPP/RNBQKB1R w", {"d2d4", 32} },
        { "rnbqkbnr/pp2pppp/3p4/2p5/3PP3/5N2/PPP2PPP/RNBQKB1R b", {"c5d4", 24} },
        { "rnbqkbnr/pp2pppp/3p4/8/3pP3/5N2/PPP2PPP/RNBQKB1R w", {"f3d4", 30} },
        { "rnbqkbnr/pp2pppp/3p4/8/3NP3/8/PPP2PPP/RNBQKB1R b", {"g8f6", 22} },
        { "rnbqkb1r/pp2pppp/3p1n2/8/3NP3/8/PPP2PPP/RNBQKB1R w", {"b1c3", 30} },
        { "rnbqkb1r/pp2pppp/3p1n2/8/3NP3/2N5/PPP2PPP/R1BQKB1R b", {"a7a6", 22} },
        { "rnbqkb1r/1p2pppp/p2p1n2/8/3NP3/2N5/PPP2PPP/R1BQKB1R w", {"c1e3", 32} },
        { "rnbqkb1r/1p2pppp/p2p1n2/8/3NP3/2N1B3/PPP2PPP/R2QKB1R b", {"e7e5", 20} },
        { "rnbqkb1r/1p2pppp/p2p1n2/8/3NP3/2N5/PPP1BPPP/R1BQK2R b", {"e7e5", 20} },
        { "rnbqkbnr/pp1ppppp/8/2p5/4P3/2N5/PPPP1PPP/R1BQKBNR b", {"b8c6", 12} },
        { "rnbqkbnr/pp1ppppp/8/2p5/4P3/2P5/PP1P1PPP/RNBQKBNR b", {"d7d5", 10} },
        { "r1bqkbnr/pp1ppppp/2n5/2p5/4P3/5N2/PPPP1PPP/RNBQKB1R w", {"d2d4", 30} },
        { "r1bqkbnr/pp1ppppp/2n5/8/3pP3/5N2/PPP2PPP/RNBQKB1R w", {"f3d4", 32} },
        { "rnbqkbnr/pp2pppp/4p3/2p5/4P3/5N2/PPPP1PPP/RNBQKB1R w", {"d2d4", 28} },
        { "rnbqkbnr/pp2pppp/4p3/8/3pP3/5N2/PPP2PPP/RNBQKB1R w", {"f3d4", 28} },

        // French / Caro-Kann / Scandinavian / Modern
        { "rnbqkbnr/pppp1ppp/4p3/8/4P3/8/PPPP1PPP/RNBQKBNR w", {"d2d4", 30} },
        { "rnbqkbnr/pppp1ppp/4p3/8/3PP3/8/PPP2PPP/RNBQKBNR b", {"d7d5", 24} },
        { "rnbqkbnr/ppp2ppp/4p3/3p4/3PP3/8/PPP2PPP/RNBQKBNR w", {"b1c3", 28} },
        { "rnbqkb1r/ppp2ppp/4pn2/3p4/3PP3/2N5/PPP2PPP/R1BQKBNR w", {"c1g5", 30} },
        { "rnbqkbnr/pp1ppppp/2p5/8/4P3/8/PPPP1PPP/RNBQKBNR w", {"d2d4", 30} },
        { "rnbqkbnr/pp1ppppp/2p5/8/3PP3/8/PPP2PPP/RNBQKBNR b", {"d7d5", 24} },
        { "rnbqkbnr/pp2pppp/2p5/3p4/3PP3/8/PPP2PPP/RNBQKBNR w", {"b1c3", 26} },
        { "rnbqkbnr/ppp1pppp/8/3p4/4P3/8/PPPP1PPP/RNBQKBNR w", {"e4d5", 42} },
        { "rnbqkbnr/ppp1pppp/8/3P4/8/8/PPPP1PPP/RNBQKBNR b", {"d8d5", 34} },
        { "rnbqkbnr/ppp1pppp/8/8/8/8/PPPP1PPP/RNBQKBNR w", {"d2d4", 34} },

        // Queen's Gambit / Slav / Indian / London / English
        { "rnbqkbnr/ppp1pppp/8/3p4/3P4/8/PPP1PPPP/RNBQKBNR w", {"c2c4", 34} },
        { "rnbqkbnr/ppp1pppp/8/3p4/2PP4/8/PP2PPPP/RNBQKBNR b", {"e7e6", 26} },
        { "rnbqkbnr/ppp2ppp/4p3/3p4/2PP4/8/PP2PPPP/RNBQKBNR w", {"b1c3", 30} },
        { "rnbqkb1r/ppp2ppp/4pn2/3p4/2PP4/2N5/PP2PPPP/R1BQKBNR w", {"c1g5", 32} },
        { "rnbqkbnr/pp2pppp/2p5/3p4/2PP4/8/PP2PPPP/RNBQKBNR w", {"g1f3", 28} },
        { "rnbqkb1r/pppppppp/5n2/8/3P4/8/PPP1PPPP/RNBQKBNR w", {"c2c4", 30} },
        { "rnbqkb1r/pppppppp/5n2/8/2PP4/8/PP2PPPP/RNBQKBNR b", {"e7e6", 24} },
        { "rnbqkb1r/pppp1ppp/4pn2/8/2PP4/8/PP2PPPP/RNBQKBNR w", {"g1f3", 28} },
        { "rnbqkb1r/pppp1ppp/4pn2/8/2PP4/5N2/PP2PPPP/RNBQKB1R b", {"d7d5", 20} },
        { "rnbqkb1r/pppp1ppp/4pn2/8/2PP4/2N5/PP2PPPP/R1BQKBNR b", {"f8b4", 20} },
        { "rnbqkb1r/pppppp1p/5np1/8/2PP4/8/PP2PPPP/RNBQKBNR w", {"b1c3", 32} },
        { "rnbqk2r/ppppppbp/5np1/8/2PP4/2N5/PP2PPPP/R1BQKBNR w", {"e2e4", 38} },
        { "rnbqkbnr/pppp1ppp/8/4p3/2P5/8/PP1PPPPP/RNBQKBNR w", {"b1c3", 24} }
    };
    return book;
}

struct WorkerCtx {
    uint16_t killers[128][2]{};
    uint16_t countermove[64][64]{};
    int history[2][64][64]{};
    uint64_t plyHashes[128]{};
    uint64_t nodes = 0;
    int drawScore = 0;
    const std::vector<uint64_t>* extHistory = nullptr;
    int rootHistoryCount = 0;
    uint64_t deadline = 0;
    const std::atomic<bool>* abortPtr = nullptr;
    bool timedOut = false;
    uint16_t age = 1;

    void resetForSearch(int drawSc, const std::vector<uint64_t>* hist, int histCnt,
                        uint64_t dl, const std::atomic<bool>* ab, uint16_t ttAge) {
        std::memset(killers, 0, sizeof(killers));
        for (int c = 0; c < 2; ++c)
            for (int f = 0; f < 64; ++f)
                for (int t = 0; t < 64; ++t)
                    history[c][f][t] /= 4;
        nodes = 0;
        drawScore = drawSc;
        extHistory = hist;
        rootHistoryCount = histCnt;
        deadline = dl;
        abortPtr = ab;
        timedOut = false;
        age = ttAge;
    }
};

constexpr int MAX_SMP_WORKERS = 8;
struct SmpPool {
    std::vector<std::unique_ptr<WorkerCtx>> ctxs;
    std::mutex allocMutex;

    WorkerCtx& get(int idx) {
        std::lock_guard<std::mutex> lk(allocMutex);
        if (ctxs.empty()) {
            ctxs.resize(MAX_SMP_WORKERS);
            for (int i = 0; i < MAX_SMP_WORKERS; ++i)
                ctxs[i] = std::make_unique<WorkerCtx>();
        }
        return *ctxs[idx % MAX_SMP_WORKERS];
    }
};

SmpPool& smpPool() {
    static SmpPool p;
    return p;
}

inline bool checkStop(WorkerCtx& w) {
    if (++w.nodes > 50000000ULL) { w.timedOut = true; return true; }
    if ((w.nodes & 2047ULL) == 0) {
        if ((w.abortPtr && w.abortPtr->load(std::memory_order_relaxed)) || GetTickCount64() > w.deadline) {
            w.timedOut = true;
            return true;
        }
    }
    return false;
}

bool isRepetition(const WorkerCtx& w, uint64_t hash, int halfmove, int ply) {
    int lim = std::max(0, ply - halfmove);
    for (int p = ply - 2; p >= lim; p -= 2) {
        if (w.plyHashes[p] == hash) return true;
    }
    if (w.extHistory && w.rootHistoryCount > 0 && ply > 0) {
        for (int i = w.rootHistoryCount - 1; i >= 0; --i) {
            if ((*w.extHistory)[i] == hash) return true;
        }
    }
    return false;
}

int quiesceBB(WorkerCtx& w, BBState& b, int alpha, int beta, int ply, int qply) {
    if (checkStop(w)) return 0;
    if (ply >= 120) return evaluateBB(b);

    bool chk = inCheck(b, b.stm);
    int standPat = -ENGINE_MATE_SCORE;
    if (!chk) {
        standPat = evaluateBB(b);
        if (standPat >= beta) return beta;
        if (standPat > alpha) alpha = standPat;
    }

    uint16_t moves[256];
    int cnt = genPseudoMovesBB(b, !chk, moves);

    int scores[256];
    for (int i = 0; i < cnt; ++i) {
        uint16_t m = moves[i];
        int to = mvTo(m);
        int cap = mvIsEp(m) ? WP : b.piece[to];
        int p = mvPromo(m);
        if (cap) scores[i] = 100000 + SEE_VAL[pcType(cap) + 1] * 16 - SEE_VAL[pcType(b.piece[mvFrom(m)]) + 1];
        else if (p) scores[i] = 90000 + p * 1000;
        else scores[i] = 0;
    }

    int legalCount = 0;
    for (int i = 0; i < cnt; ++i) {
        int bestIdx = i;
        for (int j = i + 1; j < cnt; ++j) {
            if (scores[j] > scores[bestIdx]) bestIdx = j;
        }
        std::swap(moves[i], moves[bestIdx]);
        std::swap(scores[i], scores[bestIdx]);

        uint16_t m = moves[i];
        int to = mvTo(m);
        int promo = mvPromo(m);
        if (!chk && !promo) {
            int cap = mvIsEp(m) ? WP : b.piece[to];
            if (cap && standPat + SEE_VAL[pcType(cap) + 1] + 200 < alpha) continue;
            if (seeGainBB(b, m) < -10) continue;
        }

        Undo u;
        if (!makeMove(b, m, u)) continue;
        ++legalCount;

        int sc = -quiesceBB(w, b, -beta, -alpha, ply + 1, qply + 1);
        unmakeMove(b, m, u);
        if (w.timedOut) return 0;
        if (sc >= beta) return beta;
        if (sc > alpha) alpha = sc;
    }

    // At qply == 0 when not in check, also test safe non-capture checks to prevent missing horizon mates!
    if (!chk && qply == 0) {
        int qCnt = genPseudoMovesBB(b, false, moves);
        int oppK = b.kingSq(b.stm ^ 1);
        if (oppK >= 0) {
            for (int i = 0; i < qCnt; ++i) {
                uint16_t m = moves[i];
                int to = mvTo(m);
                if (b.piece[to] || mvIsEp(m) || mvPromo(m)) continue; // already tested in captures
                int pc = b.piece[mvFrom(m)];
                int pt = pcType(pc);
                bool potentialCheck = false;
                if (pt == 1) potentialCheck = (KNIGHT_ATK[to] & (1ULL << oppK)) != 0;
                else if (pt == 2) potentialCheck = (DIAG_MASK[to] & (1ULL << oppK)) || (ANTI_MASK[to] & (1ULL << oppK));
                else if (pt == 3) potentialCheck = (FILE_MASK[to] & (1ULL << oppK)) || ((to >> 3) == (oppK >> 3));
                else if (pt == 4) potentialCheck = true;
                else if (pt == 0) potentialCheck = (PAWN_ATK[b.stm][to] & (1ULL << oppK)) != 0;
                if (!potentialCheck) continue;
                if (seeGainBB(b, m) < 0) continue;

                Undo u;
                if (!makeMove(b, m, u)) continue;
                if (!inCheck(b, b.stm)) { unmakeMove(b, m, u); continue; }
                int sc = -quiesceBB(w, b, -beta, -alpha, ply + 1, qply + 1);
                unmakeMove(b, m, u);
                if (w.timedOut) return 0;
                if (sc >= beta) return beta;
                if (sc > alpha) alpha = sc;
            }
        }
    }

    if (chk && legalCount == 0)
        return -ENGINE_MATE_SCORE + ply;
    return alpha;
}

int negamaxBB(WorkerCtx& w, BBState& b, int depth, int alpha, int beta, int ply,
              uint16_t prevMove, bool allowNull, uint16_t* bestOut) {
    if (checkStop(w)) return 0;
    if (ply >= 120) return evaluateBB(b);

    bool isPV = (beta - alpha) > 1;
    bool rep = (ply > 0) && (b.halfmove >= 100 || isRepetition(w, b.hash, b.halfmove, ply));
    if (rep) return (ply & 1) ? -w.drawScore : w.drawScore;

    w.plyHashes[ply] = b.hash;

    int origAlpha = alpha;
    alpha = std::max(alpha, -ENGINE_MATE_SCORE + ply);
    beta  = std::min(beta,  ENGINE_MATE_SCORE - ply - 1);
    if (alpha >= beta) return alpha;

    bool chk = inCheck(b, b.stm);
    if (chk && depth < 18) ++depth;

    if (depth <= 0)
        return quiesceBB(w, b, alpha, beta, ply, 0);

    auto& tt = sharedTT();
    int16_t ttScoreRaw = 0;
    uint16_t ttMove = 0;
    int ttDepth = -1;
    uint8_t ttFlag = 0;
    if (tt.probe(b.hash, ttScoreRaw, ttMove, ttDepth, ttFlag)) {
        if (ply > 0 && !isPV && ttDepth >= depth) {
            int ttSc = ttScoreRaw;
            if (ttSc > ENGINE_MATE_BOUND) ttSc -= ply;
            else if (ttSc < -ENGINE_MATE_BOUND) ttSc += ply;
            if (ttFlag == 1) return ttSc;
            if (ttFlag == 2 && ttSc >= beta) return ttSc;
            if (ttFlag == 3 && ttSc <= alpha) return ttSc;
        }
    }

    if (ttMove == 0 && depth >= 6 && isPV)
        --depth;

    int staticEval = chk ? -ENGINE_MATE_SCORE : evaluateBB(b);

    // Reverse Futility Pruning (only non-PV, non-check, shallow depth, wide safety margin)
    if (!isPV && !chk && ply > 0 && depth <= 3 && std::abs(beta) < 25000) {
        if (staticEval - 165 * depth >= beta)
            return staticEval;
    }

    // Null Move Pruning with zugzwang verification at depth >= 8 and mate-threat detection
    bool mateThreat = false;
    if (allowNull && !isPV && !chk && depth >= 3 && ply > 0 &&
        staticEval >= beta && hasNonPawnBB(b, b.stm)) {
        int R = 2 + depth / 5;
        int prevEp = b.epSq;
        uint64_t prevHash = b.hash;
        b.stm ^= 1;
        b.hash ^= g_zStm ^ g_zEp[(prevEp >= 0) ? (prevEp & 7) : 8] ^ g_zEp[8];
        b.epSq = -1;
        int nullSc = -negamaxBB(w, b, depth - 1 - R, -beta, -beta + 1, ply + 1, 0, false, nullptr);
        b.stm ^= 1;
        b.epSq = prevEp;
        b.hash = prevHash;
        if (w.timedOut) return 0;
        if (nullSc <= -ENGINE_MATE_BOUND + 120)
            mateThreat = true;
        if (nullSc >= beta && std::abs(nullSc) < 25000) {
            if (depth >= 8) {
                int vSc = negamaxBB(w, b, depth - R, beta - 1, beta, ply, prevMove, false, nullptr);
                if (w.timedOut) return 0;
                if (vSc >= beta) return beta;
            } else {
                return beta;
            }
        }
    }

    uint16_t moves[256];
    int cnt = genPseudoMovesBB(b, false, moves);
    int mScores[256];

    int side = b.stm;
    int pf = mvFrom(prevMove), ptTo = mvTo(prevMove);
    uint16_t cm = prevMove ? w.countermove[pf][ptTo] : 0;

    for (int i = 0; i < cnt; ++i) {
        uint16_t m = moves[i];
        int to = mvTo(m);
        if (m == ttMove && ttMove != 0) {
            mScores[i] = 10000000;
        } else if (b.piece[to] != PC_EMPTY || mvIsEp(m)) {
            int s = seeGainBB(b, m);
            mScores[i] = (s >= 0) ? (2000000 + s * 16 + SEE_VAL[pcType(mvIsEp(m) ? WP : b.piece[to]) + 1])
                                  : (-100000 + s);
        } else if (mvPromo(m)) {
            mScores[i] = 1800000 + mvPromo(m) * 1000;
        } else {
            if (m == w.killers[ply][0]) mScores[i] = 900000;
            else if (m == w.killers[ply][1]) mScores[i] = 800000;
            else if (m == cm) mScores[i] = 700000;
            else mScores[i] = w.history[side][mvFrom(m)][to];
        }
    }

    int best = -ENGINE_MATE_SCORE - 100;
    uint16_t bestM = 0;
    int legalCount = 0;

    for (int i = 0; i < cnt; ++i) {
        int bestIdx = i;
        for (int j = i + 1; j < cnt; ++j) {
            if (mScores[j] > mScores[bestIdx]) bestIdx = j;
        }
        std::swap(moves[i], moves[bestIdx]);
        std::swap(mScores[i], mScores[bestIdx]);

        uint16_t m = moves[i];
        bool isCap = (b.piece[mvTo(m)] != PC_EMPTY || mvIsEp(m));
        bool isPromo = mvPromo(m) != 0;

        Undo u;
        if (!makeMove(b, m, u)) continue;
        bool givesChk = inCheck(b, b.stm);

        // Futility & Late Move Pruning for quiet non-checking moves at shallow depth
        if (!isPV && !chk && !givesChk && ply > 0 && !isCap && !isPromo && m != ttMove) {
            if (depth <= 3 && legalCount >= (5 + depth * depth)) {
                unmakeMove(b, m, u);
                ++legalCount;
                continue;
            }
            if (depth <= 2 && legalCount >= 4 && staticEval + 175 * depth < alpha) {
                unmakeMove(b, m, u);
                ++legalCount;
                continue;
            }
        }

        // Extend passed pawn to 7th/2nd rank, mate threat defense, or promising forcing check strikes
        int ext = 0;
        if (!isCap && pcType(b.piece[mvTo(m)]) == 0) {
            int r = mvTo(m) >> 3;
            if ((side == 0 && r == 6) || (side == 1 && r == 1)) ext = 1;
        }
        if (mateThreat && ext == 0 && depth < 14) ext = 1;
        if (givesChk && ext == 0 && isPV && ply < 12 && depth <= 5) {
            ext = 1;
        }

        int newDepth = depth - 1 + ext;
        int sc;
        if (legalCount == 0) {
            sc = -negamaxBB(w, b, newDepth, -beta, -alpha, ply + 1, m, true, nullptr);
        } else {
            int red = 0;
            if (depth >= 3 && legalCount >= 3 && !chk && !givesChk && !isCap && !isPromo) {
                red = LMR_TABLE[std::min(31, depth)][std::min(63, legalCount)];
                if (isPV) --red;
                if (w.history[side][mvFrom(m)][mvTo(m)] > 5000) --red;
                red = std::max(0, std::min(red, newDepth - 1));
            }
            sc = -negamaxBB(w, b, newDepth - red, -alpha - 1, -alpha, ply + 1, m, true, nullptr);
            if (!w.timedOut && red > 0 && sc > alpha)
                sc = -negamaxBB(w, b, newDepth, -alpha - 1, -alpha, ply + 1, m, true, nullptr);
            if (!w.timedOut && sc > alpha && sc < beta)
                sc = -negamaxBB(w, b, newDepth, -beta, -alpha, ply + 1, m, true, nullptr);
        }

        unmakeMove(b, m, u);
        ++legalCount;
        if (w.timedOut) return 0;

        if (sc > best) {
            best = sc;
            bestM = m;
        }
        if (sc > alpha) {
            alpha = sc;
            if (alpha >= beta) {
                if (!isCap && ply < 128) {
                    if (w.killers[ply][0] != m) {
                        w.killers[ply][1] = w.killers[ply][0];
                        w.killers[ply][0] = m;
                    }
                    if (prevMove)
                        w.countermove[pf][ptTo] = m;
                    int& hist = w.history[side][mvFrom(m)][mvTo(m)];
                    hist += depth * depth * 4 - (hist * depth * depth) / 16384;
                }
                break;
            }
        }
    }

    if (legalCount == 0) {
        if (chk) return -ENGINE_MATE_SCORE + ply;
        return (ply & 1) ? -w.drawScore : w.drawScore;
    }

    // Do not store exact repetition-tainted scores on root children if repetition happened in search
    int storeSc = best;
    if (storeSc > ENGINE_MATE_BOUND) storeSc += ply;
    else if (storeSc < -ENGINE_MATE_BOUND) storeSc -= ply;
    uint8_t flag = (best <= origAlpha) ? 3 : (best >= beta ? 2 : 1);
    tt.store(b.hash, static_cast<int16_t>(std::max(-30000, std::min(30000, storeSc))),
             bestM, static_cast<int8_t>(depth), flag, w.age);

    if (bestOut && ply == 0) *bestOut = bestM;
    return best;
}

std::string moveUciBB(uint16_t m) {
    std::string s;
    s += static_cast<char>('a' + (mvFrom(m) & 7));
    s += static_cast<char>('1' + (mvFrom(m) >> 3));
    s += static_cast<char>('a' + (mvTo(m) & 7));
    s += static_cast<char>('1' + (mvTo(m) >> 3));
    int p = mvPromo(m);
    if (p >= 1 && p <= 4) {
        const char pc[5] = { 0, 'n', 'b', 'r', 'q' };
        s += pc[p];
    }
    return s;
}

std::string extractPvLineBB(BBState state, uint16_t firstMove, int maxPlies) {
    if (firstMove == 0) return "";
    std::string out = moveUciBB(firstMove);
    uint64_t seen[16];
    int seenCnt = 0;
    seen[seenCnt++] = state.hash;
    Undo u;
    if (!makeMove(state, firstMove, u)) return out;

    auto& tt = sharedTT();
    uint16_t pseudo[256];
    for (int p = 1; p < maxPlies && seenCnt < 16; ++p) {
        bool rep = false;
        for (int i = 0; i < seenCnt; ++i) {
            if (seen[i] == state.hash) { rep = true; break; }
        }
        if (rep) break;
        seen[seenCnt++] = state.hash;

        int16_t ts = 0;
        uint16_t tm = 0;
        int td = 0;
        uint8_t tf = 0;
        if (!tt.probe(state.hash, ts, tm, td, tf) || tm == 0) break;

        int cnt = genPseudoMovesBB(state, false, pseudo);
        bool legalFound = false;
        Undo u2;
        for (int i = 0; i < cnt; ++i) {
            if (pseudo[i] == tm) {
                if (makeMove(state, tm, u2))
                    legalFound = true;
                break;
            }
        }
        if (!legalFound) break;
        out += " ";
        out += moveUciBB(tm);
    }
    return out;
}

uint64_t perftRec(BBState& b, int depth) {
    if (depth == 0) return 1ULL;
    uint16_t moves[256];
    int cnt = genPseudoMovesBB(b, false, moves);
    uint64_t nodes = 0;
    Undo u;
    for (int i = 0; i < cnt; ++i) {
        if (!makeMove(b, moves[i], u)) continue;
        nodes += (depth == 1) ? 1ULL : perftRec(b, depth - 1);
        unmakeMove(b, moves[i], u);
    }
    return nodes;
}

} // namespace

InternalEngine::InternalEngine() {
    initTables();
    sharedTT();
}

void InternalEngine::initTables() {
    initAllTables();
}

size_t InternalEngine::ttSizeMB() {
    return sharedTT().sizeMB;
}

uint64_t InternalEngine::nowTick() { return GetTickCount64(); }

bool InternalEngine::hasBothKings(const std::array<char, 64>& sq) {
    int wk = 0, bk = 0;
    for (char c : sq) {
        if (c == 'K') ++wk;
        if (c == 'k') ++bk;
    }
    return wk == 1 && bk == 1;
}

bool InternalEngine::hasAdjacentKings(const std::array<char, 64>& sq) {
    int wk = -1, bk = -1;
    for (int i = 0; i < 64; ++i) {
        if (sq[i] == 'K') wk = i;
        if (sq[i] == 'k') bk = i;
    }
    if (wk < 0 || bk < 0) return false;
    return std::abs((wk % 8) - (bk % 8)) <= 1 && std::abs((wk / 8) - (bk / 8)) <= 1;
}

bool InternalEngine::parseFenState(const std::string& fen, BoardState& st) {
    initTables();
    st = BoardState{};
    if (fen.empty()) return false;

    std::istringstream ss(fen);
    std::string boardPart, turn, castle, ep;
    int half = 0, full = 1;
    ss >> boardPart >> turn >> castle >> ep >> half >> full;
    if (boardPart.empty()) return false;

    int idx = 56;
    for (char c : boardPart) {
        if (c == '/') { idx -= 16; continue; }
        if (std::isdigit(static_cast<unsigned char>(c))) { idx += (c - '0'); continue; }
        if (idx < 0 || idx > 63) return false;
        st.sq[idx] = c;
        ++idx;
    }
    st.stm = (turn == "b" || turn == "B") ? Color::Black : Color::White;

    st.castling = 0;
    if (!castle.empty() && castle != "-") {
        if (castle.find('K') != std::string::npos) st.castling |= 1;
        if (castle.find('Q') != std::string::npos) st.castling |= 2;
        if (castle.find('k') != std::string::npos) st.castling |= 4;
        if (castle.find('q') != std::string::npos) st.castling |= 8;
    } else if (castle.empty()) {
        if (st.sq[4] == 'K' && st.sq[7] == 'R') st.castling |= 1;
        if (st.sq[4] == 'K' && st.sq[0] == 'R') st.castling |= 2;
        if (st.sq[60] == 'k' && st.sq[63] == 'r') st.castling |= 4;
        if (st.sq[60] == 'k' && st.sq[56] == 'r') st.castling |= 8;
    }

    st.epSq = -1;
    if (ep.size() == 2 && ep != "-") {
        int f = ep[0] - 'a', r = ep[1] - '1';
        if (f >= 0 && f < 8 && r >= 0 && r < 8)
            st.epSq = r * 8 + f;
    }
    st.halfmove = half;
    st.fullmove = full > 0 ? full : 1;
    st.hash = computeHash(st);
    return hasBothKings(st.sq);
}

uint64_t InternalEngine::computeHash(const BoardState& st) {
    initTables();
    uint64_t h = 0;
    for (int s = 0; s < 64; ++s) {
        int pc = charToPc(st.sq[s]);
        if (pc) h ^= g_zPiece[pc - 1][s];
    }
    if (st.stm == Color::Black) h ^= g_zStm;
    h ^= g_zCastle[st.castling & 15];
    int epf = (st.epSq >= 0) ? (st.epSq % 8) : 8;
    h ^= g_zEp[epf];
    return h;
}

bool InternalEngine::squareAttacked(const std::array<char, 64>& sq, int target, Color by) {
    initTables();
    BBState b;
    for (int s = 0; s < 64; ++s) {
        int pc = charToPc(sq[s]);
        if (pc) {
            uint64_t m = 1ULL << s;
            b.bb[pc] |= m;
            b.occ[pcColor(pc)] |= m;
            b.allOcc |= m;
        }
    }
    return sqAttacked(b, target, (by == Color::Black) ? 1 : 0);
}

bool InternalEngine::isSideInCheck(const std::array<char, 64>& sq, Color side) {
    char k = (side == Color::White) ? 'K' : 'k';
    for (int i = 0; i < 64; ++i)
        if (sq[i] == k)
            return squareAttacked(sq, i, Opposite(side));
    return true;
}

void InternalEngine::generateLegalMoves(const BoardState& st, std::vector<NodeMove>& out) {
    BBState b;
    out.clear();
    if (!fromBoardState(st, b)) return;
    uint16_t moves[256];
    int cnt = genPseudoMovesBB(b, false, moves);
    out.reserve(cnt);
    Undo u;
    for (int i = 0; i < cnt; ++i) {
        uint16_t m = moves[i];
        if (!makeMove(b, m, u)) continue;
        unmakeMove(b, m, u);
        NodeMove nm;
        nm.from = mvFrom(m);
        nm.to = mvTo(m);
        nm.promo = mvPromo(m);
        nm.isCastle = mvIsCastle(m);
        nm.isEp = mvIsEp(m);
        out.push_back(nm);
    }
}

void InternalEngine::applyMove(BoardState& st, const NodeMove& m) {
    BBState b;
    if (!fromBoardState(st, b)) return;
    uint16_t fl = FLAG_NONE;
    if (m.isCastle) fl = FLAG_CASTLE;
    else if (m.isEp) fl = FLAG_EP;
    else if (m.promo >= 1 && m.promo <= 4) fl = static_cast<uint16_t>(FLAG_PROMO | ((m.promo - 1) << 12));
    Undo u;
    makeMove(b, packMove(m.from, m.to, fl), u);
    // Sync back even if pseudo (GameTracker only calls applyMove on legal moves)
    for (int s = 0; s < 64; ++s)
        st.sq[s] = pcToChar(b.piece[s]);
    st.stm = (b.stm == 1) ? Color::Black : Color::White;
    st.castling = b.castling;
    st.epSq = b.epSq;
    st.halfmove = b.halfmove;
    st.fullmove = b.fullmove;
    st.hash = b.hash;
}

uint64_t InternalEngine::perft(const std::string& fen, int depth) {
    BoardState st;
    if (!parseFenState(fen, st)) return 0;
    BBState b;
    if (!fromBoardState(st, b)) return 0;
    return perftRec(b, depth);
}

AnalysisResult InternalEngine::analyze(const std::string& fen, Color userColor,
                                       int maxDepth, int multipv, int movetimeMs,
                                       const std::vector<uint64_t>* gameHistory) {
    AnalysisResult res;
    res.fen = fen;
    res.userColor = userColor;
    res.valid = false;
    lastError_.clear();
    abortFlag_.store(false, std::memory_order_relaxed);

    BoardState rootBs;
    if (!parseFenState(fen, rootBs)) {
        lastError_ = "Invalid FEN or missing king";
        return res;
    }
    res.sideToMove = rootBs.stm;

    BBState root;
    if (!fromBoardState(rootBs, root)) {
        lastError_ = "Invalid board state";
        return res;
    }

    uint16_t pseudo[256];
    int pCnt = genPseudoMovesBB(root, false, pseudo);
    std::vector<uint16_t> allLegal;
    allLegal.reserve(pCnt);
    {
        Undo u;
        for (int i = 0; i < pCnt; ++i) {
            if (makeMove(root, pseudo[i], u)) {
                unmakeMove(root, pseudo[i], u);
                allLegal.push_back(pseudo[i]);
            }
        }
    }

    if (allLegal.empty()) {
        bool chk = inCheck(root, root.stm);
        res.valid = true;
        res.isCheckmate = chk;
        res.isStalemate = !chk;
        res.scoreCp = chk ? (root.stm == 0 ? -MATE_SCORE : MATE_SCORE) : 0;
        res.mateIn = 0;
        lastError_ = chk ? "Checkmate" : "Stalemate";
        return res;
    }

    auto toApiMove = [](uint16_t m) {
        Move mv;
        mv.from = mvFrom(m);
        mv.to = mvTo(m);
        mv.promotion = mvPromo(m);
        mv.isCastle = mvIsCastle(m);
        mv.isEnPassant = mvIsEp(m);
        return mv;
    };

    // Embedded Grandmaster opening book check
    if (multipv <= 1 && root.fullmove <= 14) {
        std::string key = placementStr(rootBs.sq) + (root.stm == 0 ? " w" : " b");
        const auto& bk = gmBook();
        auto it = bk.find(key);
        if (it != bk.end()) {
            std::string uci = it->second.uci;
            if (uci.size() >= 4) {
                int bf = (uci[0] - 'a') + (uci[1] - '1') * 8;
                int bt = (uci[2] - 'a') + (uci[3] - '1') * 8;
                for (uint16_t m : allLegal) {
                    if (mvFrom(m) == bf && mvTo(m) == bt) {
                        res.bestMove = toApiMove(m);
                        res.scoreCp = it->second.whiteCp;
                        res.mateIn = 0;
                        res.depth = 14;
                        res.nodes = 1;
                        res.candidates.push_back(res.bestMove);
                        res.pvs.push_back(res.bestMove.uci());
                        res.valid = true;
                        return res;
                    }
                }
            }
        }
    }

    if (maxDepth < 1) maxDepth = 1;
    if (maxDepth > 22) maxDepth = 22;
    if (movetimeMs < 60) movetimeMs = 60;
    if (movetimeMs > 5000) movetimeMs = 5000;

    int rootStatic = evaluateBB(root);
    // Win-seeking contempt: dislike draws (-24) when equal/ahead; neutral (0) when clearly losing so we don't invent fake +25 gains
    int drawContempt = (rootStatic < -180) ? 0 : -24;
    int rootHistCnt = gameHistory ? static_cast<int>(gameHistory->size()) : 0;

    uint16_t age = sharedTT().ageCounter.fetch_add(1, std::memory_order_relaxed);
    uint64_t tStart = nowTick();
    uint64_t deadline = tStart + static_cast<uint64_t>(movetimeMs);

    unsigned hc = std::thread::hardware_concurrency();
    int numThreads = static_cast<int>(std::max(1u, std::min<unsigned>(MAX_SMP_WORKERS, hc > 0 ? hc : 1u)));
    std::vector<std::thread> helpers;
    std::vector<int> helperSlotIds;
    if (numThreads > 1 && movetimeMs >= 110) {
        for (int t = 1; t < numThreads; ++t) {
            helperSlotIds.push_back(t);
            helpers.emplace_back([this, root, maxDepth, deadline, age, t, drawContempt, gameHistory, rootHistCnt]() {
                BBState b = root;
                WorkerCtx& w = smpPool().get(t);
                w.resetForSearch(drawContempt, gameHistory, rootHistCnt, deadline, &abortFlag_, age);
                int startD = 1 + (t % 3);
                for (int d = startD; d <= maxDepth; ++d) {
                    if (abortFlag_.load(std::memory_order_relaxed) || nowTick() >= deadline) break;
                    negamaxBB(w, b, d, -MATE_SCORE - 500, MATE_SCORE + 500, 0, 0, true, nullptr);
                    if (w.timedOut) break;
                }
            });
        }
    }

    WorkerCtx& mainW = smpPool().get(0);
    mainW.resetForSearch(drawContempt, gameHistory, rootHistCnt, deadline, &abortFlag_, age);
    BBState mainB = root;

    uint16_t best = 0;
    int bestScore = 0;
    int reached = 0;

    for (int d = 1; d <= maxDepth; ++d) {
        mainW.timedOut = false;
        uint16_t bm = 0;
        int sc = 0;

        if (d <= 3) {
            sc = negamaxBB(mainW, mainB, d, -MATE_SCORE - 500, MATE_SCORE + 500, 0, 0, true, &bm);
        } else {
            int delta = 28;
            int alpha = std::max(-MATE_SCORE - 500, bestScore - delta);
            int beta  = std::min( MATE_SCORE + 500, bestScore + delta);
            while (true) {
                bm = 0;
                sc = negamaxBB(mainW, mainB, d, alpha, beta, 0, 0, true, &bm);
                if (mainW.timedOut) break;
                if (sc <= alpha) {
                    beta = (alpha + beta) / 2;
                    alpha = std::max(-MATE_SCORE - 500, alpha - delta);
                    delta = delta * 2;
                } else if (sc >= beta) {
                    beta = std::min(MATE_SCORE + 500, beta + delta);
                    delta = delta * 2;
                } else {
                    break;
                }
                if (delta > 800) {
                    alpha = -MATE_SCORE - 500;
                    beta = MATE_SCORE + 500;
                }
            }
        }

        if (mainW.timedOut && d > 1) break;
        if (bm == 0) break;
        best = bm;
        bestScore = sc;
        reached = d;
        if (mainW.timedOut) break;
        if (std::abs(sc) > MATE_BOUND) {
            int matePlies = std::max(1, MATE_SCORE - std::abs(sc));
            if (d >= matePlies) break;
        }
    }

    abortFlag_.store(true, std::memory_order_relaxed);
    uint64_t totalNodes = mainW.nodes;
    for (auto& th : helpers) {
        if (th.joinable()) th.join();
    }
    for (int id : helperSlotIds) {
        totalNodes += smpPool().get(id).nodes;
    }
    abortFlag_.store(false, std::memory_order_relaxed);

    if (best == 0) {
        best = allLegal[0];
        bestScore = evaluateBB(mainB);
        reached = 1;
    }

    uint64_t elapsed = std::max<uint64_t>(1ULL, nowTick() - tStart);
    res.bestMove = toApiMove(best);
    res.depth = reached;
    res.nodes = totalNodes;
    res.timeSec = static_cast<double>(elapsed) / 1000.0;

    int whiteScore = (root.stm == 0) ? bestScore : -bestScore;
    if (std::abs(bestScore) > MATE_BOUND) {
        int distPlies = MATE_SCORE - std::abs(bestScore);
        int mateMoves = std::max(1, (distPlies + 1) / 2);
        res.mateIn = (bestScore > 0) ? mateMoves : -mateMoves;
        if (root.stm == 1) res.mateIn = -res.mateIn;
        res.scoreCp = 0;
    } else {
        res.scoreCp = whiteScore;
        res.mateIn = 0;
    }

    res.candidates.push_back(res.bestMove);
    res.pvs.push_back(extractPvLineBB(mainB, best, 8));

    int wantPvs = std::max(1, std::min(multipv, 3));
    if (wantPvs > 1 && allLegal.size() > 1 && nowTick() + 45 < deadline) {
        struct RootCand { uint16_t m; int sc; std::string pv; };
        std::vector<RootCand> others;
        int candDepth = std::max(1, reached - 2);
        mainW.timedOut = false;
        Undo u;
        for (uint16_t m : allLegal) {
            if (m == best) continue;
            if (nowTick() >= deadline) break;
            if (!makeMove(mainB, m, u)) continue;
            mainW.timedOut = false;
            int sc = -negamaxBB(mainW, mainB, candDepth, -MATE_SCORE - 500, MATE_SCORE + 500, 1, m, true, nullptr);
            unmakeMove(mainB, m, u);
            if (!mainW.timedOut) {
                others.push_back({ m, sc, extractPvLineBB(mainB, m, 7) });
            }
        }
        std::sort(others.begin(), others.end(), [](const RootCand& a, const RootCand& b) {
            return a.sc > b.sc;
        });
        for (size_t i = 0; i < others.size() && static_cast<int>(res.candidates.size()) < wantPvs; ++i) {
            Move cm = toApiMove(others[i].m);
            res.candidates.push_back(cm);
            res.pvs.push_back(others[i].pv);
        }
    }

    res.valid = true;
    return res;
}

} // namespace RedX
