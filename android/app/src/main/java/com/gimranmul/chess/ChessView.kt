package com.gimranmul.chess

import android.content.Context
import android.graphics.Canvas
import android.graphics.Color
import android.graphics.Paint
import android.graphics.Path
import android.graphics.Rect
import android.graphics.RectF
import android.graphics.Typeface
import android.os.Handler
import android.os.Looper
import android.view.MotionEvent
import android.view.View
import kotlin.math.PI
import kotlin.math.abs
import kotlin.math.cos
import kotlin.math.sin

// Экраны и вся логика интерфейса: перенос okak.cpp (Windows) на Android.
// Рисуем в логических координатах 680x1000 и масштабируем под экран (фон - шашечный).

private const val LW = 680          // логическая ширина
private const val LH = 1000         // логическая высота (внизу - столы взятых фигур)
private const val CELL = 80         // клетка игровой доски
private const val BOARD_X = 20
private const val BOARD_Y = 70
private const val ECELL = 60        // клетка редактора
private const val EDIT_X = 20
private const val EDIT_Y = 70
private const val BOT_DELAY_MS = 500L  // бот ходит не раньше чем через полсекунды (как в C++)
private const val PAL_VISIBLE = 12     // сколько строк палитры видно сразу
private const val PAL_ROW = 40         // высота строки палитры
private const val PAL_TOP = 70

private enum class Screen { MODE, BOTSETUP, EDITOR, GAME }
private enum class Align { LEFT, CENTER }

private val LEVEL_NAMES = arrayOf("Лёгкий", "Средний", "Трудный")

// Палитра редактора: фигуры обеих сторон и ластик ('.').
private val PALETTE = charArrayOf('K', 'Q', 'R', 'B', 'N', 'P', 'G', 'V', 'C', 'A', 'J', 'H', 'M', 'Y', 'W',
                                  'k', 'q', 'r', 'b', 'n', 'p', 'g', 'v', 'c', 'a', 'j', 'h', 'm', 'y', 'w', '.')
private val PALETTE_NAMES = arrayOf(
    "Белый король", "Белый ферзь", "Белая ладья", "Белый слон", "Белый конь", "Белая пешка",
    "Белый пегас", "Белая валькирия", "Белый кентавр", "Белый паладин", "Белый кузнечик", "Белый хамелеон",
    "Белый командир", "Белая обр. пешка", "Белая стена",
    "Чёрный король", "Чёрный ферзь", "Чёрная ладья", "Чёрный слон", "Чёрный конь", "Чёрная пешка",
    "Чёрный пегас", "Чёрная валькирия", "Чёрный кентавр", "Чёрный паладин", "Чёрный кузнечик", "Чёрный хамелеон",
    "Чёрный командир", "Чёрная обр. пешка", "Чёрная стена",
    "Ластик")

private fun rgb(r: Int, g: Int, b: Int): Int = Color.rgb(r, g, b)

private fun gradeColor(g: Grade): Int = when (g) {
    Grade.BOOK -> rgb(160, 110, 70)
    Grade.BRILLIANT -> rgb(27, 172, 169)
    Grade.GREAT -> rgb(82, 139, 190)
    Grade.BEST -> rgb(150, 190, 70)
    Grade.GOOD -> rgb(120, 170, 90)
    Grade.INACCURACY -> rgb(230, 190, 60)
    Grade.MISTAKE -> rgb(240, 140, 40)
    Grade.BLUNDER -> rgb(220, 50, 50)
    Grade.MISS -> rgb(160, 80, 200)
    Grade.NONE -> Color.BLACK
}

// Юникод-символы шахматных фигур. Заглавные - контурные, строчные - закрашенные.
private fun glyph(p: Char): String = when (p) {
    'K' -> "♔"; 'Q' -> "♕"; 'R' -> "♖"; 'B' -> "♗"; 'N' -> "♘"; 'P' -> "♙"
    'k' -> "♚"; 'q' -> "♛"; 'r' -> "♜"; 'b' -> "♝"; 'n' -> "♞"; 'p' -> "♟"
    else -> ""
}

private fun rectOf(l: Int, t: Int, r: Int, b: Int) = Rect(l, t, r, b)

// Кнопки и поля - те же координаты, что в okak.cpp.
private fun modeButton(i: Int) = rectOf(140, 200 + i * 90, 540, 260 + i * 90)  // 0 бот, 1 вдвоём, 2 кастом
private fun menuLevelButton(i: Int): Rect { val x = 40 + i * 210; return rectOf(x, 190, x + 190, 250) }
private fun menuColorButton(i: Int): Rect { val x = 40 + i * 310; return rectOf(x, 330, x + 290, 390) }
private fun menuStartButton() = rectOf(190, 450, 490, 520)
private fun setupBackButton() = rectOf(190, 560, 490, 600)
private fun backButton() = rectOf(20, 15, 180, 55)
private fun newGameButton() = rectOf(480, 15, 660, 55)
private fun paletteButton(v: Int) = rectOf(504, PAL_TOP + v * PAL_ROW, 668, PAL_TOP + v * PAL_ROW + 37)
private fun edClearButton() = rectOf(20, 580, 160, 616)
private fun edStdButton() = rectOf(175, 580, 315, 616)
private fun edTurnButton() = rectOf(330, 580, 500, 616)
private fun edBackButton() = rectOf(510, 580, 660, 616)
private fun edWithBotButton() = rectOf(20, 626, 330, 662)
private fun edWithFriendButton() = rectOf(350, 626, 660, 662)
private fun promoRect(i: Int) = rectOf(BOARD_X + (2 + i) * CELL, BOARD_Y + 3 * CELL,
                                       BOARD_X + (3 + i) * CELL, BOARD_Y + 4 * CELL)
private fun capturedWhitePanel() = rectOf(20, 780, 335, 980)
private fun capturedBlackPanel() = rectOf(345, 780, 660, 980)

class ChessView(context: Context) : View(context) {

    // ---------- Состояние ----------
    private var screen = Screen.MODE

    private var menuLevel = 2          // 1, 2 или 3
    private var menuWhite = true       // играть белыми

    private var vsBot = true           // true - с ботом, false - вдвоём
    private var level = 2              // уровень бота в этой партии
    private var playerWhite = true     // цвет игрока против бота
    private var startPosition: Board = startBoard()
    private var startWhite = true

    private var board: Board = startBoard()
    private var whiteToMove = true
    private var hasSel = false
    private var sel = -1
    private var selMoves: List<Move> = emptyList()
    private var gameOver = false
    private var status = ""
    private var lastFrom = -1
    private var lastTo = -1
    private var checkSq = -1
    private var lastGrade = Grade.NONE
    private var reviewText = ""
    private var ply = 0
    private var startStandard = true
    private var promoPending = false
    private var promoMoves: List<Move> = emptyList()
    private var reviewId = 0
    private var reviewPrefix = ""
    private val history = ArrayList<Pair<Board, Boolean>>()  // позиции партии для повторов
    private val capturedByWhite = ArrayList<Char>()           // чёрные фигуры, которые взяли белые
    private val capturedByBlack = ArrayList<Char>()           // белые фигуры, которые взяли чёрные

    private var editBoard: Board = emptyBoard()
    private var editWhite = true
    private var palSel = 0
    private var palScroll = 0          // первая видимая строка палитры
    private var palDrag = 0f           // накопленное движение пальца по палитре
    private var palTouch = false       // касание началось внутри палитры
    private var lastTouchLy = 0f
    private var editMsg = ""

    private val rnd = java.util.Random()
    private val mainHandler = Handler(Looper.getMainLooper())
    private val botTick = Runnable { onBotTick() }

    // ---------- Рисование ----------
    private val paint = Paint(Paint.ANTI_ALIAS_FLAG)

    override fun onDraw(canvas: Canvas) {
        super.onDraw(canvas)
        drawBackdrop(canvas, width, height)
        val scale = minOf(width.toFloat() / LW, height.toFloat() / LH)
        val offX = (width - LW * scale) / 2f
        val offY = (height - LH * scale) / 2f
        canvas.save()
        canvas.translate(offX, offY)
        canvas.scale(scale, scale)
        drawLogical(canvas)
        canvas.restore()
    }

    // Фон окна: тёмная шашечная текстура (вместо чёрных полос по бокам).
    private fun drawBackdrop(c: Canvas, w: Int, h: Int) {
        fill(c, Rect(0, 0, w, h), rgb(26, 23, 21))
        val s = 120
        for (y in 0 until h step s) for (x in 0 until w step s)
            if ((x / s + y / s) % 2 == 0) fill(c, Rect(x, y, x + s, y + s), rgb(32, 29, 27))
    }

    private fun drawLogical(c: Canvas) {
        fill(c, Rect(0, 0, LW, LH), rgb(49, 46, 43))
        when (screen) {
            Screen.MODE -> paintMode(c)
            Screen.BOTSETUP -> paintBotSetup(c)
            Screen.EDITOR -> paintEditor(c)
            Screen.GAME -> paintGame(c)
        }
    }

    private fun fill(c: Canvas, r: Rect, color: Int) {
        paint.style = Paint.Style.FILL
        paint.color = color
        c.drawRect(r, paint)
    }

    private fun text(c: Canvas, r: Rect, s: String, size: Float, color: Int,
                     align: Align = Align.CENTER, bold: Boolean = false,
                     face: Typeface = Typeface.DEFAULT) {
        val tp = Paint(Paint.ANTI_ALIAS_FLAG)
        tp.typeface = if (bold) Typeface.create(face, Typeface.BOLD) else face
        tp.textSize = size
        tp.color = color
        val fm = tp.fontMetrics
        val baseline = r.exactCenterY() - (fm.ascent + fm.descent) / 2f
        if (align == Align.CENTER) {
            tp.textAlign = Paint.Align.CENTER
            c.drawText(s, r.exactCenterX(), baseline, tp)
        } else {
            tp.textAlign = Paint.Align.LEFT
            c.drawText(s, r.left.toFloat(), baseline, tp)
        }
    }

    // Скруглённый прямоугольник: заливка и (необязательно) контур.
    private fun roundRect(c: Canvas, r: Rect, fillColor: Int, edge: Int?, radius: Float) {
        val rf = RectF(r)
        paint.style = Paint.Style.FILL
        paint.color = fillColor
        c.drawRoundRect(rf, radius, radius, paint)
        if (edge != null) {
            paint.style = Paint.Style.STROKE
            paint.strokeWidth = 1f
            paint.color = edge
            c.drawRoundRect(rf, radius, radius, paint)
        }
    }

    // Кнопка: тень, объёмная заливка, светлая полоса сверху и подпись.
    private fun button(c: Canvas, r: Rect, label: String, selected: Boolean) {
        val shadow = Rect(r)
        shadow.offset(0, 4)
        roundRect(c, shadow, rgb(16, 14, 12), rgb(16, 14, 12), 14f)
        roundRect(c, r, if (selected) rgb(108, 140, 78) else rgb(88, 82, 76),
                  if (selected) rgb(62, 88, 40) else rgb(54, 50, 46), 14f)
        val light = rectOf(r.left + 10, r.top + 3, r.right - 10, r.top + 7)
        roundRect(c, light, if (selected) rgb(158, 192, 118) else rgb(128, 120, 111), null, 4f)
        text(c, r, label, 20f, Color.WHITE)
    }

    private fun polygon(c: Canvas, pts: List<FloatArray>, fillColor: Int, strokeColor: Int, stroke: Float = 1f) {
        val path = Path()
        path.moveTo(pts[0][0], pts[0][1])
        for (i in 1 until pts.size) path.lineTo(pts[i][0], pts[i][1])
        path.close()
        paint.style = Paint.Style.FILL
        paint.color = fillColor
        c.drawPath(path, paint)
        paint.style = Paint.Style.STROKE
        paint.strokeWidth = stroke
        paint.color = strokeColor
        c.drawPath(path, paint)
    }

    private fun line(c: Canvas, x1: Float, y1: Float, x2: Float, y2: Float, color: Int, width: Float) {
        paint.style = Paint.Style.STROKE
        paint.strokeWidth = width
        paint.color = color
        c.drawLine(x1, y1, x2, y2, paint)
    }

    // Крылья пегаса: два крыла, оба смотрят вверх-вправо, туда же, где грива.
    private fun drawWings(c: Canvas, r: Rect, white: Boolean) {
        val w = r.width().toFloat()
        val h = r.height().toFloat()
        fun pt(fx: Double, fy: Double) = floatArrayOf(r.left + (fx * w).toFloat(), r.top + (fy * h).toFloat())
        val wing = arrayOf(
            doubleArrayOf(0.50, 0.52), doubleArrayOf(0.64, 0.26), doubleArrayOf(0.94, 0.03),
            doubleArrayOf(0.84, 0.22), doubleArrayOf(0.97, 0.25), doubleArrayOf(0.83, 0.40),
            doubleArrayOf(0.91, 0.46), doubleArrayOf(0.70, 0.60), doubleArrayOf(0.56, 0.64))
        val far = wing.map { pt(it[0] - 0.10, it[1] + 0.04) }
        val near = wing.map { pt(it[0], it[1]) }
        polygon(c, far,
                if (white) rgb(206, 200, 186) else rgb(55, 55, 60),
                if (white) rgb(60, 50, 40) else rgb(190, 190, 190))
        polygon(c, near,
                if (white) rgb(246, 244, 236) else rgb(96, 96, 104),
                if (white) rgb(60, 50, 40) else rgb(190, 190, 190))
        val f1 = pt(0.62, 0.44); val f2 = pt(0.84, 0.20)
        val f3 = pt(0.66, 0.50); val f4 = pt(0.90, 0.38)
        line(c, f1[0], f1[1], f2[0], f2[1], if (white) rgb(60, 50, 40) else rgb(190, 190, 190), 1f)
        line(c, f3[0], f3[1], f4[0], f4[1], if (white) rgb(60, 50, 40) else rgb(190, 190, 190), 1f)
    }

    // Золотая корона валькирии над головой коня.
    private fun drawCrown(c: Canvas, r: Rect) {
        val w = r.width().toFloat()
        val h = r.height().toFloat()
        val crown = arrayOf(
            doubleArrayOf(0.34, 0.24), doubleArrayOf(0.34, 0.10), doubleArrayOf(0.45, 0.18),
            doubleArrayOf(0.53, 0.02), doubleArrayOf(0.61, 0.18), doubleArrayOf(0.72, 0.10),
            doubleArrayOf(0.72, 0.24))
        polygon(c, crown.map { floatArrayOf(r.left + (it[0] * w).toFloat(), r.top + (it[1] * h).toFloat()) },
                rgb(232, 186, 60), rgb(110, 70, 10))
    }

    // Голова коня над башней ладьи (кентавр).
    private fun drawCentaurHead(c: Canvas, r: Rect, white: Boolean) {
        val h = r.height()
        val head = rectOf(r.left, r.top - (h * 0.10f).toInt(), r.right, r.top + (h * 0.52f).toInt())
        val size = h * 0.5f
        text(c, head, glyph('n'), size, if (white) rgb(250, 248, 240) else rgb(45, 42, 40))
        text(c, head, glyph('N'), size, if (white) rgb(40, 30, 20) else rgb(190, 185, 175))
    }

    // Золотой крест на голове паладина.
    private fun drawCross(c: Canvas, r: Rect) {
        val w = r.width().toFloat()
        val h = r.height().toFloat()
        val cross = arrayOf(
            doubleArrayOf(0.495, 0.02), doubleArrayOf(0.545, 0.02), doubleArrayOf(0.545, 0.08),
            doubleArrayOf(0.59, 0.08), doubleArrayOf(0.59, 0.13), doubleArrayOf(0.545, 0.13),
            doubleArrayOf(0.545, 0.22), doubleArrayOf(0.495, 0.22), doubleArrayOf(0.495, 0.13),
            doubleArrayOf(0.45, 0.13), doubleArrayOf(0.45, 0.08), doubleArrayOf(0.495, 0.08))
        polygon(c, cross.map { floatArrayOf(r.left + (it[0] * w).toFloat(), r.top + (it[1] * h).toFloat()) },
                rgb(235, 200, 80), rgb(90, 60, 10))
    }

    // Лапки кузнечика по бокам пешки (рисуются под фигурой).
    private fun drawLegs(c: Canvas, r: Rect) {
        val w = r.width().toFloat()
        val h = r.height().toFloat()
        fun pt(fx: Double, fy: Double) = floatArrayOf(r.left + (fx * w).toFloat(), r.top + (fy * h).toFloat())
        val leg = arrayOf(
            doubleArrayOf(0.40, 0.66), doubleArrayOf(0.18, 0.72), doubleArrayOf(0.06, 0.82),
            doubleArrayOf(0.16, 0.92), doubleArrayOf(0.24, 0.90), doubleArrayOf(0.16, 0.84),
            doubleArrayOf(0.28, 0.76), doubleArrayOf(0.44, 0.80))
        polygon(c, leg.map { pt(it[0], it[1]) }, rgb(110, 170, 60), rgb(30, 60, 20))
        polygon(c, leg.map { pt(1.0 - it[0], it[1]) }, rgb(110, 170, 60), rgb(30, 60, 20))
    }

    // Усики кузнечика на голове.
    private fun drawAntennae(c: Canvas, r: Rect) {
        val w = r.width().toFloat()
        val h = r.height().toFloat()
        fun pt(fx: Double, fy: Double) = floatArrayOf(r.left + (fx * w).toFloat(), r.top + (fy * h).toFloat())
        val a1 = pt(0.42, 0.24); val a2 = pt(0.30, 0.04)
        val b1 = pt(0.58, 0.24); val b2 = pt(0.70, 0.04)
        line(c, a1[0], a1[1], a2[0], a2[1], rgb(30, 60, 20), 2f)
        line(c, b1[0], b1[1], b2[0], b2[1], rgb(30, 60, 20), 2f)
    }

    // Красная звёздочка на голове командира отряда.
    private fun drawCommanderStar(c: Canvas, r: Rect) {
        val w = r.width().toFloat()
        val h = r.height().toFloat()
        val cx = r.left + 0.5f * w
        val cy = r.top + 0.22f * h
        val outer = 0.13f * h
        val inner = outer * 0.45f
        val pts = (0 until 10).map { i ->
            val rad = if (i % 2 == 0) outer else inner
            val ang = (-PI / 2 + i * PI / 5).toFloat()
            floatArrayOf(cx + rad * cos(ang), cy + rad * sin(ang))
        }
        polygon(c, pts, rgb(220, 30, 30), rgb(90, 0, 0))
    }

    // Вопросительный знак на голове обратной пешки (вместо звёздочки командира).
    private fun drawQuestionMark(c: Canvas, r: Rect) {
        val w = r.width()
        val h = r.height()
        val cx = r.left + w / 2
        val cy = r.top + (0.22f * h).toInt()
        val size = 0.42f * h
        val half = w / 4
        val shadow = rectOf(cx - half + 1, cy - h / 4 + 1, cx + half + 1, cy + h / 4 + 1)
        val mark = rectOf(cx - half, cy - h / 4, cx + half, cy + h / 4)
        text(c, shadow, "?", size, rgb(20, 20, 60), bold = true)
        text(c, mark, "?", size, rgb(40, 120, 235), bold = true)
    }

    // Узор хамелеона: тёмные пятнышки на теле и небольшой блик.
    private fun drawChameleonSkin(c: Canvas, r: Rect, white: Boolean) {
        val w = r.width().toFloat()
        val h = r.height().toFloat()
        fun dot(fx: Float, fy: Float, rad: Float, color: Int) {
            paint.style = Paint.Style.FILL
            paint.color = color
            c.drawCircle(r.left + fx * w, r.top + fy * h, rad, paint)
        }
        val spot = if (white) rgb(110, 180, 80) else rgb(120, 200, 100)
        dot(0.42f, 0.62f, 3f, spot)
        dot(0.58f, 0.66f, 3f, spot)
        dot(0.50f, 0.46f, 2f, spot)
        dot(0.44f, 0.30f, 2f, if (white) Color.WHITE else rgb(190, 240, 160))  // блик
    }

    // Зелёная аура вокруг хамелеона: два тонких кольца.
    private fun drawAura(c: Canvas, r: Rect) {
        val w = r.width().toFloat()
        val h = r.height().toFloat()
        for ((inset, color) in listOf(0.04f to rgb(150, 235, 120), 0.12f to rgb(90, 200, 70))) {
            paint.style = Paint.Style.STROKE
            paint.strokeWidth = 2f
            paint.color = color
            val dx = inset * w
            val dy = inset * h
            c.drawOval(RectF(r.left + dx, r.top + dy, r.right - dx, r.bottom - dy), paint)
        }
    }

    // Стена: ряды кирпичей (светлые у белых, тёмные у чёрных).
    private fun drawWall(c: Canvas, r: Rect, white: Boolean) {
        val w = r.width().toFloat()
        val h = r.height().toFloat()
        val brick = if (white) rgb(226, 214, 190) else rgb(86, 76, 66)
        val edge = if (white) rgb(196, 182, 156) else rgb(52, 45, 38)
        val x0 = r.left + 0.06f * w
        val x1 = r.left + 0.94f * w
        val y0 = r.top + 0.18f * h
        val y1 = r.top + 0.86f * h
        val rows = 4
        val rowH = (y1 - y0) / rows
        val brickW = (x1 - x0) / 2
        for (row in 0 until rows) {
            val top = y0 + row * rowH
            val bottom = top + rowH
            val shift = if (row % 2 == 0) 0f else brickW / 2  // соседние ряды сдвинуты, как кирпичи
            for (k in -1..1) {
                val bl = maxOf(x0, x0 + shift + k * brickW)
                val br = minOf(x1, x0 + shift + (k + 1) * brickW)
                if (br > bl) {
                    val rc = RectF(bl, top, br, bottom)
                    paint.style = Paint.Style.FILL
                    paint.color = brick
                    c.drawRect(rc, paint)
                    paint.style = Paint.Style.STROKE
                    paint.strokeWidth = 2f
                    paint.color = edge
                    c.drawRect(rc, paint)
                }
            }
        }
    }

    // Фигура без контрастной обводки: мягкая тень и закрашенный символ цвета стороны.
    private fun drawPiece(c: Canvas, r: Rect, p: Char, size: Float) {
        if (p == '.') return
        if (isWall(p)) {
            drawWall(c, r, isWhitePiece(p))
            return
        }
        val white = isWhitePiece(p)
        val upper = p.uppercaseChar()
        val pegasus = upper == 'G'
        val valkyrie = upper == 'V'
        val centaur = upper == 'C'
        val paladin = upper == 'A'
        val grass = upper == 'J'
        val chameleon = upper == 'H'
        val commander = upper == 'M'
        val reversePawn = upper == 'Y'
        val base = when {
            grass || commander || reversePawn -> 'P'
            chameleon -> 'B'
            pegasus || valkyrie || paladin -> 'N'
            centaur -> 'R'
            else -> upper
        }
        val fillGlyph = glyph(base.lowercaseChar())

        if (pegasus) drawWings(c, r, white)
        if (grass) drawLegs(c, r)
        if (chameleon) drawAura(c, r)

        val shadow = Rect(r)
        shadow.offset(1, 2)
        text(c, shadow, fillGlyph, size, rgb(90, 80, 70))
        // Кузнечик - зелёный: светло-зелёный у белых, тёмно-зелёный у чёрных.
        val body = when {
            grass -> if (white) rgb(190, 230, 160) else rgb(40, 85, 35)
            chameleon -> if (white) rgb(205, 240, 170) else rgb(35, 80, 45)
            else -> if (white) rgb(250, 248, 240) else rgb(45, 42, 40)
        }
        text(c, r, fillGlyph, size, body)
        if (valkyrie) drawCrown(c, r)
        if (chameleon) drawChameleonSkin(c, r, white)
        if (commander) drawCommanderStar(c, r)
        if (reversePawn) drawQuestionMark(c, r)
        if (grass) drawAntennae(c, r)
        if (centaur) drawCentaurHead(c, r, white)
        if (paladin) drawCross(c, r)
    }

    private fun drawBadge(c: Canvas, cell: Rect, g: Grade) {
        val rad = 14
        val cx = cell.right - rad - 2
        val cy = cell.top + rad + 2
        paint.style = Paint.Style.FILL
        paint.color = gradeColor(g)
        c.drawCircle(cx.toFloat(), cy.toFloat(), rad.toFloat(), paint)
        paint.style = Paint.Style.STROKE
        paint.strokeWidth = 1f
        paint.color = rgb(25, 25, 25)
        c.drawCircle(cx.toFloat(), cy.toFloat(), rad.toFloat(), paint)
        text(c, rectOf(cx - rad, cy - rad, cx + rad, cy + rad), g.symbol, 15f, Color.WHITE, bold = true)
    }

    private fun paintMode(c: Canvas) {
        val title = rectOf(0, 60, LW, 150)
        text(c, rectOf(4, 64, LW + 4, 154), "ШАХМАТЫ", 56f, rgb(14, 12, 10), bold = true)
        text(c, title, "ШАХМАТЫ", 56f, rgb(240, 217, 181), bold = true)
        // Золотые линии под заголовком и внизу, ряд декоративных фигур.
        fill(c, rectOf(190, 150, 490, 153), rgb(176, 142, 84))
        val row = charArrayOf('N', 'B', 'Q', 'k', 'b', 'n')
        for (i in row.indices) {
            val x = 130 + i * 84
            drawPiece(c, rectOf(x, 620, x + 70, 690), row[i], 56f)
        }
        fill(c, rectOf(190, 712, 490, 715), rgb(176, 142, 84))

        button(c, modeButton(0), "С ботом", false)
        button(c, modeButton(1), "Вдвоём (на одном устройстве)", false)
        button(c, modeButton(2), "Кастомный режим", false)
    }

    private fun paintBotSetup(c: Canvas) {
        text(c, rectOf(0, 40, LW, 110), "Игра с ботом", 56f, rgb(240, 217, 181), bold = true)
        text(c, rectOf(0, 150, LW, 180), "Уровень бота", 22f, rgb(220, 220, 220))
        for (i in 0 until 3) button(c, menuLevelButton(i), LEVEL_NAMES[i], menuLevel == i + 1)
        text(c, rectOf(0, 290, LW, 320), "Ваш цвет", 22f, rgb(220, 220, 220))
        button(c, menuColorButton(0), "Белые", menuWhite)
        button(c, menuColorButton(1), "Чёрные", !menuWhite)
        button(c, menuStartButton(), "Начать игру", true)
        button(c, setupBackButton(), "Назад", false)
    }

    private fun paintEditor(c: Canvas) {
        for (r in 0 until 8) for (col in 0 until 8) {
            val sq = r * 8 + col
            val cell = rectOf(EDIT_X + col * ECELL, EDIT_Y + r * ECELL,
                              EDIT_X + (col + 1) * ECELL, EDIT_Y + (r + 1) * ECELL)
            val light = (r + col) % 2 == 0
            fill(c, cell, if (light) rgb(240, 217, 181) else rgb(181, 136, 99))
            if (editBoard[sq] != '.') drawPiece(c, cell, editBoard[sq], 46f)
        }

        // Палитра: видно 12 строк, остальные - прокруткой пальцем.
        for (v in 0 until PAL_VISIBLE) {
            val i = palScroll + v
            val rc = paletteButton(v)
            fill(c, rc, if (palSel == i) rgb(118, 150, 86) else rgb(80, 76, 72))
            val glyphRc = rectOf(rc.left, rc.top, rc.left + 40, rc.bottom)
            val nameRc = rectOf(rc.left + 42, rc.top, rc.right, rc.bottom)
            if (PALETTE[i] != '.') drawPiece(c, glyphRc, PALETTE[i], 26f)
            else text(c, glyphRc, "×", 20f, Color.WHITE)
            text(c, nameRc, PALETTE_NAMES[i], 15f, Color.WHITE, Align.LEFT)
        }

        button(c, edClearButton(), "Очистить", false)
        button(c, edStdButton(), "Стандарт", false)
        button(c, edTurnButton(), if (editWhite) "Ходят: белые" else "Ходят: чёрные", false)
        button(c, edBackButton(), "Назад", false)
        button(c, edWithBotButton(), "Играть с ботом", true)
        button(c, edWithFriendButton(), "Играть вдвоём", true)

        text(c, rectOf(20, 680, 660, 720), editMsg, 22f, rgb(255, 220, 120), Align.LEFT)
    }

    private fun paintGame(c: Canvas) {
        button(c, backButton(), "В меню", false)
        button(c, newGameButton(), "Новая игра", false)

        for (r in 0 until 8) for (col in 0 until 8) {
            val sq = viewSquare(r, col)
            val cell = rectOf(BOARD_X + col * CELL, BOARD_Y + r * CELL,
                              BOARD_X + (col + 1) * CELL, BOARD_Y + (r + 1) * CELL)
            val light = (r + col) % 2 == 0
            var color = if (light) rgb(240, 217, 181) else rgb(181, 136, 99)
            if (sq == lastFrom || sq == lastTo) color = rgb(246, 246, 105)   // последний ход - жёлтый
            if (hasSel && sq == sel) color = rgb(130, 190, 240)              // выбранная фигура - голубая
            if (sq == checkSq) color = rgb(230, 60, 60)                      // король под шахом - красный
            fill(c, cell, color)

            if (board[sq] != '.') drawPiece(c, cell, board[sq], 62f)

            for (m in selMoves) {
                if (m.to != sq) continue
                paint.style = Paint.Style.FILL
                paint.color = rgb(90, 110, 70)
                c.drawCircle(cell.exactCenterX(), cell.exactCenterY(), 12f, paint)
            }
        }

        if (promoPending) {
            fill(c, rectOf(BOARD_X + 2 * CELL - 6, BOARD_Y + 3 * CELL - 6,
                           BOARD_X + 6 * CELL + 6, BOARD_Y + 4 * CELL + 6), rgb(40, 40, 40))
            for (i in 0 until minOf(4, promoMoves.size)) {
                val rc = promoRect(i)
                fill(c, rc, rgb(235, 230, 220))
                var ch = promoMoves[i].promo
                if (!whiteToMove) ch = ch.lowercaseChar()
                drawPiece(c, rc, ch, 62f)
            }
        }

        if (lastGrade != Grade.NONE && lastTo >= 0) {
            for (r in 0 until 8) for (col in 0 until 8) {
                if (viewSquare(r, col) != lastTo) continue
                drawBadge(c, rectOf(BOARD_X + col * CELL, BOARD_Y + r * CELL,
                                    BOARD_X + (col + 1) * CELL, BOARD_Y + (r + 1) * CELL), lastGrade)
            }
        }

        text(c, rectOf(20, BOARD_Y + 8 * CELL + 6, LW - 20, BOARD_Y + 8 * CELL + 36), status, 24f,
             Color.WHITE, Align.LEFT)
        text(c, rectOf(20, BOARD_Y + 8 * CELL + 38, LW - 20, BOARD_Y + 8 * CELL + 64), reviewText, 22f,
             rgb(230, 220, 170), Align.LEFT)

        // Столы взятых фигур: слева - что взяли белые, справа - что взяли чёрные.
        val diff = sumValue(capturedByWhite) - sumValue(capturedByBlack)  // >0 - перевес белых
        val leftBal = if (diff > 0) "Перевес: +${pawnsText(diff)}" else ""
        val rightBal = if (diff < 0) "Перевес: +${pawnsText(diff)}" else ""
        drawCapturedPanel(c, capturedWhitePanel(), "Взято белыми", capturedByWhite, leftBal)
        drawCapturedPanel(c, capturedBlackPanel(), "Взято чёрными", capturedByBlack, rightBal)
    }

    private fun sumValue(pieces: List<Char>): Int = pieces.sumOf { pieceValue(it.uppercaseChar()) }

    // Перевес в пешках: 1,5 и т.п. (считаем в десятых долях пешки).
    private fun pawnsText(value: Int): String {
        val t = abs(value) / 10
        return "${t / 10},${t % 10}"
    }

    private fun drawCapturedPanel(c: Canvas, rc: Rect, title: String, pieces: List<Char>, balance: String) {
        roundRect(c, rc, rgb(44, 40, 36), rgb(96, 80, 56), 18f)
        text(c, rectOf(rc.left + 14, rc.top + 8, rc.right - 14, rc.top + 36), title, 20f,
             rgb(240, 217, 181), Align.LEFT, bold = true)
        if (pieces.isEmpty()) {
            text(c, rectOf(rc.left + 14, rc.top + 40, rc.right - 14, rc.top + 70), "пока пусто", 18f,
                 rgb(150, 140, 125), Align.LEFT)
        }
        val cell = 44
        val cols = maxOf(1, (rc.width() - 20) / cell)
        val sorted = pieces.sortedByDescending { victimValue(it) }  // сильные фигуры - первыми
        for ((i, p) in sorted.withIndex()) {
            val x = rc.left + 10 + (i % cols) * cell
            val y = rc.top + 40 + (i / cols) * cell
            if (y + cell > rc.bottom - 30) break
            drawPiece(c, rectOf(x, y, x + cell, y + cell), p, 36f)
        }
        if (balance.isNotEmpty()) {
            text(c, rectOf(rc.left + 14, rc.bottom - 34, rc.right - 14, rc.bottom - 8), balance, 20f,
                 rgb(230, 220, 170), Align.LEFT, bold = true)
        }
    }

    // ---------- Логика партии ----------

    // Индекс клетки доски, которая стоит на экранной позиции (r, c).
    private fun viewSquare(r: Int, c: Int): Int =
        if (vsBot && !playerWhite) (7 - r) * 8 + (7 - c) else r * 8 + c

    private fun canHumanMove() = !gameOver && (!vsBot || whiteToMove == playerWhite)
    private fun humanSide() = if (vsBot) playerWhite else whiteToMove

    private fun updateStatus() {
        checkSq = if (isInCheck(board, whiteToMove)) findKing(board, whiteToMove) else -1
        val legal = legalMoves(board, whiteToMove)
        if (legal.isEmpty()) {
            gameOver = true
            status = when {
                checkSq < 0 -> "Пат! Ничья."
                !vsBot -> if (whiteToMove) "Мат! Победили чёрные." else "Мат! Победили белые."
                else -> if (whiteToMove == playerWhite) "Мат! Бот победил." else "Мат! Вы победили!"
            }
            return
        }

        // Троекратное повторение позиции (с тем же ходящим) - ничья.
        history.add(board.copyOf() to whiteToMove)
        val repeats = history.count { it.second == whiteToMove && it.first.contentEquals(board) }
        if (repeats >= 3) {
            gameOver = true
            status = "Ничья: троекратное повторение позиции."
            return
        }

        // Недостаточно материала для мата: только короли и не больше одной лёгкой фигуры.
        var minors = 0
        var onlyMinors = true
        for (p in board) {
            if (p == '.') continue
            val t = p.uppercaseChar()
            if (t == 'K') continue
            if (t == 'N' || t == 'B') minors++ else onlyMinors = false
        }
        if (onlyMinors && minors <= 1) {
            gameOver = true
            status = "Ничья: недостаточно фигур для мата."
            return
        }

        status = when {
            !vsBot -> "${if (whiteToMove) "Ход белых" else "Ход чёрных"}${if (checkSq >= 0) ". Шах!" else "."}"
            whiteToMove != playerWhite -> "Бот думает..."
            checkSq >= 0 -> "Ваш ход. Шах!"
            else -> "Ваш ход."
        }
    }

    private fun cancelBot() = mainHandler.removeCallbacks(botTick)

    private fun scheduleBot(delay: Long) {
        cancelBot()
        mainHandler.postDelayed(botTick, delay)
    }

    private fun resetGame() {
        cancelBot()
        board = startPosition.copyOf()
        startStandard = startPosition.contentEquals(startBoard())
        lastGrade = Grade.NONE
        reviewText = ""
        ply = 0
        reviewId++  // результаты оценок прошлой партии больше не применяются
        promoPending = false
        promoMoves = emptyList()
        whiteToMove = startWhite
        lastFrom = -1
        lastTo = -1
        hasSel = false
        selMoves = emptyList()
        gameOver = false
        history.clear()
        capturedByWhite.clear()
        capturedByBlack.clear()
        updateStatus()
        if (vsBot && !gameOver && whiteToMove != playerWhite) scheduleBot(BOT_DELAY_MS)
        invalidate()
    }

    private fun startGame() {
        level = menuLevel
        playerWhite = menuWhite
        screen = Screen.GAME
        resetGame()
    }

    // Проверка кастомной позиции перед стартом.
    private fun validateEditPosition(): Boolean {
        if (editBoard.all { it == '.' }) {
            editMsg = "Поставьте хотя бы одну фигуру."
            return false
        }
        if (findKing(editBoard, true) < 0) {
            editMsg = "Поставьте белого короля или паладина - без королевской фигуры начать нельзя."
            return false
        }
        if (findKing(editBoard, false) < 0) {
            editMsg = "Поставьте чёрного короля или паладина - без королевской фигуры начать нельзя."
            return false
        }
        if (isInCheck(editBoard, !editWhite)) {
            editMsg = "Король противника уже под шахом - такая позиция невозможна."
            return false
        }
        return true
    }

    // Постановка фигуры из палитры на клетку редактора.
    private fun placeOnEditor(sq: Int) {
        val p = PALETTE[palSel]
        editMsg = ""
        if ((p == 'P' || p == 'p' || p == 'J' || p == 'j') && (sq / 8 == 0 || sq / 8 == 7)) {
            editMsg = "Пешки нельзя ставить на первую и последнюю горизонталь."
            return
        }
        // Королевская фигура одна на сторону: король или паладин (паладин заменяет короля).
        if (p == 'K' || p == 'k' || p == 'A' || p == 'a') {
            val royal = findKing(editBoard, isWhitePiece(p))
            if (royal >= 0 && royal != sq) {
                editMsg = "У этой стороны уже есть король или паладин - больше одной такой фигуры нельзя."
                return
            }
        }
        editBoard[sq] = p
    }

    // Оценка хода в фоне. Пока она считается, интерфейс не зависает.
    private fun recordMove(b: Board, white: Boolean, m: Move) {
        // Запоминаем взятую фигуру для столов взятых фигур.
        if (b[m.to] != '.') (if (white) capturedByWhite else capturedByBlack).add(b[m.to])
        val prefix = (if (white) "Ход белых " else "Ход чёрных ") + moveText(m)
        val id = ++reviewId
        val thisPly = ply++
        reviewPrefix = prefix
        reviewText = "$prefix: анализ..."
        lastGrade = Grade.NONE

        if (startStandard && thisPly <= 1 && isBookMove(m)) {  // учебный ход из книги дебютов
            lastGrade = Grade.BOOK
            reviewText = "$prefix: ${Grade.BOOK.title}"
            return
        }

        val copy = b.copyOf()
        Thread {
            val g = reviewMove(copy, white, m)
            mainHandler.post {
                // Применяем, только если это оценка последнего хода.
                if (id == reviewId) {
                    lastGrade = g
                    reviewText = "$prefix: ${g.title}"
                    invalidate()
                }
            }
        }.start()
    }

    private fun playHumanMove(m: Move) {
        recordMove(board, whiteToMove, m)
        board = applyMove(board, m)
        lastFrom = m.from
        lastTo = m.to
        hasSel = false
        selMoves = emptyList()
        whiteToMove = !whiteToMove
        updateStatus()
        if (vsBot && !gameOver) scheduleBot(BOT_DELAY_MS)
        invalidate()
    }

    // Клик по клетке доски на игровом экране (sq - индекс клетки в массиве доски).
    private fun onBoardClick(sq: Int) {
        if (!canHumanMove()) return
        val side = humanSide()

        if (hasSel) {
            val matches = selMoves.filter { it.to == sq }
            if (matches.size == 1) {
                playHumanMove(matches[0])
                return
            }
            if (matches.size > 1) {  // превращение - игрок выбирает фигуру
                promoPending = true
                promoMoves = matches
                return
            }
        }

        if (board[sq] != '.' && isWhitePiece(board[sq]) == side) {
            sel = sq
            hasSel = true
            selMoves = legalMoves(board, side).filter { it.from == sq }
        } else {
            hasSel = false
            selMoves = emptyList()
        }
    }

    private fun onBotTick() {
        if (screen == Screen.GAME && vsBot && !gameOver && whiteToMove != playerWhite) {
            invalidate()
            mainHandler.post { doBotMove() }
        }
    }

    private fun doBotMove() {
        if (screen != Screen.GAME || !vsBot || gameOver || whiteToMove == playerWhite) return
        val m = botMove(board, whiteToMove, level, rnd)
        recordMove(board, whiteToMove, m)
        board = applyMove(board, m)
        lastFrom = m.from
        lastTo = m.to
        whiteToMove = !whiteToMove
        updateStatus()
        invalidate()
    }

    // ---------- Нажатия ----------

    override fun onTouchEvent(event: MotionEvent): Boolean {
        val scale = minOf(width.toFloat() / LW, height.toFloat() / LH)
        val offX = (width - LW * scale) / 2f
        val offY = (height - LH * scale) / 2f
        val lx = (event.x - offX) / scale
        val ly = (event.y - offY) / scale
        when (event.actionMasked) {
            MotionEvent.ACTION_DOWN -> {
                lastTouchLy = ly
                palDrag = 0f
                palTouch = screen == Screen.EDITOR && lx >= 504 && lx < 668 &&
                           ly >= PAL_TOP && ly < PAL_TOP + PAL_VISIBLE * PAL_ROW
                val x = lx.toInt()
                val y = ly.toInt()
                if (x < 0 || y < 0 || x >= LW || y >= LH) return true  // клик по фону
                handleClick(x, y)
                invalidate()
            }
            MotionEvent.ACTION_MOVE -> {
                if (palTouch) scrollPalette(ly - lastTouchLy)  // палец вверх - список уходит вверх
                lastTouchLy = ly
            }
            MotionEvent.ACTION_UP, MotionEvent.ACTION_CANCEL -> palTouch = false
        }
        return true
    }

    // Прокрутка палитры: каждые 40 логических пикселей сдвигают список на одну строку.
    private fun scrollPalette(dy: Float) {
        val maxScroll = PALETTE.size - PAL_VISIBLE
        palDrag += dy
        while (palDrag >= PAL_ROW) {
            if (palScroll < maxScroll) palScroll++
            palDrag -= PAL_ROW
        }
        while (palDrag <= -PAL_ROW) {
            if (palScroll > 0) palScroll--
            palDrag += PAL_ROW
        }
        invalidate()
    }

    private fun handleClick(x: Int, y: Int) {
        when (screen) {
            Screen.MODE -> clickMode(x, y)
            Screen.BOTSETUP -> clickBotSetup(x, y)
            Screen.EDITOR -> clickEditor(x, y)
            Screen.GAME -> clickGame(x, y)
        }
    }

    private fun clickMode(x: Int, y: Int) {
        if (modeButton(0).contains(x, y)) {  // с ботом
            vsBot = true
            startPosition = startBoard()
            startWhite = true
            screen = Screen.BOTSETUP
        } else if (modeButton(1).contains(x, y)) {  // вдвоём
            vsBot = false
            startPosition = startBoard()
            startWhite = true
            startGame()
        } else if (modeButton(2).contains(x, y)) {  // кастомный режим
            screen = Screen.EDITOR
        }
    }

    private fun clickBotSetup(x: Int, y: Int) {
        for (i in 0 until 3) if (menuLevelButton(i).contains(x, y)) menuLevel = i + 1
        for (i in 0 until 2) if (menuColorButton(i).contains(x, y)) menuWhite = (i == 0)
        if (menuStartButton().contains(x, y)) startGame()
        if (setupBackButton().contains(x, y)) screen = Screen.MODE
    }

    private fun clickEditor(x: Int, y: Int) {
        for (v in 0 until PAL_VISIBLE) if (paletteButton(v).contains(x, y)) palSel = palScroll + v

        when {
            edClearButton().contains(x, y) -> { editBoard = emptyBoard(); editMsg = "" }
            edStdButton().contains(x, y) -> { editBoard = startBoard(); editMsg = "" }
            edTurnButton().contains(x, y) -> editWhite = !editWhite
            edBackButton().contains(x, y) -> screen = Screen.MODE
            edWithBotButton().contains(x, y) -> if (validateEditPosition()) {
                vsBot = true
                startPosition = editBoard.copyOf()
                startWhite = editWhite
                screen = Screen.BOTSETUP
            }
            edWithFriendButton().contains(x, y) -> if (validateEditPosition()) {
                vsBot = false
                startPosition = editBoard.copyOf()
                startWhite = editWhite
                startGame()
            }
        }

        if (x >= EDIT_X && y >= EDIT_Y && x < EDIT_X + 8 * ECELL && y < EDIT_Y + 8 * ECELL) {
            val col = (x - EDIT_X) / ECELL
            val row = (y - EDIT_Y) / ECELL
            placeOnEditor(row * 8 + col)
        }
    }

    private fun clickGame(x: Int, y: Int) {
        if (promoPending) {  // клик в окне выбора фигуры (или мимо - отмена)
            promoPending = false
            for (i in 0 until minOf(4, promoMoves.size)) {
                if (promoRect(i).contains(x, y)) {
                    val chosen = promoMoves[i]
                    promoMoves = emptyList()
                    playHumanMove(chosen)
                    return
                }
            }
            promoMoves = emptyList()
            return
        }
        when {
            backButton().contains(x, y) -> {
                cancelBot()
                screen = Screen.MODE
            }
            newGameButton().contains(x, y) -> resetGame()
            x >= BOARD_X && y >= BOARD_Y && x < BOARD_X + 8 * CELL && y < BOARD_Y + 8 * CELL -> {
                val col = (x - BOARD_X) / CELL
                val row = (y - BOARD_Y) / CELL
                onBoardClick(viewSquare(row, col))
            }
        }
    }

    override fun onDetachedFromWindow() {
        cancelBot()
        super.onDetachedFromWindow()
    }
}
