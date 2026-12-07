package com.gimranmul.chess

// Движок: точный перенос правил и оценки из okak.cpp (Windows-версия).
// Белые фигуры - заглавные буквы, чёрные - строчные, '.' - пустая клетка.

typealias Board = CharArray

// Слот 64 доски - взятие на проходе: клетка, которую пешка перескочила последним ходом, или '.'.
// Хранится как символ с кодом 0x100 + индекс клетки, чтобы не спутать с '.' (код 46).
const val EP_SLOT = 64
const val EP_BASE = 0x100
fun epSquare(b: Board): Int = if (b[EP_SLOT] == '.') -1 else b[EP_SLOT].code - EP_BASE
fun epChar(sq: Int): Char = if (sq < 0) '.' else (EP_BASE + sq).toChar()

// promo: превращение ('Q', 'R', 'B', 'N' или '\u0000' - без превращения).
data class Move(val from: Int, val to: Int, val promo: Char = '\u0000')

const val MATE_SCORE = 100000
const val INF = 1000000
const val ANALYSIS_DEPTH = 5  // глубина перебора для оценки каждого хода (полуходов)

val DR_ALL = intArrayOf(-1, -1, -1, 0, 0, 1, 1, 1)
val DC_ALL = intArrayOf(-1, 0, 1, -1, 1, -1, 0, 1)
val KN_DR = intArrayOf(-2, -2, -1, -1, 1, 1, 2, 2)
val KN_DC = intArrayOf(-1, 1, -2, 2, -2, 2, -1, 1)

// Позиционные бонусы (точка зрения белых, row 0 = восьмая горизонталь).
val PAWN_PST = intArrayOf(
    0, 0, 0, 0, 0, 0, 0, 0,
    50, 50, 50, 50, 50, 50, 50, 50,
    10, 10, 20, 30, 30, 20, 10, 10,
    5, 5, 10, 25, 25, 10, 5, 5,
    0, 0, 0, 20, 20, 0, 0, 0,
    5, -5, -10, 0, 0, -10, -5, 5,
    5, 10, 10, -20, -20, 10, 10, 5,
    0, 0, 0, 0, 0, 0, 0, 0)

val KNIGHT_PST = intArrayOf(
    -50, -40, -30, -30, -30, -30, -40, -50,
    -40, -20, 0, 0, 0, 0, -20, -40,
    -30, 0, 10, 15, 15, 10, 0, -30,
    -30, 5, 15, 20, 20, 15, 5, -30,
    -30, 0, 15, 20, 20, 15, 0, -30,
    -30, 5, 10, 15, 15, 10, 5, -30,
    -40, -20, 0, 5, 5, 0, -20, -40,
    -50, -40, -30, -30, -30, -30, -40, -50)

fun isWhitePiece(p: Char): Boolean = p in 'A'..'Z'
// Стена: её не берут пешки, кузнечик через неё не прыгает, командир её не ломает.
fun isWall(p: Char): Boolean = p == 'W' || p == 'w'
fun inside(r: Int, c: Int): Boolean = r in 0..7 && c in 0..7

fun pieceValue(t: Char): Int = when (t) {  // t - заглавная буква фигуры
    'P' -> 100
    'N' -> 320
    'B' -> 330
    'R' -> 500
    'Q' -> 900
    'G' -> 800   // пегас (около 8 пешек)
    'J' -> 200   // кузнечик (2 пешки)
    'V' -> 1200  // валькирия (около 12 пешек)
    'C' -> 850   // кентавр (около 8,5 пешек)
    'H' -> 350   // хамелеон (около 3,5 пешек)
    'M' -> 250   // командир отряда (2,5 пешки)
    'Y' -> 150   // обратная пешка (1,5 пешки)
    'W' -> 150   // стена (1,5 пешки)
    else -> 0    // король и паладин
}

fun victimValue(p: Char): Int = if (p == '.') 0 else pieceValue(p.uppercaseChar())

fun startBoard(): Board {
    val rows = arrayOf("rnbqkbnr", "pppppppp", "........", "........",
                       "........", "........", "PPPPPPPP", "RNBQKBNR")
    val b = CharArray(EP_SLOT + 1) { '.' }
    for (r in 0 until 8) for (c in 0 until 8) b[r * 8 + c] = rows[r][c]
    return b
}

fun emptyBoard(): Board = CharArray(EP_SLOT + 1) { '.' }

// Взятие на проходе: пешка (P/J) бьёт по диагонали на пустую клетку, которую пешка противника
// перескочила последним ходом; сама пешка противника стоит рядом (в той же строке, что ходящая пешка).
fun isEpCapture(b: Board, m: Move): Boolean {
    val t = b[m.from].uppercaseChar()
    if (t != 'P' && t != 'J') return false
    if (m.from % 8 == m.to % 8) return false
    return b[m.to] == '.' && m.to == epSquare(b)
}

// Фигура, которую забирает ход (для взятия на проходе - пешка рядом, а не на клетке назначения).
fun capturedPiece(b: Board, m: Move): Char =
    if (isEpCapture(b, m)) b[(m.from / 8) * 8 + m.to % 8] else b[m.to]

// Выполнить ход (без проверки легальности).
// Пешка, дошедшая до края, становится ферзём; для остальных превращение задаёт m.promo.
fun applyMove(b: Board, m: Move): Board {
    val nb = b.copyOf()
    val p = b[m.from]
    if (isEpCapture(b, m)) nb[(m.from / 8) * 8 + m.to % 8] = '.'  // убираем пешку, которую побили на проходе
    nb[m.to] = p
    nb[m.from] = '.'
    // Пешка сделала ход на две клетки: следующим ходом противник может побить её на проходе.
    nb[EP_SLOT] = if ((p == 'P' || p == 'p') && Math.abs(m.to - m.from) == 16) epChar((m.from + m.to) / 2) else '.'
    val promotable = when (p.uppercaseChar()) {
        'P', 'J', 'H', 'Y', 'M' -> true
        else -> false
    }
    if (m.promo != '\u0000' && promotable) {
        nb[m.to] = if (isWhitePiece(p)) m.promo else m.promo.lowercaseChar()
    } else if (p == 'P' && m.to / 8 == 0) {
        nb[m.to] = 'Q'
    } else if (p == 'p' && m.to / 8 == 7) {
        nb[m.to] = 'q'
    }
    return nb
}

// Ход пешки (или кузнечика). На последней горизонтали - варианты превращения:
// пешка - в ферзя, ладью, слона или коня; кузнечик - только в ладью, слона или коня.
fun addPawnMove(out: MutableList<Move>, from: Int, to: Int, grasshopper: Boolean) {
    if (to / 8 == 0 || to / 8 == 7) {
        val promos = if (grasshopper) charArrayOf('R', 'B', 'N') else charArrayOf('Q', 'R', 'B', 'N')
        for (pr in promos) out.add(Move(from, to, pr))
    } else {
        out.add(Move(from, to))
    }
}

// Ход фигуры, которая может превращаться (обратная пешка, командир): на последней горизонтали - выбор.
fun addPromotingMove(out: MutableList<Move>, from: Int, to: Int) {
    if (to / 8 == 0 || to / 8 == 7) {
        for (pr in charArrayOf('Q', 'R', 'B', 'N')) out.add(Move(from, to, pr))
    } else {
        out.add(Move(from, to))
    }
}

// Псевдолегальные ходы: не учитывают, остаётся ли свой король под шахом.
fun genPseudo(b: Board, white: Boolean, out: MutableList<Move>) {
    for (i in 0 until 64) {
        val p = b[i]
        if (p == '.' || isWhitePiece(p) != white) continue

        val r = i / 8
        val c = i % 8
        val t = p.uppercaseChar()

        if (t == 'P' || t == 'J') {
            val grass = t == 'J'
            val dir = if (white) -1 else 1
            val startRow = if (white) 6 else 1
            val nr = r + dir
            if (inside(nr, c) && b[nr * 8 + c] == '.') {
                addPawnMove(out, i, nr * 8 + c, grass)
                if (r == startRow && b[(r + 2 * dir) * 8 + c] == '.')
                    out.add(Move(i, (r + 2 * dir) * 8 + c))
            } else if (grass && inside(nr, c) && inside(r + 2 * dir, c) && !isWall(b[nr * 8 + c]) &&
                       b[(r + 2 * dir) * 8 + c] == '.') {
                // Кузнечик: через одну фигуру на пути перепрыгивает на две клетки.
                addPawnMove(out, i, (r + 2 * dir) * 8 + c, grass)
            }
            for (dc in intArrayOf(-1, 1)) {
                val nc = c + dc
                if (!inside(nr, nc)) continue
                val target = b[nr * 8 + nc]
                if (target != '.' && isWhitePiece(target) != white && !isWall(target)) {
                    addPawnMove(out, i, nr * 8 + nc, grass)
                } else if (target == '.' && nr * 8 + nc == epSquare(b) && b[r * 8 + nc] == (if (white) 'p' else 'P')) {
                    // Взятие на проходе: пешка противника только что прошла две клетки рядом с нами.
                    out.add(Move(i, nr * 8 + nc))
                }
            }
        } else if (t == 'N' || t == 'G' || t == 'V' || t == 'C' || t == 'A') {
            // Конь; пегас, валькирия, кентавр и паладин тоже ходят как конь.
            for (k in 0 until 8) {
                val nr = r + KN_DR[k]
                val nc = c + KN_DC[k]
                if (!inside(nr, nc)) continue
                val target = b[nr * 8 + nc]
                if (target == '.' || isWhitePiece(target) != white) out.add(Move(i, nr * 8 + nc))
            }
        } else if (t == 'K' || t == 'M') {
            // Командир ходит на соседнюю клетку, как король (но королём не является).
            for (k in 0 until 8) {
                val nr = r + DR_ALL[k]
                val nc = c + DC_ALL[k]
                if (!inside(nr, nc)) continue
                val target = b[nr * 8 + nc]
                // Командир не ломает стену.
                if (target == '.' || (isWhitePiece(target) != white && !(t == 'M' && isWall(target)))) {
                    if (t == 'M') addPromotingMove(out, i, nr * 8 + nc)
                    else out.add(Move(i, nr * 8 + nc))
                }
            }
        }
        if (t == 'A') {  // паладин ходит ещё и как король (на соседнюю клетку)
            for (k in 0 until 8) {
                val nr = r + DR_ALL[k]
                val nc = c + DC_ALL[k]
                if (!inside(nr, nc)) continue
                val target = b[nr * 8 + nc]
                if (target == '.' || isWhitePiece(target) != white) out.add(Move(i, nr * 8 + nc))
            }
        }
        if (t == 'B' || t == 'R' || t == 'Q' || t == 'G' || t == 'V' || t == 'C' || t == 'H' || t == 'W') {
            // Скользящие фигуры: пегас и хамелеон - как слон, валькирия - как ферзь,
            // стена - только по горизонтали.
            for (k in 0 until 8) {
                val diagonal = DR_ALL[k] != 0 && DC_ALL[k] != 0
                if ((t == 'B' || t == 'G' || t == 'H') && !diagonal) continue
                if (t == 'W' && DR_ALL[k] != 0) continue
                if ((t == 'R' || t == 'C') && diagonal) continue
                var nr = r + DR_ALL[k]
                var nc = c + DC_ALL[k]
                while (inside(nr, nc)) {
                    val target = b[nr * 8 + nc]
                    if (target == '.') {
                        out.add(Move(i, nr * 8 + nc))
                    } else {
                        if (isWhitePiece(target) != white) out.add(Move(i, nr * 8 + nc))
                        break
                    }
                    nr += DR_ALL[k]
                    nc += DC_ALL[k]
                }
            }
        }
        if (t == 'Y') {
            // Обратная пешка: на одну клетку по диагонали вперёд (только на пустое поле),
            // бьёт на одну клетку прямо вперёд. Назад не ходит.
            val fwd = if (white) -1 else 1
            val nr = r + fwd
            if (inside(nr, c) && b[nr * 8 + c] != '.' && isWhitePiece(b[nr * 8 + c]) != white &&
                !isWall(b[nr * 8 + c]))
                addPromotingMove(out, i, nr * 8 + c)
            for (dc in intArrayOf(-1, 1)) {
                val nc = c + dc
                if (inside(nr, nc) && b[nr * 8 + nc] == '.') addPromotingMove(out, i, nr * 8 + nc)
            }
        }
        if (t == 'H') {
            // Хамелеон ходит ещё и на одну клетку вперёд, как пешка (без взятия).
            val dir = if (white) -1 else 1
            val startRow = if (white) 6 else 1
            val nr = r + dir
            if (inside(nr, c) && b[nr * 8 + c] == '.') {
                if (nr == 0 || nr == 7) {
                    for (pr in charArrayOf('Q', 'R', 'B', 'N')) out.add(Move(i, nr * 8 + c, pr))
                } else {
                    out.add(Move(i, nr * 8 + c))
                }
                if (r == startRow && b[(r + 2 * dir) * 8 + c] == '.')
                    out.add(Move(i, (r + 2 * dir) * 8 + c))
            }
        }
    }
}

// Королевская фигура стороны: король (K) или паладин (A), на доске может быть только одна.
fun findKing(b: Board, white: Boolean): Int {
    val king = if (white) 'K' else 'k'
    val paladin = if (white) 'A' else 'a'
    for (i in 0 until 64) if (b[i] == king || b[i] == paladin) return i
    return -1
}

// Фигура p стороны white с буквой типа type (заглавной).
fun isKind(p: Char, white: Boolean, type: Char): Boolean =
    p == (if (white) type else type.lowercaseChar())

// Атакована ли клетка sq фигурами стороны byWhite. Ищем атакующих от клетки назад.
fun isSquareAttacked(b: Board, sq: Int, byWhite: Boolean): Boolean {
    val r = sq / 8
    val c = sq % 8

    // Пешки: белая атакует вверх, значит бьёт её пешка с ряда r+1.
    val pr = if (byWhite) r + 1 else r - 1
    if (inside(pr, 0)) {
        for (dc in intArrayOf(-1, 1)) {
            val pc = c + dc
            if (inside(pr, pc) && (isKind(b[pr * 8 + pc], byWhite, 'P') || isKind(b[pr * 8 + pc], byWhite, 'J')))
                return true
        }
    }
    // Обратная пешка бьёт прямо вперёд: атакует клетку, если стоит прямо позади неё.
    val yr = if (byWhite) r + 1 else r - 1
    if (inside(yr, c) && isKind(b[yr * 8 + c], byWhite, 'Y')) return true

    // Прыгающие фигуры: конь, пегас, валькирия, кентавр, паладин.
    for (k in 0 until 8) {
        val nr = r + KN_DR[k]
        val nc = c + KN_DC[k]
        if (!inside(nr, nc)) continue
        val p = b[nr * 8 + nc]
        if (isKind(p, byWhite, 'N') || isKind(p, byWhite, 'G') || isKind(p, byWhite, 'V') ||
            isKind(p, byWhite, 'C') || isKind(p, byWhite, 'A'))
            return true
    }

    // Король (соседние клетки). Командир бьёт соседние клетки, кроме стены.
    val wallHere = isWall(b[sq])
    for (k in 0 until 8) {
        val nr = r + DR_ALL[k]
        val nc = c + DC_ALL[k]
        if (!inside(nr, nc)) continue
        val p = b[nr * 8 + nc]
        if (isKind(p, byWhite, 'K') || isKind(p, byWhite, 'A') || (!wallHere && isKind(p, byWhite, 'M')))
            return true
    }

    // Скользящие фигуры по лучам: диагонали и прямые линии.
    for (k in 0 until 8) {
        val diagonal = DR_ALL[k] != 0 && DC_ALL[k] != 0
        var nr = r + DR_ALL[k]
        var nc = c + DC_ALL[k]
        while (inside(nr, nc)) {
            val p = b[nr * 8 + nc]
            if (p != '.') {
                val hit = if (diagonal) {
                    isKind(p, byWhite, 'B') || isKind(p, byWhite, 'G') || isKind(p, byWhite, 'Q') ||
                        isKind(p, byWhite, 'V') || isKind(p, byWhite, 'H')
                } else {
                    isKind(p, byWhite, 'R') || isKind(p, byWhite, 'C') || isKind(p, byWhite, 'Q') ||
                        isKind(p, byWhite, 'V') || (DR_ALL[k] == 0 && isKind(p, byWhite, 'W'))
                }
                if (hit) return true
                break
            }
            nr += DR_ALL[k]
            nc += DC_ALL[k]
        }
    }
    return false
}

// Атакован ли король стороны white противником.
fun isInCheck(b: Board, white: Boolean): Boolean {
    val king = findKing(b, white)
    if (king < 0) return false
    return isSquareAttacked(b, king, !white)
}

// Легальные ходы: после хода свой король не должен оказаться под шахом.
fun legalMoves(b: Board, white: Boolean): List<Move> {
    val pseudo = ArrayList<Move>()
    genPseudo(b, white, pseudo)
    val king = findKing(b, white)
    val legal = ArrayList<Move>()
    for (m in pseudo) {
        val nb = applyMove(b, m)
        val k = if (king == m.from) m.to else king  // если ходит король, его новая клетка
        if (k < 0 || !isSquareAttacked(nb, k, !white)) legal.add(m)
    }
    return legal
}

// Оценка позиции с точки зрения белых (плюс - лучше белым).
fun evaluate(b: Board): Int {
    var score = 0
    for (i in 0 until 64) {
        val p = b[i]
        if (p == '.') continue
        val white = isWhitePiece(p)
        val t = p.uppercaseChar()
        val idx = if (white) i else (i xor 56)  // для чёрных зеркалим таблицу по горизонтали
        val pst = when (t) {
            'P' -> PAWN_PST[idx]
            'N' -> KNIGHT_PST[idx]
            else -> 0
        }
        val total = pieceValue(t) + pst
        score += if (white) total else -total
    }
    return score
}

// Сначала пробуем взятия самых дорогих фигур (помогает альфа-бета отсечению).
fun orderMoves(b: Board, moves: List<Move>): List<Move> =
    moves.sortedByDescending { victimValue(capturedPiece(b, it)) }

// Поиск взятий на листьях перебора (борьба с "эффектом горизонта").
// Возвращает оценку с точки зрения стороны, которая ходит (как и negamax).
fun qsearch(b: Board, white: Boolean, alpha0: Int, beta: Int): Int {
    var alpha = alpha0
    val stand = evaluate(b)
    var best = if (white) stand else -stand  // "стоять на месте": не брать ничего
    if (best >= beta) return best
    if (best > alpha) alpha = best
    val caps = orderMoves(b, legalMoves(b, white).filter { b[it.to] != '.' || isEpCapture(b, it) })
    for (m in caps) {
        val score = -qsearch(applyMove(b, m), !white, -beta, -alpha)
        if (score > best) best = score
        if (best > alpha) alpha = best
        if (alpha >= beta) break
    }
    return best
}

// Негамакс с альфа-бета отсечением. Возвращает оценку с точки зрения стороны white.
fun negamax(b: Board, white: Boolean, depth: Int, alphaIn: Int, beta: Int, ply: Int): Int {
    if (depth == 0) return qsearch(b, white, alphaIn, beta)  // лист перебора: досчитываем взятия
    val moves = legalMoves(b, white)
    if (moves.isEmpty()) {
        // Мат (чем раньше, тем хуже для проигравшего) или пат.
        return if (isInCheck(b, white)) -(MATE_SCORE - ply) else 0
    }
    var alpha = alphaIn
    var best = -INF
    for (m in orderMoves(b, moves)) {
        val score = -negamax(applyMove(b, m), !white, depth - 1, -beta, -alpha, ply + 1)
        if (score > best) best = score
        if (best > alpha) alpha = best
        if (alpha >= beta) break
    }
    return best
}

// Лучший ход на заданную глубину. Среди равноценных выбирается случайный.
fun chooseBestMove(b: Board, white: Boolean, depth: Int, rnd: java.util.Random): Move {
    val moves = orderMoves(b, legalMoves(b, white))
    var bestScore = -INF
    val candidates = ArrayList<Move>()
    for (m in moves) {
        // Окно (-INF, -(bestScore - 1)) даёт точную оценку для ходов не хуже лучшего.
        val score = -negamax(applyMove(b, m), !white, depth - 1, -INF, -(bestScore - 1), 1)
        if (score > bestScore) {
            bestScore = score
            candidates.clear()
            candidates.add(m)
        } else if (score == bestScore) {
            candidates.add(m)
        }
    }
    return candidates[rnd.nextInt(candidates.size)]
}

// Ход бота: 1 - лёгкий, 2 - средний, 3 - трудный.
fun botMove(b: Board, white: Boolean, level: Int, rnd: java.util.Random): Move {
    if (level == 1) {
        val moves = legalMoves(b, white)
        return moves[rnd.nextInt(moves.size)]
    }
    val depth = if (level == 2) 2 else 4
    return chooseBestMove(b, white, depth, rnd)
}

// ======================= ОЦЕНКА ХОДОВ (как в chess.com) =======================

enum class Grade(val title: String, val symbol: String) {
    NONE("", ""),
    BOOK("Учебный", "B"),
    BRILLIANT("Бриллиантовый", "!!"),
    GREAT("Отличный", "!"),
    BEST("Превосходный", "★"),
    GOOD("Хороший", "✓"),
    INACCURACY("Неточность", "?!"),
    MISTAKE("Ошибка", "?"),
    BLUNDER("Зевок", "??"),
    MISS("Пропуск выигрышной позиции", "×")
}

// Ход в виде "e2e4".
fun moveText(m: Move): String = buildString {
    append('a' + m.from % 8)
    append('8' - m.from / 8)
    append('a' + m.to % 8)
    append('8' - m.to / 8)
}

// Небольшая книга дебюта: учебные первые ходы (только из обычной стартовой позиции).
private val BOOK = setOf("e2e4", "d2d4", "g1f3", "c2c4", "b1c3",
                         "e7e5", "c7c5", "e7e6", "c7c6", "d7d5", "g8f6", "d7d6")

fun isBookMove(m: Move): Boolean = moveText(m) in BOOK

data class RootAnalysis(val best: Int, val second: Int, val bestMove: Move)

// Лучшая и вторая по силе оценки среди ходов (с точки зрения того, кто ходит).
fun analyzeRoot(b: Board, white: Boolean, depth: Int): RootAnalysis {
    var best = -INF
    var second = -INF
    var bestMove = Move(0, 0)
    for (m in orderMoves(b, legalMoves(b, white))) {
        val score = -negamax(applyMove(b, m), !white, depth - 1, -INF, -second, 1)
        if (score > best) {
            second = best
            best = score
            bestMove = m
        } else if (score > second) {
            second = score
        }
    }
    return RootAnalysis(best, second, bestMove)
}

// Оценка сделанного хода m в позиции b (ход ещё не сделан).
fun reviewMove(b: Board, white: Boolean, m: Move): Grade {
    val ra = analyzeRoot(b, white, ANALYSIS_DEPTH)
    val best = ra.best
    var second = ra.second

    // Точная оценка сыгранного хода. Если это лучший ход, его оценка уже известна.
    var played = -INF
    var found = false
    for (lm in legalMoves(b, white)) {
        if (lm.from == m.from && lm.to == m.to && lm.promo == m.promo) {
            val bm = ra.bestMove
            val isBest = lm.from == bm.from && lm.to == bm.to && lm.promo == bm.promo
            played = if (isBest) best else -negamax(applyMove(b, lm), !white, ANALYSIS_DEPTH - 1, -INF, INF, 1)
            found = true
        }
    }
    if (!found) return Grade.NONE
    if (second == -INF) second = best  // единственный legal ход

    val loss = best - played  // сколько сотых пешки потеряно по сравнению с лучшим
    val gap = best - second   // насколько лучший ход лучше второго

    // Жертва: фигура дороже взятой, и её реально может законно взять противник.
    // (Король не берёт защищённую фигуру, поэтому такой ход жертвой не считается.)
    val after = applyMove(b, m)
    val attacked = legalMoves(after, !white).any { it.to == m.to }
    val moved = pieceValue(b[m.from].uppercaseChar())
    val sacrifice = attacked && moved >= victimValue(capturedPiece(b, m)) + 300
    // Как в chess.com: жертва не считается, если позиция и так полностью выиграна.
    var before = evaluate(b)
    if (!white) before = -before
    val alreadyWinning = before >= 600

    if (loss <= 5) {
        if (sacrifice && gap >= 100 && !alreadyWinning) return Grade.BRILLIANT
        if (gap >= 150) return Grade.GREAT
        return Grade.BEST
    }
    if (best >= 300 && played < 150) return Grade.MISS  // выигрышная позиция упущена
    if (loss <= 25) return Grade.GOOD
    if (loss <= 80) return Grade.INACCURACY
    if (loss <= 200) return Grade.MISTAKE
    return Grade.BLUNDER
}
