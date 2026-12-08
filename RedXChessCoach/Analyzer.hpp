#pragma once

#include "Types.hpp"
#include "Board.hpp"
#include "InternalEngine.hpp"
#include "StockfishManager.hpp"
#include <string>
#include <vector>
#include <mutex>
#include <atomic>

namespace RedX {

class Analyzer {
public:
    Analyzer() = default;
    ~Analyzer() { shutdown(); }

    bool init(const std::string& stockfishPath = "");
    void shutdown();
    void cancel();

    void setUserColor(Color c) { userColor_ = c; }
    Color userColor() const { return userColor_.load(); }

    AnalysisResult analyzePosition(const std::string& fen,
                                   int depth = 14,
                                   int multipv = 1,
                                   int movetimeMs = 650,
                                   const std::vector<uint64_t>* gameHistory = nullptr);

    AnalysisResult analyzeBoard(Board& board,
                                int depth = 14,
                                int multipv = 1,
                                int movetimeMs = 650);

    AnalysisResult bestMoveForMe(const std::string& fen, int depth = 12);

    std::string lastError() const { return lastError_; }
    std::string engineName() const;
    bool usingStockfish() const { return useStockfish_; }
    InternalEngine& engine() { return internal_; }
    bool isReady() const { return ready_; }
    bool isBusy() const { return busy_; }

private:
    StockfishManager stockfish_;
    InternalEngine internal_;
    bool useStockfish_ = false;
    std::atomic<Color> userColor_{Color::White};
    std::string lastError_;
    bool ready_ = false;
    std::mutex mutex_;
    std::atomic<bool> busy_{false};
};

} // namespace RedX
