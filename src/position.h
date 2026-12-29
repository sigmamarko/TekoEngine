// TekoEngine - position.h: board representation, make/unmake, SEE, draw detection.
//
// Copyright (C) 2026 sigmamarko
// Parts based on Stockfish, Copyright (C) 2004-2021 The Stockfish developers
// (see THIRD_PARTY.md)
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <string>
#include <vector>

#include "bitboard.h"
#include "types.h"

namespace teko {

namespace Zobrist {
extern Key psq[PIECE_NB][SQUARE_NB];
extern Key enpassant[FILE_NB];
extern Key castling[CASTLING_RIGHT_NB];
extern Key side;
extern Key noPawns;
}  // namespace Zobrist

// Incrementally updated piece-square + material score (white's point of view),
// filled from the tunable evaluation parameters by Eval::init().
namespace PSQT {
extern Score psq[PIECE_NB][SQUARE_NB];
}

// Per-ply state that is saved on do_move() and restored on undo_move().
struct StateInfo {
    // Copied from the previous state on do_move()
    Key pawnKey;
    Key materialKey;
    Score psq;
    Value nonPawnMaterial[COLOR_NB];
    int castlingRights;
    int rule50;
    int pliesFromNull;
    Square epSquare;

    // Recomputed on every move
    Key key;
    Bitboard checkersBB;
    Bitboard blockersForKing[COLOR_NB];
    Bitboard pinners[COLOR_NB];
    Bitboard checkSquares[PIECE_TYPE_NB];
    Piece capturedPiece;
    int repetition;
};

class Position {
  public:
    static void init();

    Position();
    // Sets up the position from a FEN string. Returns false (and leaves the
    // start position) when the FEN does not describe a usable position.
    bool set(const std::string& fen);
    std::string fen() const;
    std::string pretty() const;

    // Piece placement
    Bitboard pieces() const { return byTypeBB[ALL_PIECES]; }
    Bitboard pieces(PieceType pt) const { return byTypeBB[pt]; }
    Bitboard pieces(PieceType p1, PieceType p2) const { return byTypeBB[p1] | byTypeBB[p2]; }
    Bitboard pieces(Color c) const { return byColorBB[c]; }
    Bitboard pieces(Color c, PieceType pt) const { return byColorBB[c] & byTypeBB[pt]; }
    Bitboard pieces(Color c, PieceType p1, PieceType p2) const { return byColorBB[c] & (byTypeBB[p1] | byTypeBB[p2]); }
    Piece piece_on(Square s) const { return board[s]; }
    bool empty(Square s) const { return board[s] == NO_PIECE; }
    int count(Color c, PieceType pt) const { return pieceCount[make_piece(c, pt)]; }
    int count(PieceType pt) const { return count(WHITE, pt) + count(BLACK, pt); }
    int count_all() const { return popcount(pieces()); }
    Square king_square(Color c) const { return kingSq[c]; }

    // Castling and en passant
    int castling_rights() const { return st().castlingRights; }
    bool can_castle(CastlingRights cr) const { return st().castlingRights & cr; }
    bool castling_impeded(CastlingRights cr) const { return pieces() & castlingPath[cr]; }
    Square castling_rook_square(CastlingRights cr) const { return castlingRookSquare[cr]; }
    Square ep_square() const { return st().epSquare; }

    // Checking
    Bitboard checkers() const { return st().checkersBB; }
    Bitboard blockers_for_king(Color c) const { return st().blockersForKing[c]; }
    Bitboard pinners(Color c) const { return st().pinners[c]; }
    Bitboard check_squares(PieceType pt) const { return st().checkSquares[pt]; }
    bool in_check() const { return st().checkersBB != 0; }

    // Attacks
    Bitboard attackers_to(Square s) const { return attackers_to(s, pieces()); }
    Bitboard attackers_to(Square s, Bitboard occupied) const;
    Bitboard slider_blockers(Bitboard sliders, Square s, Bitboard& pinners) const;

    // Move properties
    bool legal(Move m) const;
    bool pseudo_legal(Move m) const;
    bool capture(Move m) const {
        return (!empty(to_sq(m)) && type_of(m) != CASTLING) || type_of(m) == EN_PASSANT;
    }
    bool capture_or_promotion(Move m) const {
        return type_of(m) == PROMOTION || capture(m);
    }
    bool gives_check(Move m) const;
    Piece moved_piece(Move m) const { return board[from_sq(m)]; }
    Piece captured_piece() const { return st().capturedPiece; }

    // Doing and undoing moves
    void do_move(Move m) { do_move(m, gives_check(m)); }
    void do_move(Move m, bool givesCheck);
    void undo_move(Move m);
    void do_null_move();
    void undo_null_move();

    // Static exchange evaluation: is the exchange on the move's square worth at least threshold?
    bool see_ge(Move m, Value threshold = 0) const;

    // Accessors
    Color side_to_move() const { return sideToMove; }
    int game_ply() const { return gamePly; }
    int rule50_count() const { return st().rule50; }
    Key key() const { return st().key; }
    Key pawn_key() const { return st().pawnKey; }
    Key material_key() const { return st().materialKey; }
    Score psq_score() const { return st().psq; }
    Value non_pawn_material(Color c) const { return st().nonPawnMaterial[c]; }
    Value non_pawn_material() const { return st().nonPawnMaterial[WHITE] + st().nonPawnMaterial[BLACK]; }
    int phase() const;  // 0 (bare kings/pawns) .. 24 (all pieces)

    // Draws
    bool is_draw(int ply) const;          // 50-move rule and repetition (search semantics)
    bool has_game_cycle_repetition() const { return st().repetition != 0; }
    bool is_threefold() const { return st().repetition < 0; }  // third occurrence
    bool has_repeated() const;  // any repetition since the last irreversible move
    bool is_insufficient_material() const; // no sequence of legal moves can mate
    bool opposite_bishops() const;

    bool pawn_passed(Color c, Square s) const {
        return !(pieces(~c, PAWN) & passed_pawn_span(c, s));
    }

    // Debugging helpers
    bool pos_is_ok(std::string* why = nullptr) const;
    Key compute_key() const;
    Key compute_pawn_key() const;
    Key compute_material_key() const;
    Score compute_psq() const;

    // Number of stored history states (for tests)
    int history_size() const { return stIdx + 1; }

  private:
    void clear();
    void set_castling_right(Color c, Square rfrom);
    void set_state();
    void set_check_info();
    void put_piece(Piece pc, Square s);
    void remove_piece(Square s);
    void move_piece(Square from, Square to);
    template<bool Do>
    void do_castling(Color us, Square kfrom, Square kto, Square& rfrom, Square& rto);

    StateInfo& st() { return states[stIdx]; }
    const StateInfo& st() const { return states[stIdx]; }

    Piece board[SQUARE_NB];
    Bitboard byTypeBB[PIECE_TYPE_NB];
    Bitboard byColorBB[COLOR_NB];
    int pieceCount[PIECE_NB];
    Square kingSq[COLOR_NB];
    int castlingRightsMask[SQUARE_NB];
    Square castlingRookSquare[CASTLING_RIGHT_NB];
    Bitboard castlingPath[CASTLING_RIGHT_NB];
    Color sideToMove;
    int gamePly;
    // The state history is kept by index so that copying a Position (one per
    // search thread) copies the whole game history safely.
    std::vector<StateInfo> states;
    int stIdx;
};

std::string square_to_string(Square s);
std::string move_to_uci(Move m);
Move uci_to_move(const Position& pos, const std::string& str);  // MOVE_NONE if illegal

}  // namespace teko
