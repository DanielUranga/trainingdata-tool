// Minimal stand-in for absl::Cleanup. lc0's chess/board.cc includes this header
// for a debug-only scope guard (ChessBoard::ApplyMove), and nothing else in the
// files the tool builds uses Abseil.
#pragma once

#include <utility>

namespace absl {

template <typename Callback>
class Cleanup {
 public:
  Cleanup(Callback callback) : callback_(std::move(callback)) {}
  Cleanup(const Cleanup&) = delete;
  Cleanup& operator=(const Cleanup&) = delete;
  ~Cleanup() { callback_(); }

 private:
  Callback callback_;
};

}  // namespace absl
