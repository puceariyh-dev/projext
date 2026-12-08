#include "Analyzer.hpp"
#include <sstream>

namespace RedX {

bool Analyzer::init(const std::string& stockfishPath) {
    if (!engine_.start(stockfishPath)) {
        lastError_ = engine_.lastError();
        return false;
    }
    engine_.setThreads(2);
    engine_.setHash(128);
    engine_.setSkillLevel(20);
    return true;
}

void Analyzer::shutdown() {
    engine_.stop();
}

AnalysisResult Analyzer::analyzePosition(const std::string& fen,
                                         int depth,
                                         int multipv,
                                         int movetimeMs) {
    return engine_.analyze(fen, userColor_, depth, multipv, movetimeMs);
}

AnalysisResult Analyzer::analyzeBoard(Board& board,
                                      int depth,
                                      int multipv,
                                      int movetimeMs) {
    return analyzePosition(board.fen(), depth, multipv, movetimeMs);
}

AnalysisResult Analyzer::bestMoveForMe(const std::string& fen, int depth) {
    return engine_.analyze(fen, userColor_, depth, 3, 500);
}

std::string Analyzer::lastError() const {
    return lastError_.empty() ? engine_.lastError() : lastError_;
}

} // namespace RedX
