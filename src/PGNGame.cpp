#include "PGNGame.h"
#include "trainingdata.h"

#include <cmath>
#include <cstring>
#include <iostream>
#include <regex>
#include <sstream>
#include <vector>

float convert_sf_score_to_win_probability(float score) {
  return 2 / (1 + exp(-0.4 * score)) - 1;
}

bool extract_lichess_comment_score(const char* comment, float& Q) {
  std::string s(comment);
  static std::regex rgx("\\[%eval (-?\\d+(\\.\\d+)?)\\]");
  static std::regex rgx2("\\[%eval #(-?\\d+)\\]");
  std::smatch matches;
  if (std::regex_search(s, matches, rgx)) {
    Q = std::stof(matches[1].str());
    return true;
  } else if (std::regex_search(s, matches, rgx2)) {
    Q = matches[1].str().at(0) == '-' ? -128.0f : 128.0f;
    return true;
  }
  return false;
}

// Returns the move in the mover's perspective: the same perspective as
// ChessBoard::GenerateLegalMoves() on the position the move is played from.
lczero::Move poly_move_to_lc0_move(move_t move, board_t* board) {
  const lczero::File from_file =
      lczero::File::FromIdx(square_file(move_from(move)));
  const lczero::File to_file =
      lczero::File::FromIdx(square_file(move_to(move)));
  const lczero::Square from(
      from_file, lczero::Rank::FromIdx(square_rank(move_from(move))));
  const lczero::Square to(
      to_file, lczero::Rank::FromIdx(square_rank(move_to(move))));

  lczero::Move m;
  if (move_is_promote(move)) {
    // Polyglot promotion codes: 1 knight, 2 bishop, 3 rook, 4 queen.
    const lczero::PieceType lookup[5] = {lczero::kKnight, lczero::kKnight,
                                         lczero::kBishop, lczero::kRook,
                                         lczero::kQueen};
    m = lczero::Move::WhitePromotion(from, to, lookup[move >> 12]);
  } else if (move_is_castle(move, board)) {
    // Polyglot and lc0 both encode castling as "king takes own rook". The rank
    // is implied (the mover's back rank), so the move is already in the
    // mover's perspective and must not be flipped.
    return lczero::Move::WhiteCastling(from_file, to_file);
  } else if (move_is_en_passant(move, board)) {
    m = lczero::Move::WhiteEnPassant(from, to);
  } else {
    m = lczero::Move::White(from, to);
  }

  if (colour_is_black(board->turn)) {
    m.Flip();
  }

  return m;
}

PGNGame::PGNGame(pgn_t* pgn) {
  strncpy(this->result, pgn->result, PGN_STRING_SIZE);
  strncpy(this->fen, pgn->fen, PGN_STRING_SIZE);

  char str[256];
  while (pgn_next_move(pgn, str, 256)) {
    this->moves.emplace_back(str, pgn->last_read_comment, pgn->last_read_nag);
  }
}

std::vector<lczero::V6TrainingData> PGNGame::getChunks(Options options) const {
  std::vector<lczero::V6TrainingData> chunks;
  lczero::ChessBoard starting_board;
  std::string starting_fen =
      std::strlen(this->fen) > 0 ? this->fen : lczero::ChessBoard::kStartposFen;

  {
    std::istringstream fen_str(starting_fen);
    std::string board;
    std::string who_to_move;
    std::string castlings;
    std::string en_passant;
    fen_str >> board >> who_to_move >> castlings >> en_passant;
    if (fen_str.eof()) {
      starting_fen.append(" 0 0");
    }
  }

  if (options.verbose) {
    std::cout << "Started new game, starting FEN: \'" << starting_fen << "\'"
              << std::endl;
  }

  starting_board.SetFromFen(starting_fen, nullptr, nullptr);

  lczero::PositionHistory position_history;
  position_history.Reset(starting_board, 0, 0);
  board_t board[1];
  board_from_fen(board, starting_fen.c_str());

  lczero::GameResult game_result;
  if (options.verbose) {
    std::cout << "Game result: " << this->result << std::endl;
  }
  if (my_string_equal(this->result, "1-0")) {
    game_result = lczero::GameResult::WHITE_WON;
  } else if (my_string_equal(this->result, "0-1")) {
    game_result = lczero::GameResult::BLACK_WON;
  } else {
    game_result = lczero::GameResult::DRAW;
  }

  char str[256];
  size_t ply = 0;  // Number of plies played before the current move.
  for (auto pgn_move : this->moves) {
    // Extract move from pgn
    int move = move_from_san(pgn_move.move, board);
    if (move == MoveNone || !move_is_legal(move, board)) {
      std::cout << "illegal move \"" << pgn_move.move << std::endl;
      break;
    }

    if (options.verbose) {
      move_to_san(move, board, str, 256);
      std::cout << "Read move: " << str << std::endl;
      if (pgn_move.comment[0]) {
        std::cout << str << " pgn comment: " << pgn_move.comment << std::endl;
      }
    }

    bool bad_move = false;
    if (pgn_move.nag[0]) {
      // If the move is bad or dubious, skip it.
      // See https://en.wikipedia.org/wiki/Numeric_Annotation_Glyphs for PGN
      // NAGs
      if (pgn_move.nag[0] == '2' || pgn_move.nag[0] == '4' ||
          pgn_move.nag[0] == '5' || pgn_move.nag[0] == '6') {
        bad_move = true;
      }
    }

    // Convert move to lc0 format
    lczero::Move lc0_move = poly_move_to_lc0_move(move, board);

    bool found = false;
    auto legal_moves = position_history.Last().GetBoard().GenerateLegalMoves();
    for (auto legal : legal_moves) {
      if (legal == lc0_move) {
        found = true;
        break;
      }
    }
    if (!found) {
      // A move lc0 cannot match would put the policy target on an illegal
      // slot, so stop reading this game here.
      std::cout << "Move not found: " << pgn_move.move << " "
                << square_file(move_to(move)) << std::endl;
      break;
    }

    // Extract SF scores and convert to win probability
    float Q = 0.0f;
    if (options.lichess_mode) {
      if (pgn_move.comment[0]) {
        float lichess_score;
        bool success =
            extract_lichess_comment_score(pgn_move.comment, lichess_score);
        if (!success) {
          break;  // Comment contained no "%eval"
        }
        Q = convert_sf_score_to_win_probability(lichess_score);
      } else {
        // This game has no comments, skip it.
        break;
      }
    }

    if (!(bad_move && options.lichess_mode)) {
      // Generate training data
      lczero::V6TrainingData chunk = get_v6_training_data(
          game_result, position_history, lc0_move, legal_moves, Q,
          static_cast<float>(this->moves.size() - ply));
      chunks.push_back(chunk);
      if (options.verbose) {
        std::string result;
        switch (game_result) {
          case lczero::GameResult::WHITE_WON:
            result = "1-0";
            break;
          case lczero::GameResult::BLACK_WON:
            result = "0-1";
            break;
          case lczero::GameResult::DRAW:
            result = "1/2-1/2";
            break;
          default:
            result = "???";
            break;
        }
        lczero::Move shown = lc0_move;
        if (position_history.Last().IsBlackToMove() && !shown.is_castling()) {
          shown.Flip();  // Print the move from White's side of the board.
        }
        std::cout << "Write chunk: [" << shown.ToString(false) << ", " << result
                  << ", " << Q << "]\n";
      }
    }

    // Execute move
    position_history.Append(lc0_move);
    move_do(board, move);
    ++ply;
  }

  if (options.verbose) {
    std::cout << "Game end." << std::endl;
  }

  return chunks;
}
