package com.gimranmul.chess

import org.junit.Assert.assertEquals
import org.junit.Test

// Проверка генерации ходов: эталон perft из стартовой позиции (20, 400, 8902), как в C++ версии.
class PerftTest {

    private fun perft(b: Board, white: Boolean, depth: Int): Long {
        if (depth == 0) return 1
        val moves = legalMoves(b, white)
        if (depth == 1) return moves.size.toLong()
        var total = 0L
        for (m in moves) total += perft(applyMove(b, m), !white, depth - 1)
        return total
    }

    @Test
    fun perftStartPosition() {
        val b = startBoard()
        assertEquals(20L, perft(b, true, 1))
        assertEquals(400L, perft(b, true, 2))
        assertEquals(8902L, perft(b, true, 3))
    }

    @Test
    fun grasshopperPromotionHasNoQueen() {
        // Белый кузнечик на a7, ходит на a8 - три варианта превращения, без ферзя.
        val b = emptyBoard()
        b[60] = 'K'  // e1
        b[4] = 'k'   // e8
        b[8] = 'J'   // a7
        val promos = legalMoves(b, true).filter { it.from == 8 && it.to == 0 }
        assertEquals(3, promos.size)
        assertEquals(false, promos.any { it.promo == 'Q' })
        assertEquals('R', applyMove(b, Move(8, 0, 'R'))[0])
    }

    @Test
    fun pegasusFromCentreAttacks21Squares() {
        // Пегас на d4 (индекс 35) без других фигур: конь (8) + слон (13) = 21, как в README.
        val b = emptyBoard()
        b[60] = 'K'
        b[4] = 'k'
        b[35] = 'G'
        val pegasusMoves = legalMoves(b, true).count { it.from == 35 }
        assertEquals(21, pegasusMoves)
    }

    @Test
    fun reversePawnMovesOnlyForwardDiagonalAndCapturesStraight() {
        // Белая обратная пешка на e4 (36): диагональ вперёд есть, назад и прямо на пустое - нет.
        val b = emptyBoard()
        b[60] = 'K'
        b[7] = 'k'
        b[36] = 'Y'
        val moves = legalMoves(b, true).filter { it.from == 36 }.map { it.to }
        assertEquals(true, 27 in moves && 29 in moves)
        assertEquals(false, 43 in moves || 45 in moves || 28 in moves)
    }

    @Test
    fun wallMovesHorizontallyOnly() {
        // Белая стена на e4 (36): влево и вправо, вверх и вниз - нет.
        val b = emptyBoard()
        b[60] = 'K'
        b[7] = 'k'
        b[36] = 'W'
        val moves = legalMoves(b, true).filter { it.from == 36 }.map { it.to }.toSet()
        assertEquals(setOf(35, 34, 33, 32, 37, 38, 39), moves)
    }

    @Test
    fun grasshopperCannotJumpOverWall() {
        // Кузнечик на e2 (52), стена на e3 (44): прыжок на e4 (36) запрещён.
        val b = emptyBoard()
        b[60] = 'K'
        b[7] = 'k'
        b[52] = 'J'
        b[44] = 'w'
        val targets = legalMoves(b, true).filter { it.from == 52 }.map { it.to }
        assertEquals(false, 36 in targets)
    }

    @Test
    fun commanderDoesNotBreakWall() {
        // Командир на e4 (36) не берёт стену на f4 (37).
        val b = emptyBoard()
        b[60] = 'K'
        b[7] = 'k'
        b[36] = 'M'
        b[37] = 'w'
        val targets = legalMoves(b, true).filter { it.from == 36 }.map { it.to }
        assertEquals(false, 37 in targets)
    }

    @Test
    fun startPositionHas20LegalMoves() {
        // Быстрая проверка стартовой позиции (полный perft выше).
        assertEquals(20, legalMoves(startBoard(), true).size)
    }
}
