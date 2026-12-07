package com.gimranmul.chess

import android.content.Context
import android.graphics.Bitmap
import android.graphics.Canvas
import android.graphics.Color
import android.graphics.LinearGradient
import android.graphics.Shader
import android.graphics.Paint
import android.graphics.Path
import android.graphics.Rect
import android.graphics.RectF
import android.graphics.Typeface
import android.os.Handler
import android.os.Looper
import android.text.InputType
import android.view.KeyEvent
import android.view.MotionEvent
import android.view.View
import android.view.inputmethod.BaseInputConnection
import android.view.inputmethod.EditorInfo
import android.view.inputmethod.InputConnection
import android.view.inputmethod.InputMethodManager
import org.json.JSONArray
import org.json.JSONObject
import com.gimranmul.chess.Net.str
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
private const val POLL_MS = 1500L      // опрос сервера: ожидание, живая комната, партия
private const val CHAT_ROWS = 7        // сколько сообщений видно в чате
private const val CHAT_ROW_H = 66      // высота строки чата
private const val CHAT_TOP = 110       // верх списка чата
private const val CHAT_MAX_LEN = 200   // длина сообщения в чате
private val CHAT_EMOJI = arrayOf("❤️", "👍", "😭", "😎", "🤣")

private enum class Screen { MODE, BOTSETUP, EDITOR, GAME, SETTINGS, AUTH, WAIT, ROOMS, ROOMSETUP, CHAT }
private enum class Align { LEFT, CENTER, RIGHT }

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
private fun modeButton(i: Int) = rectOf(140, 190 + i * 76, 540, 246 + i * 76)  // 0 бот, 1 вдвоём, 2 кастом, 3 онлайн, 4 настройки
private fun menuLevelButton(i: Int): Rect { val x = 40 + i * 210; return rectOf(x, 190, x + 190, 250) }
private fun menuColorButton(i: Int): Rect { val x = 40 + i * 310; return rectOf(x, 330, x + 290, 390) }
private fun menuStartButton() = rectOf(190, 450, 490, 520)
private fun setupBackButton() = rectOf(190, 560, 490, 600)
private fun settingsLangButton() = rectOf(140, 260, 540, 320)
private fun settingsBackButton() = rectOf(140, 350, 540, 410)
private fun backButton() = rectOf(20, 15, 180, 55)
private fun newGameButton() = rectOf(480, 15, 660, 55)
private fun surrenderButton() = rectOf(330, 15, 470, 55)
private fun chatButton() = rectOf(560, 15, 660, 55)
private fun paletteButton(v: Int) = rectOf(504, PAL_TOP + v * PAL_ROW, 668, PAL_TOP + v * PAL_ROW + 37)
private fun edClearButton() = rectOf(20, 580, 160, 616)
private fun edStdButton() = rectOf(175, 580, 315, 616)
private fun edTurnButton() = rectOf(330, 580, 500, 616)
private fun edBackButton() = rectOf(510, 580, 660, 616)
private fun edWithBotButton() = rectOf(20, 626, 330, 662)
private fun edWithFriendButton() = rectOf(350, 626, 660, 662)
private fun edReadyButton() = rectOf(20, 626, 660, 662)  // живая комната: "Готово" вместо игры
private fun promoRect(i: Int) = rectOf(BOARD_X + (2 + i) * CELL, BOARD_Y + 3 * CELL,
                                       BOARD_X + (3 + i) * CELL, BOARD_Y + 4 * CELL)
private fun capturedWhitePanel() = rectOf(20, 780, 335, 980)
private fun capturedBlackPanel() = rectOf(345, 780, 660, 980)

// Онлайн: авторизация, комнаты, ожидание, подтверждения, чат, админ-панель.
private fun authNickRect() = rectOf(190, 240, 490, 290)
private fun authPassRect() = rectOf(190, 330, 490, 380)
private fun authToggleButton() = rectOf(190, 400, 490, 450)
private fun authSubmitButton() = rectOf(190, 470, 490, 530)
private fun authBackButton() = rectOf(190, 550, 490, 600)
private fun waitCancelButton() = rectOf(190, 420, 490, 480)
private fun roomRowButton(i: Int) = rectOf(60, 120 + i * 70, 620, 180 + i * 70)
private fun roomsNewButton() = rectOf(60, 545, 340, 600)
private fun roomsRefreshButton() = rectOf(360, 545, 620, 600)
private fun roomsResumeButton() = rectOf(60, 610, 340, 650)
private fun roomsLogoutButton() = rectOf(360, 610, 620, 650)
private fun roomSetupKindButton() = rectOf(140, 190, 540, 250)
private fun roomSetupModeButton() = rectOf(140, 290, 540, 350)
private fun roomSetupColorButton(casual: Boolean) = if (casual) rectOf(140, 290, 540, 350) else rectOf(140, 410, 540, 470)
private fun roomSetupNextButton(casual: Boolean) = if (casual) rectOf(190, 380, 490, 440) else rectOf(190, 500, 490, 560)
private fun chatRowRect(v: Int) = rectOf(20, CHAT_TOP + v * CHAT_ROW_H, 660, CHAT_TOP + (v + 1) * CHAT_ROW_H - 4)
private fun chatInputRect() = rectOf(20, 592, 500, 642)
private fun chatSendButton() = rectOf(510, 592, 660, 642)
private fun chatPickerRect(x: Int, y: Int): Rect {
    val px = (x - 150).coerceIn(10, LW - 310)
    var py = y - 66
    if (py < 100) py = y + 10
    return rectOf(px, py, px + 300, py + 52)
}
private fun chatEmojiRect(p: Rect, i: Int) = rectOf(p.left + 6 + i * 58, p.top + 4, p.left + 6 + i * 58 + 54, p.bottom - 4)
private fun confirmBox() = rectOf(60, 250, 620, 430)
private fun confirmYesButton() = rectOf(150, 340, 320, 395)
private fun confirmNoButton() = rectOf(360, 340, 530, 395)
private fun adminButton() = rectOf(560, LH - 40, 670, LH - 8)
private fun adminPanel() = rectOf(30, 110, 650, 700)
private fun adminNickField() = rectOf(60, 200, 620, 246)
private fun adminBanButton() = rectOf(60, 262, 320, 308)
private fun adminUnbanButton() = rectOf(360, 262, 620, 308)
private fun adminPieceButton() = rectOf(60, 200, 300, 246)
private fun adminColorButton() = rectOf(320, 200, 470, 246)
private fun adminSqField() = rectOf(490, 200, 620, 246)
private fun adminPlaceButton() = rectOf(60, 262, 320, 308)
private fun adminRemoveButton() = rectOf(360, 262, 620, 308)
private fun adminSkipButton() = rectOf(60, 364, 320, 410)
private fun adminControlButton() = rectOf(360, 364, 620, 410)
private fun adminResultButton() = rectOf(60, 466, 400, 512)
private fun adminEndButton() = rectOf(420, 466, 620, 512)

private val ADMIN_PIECES = "KQRBNPAVCMJHGYW"
// Названия выдаваемых фигур (по порядку ADMIN_PIECES), переводятся через I18n.
private val ADMIN_PIECE_NAMES = arrayOf("Король", "Ферзь", "Ладья", "Слон", "Конь", "Пешка", "Паладин",
                                        "Валькирия", "Кентавр", "Командир", "Кузнечик", "Хамелеон",
                                        "Пегас", "Обратная пешка", "Стена")
private val ADMIN_RESULTS = arrayOf("draw", "white", "black")
private val ADMIN_RESULT_NAMES = arrayOf("Итог: ничья", "Итог: победа белых", "Итог: победа чёрных")

class ChessView(context: Context) : View(context) {

    private val appCtx = context.applicationContext

    // ---------- Состояние ----------
    private var screen = Screen.MODE

    private var menuLevel = 2          // 1, 2 или 3
    private var menuWhite = true       // играть белыми

    private var vsBot = true           // true - с ботом, false - вдвоём
    private var level = 2              // уровень бота в этой партии
    private var playerWhite = true     // цвет игрока против бота (и онлайн)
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
    private var reviewSide = ""              // "Ход белых" / "Ход чёрных" (пусто - оценки нет)
    private var reviewMoveText = ""
    private var reviewTitle: String? = null  // null - ещё анализ
    private var ply = 0
    private var startStandard = true
    private var promoPending = false
    private var promoMoves: List<Move> = emptyList()
    private var reviewId = 0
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
    private var downLx = 0f
    private var downLy = 0f
    private var touchMoved = false
    private var editMsg = ""

    // Онлайн.
    private var online = false         // текущая партия идёт через сервер
    private var gameId = ""
    private var control = false        // режим контроля (сервер)
    private var moveCount = 0          // сколько ходов сервера уже применено
    private var onlineMsg = ""
    private var confirmKind = 0        // окно подтверждения: 0 - нет, 1 - выход в меню, 2 - сдача
    private var resumeGameId = ""
    private var waitRoomId = ""
    private val rooms = ArrayList<RoomInfo>()
    private var roomScroll = 0
    private var roomCasual = true
    private var roomEach = false
    private var roomWhite = true

    // Вход.
    private var authNick = ""
    private var authPass = ""
    private var authField = 0          // 0 - ник, 1 - пароль
    private var authRegister = false
    private var authMsg = ""

    // Живая комната (расстановка).
    private var live = false
    private var liveId = ""
    private var liveSide = "creator"
    private var liveCreator = ""
    private var liveJoiner = ""
    private var liveVersion = -1
    private var liveReadyCreator = false
    private var liveReadyJoiner = false
    // Ошибка проверки доски при "Готово": сервер сбрасывает готовность у обоих, а сообщение должно остаться видимым.
    private var liveError = ""
    private var editEach = false       // каждый ставит свою половину
    private var editZoneWhite = true   // чья половина доски у этого игрока

    // Чат.
    private val chat = ArrayList<ChatMsg>()
    private var chatKey = ""
    private var chatSeen = 0L
    private var chatUnread = 0
    private var chatInput = ""
    private var chatMsg = ""
    private var chatBackScreen = Screen.GAME
    private var chatOffset = 0         // сколько последних сообщений пролистано вверх
    private var chatDrag = 0f
    private var pressRow = -1          // строка чата, на которой начали касание
    private var pickId = -1L           // сообщение, для которого открыта панель реакций
    private var pickX = 0
    private var pickY = 0

    // Админ-панель.
    private var adminOpen = false
    private var adminField = 0         // 0 - ник для бана, 1 - клетка для фигуры
    private var adminNick = ""
    private var adminSq = ""
    private var adminPiece = 0
    private var adminWhite = true
    private var adminResult = 0
    private var adminMsg = ""
    private var adminBans: List<String> = emptyList()

    private val rnd = java.util.Random()
    private val mainHandler = Handler(Looper.getMainLooper())
    private val botTick = Runnable { onBotTick() }
    private val longPress = Runnable { openReactionPicker() }
    private val pollTick: Runnable = Runnable {
        pollOnline()
        if (needsPolling()) mainHandler.postDelayed(pollTick, POLL_MS)
    }
    private var pollCount = 0
    private var pollBusy = false

    // Кэш отрисовки фигур: готовые картинки по виду фигуры и размеру клетки.
    private val pieceCache = HashMap<String, Bitmap>()

    // ---------- Данные онлайна ----------
    private class RoomInfo(val id: String, val creator: String, val kind: String, val color: String,
                           val mode: String, val joiner: String)
    private class ChatMsg(val id: Long, val nick: String, val text: String, val react: Array<MutableList<String>>)
    private class OnlineView(val board: Board, val start: Board, val startWhite: Boolean, val whiteToMove: Boolean,
                             val over: Boolean, val lastFrom: Int, val lastTo: Int, val checkSq: Int,
                             val you: String, val winner: String, val reason: String, val moves: List<String>,
                             val control: Boolean)

    // ---------- Рисование ----------
    private val paint = Paint(Paint.ANTI_ALIAS_FLAG)

    init {
        I18n.load(context)
        Net.load(context)
        isFocusable = true
        isFocusableInTouchMode = true
        if (Net.token.isNotEmpty()) refreshAdmin()
    }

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
            Screen.SETTINGS -> paintSettings(c)
            Screen.AUTH -> paintAuth(c)
            Screen.WAIT -> paintWait(c)
            Screen.ROOMS -> paintRooms(c)
            Screen.ROOMSETUP -> paintRoomSetup(c)
            Screen.CHAT -> paintChat(c)
        }
        if (Net.isAdmin && screen != Screen.AUTH) drawAdminButton(c)
        if (adminOpen) drawAdminPanel(c)
        if (confirmKind != 0) drawConfirm(c)
    }

    private fun fill(c: Canvas, r: Rect, color: Int) {
        paint.style = Paint.Style.FILL
        paint.color = color
        c.drawRect(r, paint)
    }

    // Текст переводится на текущий язык (I18n.t); размер и выравнивание задаёт вызывающий код.
    private fun text(c: Canvas, r: Rect, raw: String, size: Float, color: Int,
                     align: Align = Align.CENTER, bold: Boolean = false,
                     face: Typeface = Typeface.DEFAULT) {
        val s = I18n.t(raw)
        val tp = Paint(Paint.ANTI_ALIAS_FLAG)
        tp.typeface = if (bold) Typeface.create(face, Typeface.BOLD) else face
        tp.textSize = size
        tp.color = color
        val fm = tp.fontMetrics
        val baseline = r.exactCenterY() - (fm.ascent + fm.descent) / 2f
        when (align) {
            Align.CENTER -> {
                tp.textAlign = Paint.Align.CENTER
                c.drawText(s, r.exactCenterX(), baseline, tp)
            }
            Align.LEFT -> {
                tp.textAlign = Paint.Align.LEFT
                c.drawText(s, r.left.toFloat(), baseline, tp)
            }
            Align.RIGHT -> {
                tp.textAlign = Paint.Align.RIGHT
                c.drawText(s, r.right.toFloat(), baseline, tp)
            }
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
        text(c, r, label, fitSize(label, 20f, r.width() - 24f), Color.WHITE)
    }

    // Размер подписи: уменьшаем, если длинная строка не влезает в кнопку.
    private fun fitSize(label: String, max: Float, width: Float): Float {
        val p = Paint(Paint.ANTI_ALIAS_FLAG)
        p.textSize = max
        val w = p.measureText(I18n.t(label))
        return if (w <= width || w <= 0f) max else max * width / w
    }

    // Подпись выбранной фигуры в админке: "Фигура: Ферзь (Q)".
    private fun adminPieceLabel(): String =
        I18n.t("Фигура: ") + I18n.t(ADMIN_PIECE_NAMES[adminPiece]) + " (" + ADMIN_PIECES[adminPiece] + ")"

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

    // ---------------- Векторные фигуры (те же, что в версии для Windows) ----------------
    // Каждая фигура рисуется в условном квадрате 100x100: тень на полу, контур, заливка с градиентом
    // (блик слева, тень справа) и мелкие детали. Особые фигуры имеют свой цвет (валькирия красная,
    // пегас жёлтый, кентавр голубой, паладин фиолетовый), а сторону показывает деталь: корона, крылья, крест.

    private fun argb(r: Int, g: Int, b: Int, a: Int = 255): Int = Color.argb(a, r, g, b)

    // pct > 0 - осветлить к белому, pct < 0 - затемнить к чёрному.
    private fun shade(c: Int, pct: Int): Int {
        fun f(v: Int): Int = if (pct > 0) v + (255 - v) * pct / 100 else v + v * pct / 100
        return Color.argb(Color.alpha(c), f(Color.red(c)), f(Color.green(c)), f(Color.blue(c)))
    }

    private fun newPath(s: MutableList<Path>): Path {
        val p = Path()
        s.add(p)
        return p
    }

    private fun addEllipse(s: MutableList<Path>, x: Float, y: Float, w: Float, h: Float) {
        newPath(s).addOval(RectF(x, y, x + w, y + h), Path.Direction.CW)
    }

    private fun addPolyF(s: MutableList<Path>, xy: FloatArray) {
        val p = newPath(s)
        p.moveTo(xy[0], xy[1])
        var i = 2
        while (i + 1 < xy.size) {
            p.lineTo(xy[i], xy[i + 1])
            i += 2
        }
        p.close()
    }

    private fun addPoly(s: MutableList<Path>, vararg xy: Int) {
        addPolyF(s, FloatArray(xy.size) { xy[it].toFloat() })
    }

    private fun addRoundRect(s: MutableList<Path>, x: Float, y: Float, w: Float, h: Float, r: Float) {
        newPath(s).addRoundRect(RectF(x, y, x + w, y + h), r, r, Path.Direction.CW)
    }

    // Колоколообразное тело: сверху шириной 2*top, снизу 2*bot, на высоте y0..y1.
    private fun addBell(s: MutableList<Path>, y0: Float, y1: Float, top: Float, bot: Float, bulge: Float) {
        val p = newPath(s)
        val yc = y0 + (y1 - y0) * 0.55f
        val y2 = yc + (y1 - yc) * 0.35f
        p.moveTo(50 - top, y0)
        p.cubicTo(50 - top, yc, 50 - bot + bulge, y2, 50 - bot, y1)
        p.lineTo(50 + bot, y1)
        p.cubicTo(50 + bot - bulge, y2, 50 + top, yc, 50 + top, y0)
        p.close()
    }

    private fun addBase(s: MutableList<Path>) {
        addRoundRect(s, 21f, 80f, 58f, 12f, 4f)
        addRoundRect(s, 26f, 74f, 48f, 9f, 3f)
    }

    // Контур (двойной толщины, половина скрыта заливкой), диагональный градиент и
    // «цилиндрическое» освещение: блик слева, тень справа.
    private fun paintShape(c: Canvas, shapes: List<Path>, base: Int, edge: Int, pw: Float, white: Boolean) {
        if (shapes.isEmpty()) return
        val pen = Paint(Paint.ANTI_ALIAS_FLAG)
        pen.style = Paint.Style.STROKE
        pen.strokeWidth = pw * 2
        pen.strokeJoin = Paint.Join.ROUND
        pen.color = edge
        val all = RectF()
        val b = RectF()
        var first = true
        for (p in shapes) {
            c.drawPath(p, pen)
            p.computeBounds(b, true)
            if (first) { all.set(b); first = false } else all.union(b)
        }
        val fillPaint = Paint(Paint.ANTI_ALIAS_FLAG)
        fillPaint.style = Paint.Style.FILL
        fillPaint.shader = LinearGradient(all.left, all.top, all.right, all.bottom,
            shade(base, if (white) 14 else 40), shade(base, if (white) -20 else -32), Shader.TileMode.CLAMP)
        val lightPaint = Paint(Paint.ANTI_ALIAS_FLAG)
        lightPaint.style = Paint.Style.FILL
        lightPaint.shader = LinearGradient(all.left, 0f, all.right, 0f,
            intArrayOf(argb(0, 0, 0, 40), argb(255, 255, 255, if (white) 120 else 80), argb(255, 255, 255, 0),
                       argb(0, 0, 0, 0), argb(0, 0, 0, 70)),
            floatArrayOf(0f, 0.26f, 0.48f, 0.62f, 1f), Shader.TileMode.CLAMP)
        for (p in shapes) {
            c.drawPath(p, fillPaint)
            c.save()
            c.clipPath(p)
            c.drawRect(all.left - 2, all.top - 2, all.right + 2, all.bottom + 2, lightPaint)
            c.restore()
        }
    }

    private fun vLine(c: Canvas, color: Int, w: Float, x1: Float, y1: Float, x2: Float, y2: Float) {
        val p = Paint(Paint.ANTI_ALIAS_FLAG)
        p.style = Paint.Style.STROKE
        p.strokeWidth = w
        p.color = color
        p.strokeCap = Paint.Cap.ROUND
        c.drawLine(x1, y1, x2, y2, p)
    }

    private fun vDot(c: Canvas, color: Int, cx: Float, cy: Float, r: Float) {
        val p = Paint(Paint.ANTI_ALIAS_FLAG)
        p.style = Paint.Style.FILL
        p.color = color
        c.drawCircle(cx, cy, r, p)
    }

    private fun vCurve(c: Canvas, color: Int, w: Float, x1: Float, y1: Float, x2: Float, y2: Float,
                       x3: Float, y3: Float, x4: Float, y4: Float) {
        val path = Path()
        path.moveTo(x1, y1)
        path.cubicTo(x2, y2, x3, y3, x4, y4)
        val p = Paint(Paint.ANTI_ALIAS_FLAG)
        p.style = Paint.Style.STROKE
        p.strokeWidth = w
        p.color = color
        p.strokeCap = Paint.Cap.ROUND
        c.drawPath(path, p)
    }

    private fun pawnShape(s: MutableList<Path>) {
        addEllipse(s, 37f, 14f, 26f, 26f)
        addBell(s, 36f, 80f, 8f, 24f, 2f)
        addRoundRect(s, 31f, 34f, 38f, 8f, 4f)
        addBase(s)
    }

    private fun bishopShape(s: MutableList<Path>) {
        val h = newPath(s)  // митра
        h.moveTo(50f, 7f)
        h.cubicTo(62f, 15f, 67f, 28f, 62f, 39f)
        h.cubicTo(58f, 47f, 42f, 47f, 38f, 39f)
        h.cubicTo(33f, 28f, 38f, 15f, 50f, 7f)
        h.close()
        addEllipse(s, 45.5f, 1.5f, 9f, 9f)
        addBell(s, 42f, 80f, 8f, 24f, 2f)
        addRoundRect(s, 31f, 41f, 38f, 8f, 4f)
        addBase(s)
    }

    private fun rookShape(s: MutableList<Path>) {
        addPoly(s, 28, 10, 28, 26, 34, 32, 36, 62, 30, 72, 30, 78, 70, 78, 70, 72, 64, 62,
                66, 32, 72, 26, 72, 10, 60, 10, 60, 19, 56, 19, 56, 10, 44, 10,
                44, 19, 40, 19, 40, 10)
        addRoundRect(s, 29f, 24f, 42f, 7f, 3f)
        addBase(s)
    }

    private fun queenShape(s: MutableList<Path>) {
        addPoly(s, 26, 24, 32, 44, 38, 18, 44, 42, 50, 14, 56, 42, 62, 18, 68, 44, 74, 24, 70, 56, 30, 56)
        for (x in floatArrayOf(26f, 38f, 50f, 62f, 74f)) {
            val y = if (x == 50f) 12f else if (x == 38f || x == 62f) 16f else 22f
            addEllipse(s, x - 4.5f, y - 4.5f, 9f, 9f)
        }
        addBell(s, 52f, 80f, 18f, 24f, 1f)
        addRoundRect(s, 29f, 52f, 42f, 8f, 4f)
        addBase(s)
    }

    private fun kingShape(s: MutableList<Path>) {
        addPoly(s, 46, 1, 54, 1, 54, 7, 61, 7, 61, 14, 54, 14, 54, 24, 46, 24, 46, 14, 39, 14, 39, 7, 46, 7)
        val d = newPath(s)  // купол
        d.moveTo(33f, 50f)
        d.cubicTo(28f, 32f, 40f, 22f, 50f, 22f)
        d.cubicTo(60f, 22f, 72f, 32f, 67f, 50f)
        d.close()
        addBell(s, 48f, 80f, 16f, 24f, 2f)
        addRoundRect(s, 29f, 47f, 42f, 8f, 4f)
        addBase(s)
    }

    // Конь, смотрит влево: плавный профиль головы и шеи (без подставки).
    private fun knightBody(s: MutableList<Path>) {
        val p = newPath(s)
        p.moveTo(27f, 78f)
        p.lineTo(31f, 70f)
        p.cubicTo(34f, 60f, 44f, 58f, 45f, 48f)   // грудь и передняя линия шеи
        p.cubicTo(40f, 48f, 33f, 54f, 27f, 57f)   // нижняя челюсть
        p.cubicTo(20f, 60f, 15f, 54f, 19f, 47f)   // морда
        p.cubicTo(22f, 40f, 29f, 36f, 34f, 27f)   // лоб
        p.cubicTo(36f, 20f, 37f, 14f, 38f, 6f)    // к уху
        p.cubicTo(44f, 9f, 47f, 12f, 50f, 16f)    // ухо
        p.cubicTo(66f, 18f, 76f, 36f, 77f, 56f)   // загривок и спина
        p.cubicTo(78f, 66f, 75f, 72f, 75f, 78f)
        p.close()
    }

    private fun knightShape(s: MutableList<Path>) {
        knightBody(s)
        addBase(s)
    }

    private fun knightDetails(c: Canvas, edge: Int, pw: Float) {
        vDot(c, edge, 33.5f, 31.5f, 2.8f)                       // глаз
        vDot(c, argb(255, 255, 255, 200), 34.2f, 30.6f, 0.9f)
        vDot(c, edge, 20.5f, 51f, 1.5f)                         // ноздря
        vLine(c, edge, pw * 0.7f, 22f, 57f, 29f, 55f)           // рот
        vCurve(c, edge, pw * 0.8f, 44f, 18f, 58f, 22f, 66f, 36f, 67f, 52f)  // грива
        vCurve(c, edge, pw * 0.8f, 41f, 26f, 52f, 30f, 58f, 40f, 58f, 52f)
    }

    // Крылья пегаса: дальнее темнее и смещено, ближнее светлее, с перьями.
    private fun drawWingsShape(c: Canvas, white: Boolean, pw: Float, nearPass: Boolean) {
        val wing = intArrayOf(50, 52, 64, 26, 94, 3, 84, 22, 97, 25, 83, 40, 91, 46, 70, 60, 56, 64)
        val far = IntArray(wing.size) { i -> if (i % 2 == 0) wing[i] - 10 else wing[i] + 4 }
        val nearC = if (white) argb(250, 250, 246) else argb(46, 46, 52)
        val farC = if (white) argb(206, 204, 196) else argb(24, 24, 28)
        val edge = if (white) argb(52, 46, 40) else argb(12, 12, 14)
        val a = ArrayList<Path>()
        val b = ArrayList<Path>()
        addPoly(a, *far)
        addPoly(b, *wing)
        if (!nearPass) {
            paintShape(c, a, farC, edge, pw, white)
            return
        }
        paintShape(c, b, nearC, edge, pw, white)
        val feather = if (white) argb(150, 146, 138) else argb(120, 120, 130)
        vLine(c, feather, pw * 0.7f, 62f, 44f, 84f, 20f)
        vLine(c, feather, pw * 0.7f, 66f, 50f, 90f, 38f)
    }

    private fun drawCrownShape(c: Canvas, white: Boolean, pw: Float) {
        val s = ArrayList<Path>()
        addPoly(s, 28, 22, 28, 8, 39, 15, 47, 1, 55, 15, 66, 8, 66, 22)
        paintShape(c, s, if (white) argb(250, 250, 246) else argb(30, 30, 34), argb(70, 20, 20), pw, white)
    }

    private fun drawCrossShape(c: Canvas, white: Boolean, pw: Float) {
        val s = ArrayList<Path>()
        addPoly(s, 48, -2, 56, -2, 56, 4, 63, 4, 63, 11, 56, 11, 56, 24, 48, 24, 48, 11, 41, 11, 41, 4, 48, 4)
        paintShape(c, s, if (white) argb(250, 250, 246) else argb(30, 30, 34), argb(50, 15, 80), pw, white)
    }

    private fun drawLegsShape(c: Canvas, base: Int, edge: Int, pw: Float, white: Boolean) {
        val leg = floatArrayOf(0.40f, 0.66f, 0.18f, 0.72f, 0.06f, 0.82f, 0.16f, 0.92f,
                               0.24f, 0.90f, 0.16f, 0.84f, 0.28f, 0.76f, 0.44f, 0.80f)
        val l = FloatArray(leg.size) { leg[it] * 100f }
        val r = FloatArray(leg.size) { i -> if (i % 2 == 0) (1f - leg[i]) * 100f else leg[i] * 100f }
        val s = ArrayList<Path>()
        addPolyF(s, l)
        addPolyF(s, r)
        paintShape(c, s, base, edge, pw, white)
    }

    private fun drawStar(c: Canvas, cx: Float, cy: Float, outer: Float, fill: Int, edge: Int) {
        val path = Path()
        for (i in 0 until 10) {
            val rad = if (i % 2 == 0) outer else outer * 0.45f
            val ang = (-PI / 2 + i * PI / 5).toFloat()
            val x = cx + rad * cos(ang)
            val y = cy + rad * sin(ang)
            if (i == 0) path.moveTo(x, y) else path.lineTo(x, y)
        }
        path.close()
        val p = Paint(Paint.ANTI_ALIAS_FLAG)
        p.style = Paint.Style.FILL
        p.color = fill
        c.drawPath(path, p)
        p.style = Paint.Style.STROKE
        p.strokeWidth = 1.2f
        p.strokeJoin = Paint.Join.ROUND
        p.color = edge
        c.drawPath(path, p)
    }

    private fun drawQuestion(c: Canvas) {
        val p = Paint(Paint.ANTI_ALIAS_FLAG)
        p.typeface = Typeface.DEFAULT_BOLD
        p.textSize = 30f
        p.textAlign = Paint.Align.CENTER
        val fm = p.fontMetrics
        val dy = -(fm.ascent + fm.descent) / 2f
        p.color = argb(20, 20, 60)
        c.drawText("?", 51f, 29f + dy, p)
        p.color = argb(60, 140, 245)
        c.drawText("?", 50f, 28f + dy, p)
    }

    private fun drawAuraRings(c: Canvas) {
        val p = Paint(Paint.ANTI_ALIAS_FLAG)
        p.style = Paint.Style.STROKE
        p.strokeWidth = 2.2f
        p.color = argb(150, 235, 120)
        c.drawOval(RectF(3f, 3f, 97f, 97f), p)
        p.color = argb(90, 200, 70)
        c.drawOval(RectF(10f, 10f, 90f, 90f), p)
    }

    // Рисует фигуру в ячейке w x h (пиксели), начало координат - левый верхний угол ячейки.
    private fun renderPiece(c: Canvas, p: Char, w: Float, h: Float) {
        val white = isWhitePiece(p)
        val up = p.uppercaseChar()
        val side = minOf(w, h) * 0.94f
        c.translate((w - side) / 2, (h - side) / 2)
        c.scale(side / 100, side / 100)
        val pw = maxOf(2f, 130f / side)  // видимая толщина контура в условных единицах

        // Базовые цвета стороны.
        var base = if (white) argb(247, 245, 238) else argb(70, 68, 68)
        var edge = if (white) argb(52, 46, 40) else argb(14, 14, 14)
        when (up) {
            'V' -> { base = argb(214, 48, 48); edge = argb(84, 14, 14) }          // красная
            'G' -> { base = argb(244, 202, 48); edge = argb(110, 80, 10) }        // жёлтый
            'C' -> {                                                              // голубой
                base = if (white) argb(140, 200, 255) else argb(30, 80, 172)
                edge = if (white) argb(30, 70, 130) else argb(8, 28, 78)
            }
            'A' -> { base = argb(150, 74, 202); edge = argb(58, 18, 92) }         // фиолетовый
            'J' -> { base = if (white) argb(176, 228, 136) else argb(40, 96, 42); edge = argb(22, 54, 22) }
            'H' -> { base = if (white) argb(204, 240, 168) else argb(36, 86, 50); edge = argb(20, 52, 26) }
        }

        // Мелкие детали (прорезь слона): на чёрных обычных фигурах светлые.
        val plainBlack = !white && "KQRBNPMY".indexOf(up) >= 0
        val detail = if (plainBlack) argb(210, 210, 210) else edge

        // Тень на полу.
        val floor = Paint(Paint.ANTI_ALIAS_FLAG)
        floor.style = Paint.Style.FILL
        floor.color = argb(0, 0, 0, 55)
        c.drawOval(RectF(16f, 85f, 84f, 94f), floor)

        val s = ArrayList<Path>()
        when (up) {
            'K' -> { kingShape(s); paintShape(c, s, base, edge, pw, white) }
            'Q' -> { queenShape(s); paintShape(c, s, base, edge, pw, white) }
            'R' -> { rookShape(s); paintShape(c, s, base, edge, pw, white) }
            'B' -> {
                bishopShape(s); paintShape(c, s, base, edge, pw, white)
                vLine(c, detail, pw * 0.9f, 46f, 35f, 56f, 20f)
            }
            'N' -> { knightShape(s); paintShape(c, s, base, edge, pw, white); knightDetails(c, detail, pw) }
            'P', 'M', 'Y' -> { pawnShape(s); paintShape(c, s, base, edge, pw, white) }
            'G' -> {
                drawWingsShape(c, white, pw, false)
                knightShape(s); paintShape(c, s, base, edge, pw, white); knightDetails(c, edge, pw)
                drawWingsShape(c, white, pw, true)
            }
            'V' -> {
                knightShape(s); paintShape(c, s, base, edge, pw, white); knightDetails(c, edge, pw)
                c.save(); c.translate(-1f, 0f); drawCrownShape(c, white, pw); c.restore()
            }
            'A' -> {
                knightShape(s); paintShape(c, s, base, edge, pw, white); knightDetails(c, edge, pw)
                c.save(); c.translate(-8f, 4f); drawCrossShape(c, white, pw); c.restore()
            }
            'C' -> {
                // Кентавр: голова коня над башней.
                addPoly(s, 30, 54, 70, 54, 72, 70, 80, 80, 80, 91, 20, 91, 20, 80, 28, 70)
                addPoly(s, 26, 50, 74, 50, 74, 58, 26, 58)
                paintShape(c, s, base, edge, pw, white)
                c.save()
                c.translate(19.6f, 1.0f)
                c.scale(0.64f, 0.64f)
                val horse = ArrayList<Path>()
                knightBody(horse)  // без собственной подставки
                paintShape(c, horse, base, edge, pw / 0.64f * 0.8f, white)
                knightDetails(c, edge, pw / 0.64f * 0.8f)
                c.restore()
            }
            'J' -> {
                drawLegsShape(c, base, edge, pw, white)
                pawnShape(s); paintShape(c, s, base, edge, pw, white)
                vLine(c, edge, pw, 45f, 20f, 32f, 3f)
                vLine(c, edge, pw, 55f, 20f, 68f, 3f)
            }
            'H' -> {
                drawAuraRings(c)
                bishopShape(s); paintShape(c, s, base, edge, pw, white)
                vLine(c, edge, pw * 0.9f, 45f, 36f, 56f, 20f)
                val spot = if (white) argb(110, 180, 80) else argb(120, 200, 100)
                vDot(c, spot, 44f, 66f, 3.4f)
                vDot(c, spot, 57f, 70f, 3.4f)
                vDot(c, spot, 50f, 56f, 2.6f)
            }
        }
        if (up == 'M') drawStar(c, 50f, 28f, 11f, argb(224, 32, 32), argb(90, 0, 0))
        if (up == 'Y') drawQuestion(c)
    }

    // Картинка фигуры рисуется один раз и потом берётся из кэша (тяжёлые фигуры тормозили при перерисовке).
    private fun drawPiece(c: Canvas, r: Rect, p: Char, size: Float) {
        if (p == '.') return
        val w = r.width()
        val h = r.height()
        if (w <= 0 || h <= 0) return
        val key = "$p|$w|$h"
        val bmp = pieceCache[key] ?: run {
            val b = Bitmap.createBitmap(w, h, Bitmap.Config.ARGB_8888)
            val bc = Canvas(b)
            if (isWall(p)) drawWall(bc, Rect(0, 0, w, h), isWhitePiece(p))
            else renderPiece(bc, p, w.toFloat(), h.toFloat())
            if (pieceCache.size > 400) pieceCache.clear()
            pieceCache[key] = b
            b
        }
        c.drawBitmap(bmp, r.left.toFloat(), r.top.toFloat(), null)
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

    private fun drawChatButton(c: Canvas, r: Rect) {
        button(c, r, "Чат", false)
        if (chatUnread > 0) {  // красный значок с числом непрочитанных
            val cx = r.right - 8
            val cy = r.top + 6
            paint.style = Paint.Style.FILL
            paint.color = rgb(220, 40, 40)
            c.drawCircle(cx.toFloat(), cy.toFloat(), 13f, paint)
            text(c, rectOf(cx - 13, cy - 13, cx + 13, cy + 13), chatUnread.toString(), 15f, Color.WHITE, bold = true)
        }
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
        button(c, modeButton(3), "Онлайн (против игроков)", false)
        button(c, modeButton(4), "Настройки", false)
    }

    private fun paintSettings(c: Canvas) {
        text(c, rectOf(0, 80, LW, 170), "НАСТРОЙКИ", 52f, rgb(240, 217, 181), bold = true)
        button(c, settingsLangButton(), "Язык: Русский", false)
        button(c, settingsBackButton(), "Назад", false)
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

    // Клетка редактора на экране: в живой комнате чёрные видят доску со своей стороны.
    private fun editView(r: Int, c: Int): Int = if (live && !editZoneWhite) (7 - r) * 8 + (7 - c) else r * 8 + c

    private fun paintEditor(c: Canvas) {
        for (r in 0 until 8) for (col in 0 until 8) {
            val sq = editView(r, col)
            val cell = rectOf(EDIT_X + col * ECELL, EDIT_Y + r * ECELL,
                              EDIT_X + (col + 1) * ECELL, EDIT_Y + (r + 1) * ECELL)
            val light = (r + col) % 2 == 0
            fill(c, cell, if (light) rgb(240, 217, 181) else rgb(181, 136, 99))
            if (editBoard[sq] != '.') drawPiece(c, cell, editBoard[sq], 46f)
        }

        // Палитра: видно 12 строк, остальные - прокруткой пальцем.
        val pal = palIndices()
        for (v in 0 until PAL_VISIBLE) {
            if (palScroll + v >= pal.size) break
            val i = pal[palScroll + v]
            val rc = paletteButton(v)
            fill(c, rc, if (palSel == i) rgb(118, 150, 86) else rgb(80, 76, 72))
            val glyphRc = rectOf(rc.left, rc.top, rc.left + 40, rc.bottom)
            val nameRc = rectOf(rc.left + 42, rc.top, rc.right, rc.bottom)
            if (PALETTE[i] != '.') drawPiece(c, glyphRc, PALETTE[i], 26f)
            else text(c, glyphRc, "×", 20f, Color.WHITE)
            text(c, nameRc, PALETTE_NAMES[i], 15f, Color.WHITE, Align.LEFT)
        }

        button(c, edClearButton(), "Очистить", false)
        if (live) {
            button(c, edTurnButton(), if (editWhite) "Ходят: белые" else "Ходят: чёрные", false)
            button(c, edBackButton(), "Назад", false)
            button(c, edReadyButton(), if (liveMineReady()) "Снять готовность" else "Готово", true)
            drawChatButton(c, chatButton())
        } else {
            button(c, edStdButton(), "Стандарт", false)
            button(c, edTurnButton(), if (editWhite) "Ходят: белые" else "Ходят: чёрные", false)
            button(c, edBackButton(), "Назад", false)
            button(c, edWithBotButton(), "Играть с ботом", true)
            button(c, edWithFriendButton(), "Играть вдвоём", true)
        }

        text(c, rectOf(20, 680, 660, 720), editMsg, 19f, rgb(255, 220, 120), Align.LEFT)
    }

    private fun paintGame(c: Canvas) {
        button(c, backButton(), "В меню", false)
        if (!online) {
            button(c, newGameButton(), "Новая игра", false)
        } else {
            if (!gameOver) button(c, surrenderButton(), "Сдаться", false)
            drawChatButton(c, chatButton())
        }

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
        text(c, rectOf(20, BOARD_Y + 8 * CELL + 38, LW - 20, BOARD_Y + 8 * CELL + 64), reviewLine(), 22f,
             rgb(230, 220, 170), Align.LEFT)

        // Столы взятых фигур: слева - что взяли белые, справа - что взяли чёрные.
        val diff = sumValue(capturedByWhite) - sumValue(capturedByBlack)  // >0 - перевес белых
        val leftBal = if (diff > 0) I18n.t("Перевес: +") + pawnsText(diff) else ""
        val rightBal = if (diff < 0) I18n.t("Перевес: +") + pawnsText(diff) else ""
        drawCapturedPanel(c, capturedWhitePanel(), "Взято белыми", capturedByWhite, leftBal)
        drawCapturedPanel(c, capturedBlackPanel(), "Взято чёрными", capturedByBlack, rightBal)
    }

    // Строка оценки последнего хода: "Ход белых e2e4: Отличный" (части переводятся отдельно).
    private fun reviewLine(): String {
        if (reviewSide.isEmpty()) return ""
        val title = reviewTitle
        val tail = if (title == null) I18n.t(": анализ...") else ": " + I18n.t(title)
        return I18n.t(reviewSide) + " " + reviewMoveText + tail
    }

    private fun sumValue(pieces: List<Char>): Int = pieces.sumOf { pieceValue(it.uppercaseChar()) }

    private fun pawnsText(value: Int): String {
        val v = abs(value)
        val pawns = v / 100
        val rest = v % 100
        return if (rest == 0) "$pawns" else "%.1f".format(v / 100.0)
    }

    private fun drawCapturedPanel(c: Canvas, rc: Rect, title: String, pieces: List<Char>, balance: String) {
        roundRect(c, rc, rgb(45, 41, 37), rgb(96, 80, 58), 16f)
        text(c, rectOf(rc.left + 14, rc.top + 8, rc.right - 14, rc.top + 36), title, 20f,
             rgb(240, 217, 181), Align.LEFT)
        if (balance.isNotEmpty())
            text(c, rectOf(rc.left + 14, rc.top + 36, rc.right - 14, rc.top + 62), balance, 18f,
                 rgb(255, 220, 120), Align.LEFT)
        if (pieces.isEmpty()) {
            text(c, rectOf(rc.left + 14, rc.top + 70, rc.right - 14, rc.top + 96), "пока пусто", 18f,
                 rgb(150, 140, 120), Align.LEFT)
            return
        }
        var x = rc.left + 14
        var y = rc.top + 70
        for (p in pieces) {
            if (x + 34 > rc.right - 10) { x = rc.left + 14; y += 34 }
            if (y + 34 > rc.bottom - 4) break
            drawPiece(c, rectOf(x, y, x + 34, y + 34), p, 24f)
            x += 36
        }
    }

    // Индекс клетки доски, которая стоит на экранной позиции (r, c).
    private fun viewSquare(r: Int, c: Int): Int =
        if ((vsBot || online) && !playerWhite) (7 - r) * 8 + (7 - c) else r * 8 + c

    private fun canHumanMove(): Boolean {
        if (gameOver) return false
        return if (online) whiteToMove == playerWhite else (!vsBot || whiteToMove == playerWhite)
    }

    private fun humanSide(): Boolean = if (vsBot || online) playerWhite else whiteToMove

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
        for (p in board.take(64)) {  // слот 64 - взятие на проходе, это не фигура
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
        // Осталось две фигуры, и обе - короли или паладины: ничья.
        val left = board.take(64).filter { it != '.' }  // первые 64 клетки, без служебных флагов рокировки
        if (left.size == 2 && left.all { it.uppercaseChar() == 'K' || it.uppercaseChar() == 'A' }) {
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
        reviewSide = ""
        reviewMoveText = ""
        reviewTitle = null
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
        online = false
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

    // Общая доска живой комнаты: каждый может ставить только в свою половину (если выбран такой режим).
    private fun canEditSquare(sq: Int): Boolean = !(live && editEach) || (if (editZoneWhite) sq >= 32 else sq < 32)

    // Постановка фигуры из палитры на клетку редактора.
    private fun placeOnEditor(sq: Int) {
        val p = PALETTE[palSel]
        editMsg = ""
        if (live) {  // живая комната: ставим на сервер, доска обновится у обоих игроков
            if (!canEditSquare(sq)) {
                editMsg = "Ставьте фигуры только в своей половине доски."
                return
            }
            sendLiveEdit("{\"ops\":[{\"sq\":$sq,\"p\":\"$p\"}]}")
            return
        }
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
        val taken = capturedPiece(b, m)  // при взятии на проходе пешка стоит не на клетке хода
        if (taken != '.') (if (white) capturedByWhite else capturedByBlack).add(taken)
        reviewSide = if (white) "Ход белых" else "Ход чёрных"
        reviewMoveText = moveText(m)
        val id = ++reviewId
        val thisPly = ply++
        reviewTitle = null
        lastGrade = Grade.NONE

        if (startStandard && thisPly <= 1 && isBookMove(m)) {  // учебный ход из книги дебютов
            lastGrade = Grade.BOOK
            reviewTitle = Grade.BOOK.title
            return
        }

        val copy = b.copyOf()
        Thread {
            val g = reviewMove(copy, white, m)
            mainHandler.post {
                // Применяем, только если это оценка последнего хода.
                if (id == reviewId) {
                    lastGrade = g
                    reviewTitle = g.title
                    invalidate()
                }
            }
        }.start()
    }

    private fun playHumanMove(m: Move) {
        if (online) {  // онлайн: ход уйдёт на сервер, доска обновится по его ответу
            sendOnlineMove(m)
            return
        }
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
        // Режим контроля (админ, онлайн): выбираем и ходим любой фигурой, в том числе вражеской.
        val ctl = online && control && Net.isAdmin
        if (ctl) {
            if (gameOver) return
        } else if (!canHumanMove()) {
            return
        }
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

        if (board[sq] != '.' && (ctl || isWhitePiece(board[sq]) == side)) {
            sel = sq
            hasSel = true
            val mover = if (ctl) isWhitePiece(board[sq]) else side  // в контроле ходит сторона самой фигуры
            selMoves = legalMoves(board, mover).filter { it.from == sq }
        } else {
            hasSel = false
            selMoves = emptyList()
        }
    }

    private fun onBotTick() {
        if (screen == Screen.GAME && vsBot && !online && !gameOver && whiteToMove != playerWhite) {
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

    // ---------- Онлайн: вход, меню, комнаты ----------

    // Истёкший вход: возвращаем на экран входа (как на сайте и в exe).
    private fun expired(r: Net.Reply): Boolean {
        if (r.status != 401) return false
        Net.clear(appCtx)
        stopPolling()
        adminOpen = false
        screen = Screen.AUTH
        authMsg = I18n.t("Сессия истекла, войдите снова.")
        refresh()
        return true
    }

    private fun refresh() {
        updateKeyboard()
        invalidate()
    }

    private fun refreshAdmin() {
        Net.isAdmin = false
        if (Net.token.isEmpty()) return
        Net.call("GET", "admin/me") { r ->
            Net.isAdmin = r.ok && r.obj().optBoolean("admin", false)
            invalidate()
        }
    }

    private fun openOnline() {
        if (Net.token.isEmpty()) {
            authMsg = ""
            screen = Screen.AUTH
            refresh()
        } else {
            enterOnlineMenu()
        }
    }

    private fun doAuth() {
        val nick = authNick.trim()
        if (nick.isEmpty() || authPass.isEmpty()) {
            authMsg = "Введите ник и пароль."
            refresh()
            return
        }
        val body = JSONObject().put("nick", nick).put("password", authPass).toString()
        Net.call("POST", if (authRegister) "register" else "login", body, auth = false) { r ->
            if (!r.ok) {
                authMsg = Net.errorText(r, "Не удалось войти.")
                refresh()
                return@call
            }
            val o = r.obj()
            Net.token = o.str("token")
            Net.nick = o.str("nick")
            Net.save(appCtx)
            authPass = ""
            authMsg = ""
            refreshAdmin()
            enterOnlineMenu()
        }
    }

    private fun logout() {
        if (Net.token.isNotEmpty()) Net.call("POST", "logout") { }
        stopPolling()
        Net.clear(appCtx)
        authNick = ""
        authPass = ""
        authMsg = ""
        adminOpen = false
        screen = Screen.AUTH
        refresh()
    }

    // Меню онлайна: если партия или комната уже открыта - возвращаемся к ней, иначе список комнат.
    private fun enterOnlineMenu() {
        stopPolling()
        onlineMsg = ""
        resumeGameId = ""
        if (Net.token.isEmpty()) {
            screen = Screen.AUTH
            refresh()
            return
        }
        Net.call("GET", "status") { r ->
            if (expired(r)) return@call
            if (!r.ok) {
                onlineMsg = Net.errorText(r, "Нет связи с сервером.")
                screen = Screen.ROOMS
                refresh()
                return@call
            }
            val o = r.obj()
            resumeGameId = o.str("gameId")
            val roomId = o.str("roomId")
            if (resumeGameId.isEmpty() && roomId.isNotEmpty()) {  // открыта моя комната
                Net.call("GET", "rooms/$roomId") { d ->
                    if (expired(d)) return@call
                    if (d.ok && d.obj().str("kind") == "custom") {  // кастомная - сразу к общей доске
                        enterLive(d.obj(), if (d.obj().str("creator") == Net.nick) "creator" else "joiner")
                        return@call
                    }
                    waitRoomId = roomId
                    screen = Screen.WAIT
                    startPolling()
                    refresh()
                }
                return@call
            }
            openRooms()
        }
    }

    private fun openRooms() {
        onlineMsg = ""
        Net.call("GET", "rooms") { r ->
            if (expired(r)) return@call
            if (!r.ok) {
                onlineMsg = Net.errorText(r, "Не удалось загрузить список.")
                refresh()
                return@call
            }
            rooms.clear()
            val a = r.arr()
            for (i in 0 until a.length()) {
                val o = a.optJSONObject(i) ?: continue
                rooms.add(RoomInfo(o.str("id"), o.str("creator"), o.str("kind"), o.str("creatorColor"),
                                   o.str("mode"), o.str("joiner")))
            }
            roomScroll = 0
            screen = Screen.ROOMS
            refresh()
        }
    }

    // Моя комната: я её создал или я в ней соперник.
    private fun isMyRoom(r: RoomInfo): Boolean = r.creator == Net.nick || (r.joiner.isNotEmpty() && r.joiner == Net.nick)

    private fun roomLabel(r: RoomInfo): String {
        if (isMyRoom(r))
            return I18n.t(if (r.kind == "casual") "Ваша комната (нажмите, чтобы отменить)"
                          else "Ваша комната (нажмите, чтобы открыть)")
        val color = I18n.t(if (r.color == "white") "белые" else "чёрные")
        val kind = I18n.t(if (r.kind == "casual") "обычная" else "кастомная")
        var text = r.creator + " · " + color + " · " + kind
        if (r.joiner.isNotEmpty()) text += I18n.t(" · занята")
        return text
    }

    // Вход в комнату из списка (или отмена своей обычной комнаты).
    private fun joinRoomAt(i: Int) {
        val room = rooms[i]
        onlineMsg = ""
        val creatorIsMe = room.creator == Net.nick
        if (room.kind == "casual") {
            if (creatorIsMe) {  // своя обычная комната - отмена
                Net.call("DELETE", "rooms/${room.id}") { d ->
                    if (expired(d)) return@call
                    openRooms()
                }
                return
            }
            Net.call("POST", "rooms/${room.id}/join", "{}") { r ->
                if (expired(r)) return@call
                if (!r.ok) {
                    onlineMsg = Net.errorText(r, "Не удалось войти в комнату.")
                    refresh()
                    return@call
                }
                enterOnlineGame(r.obj().str("gameId"))
            }
            return
        }
        // Кастомная комната: открываем общую доску - свою или свободную (там ждёт соперника).
        val joinerIsMe = room.joiner.isNotEmpty() && room.joiner == Net.nick
        if (creatorIsMe || joinerIsMe) {
            Net.call("GET", "rooms/${room.id}") { d ->
                if (expired(d)) return@call
                if (!d.ok) {
                    onlineMsg = Net.errorText(d, "Комната уже закрыта.")
                    refresh()
                    return@call
                }
                enterLive(d.obj(), if (creatorIsMe) "creator" else "joiner")
            }
            return
        }
        if (room.joiner.isNotEmpty()) {
            onlineMsg = I18n.t("В этой комнате уже есть соперник.")
            refresh()
            return
        }
        Net.call("POST", "rooms/${room.id}/join", "{}") { r ->
            if (expired(r)) return@call
            if (!r.ok) {
                onlineMsg = Net.errorText(r, "Не удалось войти в комнату.")
                refresh()
                return@call
            }
            enterLive(r.obj(), "joiner")
        }
    }

    // Обычная катка: создаём комнату со стандартной расстановкой и ждём соперника.
    private fun createCasual(white: Boolean) {
        onlineMsg = ""
        val body = JSONObject().put("kind", "casual").put("color", if (white) "white" else "black")
            .put("startWhite", true).toString()
        Net.call("POST", "rooms", body) { r ->
            if (expired(r)) return@call
            if (!r.ok) {
                onlineMsg = Net.errorText(r, "Не удалось создать комнату.")
                refresh()
                return@call
            }
            waitRoomId = r.obj().str("id")
            screen = Screen.WAIT
            startPolling()
            refresh()
        }
    }

    // Кастомная комната: появляется в списке сразу, а создатель ставит фигуры.
    private fun createLiveRoom() {
        onlineMsg = ""
        val body = JSONObject().put("kind", "custom").put("mode", if (roomEach) "each" else "agreed")
            .put("color", if (roomWhite) "white" else "black").put("startWhite", true).toString()
        Net.call("POST", "rooms", body) { r ->
            if (expired(r)) return@call
            if (!r.ok) {
                onlineMsg = Net.errorText(r, "Не удалось создать комнату.")
                refresh()
                return@call
            }
            Net.call("GET", "rooms/" + r.obj().str("id")) { d ->
                if (expired(d)) return@call
                if (!d.ok) {
                    onlineMsg = Net.errorText(d, "Комната уже закрыта.")
                    refresh()
                    return@call
                }
                enterLive(d.obj(), "creator")
            }
        }
    }

    // ---------- Онлайн: партия ----------

    // Доска с сервера: 64 клетки и слот 68 - взятие на проходе (номер клетки или '.'), переносим в слот 64.
    private fun parseBoard(a: JSONArray?): Board {
        val b = CharArray(EP_SLOT + 1) { '.' }
        if (a != null) for (i in 0 until minOf(64, a.length())) {
            val s = a.optString(i, ".")
            b[i] = if (s.isEmpty()) '.' else s[0]
        }
        if (a != null && a.length() > 68) {
            val ep = a.optString(68, "").toIntOrNull()
            if (ep != null && ep in 0..63) b[EP_SLOT] = epChar(ep)
        }
        return b
    }

    private fun parseView(o: JSONObject): OnlineView {
        val moves = ArrayList<String>()
        val ma = o.optJSONArray("moves")
        if (ma != null) for (i in 0 until ma.length()) moves.add(ma.optString(i, ""))
        return OnlineView(
            board = parseBoard(o.optJSONArray("board")),
            start = parseBoard(o.optJSONArray("start")),
            startWhite = o.optBoolean("startWhite", true),
            whiteToMove = o.optBoolean("whiteToMove", true),
            over = o.optBoolean("over", false),
            lastFrom = o.optInt("lastFrom", -1),
            lastTo = o.optInt("lastTo", -1),
            checkSq = o.optInt("checkSq", -1),
            you = o.str("you"),
            winner = o.str("winner"),
            reason = o.str("reason"),
            moves = moves,
            control = o.optBoolean("control", false))
    }

    // Открывает онлайн-партию по id и показывает экран партии.
    private fun enterOnlineGame(gid: String) {
        if (gid.isEmpty()) return
        Net.call("GET", "games/$gid") { r ->
            if (expired(r)) return@call
            if (!r.ok) {
                onlineMsg = Net.errorText(r, "Не удалось открыть партию.")
                refresh()
                return@call
            }
            val v = parseView(r.obj())
            gameId = gid
            online = true
            vsBot = false
            playerWhite = v.you == "white"
            startPosition = v.start.copyOf()
            startWhite = v.startWhite
            startStandard = false   // книгу дебютов онлайн не используем
            board = v.start.copyOf()
            whiteToMove = v.startWhite
            moveCount = 0
            ply = 0
            history.clear()
            capturedByWhite.clear()
            capturedByBlack.clear()
            lastGrade = Grade.NONE
            reviewSide = ""
            reviewMoveText = ""
            reviewTitle = null
            ++reviewId
            hasSel = false
            selMoves = emptyList()
            promoPending = false
            promoMoves = emptyList()
            gameOver = false
            lastFrom = -1
            lastTo = -1
            onlineMsg = ""
            syncOnline(v)
            screen = Screen.GAME
            startPolling()
            refresh()
        }
    }

    // Догоняет локальную доску по ходам сервера, а потом берёт доску сервера (он - источник истины).
    private fun syncOnline(v: OnlineView) {
        val before = moveCount
        for (i in moveCount until v.moves.size) {
            val t = v.moves[i]
            if (t.length < 4) break
            val from = sqOf(t, 0)
            val to = sqOf(t, 2)
            val promo = if (t.length > 4) t[4] else '\u0000'
            val m = legalMoves(board, whiteToMove).firstOrNull { it.from == from && it.to == to && it.promo == promo }
                ?: break
            recordMove(board, whiteToMove, m)
            board = applyMove(board, m)
            whiteToMove = !whiteToMove
        }
        board = v.board.copyOf()
        whiteToMove = v.whiteToMove
        moveCount = v.moves.size
        lastFrom = v.lastFrom
        lastTo = v.lastTo
        checkSq = v.checkSq
        control = v.control
        gameOver = v.over
        // Выбор фигуры сбрасываем только когда ходы действительно изменились.
        if (v.moves.size != before) {
            hasSel = false
            selMoves = emptyList()
            promoPending = false
            promoMoves = emptyList()
        }
        status = onlineStatus(v)
    }

    // Клетка из текста хода вида "e2e4" (тот же формат, что пишет сервер).
    private fun sqOf(t: String, i: Int): Int {
        val file = t[i] - 'a'
        val rank = t[i + 1] - '1'
        return (7 - rank) * 8 + file
    }

    private fun onlineStatus(v: OnlineView): String {
        val side = if (playerWhite) "white" else "black"
        if (v.over) {
            return when (v.reason) {
                "admin" -> when {
                    v.winner.isEmpty() -> "Партию завершил администратор: ничья."
                    v.winner == side -> "Партию завершил администратор: вы победили."
                    else -> "Партию завершил администратор: поражение."
                }
                "resign" -> if (v.winner == side) "Соперник вышел из партии. Вы победили!" else "Вы вышли из партии: поражение."
                "checkmate" -> if (v.winner == side) "Мат! Вы победили!" else "Мат! Вы проиграли."
                "stalemate" -> "Пат! Ничья."
                "repetition" -> "Ничья: троекратное повторение позиции."
                else -> "Ничья: недостаточно фигур для мата."
            }
        }
        val mine = v.whiteToMove == playerWhite
        return if (mine) {
            if (v.checkSq >= 0) "Ваш ход. Шах!" else "Ваш ход."
        } else {
            if (v.checkSq >= 0) "Ход соперника. Шах!" else "Ход соперника."
        }
    }

    private fun sendOnlineMove(m: Move) {
        hasSel = false
        selMoves = emptyList()
        promoPending = false
        promoMoves = emptyList()
        val promo = if (m.promo == '\u0000') "" else m.promo.toString()
        val body = "{\"from\":${m.from},\"to\":${m.to},\"promo\":\"$promo\"}"
        Net.call("POST", "games/$gameId/move", body) { r ->
            if (expired(r)) return@call
            if (r.ok) syncOnline(parseView(r.obj()))
            else status = Net.errorText(r, "Сервер не принял ход.")
            refresh()
        }
    }

    // Выход из партии во время игры = поражение (как на сайте и в exe).
    private fun resignOnline() {
        if (!online || gameOver || gameId.isEmpty() || Net.token.isEmpty()) return
        Net.call("POST", "games/$gameId/resign") { }
        gameOver = true
    }

    private fun leaveOnlineGame() {
        resignOnline()
        online = false
        gameId = ""
        control = false
        enterOnlineMenu()
    }

    // Окно подтверждения: "Да" выполняет действие, "Нет" закрывает окно.
    private fun confirmYes() {
        val kind = confirmKind
        confirmKind = 0
        if (kind == 1) {
            cancelBot()
            leaveOnlineGame()
        } else if (kind == 2) {
            resignOnline()
            status = "Вы сдались: поражение."
            refresh()
        }
    }

    // ---------- Живая комната (расстановка) ----------

    private fun liveMineReady(): Boolean = if (liveSide == "creator") liveReadyCreator else liveReadyJoiner

    private fun liveMessage(): String {
        if (liveJoiner.isEmpty()) return I18n.t("Комната открыта. Соперник увидит её в списке комнат и сможет войти.")
        val who = I18n.t("Соперник: ") + (if (liveSide == "creator") liveJoiner else liveCreator) + ". "
        val mine = liveMineReady()
        val other = if (liveSide == "creator") liveReadyJoiner else liveReadyCreator
        return when {
            mine && other -> who + I18n.t("Оба готовы - партия начинается...")
            mine -> who + I18n.t("Вы готовы, ждём соперника.")
            other -> who + I18n.t("Соперник готов. Нажмите «Готово», когда расстановка готова.")
            else -> who + I18n.t("Ставьте фигуры вместе. Когда готовы - «Готово».")
        }
    }

    // Состояние комнаты с сервера. Старые ответы (версия не новее) пропускаем.
    private fun applyLive(o: JSONObject) {
        val version = o.optInt("version", -1)
        if (version <= liveVersion) return
        liveVersion = version
        val squares = o.str("squares")
        if (squares.length == 64) for (sq in 0 until 64) editBoard[sq] = squares[sq]
        editWhite = o.optBoolean("startWhite", true)
        liveCreator = o.str("creator")
        liveJoiner = o.str("joiner")
        val ready = o.optJSONObject("ready")
        liveReadyCreator = ready?.optBoolean("creator", false) ?: false
        liveReadyJoiner = ready?.optBoolean("joiner", false) ?: false
        editMsg = if (liveError.isNotEmpty()) liveError else liveMessage()
    }

    private fun enterLive(o: JSONObject, side: String) {
        live = true
        liveId = o.str("id")
        liveSide = side
        liveVersion = -1
        editEach = o.str("mode") == "each"
        val creatorWhite = o.str("creatorColor") == "white"
        editZoneWhite = if (side == "creator") creatorWhite else !creatorWhite
        palSel = palIndices().first()
        palScroll = 0
        onlineMsg = ""
        editBoard = emptyBoard()
        liveError = ""
        applyLive(o)
        screen = Screen.EDITOR
        startPolling()
        refresh()
    }

    private fun stopLive() {
        live = false
        liveId = ""
    }

    // Комната закрыта: либо партия уже началась (открываем её), либо соперник/создатель вышел.
    private fun liveClosed() {
        stopLive()
        Net.call("GET", "status") { s ->
            val gid = s.obj().str("gameId")
            if (gid.isNotEmpty()) {
                enterOnlineGame(gid)
                return@call
            }
            openRooms()
            onlineMsg = I18n.t("Комната закрыта: соперник вышел или комната отменена.")
        }
    }

    private fun sendLiveEdit(json: String) {
        if (!live) return
        liveError = ""
        Net.call("POST", "rooms/$liveId/edit", json) { r ->
            if (expired(r)) return@call
            when {
                r.ok -> applyLive(r.obj())
                r.status == 404 -> liveClosed()
                else -> editMsg = Net.errorText(r, "Не удалось изменить расстановку.")
            }
            refresh()
        }
    }

    // Кнопка "Готово": когда оба готовы, сервер проверяет доску и начинает партию.
    private fun toggleReadyLive() {
        if (!live) return
        if (liveJoiner.isEmpty()) {
            editMsg = I18n.t("Ждём соперника.")
            refresh()
            return
        }
        val body = if (liveMineReady()) "{\"ready\":false}" else "{\"ready\":true}"
        liveError = ""
        Net.call("POST", "rooms/$liveId/ready", body) { r ->
            if (expired(r)) return@call
            when {
                r.ok -> {
                    val gid = r.obj().str("gameId")
                    if (gid.isNotEmpty()) {
                        stopLive()
                        enterOnlineGame(gid)
                    } else {
                        applyLive(r.obj())
                    }
                }
                r.status == 404 -> liveClosed()
                else -> {
                    // Например, неверная расстановка: сервер сбросил готовность у обоих, причину показываем и держим.
                    liveError = Net.errorText(r, "Не удалось отметить готовность.")
                    editMsg = liveError
                }
            }
            refresh()
        }
    }

    // Очистка: убираем свои фигуры (в общей расстановке - все).
    private fun liveClear() {
        val ops = StringBuilder()
        for (sq in 0 until 64) {
            if (!canEditSquare(sq) || editBoard[sq] == '.') continue
            if (ops.isNotEmpty()) ops.append(',')
            ops.append("{\"sq\":$sq,\"p\":\".\"}")
        }
        if (ops.isNotEmpty()) sendLiveEdit("{\"ops\":[$ops]}")
    }

    // Выход из своей или чужой живой комнаты: создатель закрывает комнату, соперник освобождает место.
    private fun leaveLive() {
        val id = liveId
        stopLive()
        stopPolling()
        Net.call("DELETE", "rooms/$id") { }
        openRooms()
    }

    // ---------- Чат партии и комнаты ----------

    // Адрес чата в API: партия (games/<id>) или живая комната (rooms/<id>). Пусто - чата нет.
    private fun chatBase(): String {
        if (online && gameId.isNotEmpty()) return "games/$gameId"
        if (live && liveId.isNotEmpty()) return "rooms/$liveId"
        return ""
    }

    private fun parseChat(a: JSONArray) {
        val out = ArrayList<ChatMsg>()
        for (i in 0 until a.length()) {
            val o = a.optJSONObject(i) ?: continue
            val react = Array(CHAT_EMOJI.size) { mutableListOf<String>() }
            val rx = o.optJSONObject("reactions")
            for (k in CHAT_EMOJI.indices) {
                val list = rx?.optJSONArray(k.toString()) ?: continue
                for (j in 0 until list.length()) react[k].add(list.optString(j, ""))
            }
            out.add(ChatMsg(o.optLong("id"), o.str("nick"), o.str("text"), react))
        }
        chat.clear()
        chat.addAll(out)
        if (chatOffset > chat.size) chatOffset = chat.size
    }

    private fun markChatSeen() {
        if (chat.isNotEmpty()) chatSeen = chat.last().id
        chatUnread = 0
    }

    private fun updateUnread() {
        chatUnread = chat.count { it.id > chatSeen }
    }

    private fun chatFetch() {
        val base = chatBase()
        if (base.isEmpty()) return
        if (chatKey != base) {  // другая партия или комната - чат с нуля
            chatKey = base
            chat.clear()
            chatSeen = 0
            chatUnread = 0
            chatOffset = 0
        }
        Net.call("GET", "$base/chat") { r ->
            if (expired(r)) return@call
            if (!r.ok) {
                chatMsg = Net.errorText(r, "Не удалось загрузить чат.")
            } else {
                parseChat(r.arr())
                chatMsg = ""
                if (screen == Screen.CHAT) markChatSeen() else updateUnread()
            }
            refresh()
        }
    }

    private fun openChat(from: Screen) {
        if (chatBase().isEmpty()) return
        chatBackScreen = from
        screen = Screen.CHAT
        chatOffset = 0
        pickId = -1
        chatMsg = ""
        chatFetch()
        refresh()
    }

    private fun chatSend() {
        val text = chatInput.trim()
        if (text.isEmpty()) {
            chatMsg = I18n.t("Напишите сообщение.")
            refresh()
            return
        }
        val body = JSONObject().put("text", text).toString()
        Net.call("POST", chatBase() + "/chat", body) { r ->
            if (expired(r)) return@call
            if (!r.ok) {
                chatMsg = Net.errorText(r, "Не удалось отправить сообщение.")
            } else {
                chatInput = ""
                chatOffset = 0
                chatFetch()
            }
            refresh()
        }
    }

    private fun chatReact(id: Long, index: Int) {
        val body = JSONObject().put("id", id).put("index", index).toString()
        Net.call("POST", chatBase() + "/chat/react", body) { r ->
            if (expired(r)) return@call
            if (!r.ok) chatMsg = Net.errorText(r, "Не удалось поставить реакцию.") else chatFetch()
            refresh()
        }
    }

    // Список показывает последние сообщения; chatOffset сдвигает окно вверх (старее).
    private fun chatWindow(): List<ChatMsg> {
        val end = (chat.size - chatOffset).coerceIn(0, chat.size)
        val start = (end - CHAT_ROWS).coerceAtLeast(0)
        return chat.subList(start, end)
    }

    private fun reactionsLine(m: ChatMsg): String {
        val parts = ArrayList<String>()
        for (k in CHAT_EMOJI.indices) if (m.react[k].isNotEmpty()) parts.add(CHAT_EMOJI[k] + m.react[k].size)
        return parts.joinToString("  ")
    }

    // Долгое нажатие на сообщение открывает панель реакций над ним.
    private fun openReactionPicker() {
        if (screen != Screen.CHAT || pressRow < 0) return
        val window = chatWindow()
        if (pressRow >= window.size) return
        pickId = window[pressRow].id
        pickX = LW / 2
        pickY = chatRowRect(pressRow).top
        touchMoved = true   // жест уже стал долгим нажатием, касание не должно быть кликом
        invalidate()
    }

    private fun chatPoll() {
        if (chatBase().isEmpty()) {
            chat.clear()
            chatUnread = 0
            chatSeen = 0
            chatKey = ""
            return
        }
        chatFetch()
    }

    private fun paintChat(c: Canvas) {
        button(c, backButton(), "Назад", false)
        text(c, rectOf(0, 50, LW, 100), "ЧАТ", 44f, rgb(240, 217, 181), bold = true)
        val window = chatWindow()
        if (chat.isEmpty())
            text(c, rectOf(20, 260, 660, 300), "Сообщений пока нет. Напишите первым!", 22f, rgb(200, 190, 170))
        for (v in window.indices) {
            val m = window[v]
            val rc = chatRowRect(v)
            roundRect(c, rc, rgb(45, 41, 37), rgb(96, 80, 58), 10f)
            text(c, rectOf(rc.left + 12, rc.top + 2, rc.right - 12, rc.top + 28), m.nick, 18f,
                 rgb(240, 217, 181), Align.LEFT, bold = true)
            val react = reactionsLine(m)
            if (react.isNotEmpty())
                text(c, rectOf(rc.left + 12, rc.top + 2, rc.right - 12, rc.top + 28), react, 17f,
                     rgb(255, 230, 150), Align.RIGHT)
            text(c, rectOf(rc.left + 12, rc.top + 30, rc.right - 12, rc.bottom - 2), m.text, 20f, Color.WHITE, Align.LEFT)
        }
        if (chatOffset > 0) text(c, rectOf(20, 580, 660, 590 + 4), "", 14f, Color.WHITE)

        val input = chatInputRect()
        roundRect(c, input, rgb(52, 48, 44), rgb(176, 142, 84), 10f)
        val shown = if (chatInput.isEmpty()) "Напишите сообщение..." else chatInput + "_"
        text(c, rectOf(input.left + 12, input.top, input.right - 12, input.bottom), shown, 20f,
             if (chatInput.isEmpty()) rgb(150, 140, 120) else Color.WHITE, Align.LEFT)
        button(c, chatSendButton(), "Отправить", true)
        text(c, rectOf(20, 655, 660, 690), chatMsg, 20f, rgb(255, 220, 120), Align.LEFT)
        text(c, rectOf(20, 690, 660, 720), "Нажмите и держите сообщение - поставить реакцию.", 18f,
             rgb(200, 190, 170), Align.LEFT)

        val pickMsg = chat.firstOrNull { it.id == pickId }
        if (pickMsg != null) {
            val p = chatPickerRect(pickX, pickY)
            roundRect(c, p, rgb(30, 27, 24), rgb(176, 142, 84), 12f)
            for (i in CHAT_EMOJI.indices) text(c, chatEmojiRect(p, i), CHAT_EMOJI[i], 26f, Color.WHITE)
        }
    }

    // ---------- Вход в аккаунт ----------
    private fun paintAuth(c: Canvas) {
        text(c, rectOf(0, 60, LW, 130), "ВХОД В АККАУНТ", 48f, rgb(240, 217, 181), bold = true)
        text(c, rectOf(190, 212, 490, 236), "Никнейм", 22f, rgb(220, 220, 220), Align.LEFT)
        val nickRc = authNickRect()
        roundRect(c, nickRc, if (authField == 0) rgb(78, 72, 66) else rgb(52, 48, 44), rgb(176, 142, 84), 10f)
        text(c, rectOf(202, 240, 478, 290), authNick + if (authField == 0) "_" else "", 24f, Color.WHITE, Align.LEFT)

        text(c, rectOf(190, 302, 490, 326), "Пароль", 22f, rgb(220, 220, 220), Align.LEFT)
        val passRc = authPassRect()
        roundRect(c, passRc, if (authField == 1) rgb(78, 72, 66) else rgb(52, 48, 44), rgb(176, 142, 84), 10f)
        val masked = "*".repeat(authPass.length) + if (authField == 1) "_" else ""
        text(c, rectOf(202, 330, 478, 380), masked, 24f, Color.WHITE, Align.LEFT)

        button(c, authToggleButton(), if (authRegister) "Уже есть аккаунт? Войти" else "Нет аккаунта? Регистрация", false)
        button(c, authSubmitButton(), if (authRegister) "Зарегистрироваться" else "Войти", true)
        button(c, authBackButton(), "Назад", false)
        if (authMsg.isNotEmpty()) text(c, rectOf(20, 620, 660, 660), authMsg, 22f, rgb(255, 220, 120))
    }

    // ---------- Ожидание, список комнат, новая комната ----------
    private fun paintWait(c: Canvas) {
        text(c, rectOf(0, 200, LW, 260), "ЖДЁМ СОПЕРНИКА", 40f, rgb(240, 217, 181), bold = true)
        text(c, rectOf(20, 300, 660, 335), "Комната создана. Соперник увидит её в списке комнат", 22f, rgb(220, 220, 220))
        text(c, rectOf(20, 335, 660, 370), "на сайте или в приложении. Партия начнётся сама.", 22f, rgb(220, 220, 220))
        button(c, waitCancelButton(), "Отмена", false)
        if (onlineMsg.isNotEmpty()) text(c, rectOf(20, 520, 660, 560), onlineMsg, 22f, rgb(255, 220, 120))
    }

    private fun paintRooms(c: Canvas) {
        button(c, backButton(), "Назад", false)
        text(c, rectOf(0, 60, LW, 130), "КОМНАТЫ", 44f, rgb(240, 217, 181), bold = true)
        if (rooms.isEmpty())
            text(c, rectOf(20, 260, 660, 300), "Открытых комнат пока нет", 22f, rgb(200, 190, 170))
        for (v in 0 until 6) {
            val idx = roomScroll + v
            if (idx >= rooms.size) break
            val room = rooms[idx]
            button(c, roomRowButton(v), roomLabel(room), isMyRoom(room))
        }
        button(c, roomsNewButton(), "Создать комнату", true)
        button(c, roomsRefreshButton(), "Обновить", false)
        if (resumeGameId.isNotEmpty()) button(c, roomsResumeButton(), "Продолжить партию", true)
        button(c, roomsLogoutButton(), "Выйти из аккаунта", false)
        if (onlineMsg.isNotEmpty()) text(c, rectOf(20, 660, 660, 700), onlineMsg, 22f, rgb(255, 220, 120))
    }

    private fun paintRoomSetup(c: Canvas) {
        button(c, backButton(), "Назад", false)
        text(c, rectOf(0, 60, LW, 130), "НОВАЯ КОМНАТА", 44f, rgb(240, 217, 181), bold = true)
        button(c, roomSetupKindButton(),
               if (roomCasual) "Обычная катка (стандартная расстановка)" else "Кастомная катка", false)
        if (!roomCasual) {
            text(c, rectOf(20, 258, 660, 286), "Как ставятся фигуры", 22f, rgb(220, 220, 220))
            button(c, roomSetupModeButton(),
                   if (roomEach) "Каждый ставит свою половину" else "Общая: создатель задаёт всю доску", false)
            text(c, rectOf(20, 378, 660, 406), "Ваш цвет", 22f, rgb(220, 220, 220))
        } else {
            text(c, rectOf(20, 258, 660, 286), "Ваш цвет", 22f, rgb(220, 220, 220))
        }
        button(c, roomSetupColorButton(roomCasual), if (roomWhite) "Белые" else "Чёрные", false)
        button(c, roomSetupNextButton(roomCasual), if (roomCasual) "Создать комнату" else "Дальше", true)
        if (onlineMsg.isNotEmpty()) text(c, rectOf(20, 620, 660, 660), onlineMsg, 22f, rgb(255, 220, 120))
    }

    // ---------- Подтверждения и админ-панель ----------

    private fun drawConfirm(c: Canvas) {
        fill(c, Rect(0, 0, LW, LH), rgb(0, 0, 0).let { Color.argb(140, 0, 0, 0) })
        val box = confirmBox()
        roundRect(c, rectOf(box.left, box.top + 4, box.right, box.bottom + 4), rgb(16, 14, 12), rgb(16, 14, 12), 18f)
        roundRect(c, box, rgb(40, 37, 34), rgb(96, 80, 58), 18f)
        val msg = if (confirmKind == 1) "Выйти из партии? Это засчитается как поражение."
                  else "Сдаться и засчитать поражение?"
        text(c, rectOf(box.left + 20, box.top + 20, box.right - 20, box.top + 85), msg, 24f, Color.WHITE, bold = true)
        button(c, confirmYesButton(), "Да", true)
        button(c, confirmNoButton(), "Нет", false)
    }

    private fun drawAdminButton(c: Canvas) {
        button(c, adminButton(), "Админ", adminOpen)
    }

    private fun drawAdminPanel(c: Canvas) {
        val text = rgb(240, 217, 181)
        val muted = rgb(201, 180, 142)
        roundRect(c, adminPanel(), rgb(45, 41, 37), rgb(96, 80, 58), 18f)
        text(c, rectOf(60, 120, 620, 165), "Админ-панель", 22f, text, Align.LEFT, bold = true)
        if (isAdminGameSection()) {
            text(c, rectOf(60, 170, 620, 194), "ФИГУРЫ И ПАРТИЯ", 15f, muted, Align.LEFT)
            button(c, adminPieceButton(), adminPieceLabel(), false)
            button(c, adminColorButton(), if (adminWhite) "Белая" else "Чёрная", false)
            drawAdminField(c, adminSqField(), adminSq, adminField == 1, "e4")
            button(c, adminPlaceButton(), "Выдать фигуру", false)
            button(c, adminRemoveButton(), "Удалить на клетке", false)
            button(c, adminSkipButton(), "Пропустить ход", false)
            button(c, adminControlButton(), if (control) "Контроль: вкл" else "Контроль: выкл", control)
            button(c, adminResultButton(), ADMIN_RESULT_NAMES[adminResult], false)
            button(c, adminEndButton(), "Завершить", false)
        } else {
            text(c, rectOf(60, 170, 620, 194), "БАН ПО НИКУ", 15f, muted, Align.LEFT)
            drawAdminField(c, adminNickField(), adminNick, adminField == 0, "Ник")
            button(c, adminBanButton(), "Забанить", false)
            button(c, adminUnbanButton(), "Разбанить", false)
            text(c, rectOf(60, 330, 620, 354), "ЗАБАНЕНЫ", 15f, muted, Align.LEFT)
            val lines = if (adminBans.isEmpty()) listOf("Пусто") else adminBans.chunked(4).map { it.joinToString(", ") }
            for ((i, line) in lines.take(4).withIndex())
                text(c, rectOf(60, 356 + i * 24, 620, 380 + i * 24), line, 18f, muted, Align.LEFT)
        }
        text(c, rectOf(60, 600, 620, 660), adminMsg, 20f, rgb(207, 232, 176), Align.LEFT)
    }

    private fun drawAdminField(c: Canvas, rc: Rect, value: String, focused: Boolean, hint: String) {
        roundRect(c, rc, rgb(33, 30, 27), if (focused) rgb(200, 160, 90) else rgb(96, 80, 58), 10f)
        val inner = rectOf(rc.left + 12, rc.top, rc.right - 12, rc.bottom)
        if (value.isEmpty() && !focused) {
            text(c, inner, hint, 20f, rgb(140, 130, 110), Align.LEFT)
        } else {
            text(c, inner, value + if (focused) "_" else "", 20f, rgb(240, 217, 181), Align.LEFT)
        }
    }

    private fun isAdminGameSection(): Boolean = screen == Screen.GAME && online

    private fun toggleAdmin() {
        adminOpen = !adminOpen
        adminMsg = ""
        if (!adminOpen) return
        adminField = if (isAdminGameSection()) 1 else 0
        if (!isAdminGameSection()) loadAdminBans()
    }

    private fun loadAdminBans() {
        Net.call("GET", "admin/bans") { r ->
            if (expired(r)) return@call
            if (!r.ok) {
                adminMsg = Net.errorText(r, "Не удалось загрузить список.")
            } else {
                val a = r.arr()
                adminBans = (0 until a.length()).mapNotNull { a.optJSONObject(it)?.str("nick") }
                if (adminBans.isEmpty()) adminBans = emptyList()
            }
            refresh()
        }
    }

    private fun adminBan(ban: Boolean) {
        val nick = adminNick.trim()
        if (nick.isEmpty()) {
            adminMsg = "Введите ник."
            refresh()
            return
        }
        val body = JSONObject().put("nick", nick).toString()
        Net.call("POST", if (ban) "admin/ban" else "admin/unban", body) { r ->
            if (expired(r)) return@call
            if (!r.ok) {
                adminMsg = Net.errorText(r, "Не удалось выполнить.")
            } else {
                adminMsg = (if (ban) "Забанен: " else "Разбанен: ") + nick
                loadAdminBans()
            }
            refresh()
        }
    }

    // Клетка "e4" -> индекс клетки. -1 - неверный ввод.
    private fun parseAdminSquare(): Int {
        if (adminSq.length != 2) return -1
        val f = adminSq[0].lowercaseChar()
        val r = adminSq[1]
        if (f !in 'a'..'h' || r !in '1'..'8') return -1
        return (8 - (r - '0')) * 8 + (f - 'a')
    }

    private fun adminGameAction(json: String) {
        if (!online || gameId.isEmpty()) return
        Net.call("POST", "admin/games/$gameId/action", json) { r ->
            if (expired(r)) return@call
            if (!r.ok) {
                adminMsg = Net.errorText(r, "Действие не выполнено.")
            } else {
                syncOnline(parseView(r.obj()))
                adminMsg = I18n.t("Готово.")
            }
            refresh()
        }
    }

    // Нажатие на панели. true - клик обработан (не уходит на экран под панелью).
    private fun clickAdmin(x: Int, y: Int): Boolean {
        if (Net.isAdmin && adminButton().contains(x, y)) {
            toggleAdmin()
            return true
        }
        if (!adminOpen) return false
        if (!adminPanel().contains(x, y)) return true
        if (isAdminGameSection()) {
            when {
                adminPieceButton().contains(x, y) -> adminPiece = (adminPiece + 1) % ADMIN_PIECES.length
                adminColorButton().contains(x, y) -> adminWhite = !adminWhite
                adminSqField().contains(x, y) -> adminField = 1
                adminPlaceButton().contains(x, y) -> {
                    val sq = parseAdminSquare()
                    if (sq < 0) adminMsg = "Укажите клетку, например e4."
                    else adminGameAction("{\"type\":\"place\",\"sq\":$sq,\"piece\":\"${ADMIN_PIECES[adminPiece]}\"," +
                                         "\"color\":\"${if (adminWhite) "white" else "black"}\"}")
                }
                adminRemoveButton().contains(x, y) -> {
                    val sq = parseAdminSquare()
                    if (sq < 0) adminMsg = "Укажите клетку, например e4."
                    else adminGameAction("{\"type\":\"remove\",\"sq\":$sq}")
                }
                adminSkipButton().contains(x, y) -> adminGameAction("{\"type\":\"skip\"}")
                adminControlButton().contains(x, y) -> adminGameAction("{\"type\":\"control\",\"on\":${!control}}")
                adminResultButton().contains(x, y) -> adminResult = (adminResult + 1) % 3
                adminEndButton().contains(x, y) -> adminGameAction("{\"type\":\"end\",\"result\":\"${ADMIN_RESULTS[adminResult]}\"}")
            }
        } else {
            when {
                adminNickField().contains(x, y) -> adminField = 0
                adminBanButton().contains(x, y) -> adminBan(true)
                adminUnbanButton().contains(x, y) -> adminBan(false)
            }
        }
        refresh()
        return true
    }

    // ---------- Ввод с клавиатуры ----------

    private fun wantsKeyboard(): Boolean = screen == Screen.AUTH || screen == Screen.CHAT || adminOpen

    // Какое поле сейчас принимает ввод (-1 - никакое). При смене поля клавиатура должна начать ввод заново,
    // иначе она продолжает собирать текст прошлого поля и дописывает его в новое (ник - в пароль).
    private var lastKbField = -1

    private fun activeField(): Int = when {
        adminOpen -> 100 + adminField
        screen == Screen.AUTH -> authField
        screen == Screen.CHAT -> 200
        else -> -1
    }

    private fun updateKeyboard() {
        val imm = context.getSystemService(Context.INPUT_METHOD_SERVICE) as? InputMethodManager ?: return
        if (wantsKeyboard()) {
            requestFocus()
            val field = activeField()
            if (field != lastKbField) {
                lastKbField = field
                imm.restartInput(this)
            }
            imm.showSoftInput(this, 0)
        } else {
            lastKbField = -1
            imm.hideSoftInputFromWindow(windowToken, 0)
        }
    }

    // Символ, пришедший с клавиатуры: попадает в открытое поле (вход, чат или админ-панель).
    private fun handleTextChar(c: Char) {
        if (adminOpen) {
            val limit = if (adminField == 0) 16 else 2
            if (adminField == 0) adminNick = editText(adminNick, c, limit)
            else adminSq = editText(adminSq, c, limit)
            return
        }
        when (screen) {
            Screen.AUTH -> {
                if (c == '\t') authField = 1 - authField
                else if (c == '\n') doAuth()
                else if (authField == 0) authNick = editText(authNick, c, 16)
                else authPass = editText(authPass, c, 40)
            }
            Screen.CHAT -> {
                if (c == '\n') chatSend()
                else chatInput = editText(chatInput, c, CHAT_MAX_LEN)
            }
            else -> return
        }
        refresh()
    }

    private fun editText(s: String, c: Char, limit: Int): String = when {
        c == '\b' -> if (s.isEmpty()) s else s.dropLast(1)
        c >= ' ' && s.length < limit -> s + c
        else -> s
    }

    override fun onCreateInputConnection(outAttrs: EditorInfo): InputConnection {
        outAttrs.inputType = InputType.TYPE_CLASS_TEXT
        outAttrs.imeOptions = EditorInfo.IME_ACTION_DONE or EditorInfo.IME_FLAG_NO_EXTRACT_UI
        return object : BaseInputConnection(this, true) {
            // Текст, который IME ещё собирает (подчёркнутый). Gboard вводит буквы именно так,
            // поэтому без этого символы до полей не доходят.
            private var composing = ""

            // Заменяет незавершённый текст в поле на новый (удаляем старый, пишем новый).
            private fun replaceComposing(newText: String) {
                repeat(composing.length) { handleTextChar('\b') }
                newText.forEach { handleTextChar(it) }
                composing = newText
            }

            override fun setComposingText(text: CharSequence?, newCursorPosition: Int): Boolean {
                replaceComposing(text?.toString() ?: "")
                return true
            }

            override fun finishComposingText(): Boolean {
                composing = ""
                return true
            }

            override fun commitText(text: CharSequence?, newCursorPosition: Int): Boolean {
                replaceComposing(text?.toString() ?: "")
                composing = ""
                return true
            }

            override fun deleteSurroundingText(beforeLength: Int, afterLength: Int): Boolean {
                composing = ""
                repeat(minOf(beforeLength, 40)) { handleTextChar('\b') }
                return true
            }

            override fun sendKeyEvent(event: KeyEvent): Boolean {
                if (event.action == KeyEvent.ACTION_DOWN) keyToText(event)
                return true
            }

            override fun performEditorAction(actionCode: Int): Boolean {
                handleTextChar('\n')
                return true
            }
        }
    }

    // Нужно, чтобы IME считал экран текстовым и подключал InputConnection (без этого клавиатура может не появиться).
    override fun onCheckIsTextEditor(): Boolean = wantsKeyboard()

    override fun onKeyDown(keyCode: Int, event: KeyEvent): Boolean {
        if (wantsKeyboard() && keyToText(event)) return true
        return super.onKeyDown(keyCode, event)
    }

    // Клавиша с физической клавиатуры или IME -> символ для полей. true - клавиша использована.
    private fun keyToText(event: KeyEvent): Boolean {
        if (!wantsKeyboard()) return false
        return when (event.keyCode) {
            KeyEvent.KEYCODE_DEL -> { handleTextChar('\b'); true }
            KeyEvent.KEYCODE_ENTER -> { handleTextChar('\n'); true }
            else -> {
                val u = event.unicodeChar
                if (u != 0) { handleTextChar(u.toChar()); true } else false
            }
        }
    }

    // ---------- Опрос сервера ----------

    private fun needsPolling(): Boolean {
        if (Net.token.isEmpty()) return false
        return screen == Screen.WAIT ||
               (live && screen == Screen.EDITOR) ||
               (online && screen == Screen.GAME && !gameOver) ||
               (screen == Screen.CHAT && chatBase().isNotEmpty()) ||
               chatBase().isNotEmpty()
    }

    private fun startPolling() {
        mainHandler.removeCallbacks(pollTick)
        mainHandler.post(pollTick)
    }

    private fun stopPolling() = mainHandler.removeCallbacks(pollTick)

    private fun pollOnline() {
        if (Net.token.isEmpty() || pollBusy) return
        pollCount++
        when {
            screen == Screen.WAIT -> {
                pollBusy = true
                Net.call("GET", "status") { r ->
                    pollBusy = false
                    if (expired(r)) return@call
                    if (r.ok) {
                        val gid = r.obj().str("gameId")
                        if (gid.isNotEmpty()) enterOnlineGame(gid)
                    }
                }
            }
            live && screen == Screen.EDITOR -> {
                pollBusy = true
                Net.call("GET", "rooms/$liveId") { r ->
                    pollBusy = false
                    if (expired(r)) return@call
                    when {
                        r.ok -> { applyLive(r.obj()); refresh() }
                        r.status == 404 -> liveClosed()
                    }
                }
            }
            online && screen == Screen.GAME && !gameOver -> {
                pollBusy = true
                Net.call("GET", "games/$gameId") { r ->
                    pollBusy = false
                    if (expired(r)) return@call
                    if (r.ok) { syncOnline(parseView(r.obj())); refresh() }
                }
            }
        }
        if (pollCount % 2 == 0) chatPoll()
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
                downLx = lx
                downLy = ly
                touchMoved = false
                chatDrag = 0f
                palDrag = 0f
                palTouch = screen == Screen.EDITOR && lx >= 504 && lx < 668 &&
                           ly >= PAL_TOP && ly < PAL_TOP + PAL_VISIBLE * PAL_ROW
                pressRow = if (screen == Screen.CHAT && ly >= CHAT_TOP && ly < CHAT_TOP + CHAT_ROWS * CHAT_ROW_H && lx >= 20 && lx < 660)
                    ((ly - CHAT_TOP) / CHAT_ROW_H).toInt() else -1
                if (pressRow >= 0) mainHandler.postDelayed(longPress, 450L)
                val x = lx.toInt()
                val y = ly.toInt()
                if (x < 0 || y < 0 || x >= LW || y >= LH) return true  // клик по фону
                handleClick(x, y)
                refresh()
            }
            MotionEvent.ACTION_MOVE -> {
                if (abs(lx - downLx) > 14 || abs(ly - downLy) > 14) {
                    touchMoved = true
                    mainHandler.removeCallbacks(longPress)
                }
                if (palTouch) scrollPalette(ly - lastTouchLy)
                if (screen == Screen.CHAT && touchMoved) scrollChat(ly - lastTouchLy)
                lastTouchLy = ly
                invalidate()
            }
            MotionEvent.ACTION_UP, MotionEvent.ACTION_CANCEL -> {
                mainHandler.removeCallbacks(longPress)
                palTouch = false
                pressRow = -1
            }
        }
        return true
    }

    // Палитра: в режиме "каждый свою половину" только фигуры своего цвета и ластик (как в версии для Windows).
    private fun palIndices(): List<Int> {
        val filter = live && editEach
        return PALETTE.indices.filter { !filter || PALETTE[it] == '.' || isWhitePiece(PALETTE[it]) == editZoneWhite }
    }

    // Прокрутка палитры: каждые 40 логических пикселей сдвигают список на одну строку.
    // Палец вниз - список едет вниз (видны строки выше), палец вверх - вниз по списку.
    private fun scrollPalette(dy: Float) {
        val maxScroll = maxOf(0, palIndices().size - PAL_VISIBLE)
        palDrag += dy
        while (palDrag >= PAL_ROW) {
            if (palScroll > 0) palScroll--
            palDrag -= PAL_ROW
        }
        while (palDrag <= -PAL_ROW) {
            if (palScroll < maxScroll) palScroll++
            palDrag += PAL_ROW
        }
        invalidate()
    }

    // Прокрутка чата пальцем: каждая строка - одно сообщение. Вниз - старее.
    private fun scrollChat(dy: Float) {
        chatDrag += dy
        while (chatDrag >= CHAT_ROW_H) {
            chatDrag -= CHAT_ROW_H
            chatOffset = (chatOffset + 1).coerceAtMost((chat.size - CHAT_ROWS).coerceAtLeast(0))
        }
        while (chatDrag <= -CHAT_ROW_H) {
            chatDrag += CHAT_ROW_H
            chatOffset = (chatOffset - 1).coerceAtLeast(0)
        }
        invalidate()
    }

    private fun handleClick(x: Int, y: Int) {
        // Окно подтверждения перехватывает все нажатия.
        if (confirmKind != 0) {
            if (confirmYesButton().contains(x, y)) confirmYes()
            else if (confirmNoButton().contains(x, y)) confirmKind = 0
            refresh()
            return
        }
        if (clickAdmin(x, y)) return
        when (screen) {
            Screen.MODE -> clickMode(x, y)
            Screen.BOTSETUP -> clickBotSetup(x, y)
            Screen.EDITOR -> clickEditor(x, y)
            Screen.GAME -> clickGame(x, y)
            Screen.SETTINGS -> clickSettings(x, y)
            Screen.AUTH -> clickAuth(x, y)
            Screen.WAIT -> clickWait(x, y)
            Screen.ROOMS -> clickRooms(x, y)
            Screen.ROOMSETUP -> clickRoomSetup(x, y)
            Screen.CHAT -> clickChat(x, y)
        }
        refresh()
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
            live = false
            screen = Screen.EDITOR
        } else if (modeButton(3).contains(x, y)) {  // онлайн
            openOnline()
        } else if (modeButton(4).contains(x, y)) {  // настройки
            screen = Screen.SETTINGS
        }
    }

    private fun clickSettings(x: Int, y: Int) {
        if (settingsLangButton().contains(x, y)) I18n.toggle(appCtx)
        else if (settingsBackButton().contains(x, y)) screen = Screen.MODE
    }

    private fun clickBotSetup(x: Int, y: Int) {
        for (i in 0 until 3) if (menuLevelButton(i).contains(x, y)) menuLevel = i + 1
        for (i in 0 until 2) if (menuColorButton(i).contains(x, y)) menuWhite = (i == 0)
        if (menuStartButton().contains(x, y)) startGame()
        if (setupBackButton().contains(x, y)) screen = Screen.MODE
    }

    private fun clickEditor(x: Int, y: Int) {
        val pal = palIndices()
        for (v in 0 until PAL_VISIBLE) {
            if (palScroll + v < pal.size && paletteButton(v).contains(x, y)) palSel = pal[palScroll + v]
        }

        if (live) {
            when {
                edClearButton().contains(x, y) -> liveClear()
                edTurnButton().contains(x, y) -> sendLiveEdit(if (editWhite) "{\"startWhite\":false}" else "{\"startWhite\":true}")
                edBackButton().contains(x, y) -> leaveLive()
                edReadyButton().contains(x, y) -> toggleReadyLive()
                chatButton().contains(x, y) -> openChat(Screen.EDITOR)
            }
        } else {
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
        }

        if (x >= EDIT_X && y >= EDIT_Y && x < EDIT_X + 8 * ECELL && y < EDIT_Y + 8 * ECELL) {
            val col = (x - EDIT_X) / ECELL
            val row = (y - EDIT_Y) / ECELL
            placeOnEditor(editView(row, col))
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
                if (online) {
                    if (gameOver) leaveOnlineGame() else confirmKind = 1  // выход из живой партии спрашиваем
                } else {
                    screen = Screen.MODE
                }
            }
            !online && newGameButton().contains(x, y) -> resetGame()
            online && !gameOver && surrenderButton().contains(x, y) -> confirmKind = 2
            online && chatButton().contains(x, y) -> openChat(Screen.GAME)
            x >= BOARD_X && y >= BOARD_Y && x < BOARD_X + 8 * CELL && y < BOARD_Y + 8 * CELL -> {
                val col = (x - BOARD_X) / CELL
                val row = (y - BOARD_Y) / CELL
                onBoardClick(viewSquare(row, col))
            }
        }
    }

    private fun clickAuth(x: Int, y: Int) {
        when {
            authNickRect().contains(x, y) -> authField = 0
            authPassRect().contains(x, y) -> authField = 1
            authToggleButton().contains(x, y) -> { authRegister = !authRegister; authMsg = "" }
            authSubmitButton().contains(x, y) -> doAuth()
            authBackButton().contains(x, y) -> screen = Screen.MODE
        }
    }

    private fun clickWait(x: Int, y: Int) {
        if (waitCancelButton().contains(x, y)) {
            stopPolling()
            Net.call("DELETE", "rooms/$waitRoomId") { }
            enterOnlineMenu()
        }
    }

    private fun clickRooms(x: Int, y: Int) {
        when {
            backButton().contains(x, y) -> screen = Screen.MODE
            roomsNewButton().contains(x, y) -> {
                onlineMsg = ""
                roomEach = false
                roomWhite = true
                roomCasual = true
                screen = Screen.ROOMSETUP
            }
            roomsRefreshButton().contains(x, y) -> openRooms()
            resumeGameId.isNotEmpty() && roomsResumeButton().contains(x, y) -> enterOnlineGame(resumeGameId)
            roomsLogoutButton().contains(x, y) -> logout()
            else -> {
                for (v in 0 until 6) {
                    val idx = roomScroll + v
                    if (idx < rooms.size && roomRowButton(v).contains(x, y)) {
                        joinRoomAt(idx)
                        return
                    }
                }
            }
        }
    }

    private fun clickRoomSetup(x: Int, y: Int) {
        when {
            backButton().contains(x, y) -> openRooms()
            roomSetupKindButton().contains(x, y) -> roomCasual = !roomCasual
            !roomCasual && roomSetupModeButton().contains(x, y) -> roomEach = !roomEach
            roomSetupColorButton(roomCasual).contains(x, y) -> roomWhite = !roomWhite
            roomSetupNextButton(roomCasual).contains(x, y) -> {
                if (roomCasual) createCasual(roomWhite) else createLiveRoom()
            }
        }
    }

    private fun clickChat(x: Int, y: Int) {
        // Открыта панель реакций: эмодзи ставит реакцию, любое другое нажатие её закрывает.
        val pick = chat.firstOrNull { it.id == pickId }
        if (pick != null) {
            val p = chatPickerRect(pickX, pickY)
            for (i in CHAT_EMOJI.indices) {
                if (chatEmojiRect(p, i).contains(x, y)) {
                    pickId = -1
                    chatReact(pick.id, i)
                    return
                }
            }
            pickId = -1
            return
        }
        when {
            backButton().contains(x, y) -> screen = chatBackScreen
            chatSendButton().contains(x, y) -> chatSend()
            chatInputRect().contains(x, y) -> updateKeyboard()
        }
    }

    override fun onDetachedFromWindow() {
        cancelBot()
        stopPolling()
        // Закрыли окно во время онлайн-партии - это сдача; живая комната закрывается (как в exe).
        if (online && !gameOver) resignOnline()
        if (live && liveId.isNotEmpty() && Net.token.isNotEmpty()) Net.call("DELETE", "rooms/$liveId") { }
        super.onDetachedFromWindow()
    }
}
