package com.gimranmul.chess

import android.content.Context

// Язык интерфейса: русский (по умолчанию) или английский.
// В коде все тексты русские; перевод - точное совпадение строки со словарём.
// Составные строки собираются из кусков, и каждый кусок переводится отдельно (как trs() в okak.cpp).
object I18n {
    var english = false

    private val dict: Map<String, String> = mapOf(
        // Названия фигур в админ-панели
        "Король" to "King", "Ферзь" to "Queen", "Ладья" to "Rook", "Слон" to "Bishop", "Конь" to "Knight",
        "Пешка" to "Pawn", "Паладин" to "Paladin", "Валькирия" to "Valkyrie", "Кентавр" to "Centaur",
        "Командир" to "Commander", "Кузнечик" to "Grasshopper", "Хамелеон" to "Chameleon", "Пегас" to "Pegasus",
        "Обратная пешка" to "Reverse pawn", "Стена" to "Wall",
        // Фигуры и оценки ходов
        "Учебный" to "Book", "Бриллиантовый" to "Brilliant", "Отличный" to "Great",
        "Превосходный" to "Best", "Хороший" to "Good", "Неточность" to "Inaccuracy",
        "Ошибка" to "Mistake", "Зевок" to "Blunder", "Пропуск выигрышной позиции" to "Missed win",
        "Лёгкий" to "Easy", "Средний" to "Medium", "Трудный" to "Hard",
        "Белый король" to "White King", "Белый ферзь" to "White Queen", "Белая ладья" to "White Rook",
        "Белый слон" to "White Bishop", "Белый конь" to "White Knight", "Белая пешка" to "White Pawn",
        "Белый пегас" to "White Pegasus", "Белая валькирия" to "White Valkyrie", "Белый кентавр" to "White Centaur",
        "Белый паладин" to "White Paladin", "Белый кузнечик" to "White Grasshopper", "Белый хамелеон" to "White Chameleon",
        "Белый командир" to "White Commander", "Белая обр. пешка" to "White reverse pawn", "Белая стена" to "White Wall",
        "Чёрный король" to "Black King", "Чёрный ферзь" to "Black Queen", "Чёрная ладья" to "Black Rook",
        "Чёрный слон" to "Black Bishop", "Чёрный конь" to "Black Knight", "Чёрная пешка" to "Black Pawn",
        "Чёрный пегас" to "Black Pegasus", "Чёрная валькирия" to "Black Valkyrie", "Чёрный кентавр" to "Black Centaur",
        "Чёрный паладин" to "Black Paladin", "Чёрный кузнечик" to "Black Grasshopper", "Чёрный хамелеон" to "Black Chameleon",
        "Чёрный командир" to "Black Commander", "Чёрная обр. пешка" to "Black reverse pawn", "Чёрная стена" to "Black Wall",
        "Ластик" to "Eraser",

        // Статусы партии
        "Пат! Ничья." to "Stalemate! Draw.", "Мат! Победили чёрные." to "Checkmate! Black wins.",
        "Мат! Победили белые." to "Checkmate! White wins.", "Мат! Бот победил." to "Checkmate! The bot wins.",
        "Мат! Вы победили!" to "Checkmate! You win!", "Мат! Вы проиграли." to "Checkmate! You lost.",
        "Ничья: троекратное повторение позиции." to "Draw: threefold repetition.",
        "Ничья: недостаточно фигур для мата." to "Draw: insufficient material.",
        "Ход белых." to "White to move.", "Ход чёрных." to "Black to move.",
        "Ход белых. Шах!" to "White to move. Check!", "Ход чёрных. Шах!" to "Black to move. Check!",
        "Бот думает..." to "The bot is thinking...", "Ваш ход. Шах!" to "Your move. Check!", "Ваш ход." to "Your move.",
        "Ход соперника. Шах!" to "Opponent's move. Check!", "Ход соперника." to "Opponent's move.",
        "Ход белых" to "White move", "Ход чёрных" to "Black move", ": анализ..." to ": analysing...",
        "Соперник вышел из партии. Вы победили!" to "The opponent left the game. You win!",
        "Вы вышли из партии: поражение." to "You left the game: defeat.",
        "Вы сдались: поражение." to "You resigned: defeat.",
        "Партию завершил администратор: вы победили." to "The administrator ended the game: you win.",
        "Партию завершил администратор: поражение." to "The administrator ended the game: defeat.",
        "Партию завершил администратор: ничья." to "The administrator ended the game: draw.",

        // Правила и подсказки
        "Поставьте хотя бы одну фигуру." to "Place at least one piece.",
        "Поставьте белого короля или паладина - без королевской фигуры начать нельзя." to
            "Place a white king or paladin - the game cannot start without a royal piece.",
        "Поставьте чёрного короля или паладина - без королевской фигуры начать нельзя." to
            "Place a black king or paladin - the game cannot start without a royal piece.",
        "Король противника уже под шахом - такая позиция невозможна." to
            "The opponent's king is already in check - such a position is impossible.",
        "Ставьте фигуры только в своей половине доски." to "Place pieces only on your half of the board.",
        "В своей половине доски - только фигуры вашего цвета." to "Your half of the board - only pieces of your colour.",
        "Пешки нельзя ставить на первую и последнюю горизонталь." to "Pawns cannot be placed on the first or last rank.",
        "Пешки нельзя ставить на первую и последнюю горизонталь" to "Pawns cannot be placed on the first or last rank",
        "У этой стороны уже есть король или паладин - больше одной такой фигуры нельзя." to
            "This side already has a king or paladin - only one is allowed.",
        "У этой стороны уже есть король или паладин - больше одной такой фигуры нельзя" to
            "This side already has a king or paladin - only one is allowed",
        "Пешки нельзя ставить на первую и последнюю горизонталь." to "Pawns cannot be placed on the first or last rank.",

        // Главное меню и настройки
        "ШАХМАТЫ" to "CHESS", "С ботом" to "vs Bot", "Вдвоём (на одном устройстве)" to "Two players (one device)",
        "Кастомный режим" to "Custom mode", "Настройки" to "Settings", "Онлайн (против игроков)" to "Online (vs players)",
        "НАСТРОЙКИ" to "SETTINGS", "Язык: Русский" to "Language: English", "Language: English" to "Language: English",
        "Назад" to "Back", "Игра с ботом" to "Play vs bot", "Уровень бота" to "Bot level", "Ваш цвет" to "Your colour",
        "Белые" to "White", "Чёрные" to "Black", "Начать игру" to "Start game", "Очистить" to "Clear",
        "Стандарт" to "Standard", "Ходят: белые" to "White to move", "Ходят: чёрные" to "Black to move",
        "Снять готовность" to "Cancel ready", "Готово" to "Ready", "Создать комнату" to "Create room",
        "Играть с ботом" to "Play vs bot", "Играть вдвоём" to "Play two players", "В меню" to "Menu",
        "Новая игра" to "New game", "Перевес: +" to "Advantage: +", "Взято белыми" to "Captured by white",
        "Взято чёрными" to "Captured by black", "Чат" to "Chat", "Отправить" to "Send",

        // Вход в аккаунт
        "ВХОД В АККАУНТ" to "LOG IN", "Никнейм" to "Nickname", "Пароль" to "Password",
        "Уже есть аккаунт? Войти" to "Already have an account? Log in",
        "Нет аккаунта? Регистрация" to "No account? Sign up", "Зарегистрироваться" to "Sign up", "Войти" to "Log in",
        "Введите ник и пароль." to "Enter nickname and password.", "Не удалось войти." to "Could not log in.",
        "Ник: 3-16 символов, буквы, цифры или _." to "Nickname: 3-16 characters, letters, digits or _.",
        "Пароль должен быть не короче 4 символов." to "Password must be at least 4 characters.",
        "Нет связи с сервером." to "No connection to the server.",
        "Нет связи с сервером. Проверьте интернет и попробуйте ещё раз." to
            "No connection to the server. Check your internet and try again.",
        "Сессия истекла, войдите снова." to "Session expired, please log in again.",
        "Нужен вход в аккаунт." to "Log in to your account first.",
        "Неверный ник или пароль." to "Wrong nickname or password.",
        "Такой ник уже занят." to "This nickname is already taken.",

        // Ожидание соперника
        "ЖДЁМ СОПЕРНИКА" to "WAITING FOR AN OPPONENT",
        "Комната создана. Соперник увидит её в списке комнат" to "The room is created. The opponent will see it in the room list",
        "на сайте или в приложении. Партия начнётся сама." to "on the website or in the app. The game will start by itself.",
        "Отмена" to "Cancel", "Ждём соперника." to "Waiting for the opponent.",

        // Список комнат
        "КОМНАТЫ" to "ROOMS", "Открытых комнат пока нет" to "No open rooms yet", "Обновить" to "Refresh",
        "Продолжить партию" to "Resume game", "Выйти из аккаунта" to "Log out",
        "Ваша комната (нажмите, чтобы отменить)" to "Your room (tap to cancel)",
        "Ваша комната (нажмите, чтобы открыть)" to "Your room (tap to open)",
        "белые" to "white", "чёрные" to "black", "обычная" to "casual", "кастомная" to "custom", " · занята" to " · taken",
        "Не удалось загрузить список." to "Could not load the list.",
        "Не удалось войти в комнату." to "Could not join the room.", "Комната уже закрыта." to "The room is already closed.",
        "В этой комнате уже есть соперник." to "This room already has an opponent.",
        "Не удалось создать комнату." to "Could not create the room.", "Не удалось открыть партию." to "Could not open the game.",
        "Сервер не принял ход." to "The server did not accept the move.",
        "В комнате уже есть соперник." to "The room already has an opponent.",
        "Вы не участник комнаты." to "You are not a member of this room.",
        "Вы не участник этой комнаты." to "You are not a member of this room.",
        "Вы не участник этой партии." to "You are not a member of this game.",
        "Комната не найдена." to "Room not found.", "Нельзя войти в свою комнату." to "You cannot join your own room.",
        "Сначала отмените свою комнату." to "Cancel your room first.", "У вас уже есть комната." to "You already have a room.",
        "Сначала выйдите из очереди." to "Leave the queue first.", "Сначала завершите текущую партию." to "Finish the current game first.",

        // Новая комната
        "НОВАЯ КОМНАТА" to "NEW ROOM", "Обычная катка (стандартная расстановка)" to "Casual game (standard setup)",
        "Кастомная катка" to "Custom game", "Как ставятся фигуры" to "How pieces are placed",
        "Каждый ставит свою половину" to "Each places their own half",
        "Общая: создатель задаёт всю доску" to "Shared: the creator sets the whole board", "Дальше" to "Next",

        // Живая комната (расстановка)
        "Комната открыта. Соперник увидит её в списке комнат и сможет войти." to
            "The room is open. The opponent will see it in the room list and can join.",
        "Соперник: " to "Opponent: ", "Оба готовы - партия начинается..." to "Both ready - the game is starting...",
        "Вы готовы, ждём соперника." to "You are ready, waiting for the opponent.",
        "Соперник готов. Нажмите «Готово», когда расстановка готова." to "The opponent is ready. Press \"Ready\" when your setup is done.",
        "Ставьте фигуры вместе. Когда готовы - «Готово»." to "Place pieces together. When ready - press \"Ready\".",
        "Комната закрыта: соперник вышел или комната отменена." to "Room closed: the opponent left or the room was cancelled.",
        "Не удалось изменить расстановку." to "Could not change the setup.",
        "Не удалось отметить готовность." to "Could not mark ready.",

        // Партия онлайн
        "Сдаться" to "Resign", "Да" to "Yes", "Нет" to "No",
        "Сдаться и засчитать поражение?" to "Resign and count it as a defeat?",
        "Выйти из партии? Это засчитается как поражение." to "Leave the game? It counts as a defeat.",
        "Партия не найдена." to "Game not found.", "Партия уже окончена." to "The game is already over.",
        "Недопустимый ход." to "Invalid move.", "Выберите фигуру для превращения." to "Choose a piece for the promotion.",
        "Пустое сообщение." to "Empty message.", "Сообщение уже не в чате." to "The message is no longer in the chat.",

        // Чат
        "ЧАТ" to "CHAT", "Сообщений пока нет. Напишите первым!" to "No messages yet. Write the first one!",
        "Напишите сообщение..." to "Write a message...", "Напишите сообщение." to "Write a message.",
        "Не удалось отправить сообщение." to "Could not send the message.",
        "Не удалось поставить реакцию." to "Could not add the reaction.",
        "Не удалось загрузить чат." to "Could not load the chat.",
        "Нажмите и держите сообщение - поставить реакцию." to "Press and hold a message to add a reaction.",
        "Неизвестная реакция." to "Unknown reaction.",

        // Админ-панель
        "Админ" to "Admin", "Админ-панель" to "Admin panel", "БАН ПО НИКУ" to "BAN BY NICKNAME",
        "Забанить" to "Ban", "Разбанить" to "Unban", "ЗАБАНЕНЫ" to "BANNED", "Пусто" to "Empty",
        "Введите ник." to "Enter a nickname.", "Забанен: " to "Banned: ", "Разбанен: " to "Unbanned: ",
        "ФИГУРЫ И ПАРТИЯ" to "PIECES AND GAME", "Фигура: " to "Piece: ", "Белая" to "White", "Чёрная" to "Black",
        "Выдать фигуру" to "Give piece", "Удалить на клетке" to "Remove on square", "Пропустить ход" to "Skip turn",
        "Контроль: вкл" to "Control: on", "Контроль: выкл" to "Control: off", "Итог: ничья" to "Result: draw",
        "Итог: победа белых" to "Result: white wins", "Итог: победа чёрных" to "Result: black wins",
        "Завершить" to "End game", "Готово." to "Done.", "Укажите клетку, например e4." to "Enter a square, for example e4.",
        "Действие не выполнено." to "Action failed.", "Не удалось выполнить." to "Action failed.",
        "Нет доступа." to "No access.", "Аккаунт заблокирован." to "The account is blocked.",
        "Нельзя заблокировать администратора." to "An administrator cannot be blocked.", "Неверный ник." to "Invalid nickname.",
        "Пустой ник." to "Empty nickname.", "Неверный результат." to "Invalid result.", "Неизвестное действие." to "Unknown action.",
        "Неверная клетка." to "Invalid square.", "Клетка занята." to "The square is occupied.", "Клетка пуста." to "The square is empty.",
        "Неизвестная фигура." to "Unknown piece.", "Неверная фигура." to "Invalid piece.",
        "Слишком много изменений сразу." to "Too many changes at once.",

        // Ошибки сервера (остальные)
        "Ошибка сервера." to "Server error.", "Не найдено." to "Not found.", "Вы не участник этой партии." to "You are not a member of this game.",
        "Сейчас ход соперника." to "It is the opponent's turn now.",
        "Ставьте фигуры только в своей половине доски." to "Place pieces only on your half of the board.",
        "Белые ставят фигуры только на свою половину доски (нижние 4 горизонтали)." to
            "White places pieces only on its half of the board (the lower 4 ranks).",
        "Чёрные ставят фигуры только на свою половину доски (верхние 4 горизонтали)." to
            "Black places pieces only on its half of the board (the upper 4 ranks).",
        "В своей части доски можно ставить только белые фигуры." to "Only white pieces can be placed on your half.",
        "В своей части доски можно ставить только чёрные фигуры." to "Only black pieces can be placed on your half.",
        "Неверный формат расстановки." to "Invalid setup format.", "Неизвестная фигура в расстановке." to "Unknown piece in the setup.",
        "Это фигуры другого цвета." to "These are pieces of the other colour.",
        "Пешки нельзя ставить на первую и последнюю горизонталь." to "Pawns cannot be placed on the first or last rank.",
    )

    private val cache = HashMap<String, String>()

    // Перевод строки на текущий язык: только точное совпадение со словарём, иначе строка без изменений.
    fun t(s: String): String {
        if (!english || s.isEmpty()) return s
        return cache.getOrPut(s) { dict[s] ?: s }
    }

    private const val PREFS = "chess_prefs"

    fun load(ctx: Context) {
        english = ctx.getSharedPreferences(PREFS, Context.MODE_PRIVATE).getBoolean("english", false)
        cache.clear()
    }

    fun save(ctx: Context) {
        ctx.getSharedPreferences(PREFS, Context.MODE_PRIVATE).edit().putBoolean("english", english).apply()
    }

    fun toggle(ctx: Context) {
        english = !english
        cache.clear()
        save(ctx)
    }
}
