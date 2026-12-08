#pragma once

#include "Types.hpp"
#include <string>
#include <vector>
#include <functional>
#include <atomic>
#include <thread>
#include <mutex>

namespace RedX {

class StockfishManager {
public:
    StockfishManager();
    ~StockfishManager();

    bool start(const std::string& path = "");
    void stop();
    bool isReady() const;

    std::string version() const { return version_; }
    std::string lastError() const { return lastError_; }
    std::string enginePath() const { return path_; }

    AnalysisResult analyze(const std::string& fen,
                           Color userColor,
                           int depth = 14,
                           int multipv = 3,
                           int movetimeMs = 800);

    using Callback = std::function<void(const AnalysisResult&)>;
    int analyzeAsync(const std::string& fen,
                     Color userColor,
                     Callback cb,
                     int depth = 14,
                     int multipv = 3,
                     int movetimeMs = 800);

    void cancel();

    void setThreads(int n);
    void setHash(int mb);
    void setSkillLevel(int level);

private:
    void* process_ = nullptr;
    void* stdinWrite_ = nullptr;
    void* stdoutRead_ = nullptr;

    std::string path_;
    std::string version_;
    std::string lastError_;

    std::atomic<int> analysisId_{0};
    std::mutex mutex_;

    bool writeLine(const std::string& line);
    std::string readLine(int timeoutMs = 5000);
    void drainStdout(int timeoutMs);
    bool sendUci();
    bool waitReady();
    void stopUnlocked();
    std::string findEngine(const std::string& explicitPath);
    AnalysisResult parseInfo(const std::vector<std::string>& lines,
                             Color userColor,
                             const std::string& fen);
};

} // namespace RedX
