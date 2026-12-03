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
}
