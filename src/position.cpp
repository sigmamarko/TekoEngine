// TekoEngine - position.cpp
//
// Copyright (C) 2026 sigmamarko
// Parts based on Stockfish, Copyright (C) 2004-2021 The Stockfish developers
// (see THIRD_PARTY.md)
// SPDX-License-Identifier: GPL-3.0-or-later

#include "position.h"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <sstream>

#include "misc.h"
#include "movegen.h"

namespace teko {

namespace Zobrist {
Key psq[PIECE_NB][SQUARE_NB];
Key enpassant[FILE_NB];
Key castling[CASTLING_RIGHT_NB];
Key side;
Key noPawns;
}  // namespace Zobrist

namespace PSQT {
Score psq[PIECE_NB][SQUARE_NB];
}

namespace {
const std::string PieceToChar(" PNBRQK  pnbrqk");
const char* StartFEN = "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1";
}  // namespace

void Position::init() {
    PRNG rng(1070372);
    for (Piece pc : {W_PAWN, W_KNIGHT, W_BISHOP, W_ROOK, W_QUEEN, W_KING,
                     B_PAWN, B_KNIGHT, B_BISHOP, B_ROOK, B_QUEEN, B_KING})
        for (Square s = SQ_A1; s <= SQ_H8; ++s)
            Zobrist::psq[pc][s] = rng.rand<Key>();
    for (File f = FILE_A; f <= FILE_H; ++f)
        Zobrist::enpassant[f] = rng.rand<Key>();
    Key single[4];
    for (int i = 0; i < 4; ++i) single[i] = rng.rand<Key>();
    for (int cr = 0; cr < CASTLING_RIGHT_NB; ++cr) {
        Zobrist::castling[cr] = 0;
        for (int i = 0; i < 4; ++i)
            if (cr & (1 << i)) Zobrist::castling[cr] ^= single[i];
    }
    Zobrist::side = rng.rand<Key>();
    Zobrist::noPawns = rng.rand<Key>();
}

Position::Position() {
    states.reserve(1024);
    set(StartFEN);
}

void Position::clear() {
    std::memset(board, 0, sizeof(board));
    std::memset(byTypeBB, 0, sizeof(byTypeBB));
    std::memset(byColorBB, 0, sizeof(byColorBB));
    std::memset(pieceCount, 0, sizeof(pieceCount));
    std::memset(castlingRightsMask, 0, sizeof(castlingRightsMask));
    std::memset(castlingPath, 0, sizeof(castlingPath));
    for (auto& s : castlingRookSquare) s = SQ_NONE;
    kingSq[WHITE] = kingSq[BLACK] = SQ_NONE;
    sideToMove = WHITE;
    gamePly = 0;
    states.assign(1, StateInfo{});
    stIdx = 0;
    st().epSquare = SQ_NONE;
}

bool Position::set(const std::string& fenStr) {
    clear();
    std::istringstream ss(fenStr);
    std::string placement, side, castle, ep;
    ss >> placement >> side >> castle >> ep;
    int halfmove = 0, fullmove = 1;
    if (!(ss >> halfmove)) halfmove = 0;
    if (!(ss >> fullmove)) fullmove = 1;

    bool ok = !placement.empty();
    int sq = SQ_A8;
    for (char c : placement) {
        if (std::isdigit(static_cast<unsigned char>(c)))
            sq += (c - '0');
        else if (c == '/')
            sq -= 16;
        else {
            size_t idx = PieceToChar.find(c);
            if (idx == std::string::npos || idx == 0 || sq < SQ_A1 || sq > SQ_H8) {
                ok = false;
                break;
            }
            put_piece(Piece(idx), Square(sq));
            ++sq;
        }
    }
    if (count(WHITE, KING) != 1 || count(BLACK, KING) != 1) ok = false;
    if (ok && (pieces(PAWN) & (Rank1BB | Rank8BB))) ok = false;
    if (!ok) {
        if (fenStr != StartFEN) set(StartFEN);
        return false;
    }

    sideToMove = (side == "b") ? BLACK : WHITE;

    for (char c : castle) {
        Color col = std::islower(static_cast<unsigned char>(c)) ? BLACK : WHITE;
        char t = char(std::toupper(static_cast<unsigned char>(c)));
        Square rsq;
        if (t == 'K') rsq = relative_square(col, SQ_H1);
        else if (t == 'Q') rsq = relative_square(col, SQ_A1);
        else continue;
        if (piece_on(rsq) == make_piece(col, ROOK) && king_square(col) == relative_square(col, SQ_E1))
            set_castling_right(col, rsq);
    }

    st().epSquare = SQ_NONE;
    if (ep.size() == 2 && ep[0] >= 'a' && ep[0] <= 'h' &&
        ((sideToMove == WHITE && ep[1] == '6') || (sideToMove == BLACK && ep[1] == '3'))) {
        Square epsq = make_square(File(ep[0] - 'a'), Rank(ep[1] - '1'));
        Color them = ~sideToMove;
        if ((pawn_attacks_bb(them, epsq) & pieces(sideToMove, PAWN)) &&
            (pieces(them, PAWN) & square_bb(epsq + pawn_push(them))) &&
            !(pieces() & (square_bb(epsq) | square_bb(epsq + pawn_push(sideToMove)))))
            st().epSquare = epsq;
    }

    st().rule50 = std::max(0, halfmove);
    gamePly = std::max(2 * (fullmove - 1), 0) + (sideToMove == BLACK);
    set_state();

    // The side not to move must not be in check.
    if (attackers_to(king_square(~sideToMove)) & pieces(sideToMove)) {
        set(StartFEN);
        return false;
    }
    assert(pos_is_ok());
    return true;
}

void Position::set_castling_right(Color c, Square rfrom) {
    Square kfrom = king_square(c);
    CastlingRights cr = CastlingRights((c == WHITE ? WHITE_CASTLING : BLACK_CASTLING) &
                                       (kfrom < rfrom ? KING_SIDE : QUEEN_SIDE));
    st().castlingRights |= cr;
    castlingRightsMask[kfrom] |= cr;
    castlingRightsMask[rfrom] |= cr;
    castlingRookSquare[cr] = rfrom;
    Square kto = relative_square(c, (cr & KING_SIDE) ? SQ_G1 : SQ_C1);
    Square rto = relative_square(c, (cr & KING_SIDE) ? SQ_F1 : SQ_D1);
    castlingPath[cr] = (between_bb(rfrom, rto) | between_bb(kfrom, kto) | square_bb(rto) | square_bb(kto)) &
                       ~(square_bb(kfrom) | square_bb(rfrom));
}

void Position::set_check_info() {
    StateInfo& s = st();
    s.blockersForKing[WHITE] = slider_blockers(pieces(BLACK), king_square(WHITE), s.pinners[BLACK]);
    s.blockersForKing[BLACK] = slider_blockers(pieces(WHITE), king_square(BLACK), s.pinners[WHITE]);

    Square ksq = king_square(~sideToMove);
    s.checkSquares[PAWN] = pawn_attacks_bb(~sideToMove, ksq);
    s.checkSquares[KNIGHT] = attacks_bb<KNIGHT>(ksq);
    s.checkSquares[BISHOP] = attacks_bb<BISHOP>(ksq, pieces());
    s.checkSquares[ROOK] = attacks_bb<ROOK>(ksq, pieces());
    s.checkSquares[QUEEN] = s.checkSquares[BISHOP] | s.checkSquares[ROOK];
    s.checkSquares[KING] = 0;
}

void Position::set_state() {
    StateInfo& s = st();
    s.key = compute_key();
    s.pawnKey = compute_pawn_key();
    s.materialKey = compute_material_key();
    s.psq = compute_psq();
    s.nonPawnMaterial[WHITE] = s.nonPawnMaterial[BLACK] = 0;
    for (Color c : {WHITE, BLACK})
        for (PieceType pt = KNIGHT; pt <= QUEEN; ++pt)
            s.nonPawnMaterial[c] += count(c, pt) * PieceValue[pt];
    s.checkersBB = attackers_to(king_square(sideToMove)) & pieces(~sideToMove);
    s.capturedPiece = NO_PIECE;
    s.repetition = 0;
    s.pliesFromNull = 0;
    set_check_info();
}

Key Position::compute_key() const {
    Key k = 0;
    for (Bitboard b = pieces(); b;) {
        Square s = pop_lsb(b);
        k ^= Zobrist::psq[piece_on(s)][s];
    }
    if (st().epSquare != SQ_NONE) k ^= Zobrist::enpassant[file_of(st().epSquare)];
    if (sideToMove == BLACK) k ^= Zobrist::side;
    k ^= Zobrist::castling[st().castlingRights];
    return k;
}

Key Position::compute_pawn_key() const {
    Key k = Zobrist::noPawns;
    for (Bitboard b = pieces(PAWN); b;) {
        Square s = pop_lsb(b);
        k ^= Zobrist::psq[piece_on(s)][s];
    }
    return k;
}

Key Position::compute_material_key() const {
    Key k = 0;
    for (Color c : {WHITE, BLACK})
        for (PieceType pt = PAWN; pt <= KING; ++pt)
            for (int cnt = 0; cnt < count(c, pt); ++cnt)
                k ^= Zobrist::psq[make_piece(c, pt)][cnt];
    return k;
}

Score Position::compute_psq() const {
    Score sc = SCORE_ZERO;
    for (Bitboard b = pieces(); b;) {
        Square s = pop_lsb(b);
        sc += PSQT::psq[piece_on(s)][s];
    }
    return sc;
}

int Position::phase() const {
    int p = 0;
    for (PieceType pt = KNIGHT; pt <= QUEEN; ++pt) p += PhaseWeight[pt] * count(pt);
    return std::min(p, PHASE_MAX);
}

Bitboard Position::attackers_to(Square s, Bitboard occupied) const {
    return (pawn_attacks_bb(BLACK, s) & pieces(WHITE, PAWN)) |
           (pawn_attacks_bb(WHITE, s) & pieces(BLACK, PAWN)) |
           (attacks_bb<KNIGHT>(s) & pieces(KNIGHT)) |
           (attacks_bb<ROOK>(s, occupied) & pieces(ROOK, QUEEN)) |
           (attacks_bb<BISHOP>(s, occupied) & pieces(BISHOP, QUEEN)) |
           (attacks_bb<KING>(s) & pieces(KING));
}

// Pieces (of either colour) that block a slider in `sliders` from attacking
// square s. `pinners` receives the sliders that pin a piece of the colour on s.
Bitboard Position::slider_blockers(Bitboard sliders, Square s, Bitboard& pinnersOut) const {
    Bitboard blockers = 0;
    pinnersOut = 0;
    Bitboard snipers = ((attacks_bb<ROOK>(s) & pieces(QUEEN, ROOK)) |
                        (attacks_bb<BISHOP>(s) & pieces(QUEEN, BISHOP))) & sliders;
    Bitboard occupancy = pieces() ^ snipers;
    while (snipers) {
        Square sniperSq = pop_lsb(snipers);
        Bitboard b = between_bb(s, sniperSq) & occupancy;
        if (b && !more_than_one(b)) {
            blockers |= b;
            if (b & pieces(color_of(piece_on(s)))) pinnersOut |= square_bb(sniperSq);
        }
    }
    return blockers;
}

bool Position::legal(Move m) const {
    assert(is_ok(m));
    Color us = sideToMove;
    Square from = from_sq(m), to = to_sq(m);
    Square ksq = king_square(us);
    assert(color_of(moved_piece(m)) == us);

    if (type_of(m) == EN_PASSANT) {
        // Full attack test with the post-capture occupancy: this also rejects
        // en passant captures that leave a non-slider check unanswered
        // (possible in hand-made FENs).
        Square capsq = to - pawn_push(us);
        Bitboard occupied = (pieces() ^ square_bb(from) ^ square_bb(capsq)) | square_bb(to);
        return !(attackers_to(ksq, occupied) & pieces(~us) & occupied);
    }

    if (type_of(m) == CASTLING) {
        // The king may not pass through or land on an attacked square.
        Direction step = to > from ? WEST : EAST;
        for (Square s = to; s != from; s += step)
            if (attackers_to(s) & pieces(~us)) return false;
        return true;
    }

    if (type_of(piece_on(from)) == KING)
        return !(attackers_to(to, pieces() ^ square_bb(from)) & pieces(~us));

    return !(blockers_for_king(us) & square_bb(from)) || aligned(from, to, ksq);
}

bool Position::pseudo_legal(Move m) const {
    if (!is_ok(m)) return false;
    Color us = sideToMove;
    Square from = from_sq(m), to = to_sq(m);
    Piece pc = moved_piece(m);

    // Special moves are rare: check them against the generated move list.
    if (type_of(m) != NORMAL) return MoveList<LEGAL>(*this).contains(m);

    if ((m >> 12) & 3) return false;  // promotion bits on a normal move
    if (pc == NO_PIECE || color_of(pc) != us) return false;
    if (pieces(us) & square_bb(to)) return false;

    if (type_of(pc) == PAWN) {
        if ((Rank8BB | Rank1BB) & square_bb(to)) return false;
        bool isCapture = pawn_attacks_bb(us, from) & pieces(~us) & square_bb(to);
        bool isPush = (from + pawn_push(us) == to) && empty(to);
        bool isDouble = (from + 2 * pawn_push(us) == to) && relative_rank(us, from) == RANK_2 && empty(to) &&
                        empty(to - pawn_push(us));
        if (!isCapture && !isPush && !isDouble) return false;
    } else if (!(attacks_bb(type_of(pc), from, pieces()) & square_bb(to)))
        return false;

    if (checkers()) {
        if (type_of(pc) != KING) {
            if (more_than_one(checkers())) return false;
            Square checker = lsb(checkers());
            if (!((between_bb(king_square(us), checker) | checkers()) & square_bb(to))) return false;
        } else if (attackers_to(to, pieces() ^ square_bb(from)) & pieces(~us))
            return false;
    }
    return true;
}

bool Position::gives_check(Move m) const {
    assert(is_ok(m));
    Square from = from_sq(m), to = to_sq(m);
    Color us = sideToMove;
    Square ksq = king_square(~us);

    if (check_squares(type_of(piece_on(from))) & square_bb(to)) return true;

    if ((blockers_for_king(~us) & square_bb(from)) && !aligned(from, to, ksq)) return true;

    switch (type_of(m)) {
    case NORMAL: return false;
    case PROMOTION: return attacks_bb(promotion_type(m), to, pieces() ^ square_bb(from)) & square_bb(ksq);
    case EN_PASSANT: {
        Square capsq = make_square(file_of(to), rank_of(from));
        Bitboard b = (pieces() ^ square_bb(from) ^ square_bb(capsq)) | square_bb(to);
        return (attacks_bb<ROOK>(ksq, b) & pieces(us, QUEEN, ROOK)) |
               (attacks_bb<BISHOP>(ksq, b) & pieces(us, QUEEN, BISHOP));
    }
    case CASTLING: {
        Square rto = relative_square(us, to > from ? SQ_F1 : SQ_D1);
        Bitboard occ = (pieces() ^ square_bb(from) ^ square_bb(relative_square(us, to > from ? SQ_H1 : SQ_A1))) |
                       square_bb(to) | square_bb(rto);
        return attacks_bb<ROOK>(rto, occ) & square_bb(ksq);
    }
    }
    return false;
}

void Position::put_piece(Piece pc, Square s) {
    board[s] = pc;
    byTypeBB[ALL_PIECES] |= square_bb(s);
    byTypeBB[type_of(pc)] |= square_bb(s);
    byColorBB[color_of(pc)] |= square_bb(s);
    pieceCount[pc]++;
    pieceCount[make_piece(color_of(pc), ALL_PIECES)]++;
    if (type_of(pc) == KING) kingSq[color_of(pc)] = s;
}

void Position::remove_piece(Square s) {
    Piece pc = board[s];
    byTypeBB[ALL_PIECES] ^= square_bb(s);
    byTypeBB[type_of(pc)] ^= square_bb(s);
    byColorBB[color_of(pc)] ^= square_bb(s);
    board[s] = NO_PIECE;
    pieceCount[pc]--;
    pieceCount[make_piece(color_of(pc), ALL_PIECES)]--;
}

void Position::move_piece(Square from, Square to) {
    Piece pc = board[from];
    Bitboard fromTo = square_bb(from) | square_bb(to);
    byTypeBB[ALL_PIECES] ^= fromTo;
    byTypeBB[type_of(pc)] ^= fromTo;
    byColorBB[color_of(pc)] ^= fromTo;
    board[from] = NO_PIECE;
    board[to] = pc;
    if (type_of(pc) == KING) kingSq[color_of(pc)] = to;
}

template<bool Do>
void Position::do_castling(Color us, Square kfrom, Square kto, Square& rfrom, Square& rto) {
    bool kingSide = kto > kfrom;
    rfrom = relative_square(us, kingSide ? SQ_H1 : SQ_A1);
    rto = relative_square(us, kingSide ? SQ_F1 : SQ_D1);
    remove_piece(Do ? kfrom : kto);
    remove_piece(Do ? rfrom : rto);
    put_piece(make_piece(us, KING), Do ? kto : kfrom);
    put_piece(make_piece(us, ROOK), Do ? rto : rfrom);
}

void Position::do_move(Move m, bool givesCheck) {
    assert(is_ok(m));
    assert(pseudo_legal(m) && legal(m));

    if (stIdx + 1 >= int(states.size())) states.emplace_back();
    const StateInfo& prev = states[stIdx];
    StateInfo& s = states[stIdx + 1];
    s.pawnKey = prev.pawnKey;
    s.materialKey = prev.materialKey;
    s.psq = prev.psq;
    s.nonPawnMaterial[WHITE] = prev.nonPawnMaterial[WHITE];
    s.nonPawnMaterial[BLACK] = prev.nonPawnMaterial[BLACK];
    s.castlingRights = prev.castlingRights;
    s.rule50 = prev.rule50 + 1;
    s.pliesFromNull = prev.pliesFromNull + 1;
    s.epSquare = prev.epSquare;
    Key k = prev.key ^ Zobrist::side;
    ++stIdx;
    ++gamePly;

    Color us = sideToMove, them = ~us;
    Square from = from_sq(m), to = to_sq(m);
    Piece pc = piece_on(from);
    Piece captured = type_of(m) == EN_PASSANT ? make_piece(them, PAWN) : piece_on(to);

    if (type_of(m) == CASTLING) {
        Square rfrom, rto;
        do_castling<true>(us, from, to, rfrom, rto);
        Piece rook = make_piece(us, ROOK);
        s.psq += PSQT::psq[rook][rto] - PSQT::psq[rook][rfrom];
        k ^= Zobrist::psq[rook][rfrom] ^ Zobrist::psq[rook][rto];
        captured = NO_PIECE;
    }

    if (captured) {
        Square capsq = to;
        if (type_of(captured) == PAWN) {
            if (type_of(m) == EN_PASSANT) capsq -= pawn_push(us);
            s.pawnKey ^= Zobrist::psq[captured][capsq];
        } else
            s.nonPawnMaterial[them] -= PieceValue[captured];
        remove_piece(capsq);
        k ^= Zobrist::psq[captured][capsq];
        s.materialKey ^= Zobrist::psq[captured][pieceCount[captured]];
        s.psq -= PSQT::psq[captured][capsq];
        s.rule50 = 0;
    }

    k ^= Zobrist::psq[pc][from] ^ Zobrist::psq[pc][to];

    if (s.epSquare != SQ_NONE) {
        k ^= Zobrist::enpassant[file_of(s.epSquare)];
        s.epSquare = SQ_NONE;
    }

    if (s.castlingRights && (castlingRightsMask[from] | castlingRightsMask[to])) {
        k ^= Zobrist::castling[s.castlingRights];
        s.castlingRights &= ~(castlingRightsMask[from] | castlingRightsMask[to]);
        k ^= Zobrist::castling[s.castlingRights];
    }

    if (type_of(m) != CASTLING) move_piece(from, to);

    if (type_of(pc) == PAWN) {
        if ((int(to) ^ int(from)) == 16 && (pawn_attacks_bb(us, to - pawn_push(us)) & pieces(them, PAWN))) {
            s.epSquare = to - pawn_push(us);
            k ^= Zobrist::enpassant[file_of(s.epSquare)];
        } else if (type_of(m) == PROMOTION) {
            Piece promotion = make_piece(us, promotion_type(m));
            remove_piece(to);
            put_piece(promotion, to);
            k ^= Zobrist::psq[pc][to] ^ Zobrist::psq[promotion][to];
            s.pawnKey ^= Zobrist::psq[pc][to];
            s.materialKey ^= Zobrist::psq[promotion][pieceCount[promotion] - 1] ^ Zobrist::psq[pc][pieceCount[pc]];
            s.psq += PSQT::psq[promotion][to] - PSQT::psq[pc][to];
            s.nonPawnMaterial[us] += PieceValue[promotion];
        }
        s.pawnKey ^= Zobrist::psq[pc][from] ^ Zobrist::psq[pc][to];
        s.rule50 = 0;
    }

    s.psq += PSQT::psq[pc][to] - PSQT::psq[pc][from];
    s.capturedPiece = captured;
    s.key = k;
    s.checkersBB = givesCheck ? attackers_to(king_square(them)) & pieces(us) : 0;
    assert(givesCheck == bool(attackers_to(king_square(them)) & pieces(us)));

    sideToMove = them;
    set_check_info();

    // Repetition bookkeeping: distance to the previous occurrence of this
    // position, negative if that occurrence was itself a repetition.
    s.repetition = 0;
    int end = std::min(s.rule50, s.pliesFromNull);
    for (int i = 4; i <= end && stIdx - i >= 0; i += 2) {
        const StateInfo& stp = states[stIdx - i];
        if (stp.key == s.key) {
            s.repetition = stp.repetition ? -i : i;
            break;
        }
    }

    assert(pos_is_ok());
}

void Position::undo_move(Move m) {
    assert(is_ok(m));
    sideToMove = ~sideToMove;
    Color us = sideToMove;
    Square from = from_sq(m), to = to_sq(m);

    if (type_of(m) == PROMOTION) {
        remove_piece(to);
        put_piece(make_piece(us, PAWN), to);
    }

    if (type_of(m) == CASTLING) {
        Square rfrom, rto;
        do_castling<false>(us, from, to, rfrom, rto);
    } else {
        move_piece(to, from);
        if (st().capturedPiece) {
            Square capsq = to;
            if (type_of(m) == EN_PASSANT) capsq -= pawn_push(us);
            put_piece(st().capturedPiece, capsq);
        }
    }
    --stIdx;
    --gamePly;
    assert(pos_is_ok());
}

void Position::do_null_move() {
    assert(!checkers());
    if (stIdx + 1 >= int(states.size())) states.emplace_back();
    states[stIdx + 1] = states[stIdx];
    ++stIdx;
    StateInfo& s = st();
    if (s.epSquare != SQ_NONE) {
        s.key ^= Zobrist::enpassant[file_of(s.epSquare)];
        s.epSquare = SQ_NONE;
    }
    s.key ^= Zobrist::side;
    ++s.rule50;
    s.pliesFromNull = 0;
    s.capturedPiece = NO_PIECE;
    s.checkersBB = 0;
    s.repetition = 0;
    sideToMove = ~sideToMove;
    set_check_info();
}

void Position::undo_null_move() {
    --stIdx;
    sideToMove = ~sideToMove;
}

bool Position::see_ge(Move m, Value threshold) const {
    assert(is_ok(m));
    if (type_of(m) != NORMAL) return VALUE_ZERO >= threshold;

    Square from = from_sq(m), to = to_sq(m);
    int swap = PieceValue[piece_on(to)] - threshold;
    if (swap < 0) return false;
    swap = PieceValue[piece_on(from)] - swap;
    if (swap <= 0) return true;

    Bitboard occupied = pieces() ^ square_bb(from) ^ square_bb(to);
    Color stm = sideToMove;
    Bitboard attackers = attackers_to(to, occupied);
    Bitboard stmAttackers, bb;
    int res = 1;

    while (true) {
        stm = ~stm;
        attackers &= occupied;
        if (!(stmAttackers = attackers & pieces(stm))) break;
        // Pinned pieces may not take part while their pinner is on the board.
        if (pinners(~stm) & occupied) {
            stmAttackers &= ~blockers_for_king(stm);
            if (!stmAttackers) break;
        }
        res ^= 1;

        if ((bb = stmAttackers & pieces(PAWN))) {
            if ((swap = PawnValue - swap) < res) break;
            occupied ^= square_bb(lsb(bb));
            attackers |= attacks_bb<BISHOP>(to, occupied) & pieces(BISHOP, QUEEN);
        } else if ((bb = stmAttackers & pieces(KNIGHT))) {
            if ((swap = KnightValue - swap) < res) break;
            occupied ^= square_bb(lsb(bb));
        } else if ((bb = stmAttackers & pieces(BISHOP))) {
            if ((swap = BishopValue - swap) < res) break;
            occupied ^= square_bb(lsb(bb));
            attackers |= attacks_bb<BISHOP>(to, occupied) & pieces(BISHOP, QUEEN);
        } else if ((bb = stmAttackers & pieces(ROOK))) {
            if ((swap = RookValue - swap) < res) break;
            occupied ^= square_bb(lsb(bb));
            attackers |= attacks_bb<ROOK>(to, occupied) & pieces(ROOK, QUEEN);
        } else if ((bb = stmAttackers & pieces(QUEEN))) {
            if ((swap = QueenValue - swap) < res) break;
            occupied ^= square_bb(lsb(bb));
            attackers |= (attacks_bb<BISHOP>(to, occupied) & pieces(BISHOP, QUEEN)) |
                         (attacks_bb<ROOK>(to, occupied) & pieces(ROOK, QUEEN));
        } else  // king: it may only capture if the opponent has no attackers left
            return (attackers & ~pieces(stm)) ? res ^ 1 : res;
    }
    return bool(res);
}

bool Position::is_draw(int ply) const {
    if (st().rule50 > 99 && (!checkers() || MoveList<LEGAL>(*this).size())) return true;
    // A repetition inside the search tree, or a third occurrence, is a draw.
    return st().repetition && st().repetition < ply;
}

bool Position::has_repeated() const {
    int end = std::min(st().rule50, st().pliesFromNull);
    for (int i = 0; i <= end && stIdx - i >= 0; ++i)
        if (states[stIdx - i].repetition) return true;
    return false;
}

bool Position::is_insufficient_material() const {
    if (pieces(PAWN) | pieces(ROOK) | pieces(QUEEN)) return false;
    if (count_all() <= 3) return true;  // KvK, KNvK, KBvK
    if (!pieces(KNIGHT)) {
        Bitboard b = pieces(BISHOP);
        if (!(b & DarkSquares) || !(b & LightSquares)) return true;  // all bishops on one colour
    }
    return false;
}

bool Position::opposite_bishops() const {
    return count(WHITE, BISHOP) == 1 && count(BLACK, BISHOP) == 1 &&
           bool(pieces(WHITE, BISHOP) & DarkSquares) != bool(pieces(BLACK, BISHOP) & DarkSquares);
}

std::string Position::fen() const {
    std::ostringstream ss;
    for (Rank r = RANK_8; r >= RANK_1; --r) {
        for (File f = FILE_A; f <= FILE_H; ++f) {
            int empty_cnt = 0;
            for (; f <= FILE_H && empty(make_square(f, r)); ++f) ++empty_cnt;
            if (empty_cnt) ss << empty_cnt;
            if (f <= FILE_H) ss << PieceToChar[piece_on(make_square(f, r))];
        }
        if (r > RANK_1) ss << '/';
    }
    ss << (sideToMove == WHITE ? " w " : " b ");
    if (can_castle(WHITE_OO)) ss << 'K';
    if (can_castle(WHITE_OOO)) ss << 'Q';
    if (can_castle(BLACK_OO)) ss << 'k';
    if (can_castle(BLACK_OOO)) ss << 'q';
    if (!can_castle(ANY_CASTLING)) ss << '-';
    ss << (ep_square() == SQ_NONE ? " - " : " " + square_to_string(ep_square()) + " ");
    ss << st().rule50 << " " << 1 + (gamePly - (sideToMove == BLACK)) / 2;
    return ss.str();
}

std::string Position::pretty() const {
    std::ostringstream ss;
    ss << "\n +---+---+---+---+---+---+---+---+\n";
    for (Rank r = RANK_8; r >= RANK_1; --r) {
        for (File f = FILE_A; f <= FILE_H; ++f)
            ss << " | " << PieceToChar[piece_on(make_square(f, r))];
        ss << " | " << (1 + r) << "\n +---+---+---+---+---+---+---+---+\n";
    }
    ss << "   a   b   c   d   e   f   g   h\n\nFen: " << fen() << "\nKey: " << std::hex << std::uppercase
       << key() << std::dec << "\nCheckers:";
    for (Bitboard b = checkers(); b;) ss << " " << square_to_string(pop_lsb(b));
    ss << "\n";
    return ss.str();
}

bool Position::pos_is_ok(std::string* why) const {
    auto fail = [&](const char* msg) {
        if (why) *why = msg;
        return false;
    };
    if (piece_on(king_square(WHITE)) != W_KING || piece_on(king_square(BLACK)) != B_KING)
        return fail("king square");
    if (count(WHITE, KING) != 1 || count(BLACK, KING) != 1) return fail("king count");
    if (attackers_to(king_square(~sideToMove)) & pieces(sideToMove)) return fail("side not to move in check");
    if ((pieces(WHITE) & pieces(BLACK)) || (pieces(WHITE) | pieces(BLACK)) != pieces())
        return fail("colour bitboards");
    for (PieceType p1 = PAWN; p1 <= KING; ++p1)
        for (PieceType p2 = PAWN; p2 <= KING; ++p2)
            if (p1 != p2 && (pieces(p1) & pieces(p2))) return fail("type bitboards overlap");
    for (Square s = SQ_A1; s <= SQ_H8; ++s) {
        Piece pc = piece_on(s);
        if (pc == NO_PIECE) {
            if (pieces() & square_bb(s)) return fail("empty square in bitboard");
        } else if (!(pieces(color_of(pc), type_of(pc)) & square_bb(s)))
            return fail("board/bitboard mismatch");
    }
    for (Piece pc : {W_PAWN, W_KNIGHT, W_BISHOP, W_ROOK, W_QUEEN, W_KING,
                     B_PAWN, B_KNIGHT, B_BISHOP, B_ROOK, B_QUEEN, B_KING})
        if (pieceCount[pc] != popcount(pieces(color_of(pc), type_of(pc)))) return fail("piece count");
    if (st().key != compute_key()) return fail("zobrist key");
    if (st().pawnKey != compute_pawn_key()) return fail("pawn key");
    if (st().materialKey != compute_material_key()) return fail("material key");
    if (st().psq != compute_psq()) return fail("psq score");
    if (st().checkersBB != (attackers_to(king_square(sideToMove)) & pieces(~sideToMove)))
        return fail("checkers");
    return true;
}

std::string square_to_string(Square s) {
    return std::string{char('a' + file_of(s)), char('1' + rank_of(s))};
}

std::string move_to_uci(Move m) {
    if (m == MOVE_NONE || m == MOVE_NULL) return "0000";
    std::string str = square_to_string(from_sq(m)) + square_to_string(to_sq(m));
    if (type_of(m) == PROMOTION) str += " pnbrqk"[promotion_type(m)];
    return str;
}

Move uci_to_move(const Position& pos, const std::string& input) {
    std::string str = to_lower(input);
    for (const auto& em : MoveList<LEGAL>(pos))
        if (str == move_to_uci(em.move)) return em.move;
    return MOVE_NONE;
}

}  // namespace teko
