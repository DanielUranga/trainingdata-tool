#if !defined(TRAININGDATA_H_INCLUDED)
#define TRAININGDATA_H_INCLUDED

#include "chess/board.h"
#include "chess/position.h"
#include "neural/encoder.h"
#include "trainingdata/trainingdata_v6.h"

// Builds the V6 record for the last position of @history.
//
// @played_move and @legal_moves are in the mover's perspective (the same
// perspective as ChessBoard::GenerateLegalMoves() on the last position).
// @Q is the evaluation from White's point of view, as before.
// @plies_left is the exact number of plies from this position to the end of
// the game, taken from the PGN.
lczero::V6TrainingData get_v6_training_data(
    lczero::GameResult game_result, const lczero::PositionHistory& history,
    lczero::Move played_move, const lczero::MoveList& legal_moves, float Q,
    float plies_left);

#endif
