#include "trainingdata.h"

#include <cstring>
#include <limits>

#include "utils/bititer.h"

namespace {
// The tool has always written classical 112 plane input. Canonical formats
// also need a board transform and en passant handling, so they are not
// supported yet.
constexpr auto kInputFormat =
    pblczero::NetworkFormat::INPUT_CLASSICAL_112_PLANE;
}  // namespace

lczero::V6TrainingData get_v6_training_data(
    lczero::GameResult game_result, const lczero::PositionHistory& history,
    lczero::Move played_move, const lczero::MoveList& legal_moves, float Q,
    float plies_left) {
  lczero::V6TrainingData result;
  std::memset(&result, 0, sizeof(result));

  result.version = 6;
  result.input_format = kInputFormat;

  // Populate planes.
  int transform = 0;
  lczero::InputPlanes planes = lczero::EncodePositionForNN(
      kInputFormat, history, 8, lczero::FillEmptyHistory::FEN_ONLY,
      &transform);
  int plane_idx = 0;
  for (auto& plane : result.planes) {
    plane = lczero::ReverseBitsInBytes(planes[plane_idx++].mask);
  }

  // Illegal moves will have "-1" probability
  for (auto& probability : result.probabilities) {
    probability = -1;
  }

  // Populate legal moves with probability "0"
  for (lczero::Move move : legal_moves) {
    result.probabilities[lczero::MoveToNNIndex(move, transform)] = 0;
  }

  // Assign "1" (100%) to the move that was actually played
  const uint16_t played_idx = lczero::MoveToNNIndex(played_move, transform);
  result.probabilities[played_idx] = 1.0f;
  result.played_idx = played_idx;
  result.best_idx = played_idx;

  const auto& position = history.Last();
  const bool black_to_move = position.IsBlackToMove();

  // Populate castlings.
  const auto& castlings = position.GetBoard().castlings();
  result.castling_us_ooo = castlings.we_can_000() ? 1 : 0;
  result.castling_us_oo = castlings.we_can_00() ? 1 : 0;
  result.castling_them_ooo = castlings.they_can_000() ? 1 : 0;
  result.castling_them_oo = castlings.they_can_00() ? 1 : 0;

  // Other params. Classical input has no transform bits in invariance_info.
  result.side_to_move_or_enpassant = black_to_move ? 1 : 0;
  result.rule50_count = position.GetRule50Ply();
  result.invariance_info = 0;
  result.dummy = 0;

  // Game result, from the point of view of the side to move.
  if (game_result == lczero::GameResult::WHITE_WON) {
    result.result_q = black_to_move ? -1.0f : 1.0f;
    result.result_d = 0.0f;
  } else if (game_result == lczero::GameResult::BLACK_WON) {
    result.result_q = black_to_move ? 1.0f : -1.0f;
    result.result_d = 0.0f;
  } else {
    result.result_q = 0.0f;
    result.result_d = 1.0f;
  }

  // Q for Q+Z training. The same value fills root, best and played, because
  // there is no search and a single evaluation per position.
  const float q = black_to_move ? -Q : Q;
  result.root_q = result.best_q = result.played_q = q;
  // We have no D information
  result.root_d = result.best_d = result.played_d = 0.0f;

  // The PGN gives the exact distance to the end of the game.
  result.plies_left = plies_left;
  result.root_m = result.best_m = result.played_m = plies_left;

  // No network evaluation was cached, so these are NaN, as lc0 writes them.
  const float nan = std::numeric_limits<float>::quiet_NaN();
  result.orig_q = result.orig_d = result.orig_m = nan;

  // No search: no visits and no policy divergence.
  result.visits = 0;
  result.policy_kld = 0.0f;
  result.reserved = 0;

  return result;
}
