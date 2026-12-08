#define NOMINMAX
#include "StockfishManager.hpp"
#include <Windows.h>
#include <sstream>
#include <algorithm>
#include <cctype>
#include <cstring>
#include <fstream>

namespace RedX {

static void engLog(const std::string& s) {
    // Optional debug log next to EXE
    static std::string path;
    if (path.empty()) {
        char exePath[MAX_PATH] = {};
        GetModuleFileNameA(nullptr, exePath, MAX_PATH);
        path = exePath;
        size_t p = path.find_last_of("\\/");
        if (p != std::string::npos) path = path.substr(0, p + 1);
        path += "redx_engine.log";
    }
    std::ofstream f(path, std::ios::app);
    if (f) f << s << "\n";
}

StockfishManager::StockfishManager() = default;

StockfishManager::~StockfishManager() {
    stop();
}

static std::string findFirstMatchingExe(const std::string& dir, const std::string& pattern) {
    WIN32_FIND_DATAA fd{};
    HANDLE h = FindFirstFileA((dir + pattern).c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return "";
    std::string found;
    do {
        if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) {
            found = dir + fd.cFileName;
            break;
        }
    } while (FindNextFileA(h, &fd));
    FindClose(h);
    return found;
}

std::string StockfishManager::findEngine(const std::string& explicitPath) {
    std::vector<std::string> candidates;
    if (!explicitPath.empty())
        candidates.push_back(explicitPath);

    char exePath[MAX_PATH] = {};
    GetModuleFileNameA(nullptr, exePath, MAX_PATH);
    std::string dir = exePath;
    size_t pos = dir.find_last_of("\\/");
    if (pos != std::string::npos)
        dir = dir.substr(0, pos + 1);

    candidates.push_back(dir + "stockfish.exe");
    candidates.push_back(dir + "engines\\stockfish.exe");
    candidates.push_back(dir + "Stockfish\\stockfish.exe");
    candidates.push_back("stockfish.exe");
    candidates.push_back("C:\\stockfish\\stockfish.exe");
    candidates.push_back("C:\\Program Files\\Stockfish\\stockfish.exe");

    for (const auto& c : candidates) {
        DWORD attr = GetFileAttributesA(c.c_str());
        if (attr != INVALID_FILE_ATTRIBUTES && !(attr & FILE_ATTRIBUTE_DIRECTORY))
            return c;
    }

    // Wildcard search for official Stockfish release binaries (e.g. stockfish-windows-x86-64-avx2.exe)
    std::vector<std::string> searchDirs = {
        dir, dir + "engines\\", dir + "Stockfish\\",
        "C:\\stockfish\\", "C:\\Program Files\\Stockfish\\"
    };
    char* profEnv = nullptr;
    size_t profLen = 0;
    if (_dupenv_s(&profEnv, &profLen, "USERPROFILE") == 0 && profEnv) {
        std::string prof(profEnv);
        free(profEnv);
        if (!prof.empty()) {
            searchDirs.push_back(prof + "\\Downloads\\");
            searchDirs.push_back(prof + "\\Desktop\\");
        }
    }
    for (const auto& sd : searchDirs) {
        std::string m = findFirstMatchingExe(sd, "stockfish*.exe");
        if (!m.empty()) return m;
    }

    char* pathEnv = nullptr;
    size_t len = 0;
    if (_dupenv_s(&pathEnv, &len, "PATH") == 0 && pathEnv) {
        std::string pathStr(pathEnv);
        free(pathEnv);
        std::stringstream ss(pathStr);
        std::string part;
        while (std::getline(ss, part, ';')) {
            if (!part.empty()) {
                std::string exact = part + "\\stockfish.exe";
                DWORD attr = GetFileAttributesA(exact.c_str());
                if (attr != INVALID_FILE_ATTRIBUTES && !(attr & FILE_ATTRIBUTE_DIRECTORY))
                    return exact;
            }
        }
    }
    return "";
}

bool StockfishManager::start(const std::string& path) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (process_) return true;

    path_ = findEngine(path);
    if (path_.empty()) {
        lastError_ = "Stockfish executable not found. Place stockfish.exe next to RedXChessCoach.exe";
        engLog("[ENGINE] NOT FOUND");
        return false;
    }

    SECURITY_ATTRIBUTES sa{ sizeof(sa), nullptr, TRUE };
    HANDLE hStdinRead = nullptr, hStdinWrite = nullptr;
    HANDLE hStdoutRead = nullptr, hStdoutWrite = nullptr;

    if (!CreatePipe(&hStdinRead, &hStdinWrite, &sa, 0) ||
        !CreatePipe(&hStdoutRead, &hStdoutWrite, &sa, 0)) {
        lastError_ = "Failed to create pipes";
        return false;
    }

    SetHandleInformation(hStdinWrite, HANDLE_FLAG_INHERIT, 0);
    SetHandleInformation(hStdoutRead, HANDLE_FLAG_INHERIT, 0);

    STARTUPINFOA si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdInput  = hStdinRead;
    si.hStdOutput = hStdoutWrite;
    si.hStdError  = hStdoutWrite;

    PROCESS_INFORMATION pi{};
    std::string cmd = "\"" + path_ + "\"";

    if (!CreateProcessA(nullptr, cmd.data(), nullptr, nullptr, TRUE,
                        CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) {
        lastError_ = "Failed to start Stockfish process";
        engLog("[ENGINE] CreateProcess failed");
        CloseHandle(hStdinRead); CloseHandle(hStdinWrite);
        CloseHandle(hStdoutRead); CloseHandle(hStdoutWrite);
        return false;
    }

    CloseHandle(hStdinRead);
    CloseHandle(hStdoutWrite);
    CloseHandle(pi.hThread);

    process_ = pi.hProcess;
    stdinWrite_ = hStdinWrite;
    stdoutRead_ = hStdoutRead;

    if (!sendUci() || !waitReady()) {
        stopUnlocked();
        lastError_ = "Stockfish did not respond to UCI";
        engLog("[ENGINE] UCI handshake failed");
        return false;
    }

    unsigned hc = std::thread::hardware_concurrency();
    int thr = static_cast<int>(std::max(2u, std::min(8u, hc > 2 ? hc - 1 : 2u)));
    MEMORYSTATUSEX ms{ sizeof(ms) };
    int hashMb = 256;
    if (GlobalMemoryStatusEx(&ms) && ms.ullTotalPhys >= 8ULL * 1024 * 1024 * 1024)
        hashMb = 512;

    writeLine("setoption name Threads value " + std::to_string(thr));
    writeLine("setoption name Hash value " + std::to_string(hashMb));
    writeLine("setoption name MultiPV value 3");
    writeLine("isready");
    waitReady();

    lastError_.clear();
    engLog("[ENGINE] READY path=" + path_ + " ver=" + version_);
    return true;
}

void StockfishManager::stopUnlocked() {
    if (!process_) return;
    writeLine("quit");
    WaitForSingleObject(static_cast<HANDLE>(process_), 800);
    TerminateProcess(static_cast<HANDLE>(process_), 0);
    CloseHandle(static_cast<HANDLE>(process_));
    if (stdinWrite_) CloseHandle(static_cast<HANDLE>(stdinWrite_));
    if (stdoutRead_) CloseHandle(static_cast<HANDLE>(stdoutRead_));
    process_ = nullptr;
    stdinWrite_ = nullptr;
    stdoutRead_ = nullptr;
    version_.clear();
}

void StockfishManager::stop() {
    cancel();
    std::lock_guard<std::mutex> lock(mutex_);
    stopUnlocked();
}

bool StockfishManager::isReady() const {
    return process_ != nullptr;
}

bool StockfishManager::writeLine(const std::string& line) {
    if (!stdinWrite_) return false;
    std::string data = line + "\n";
    DWORD written = 0;
    bool ok = WriteFile(static_cast<HANDLE>(stdinWrite_), data.data(),
                        static_cast<DWORD>(data.size()), &written, nullptr) != 0;
    engLog("[>>] " + line);
    return ok;
}

std::string StockfishManager::readLine(int timeoutMs) {
    if (!stdoutRead_) return "";

    std::string result;
    char buf[1];
    DWORD read = 0;
    auto start = GetTickCount64();

    while (GetTickCount64() - start < static_cast<ULONGLONG>(timeoutMs)) {
        DWORD avail = 0;
        if (!PeekNamedPipe(static_cast<HANDLE>(stdoutRead_), nullptr, 0, nullptr, &avail, nullptr))
            break;
        if (avail == 0) {
            Sleep(2);
            continue;
        }
        if (!ReadFile(static_cast<HANDLE>(stdoutRead_), buf, 1, &read, nullptr) || read == 0)
            break;
        if (buf[0] == '\n') break;
        if (buf[0] != '\r')
            result += buf[0];
    }
    if (!result.empty())
        engLog("[<<] " + result);
    return result;
}

// Drain any pending output (after stop) until quiet or timeout
void StockfishManager::drainStdout(int timeoutMs) {
    auto deadline = GetTickCount64() + timeoutMs;
    while (GetTickCount64() < deadline) {
        std::string line = readLine(50);
        if (line.empty()) {
            DWORD avail = 0;
            if (!PeekNamedPipe(static_cast<HANDLE>(stdoutRead_), nullptr, 0, nullptr, &avail, nullptr) || avail == 0)
                break;
        }
        if (line.rfind("bestmove", 0) == 0)
            break;
    }
}

bool StockfishManager::sendUci() {
    writeLine("uci");
    auto deadline = GetTickCount64() + 4000;
    while (GetTickCount64() < deadline) {
        std::string line = readLine(600);
        if (line.find("id name") != std::string::npos) {
            if (line.size() > 8) version_ = line.substr(8);
        }
        if (line == "uciok") return true;
    }
    return false;
}

bool StockfishManager::waitReady() {
    writeLine("isready");
    auto deadline = GetTickCount64() + 5000;
    while (GetTickCount64() < deadline) {
        if (readLine(500) == "readyok") return true;
    }
    return false;
}

void StockfishManager::setThreads(int n) {
    if (n < 1) n = 1;
    if (n > 8) n = 8;
    std::lock_guard<std::mutex> lock(mutex_);
    writeLine("setoption name Threads value " + std::to_string(n));
}

void StockfishManager::setHash(int mb) {
    if (mb < 16) mb = 16;
    if (mb > 1024) mb = 1024;
    std::lock_guard<std::mutex> lock(mutex_);
    writeLine("setoption name Hash value " + std::to_string(mb));
}

void StockfishManager::setSkillLevel(int level) {
    if (level < 0) level = 0;
    if (level > 20) level = 20;
    std::lock_guard<std::mutex> lock(mutex_);
    writeLine("setoption name Skill Level value " + std::to_string(level));
}

void StockfishManager::cancel() {
    analysisId_++;
    std::lock_guard<std::mutex> lock(mutex_);
    if (process_) {
        writeLine("stop");
        drainStdout(800);
    }
}

AnalysisResult StockfishManager::parseInfo(const std::vector<std::string>& lines,
                                           Color userColor,
                                           const std::string& fen) {
    AnalysisResult res;
    res.fen = fen;
    res.userColor = userColor;
    res.valid = false;

    {
        std::istringstream ss(fen);
        std::string boardPart, turn;
        ss >> boardPart >> turn;
        res.sideToMove = (turn == "b" || turn == "B") ? Color::Black : Color::White;
    }

    struct Candidate {
        int multipv = 1;
        int depth = 0;
        int scoreCp = 0;
        int mate = 0;
        std::string pv;
    };
    std::vector<Candidate> cands;

    for (const auto& line : lines) {
        if (line.rfind("info", 0) != 0) continue;
        if (line.find(" pv ") == std::string::npos) continue;

        Candidate c;
        std::istringstream ss(line);
        std::string token;
        while (ss >> token) {
            if (token == "depth") ss >> c.depth;
            else if (token == "multipv") ss >> c.multipv;
            else if (token == "score") {
                std::string type;
                ss >> type;
                if (type == "cp") ss >> c.scoreCp;
                else if (type == "mate") ss >> c.mate;
            }
            else if (token == "pv") {
                std::string rest;
                std::getline(ss, rest);
                c.pv = rest;
                while (!c.pv.empty() && c.pv.front() == ' ')
                    c.pv.erase(c.pv.begin());
                break;
            }
        }
        if (!c.pv.empty())
            cands.push_back(c);
    }

    auto parseFirstMove = [](const std::string& pv, Move& m) {
        std::istringstream pvs(pv);
        std::string mv;
        pvs >> mv;
        if (mv.size() >= 4 && mv != "(none)") {
            m.from = (mv[0] - 'a') + (mv[1] - '1') * 8;
            m.to   = (mv[2] - 'a') + (mv[3] - '1') * 8;
            if (m.from < 0 || m.from > 63 || m.to < 0 || m.to > 63) {
                m.from = m.to = -1;
                return;
            }
            if (mv.size() >= 5) {
                char p = static_cast<char>(std::tolower(static_cast<unsigned char>(mv[4])));
                if (p == 'n') m.promotion = 1;
                else if (p == 'b') m.promotion = 2;
                else if (p == 'r') m.promotion = 3;
                else if (p == 'q') m.promotion = 4;
            }
        }
    };

    // Always try bestmove line
    for (const auto& line : lines) {
        if (line.rfind("bestmove", 0) == 0) {
            std::istringstream ss(line);
            std::string bm, move;
            ss >> bm >> move;
            if (move.size() >= 4 && move != "(none)") {
                parseFirstMove(move, res.bestMove);
                if (res.bestMove.from >= 0)
                    res.valid = true;
            }
            break;
        }
    }

    if (!cands.empty()) {
        std::sort(cands.begin(), cands.end(),
                  [](const Candidate& a, const Candidate& b) {
                      if (a.multipv != b.multipv) return a.multipv < b.multipv;
                      return a.depth > b.depth;
                  });
        std::vector<Candidate> unique;
        for (const auto& c : cands) {
            if (unique.empty() || unique.back().multipv != c.multipv)
                unique.push_back(c);
        }
        auto& best = unique.front();
        res.depth = best.depth;
        // UCI reports score from side-to-move's perspective; normalize to White's perspective
        int sign = (res.sideToMove == Color::Black) ? -1 : 1;
        res.scoreCp = best.scoreCp * sign;
        res.mateIn = best.mate * sign;
        if (res.bestMove.from < 0)
            parseFirstMove(best.pv, res.bestMove);
        res.pvs.clear();
        res.candidates.clear();
        for (const auto& c : unique) {
            Move m;
            parseFirstMove(c.pv, m);
            res.candidates.push_back(m);
            res.pvs.push_back(c.pv);
        }
        if (res.bestMove.from >= 0)
            res.valid = true;
    }

    engLog(std::string("[ENGINE] parse valid=") + (res.valid ? "1" : "0") +
           " move=" + res.bestMove.uci() + " depth=" + std::to_string(res.depth));
    return res;
}

AnalysisResult StockfishManager::analyze(const std::string& fen,
                                         Color userColor,
                                         int depth,
                                         int multipv,
                                         int movetimeMs) {
    AnalysisResult empty;
    empty.fen = fen;
    empty.userColor = userColor;

    // Entire analysis under one lock — no concurrent UCI traffic
    std::lock_guard<std::mutex> lock(mutex_);

    if (!process_) {
        // try start without re-entering lock: unlock pattern not available easily;
        // caller should have called start() already
        lastError_ = "Engine not running";
        engLog("[ENGINE] analyze called but process null");
        return empty;
    }

    int myId = ++analysisId_;

    // Stop any previous search and drain
    writeLine("stop");
    drainStdout(600);

    // Correct UCI: MultiPV is setoption, NOT a go argument
    int mpv = std::max(1, std::min(multipv, 5));
    writeLine("setoption name MultiPV value " + std::to_string(mpv));
    writeLine("isready");
    // brief ready wait
    {
        auto dl = GetTickCount64() + 2000;
        while (GetTickCount64() < dl) {
            if (readLine(200) == "readyok") break;
        }
    }

    writeLine("position fen " + fen);
    // Prefer movetime for responsiveness; depth as soft limit
    writeLine("go movetime " + std::to_string(std::max(100, movetimeMs)));

    engLog("[ENGINE] analyze fen=" + fen);

    std::vector<std::string> lines;
    auto deadline = GetTickCount64() + static_cast<ULONGLONG>(movetimeMs + 5000);

    while (GetTickCount64() < deadline) {
        if (myId != analysisId_) {
            engLog("[ENGINE] analysis cancelled");
            return empty;
        }
        std::string line = readLine(300);
        if (line.empty()) continue;
        lines.push_back(line);
        if (line.rfind("bestmove", 0) == 0) break;
    }

    if (myId != analysisId_)
        return empty;

    return parseInfo(lines, userColor, fen);
}

int StockfishManager::analyzeAsync(const std::string& fen,
                                   Color userColor,
                                   Callback cb,
                                   int depth,
                                   int multipv,
                                   int movetimeMs) {
    int id = ++analysisId_;
    std::thread([this, fen, userColor, cb, depth, multipv, movetimeMs, id]() {
        AnalysisResult r = analyze(fen, userColor, depth, multipv, movetimeMs);
        if (id == analysisId_ && cb)
            cb(r);
    }).detach();
    return id;
}

} // namespace RedX
