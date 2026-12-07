// Шахматы (графический интерфейс, Windows API).
// Режимы:
//   С ботом   : уровни Лёгкий / Средний / Трудный, выбор цвета
//   Вдвоём    : двое играют по очереди на одном устройстве
//   Кастомный : расстановка фигур вручную (не больше одного короля каждого цвета),
//               затем игра вдвоём или с ботом
// Кликните фигуру, затем клетку, куда её нужно поставить. Пешка превращается в ферзя.
// Рокировка: король или паладин с ладьёй или кентавром (король идёт на две клетки, партнёр перепрыгивает).
// Не реализовано взятие на проходе.

#include <windows.h>
#include <winhttp.h>

#include <algorithm>
#include <cstdlib>
#include <array>
#include <cctype>
#include <cmath>
#include <map>
#include <memory>
#include <random>
#include <tuple>
#include <string>
#include <vector>

// GDI+ использует min/max без std::.
using std::min;
using std::max;
#include <gdiplus.h>

#ifdef _MSC_VER
#pragma execution_character_set("utf-8")
#endif

using namespace std;

// ======================= ШАХМАТНЫЙ ДВИЖОК =======================

// Доска: 64 клетки, индекс = row * 8 + col.
// row 0 - восьмая горизонталь (верх), row 7 - первая (низ).
// Белые фигуры - заглавные буквы, чёрные - строчные, '.' - пустая клетка.
// Клетки 0..63, дальше 4 служебные ячейки с правами на рокировку:
// 64 - белые в сторону левого края, 65 - белые вправо, 66 - чёрные влево, 67 - чёрные вправо.
// 'x' - право на рокировку сохранено, любой другой символ - нет.
// Слот 68 - взятие на проходе: 'a'..'h' - файл поля, которое пересекла пешка после двойного хода
// (бить им можно только на следующем ходе), '.' - такого хода нет.
using Board = array<char, 69>;
const int CASTLE_BASE = 64;
const int EP_SLOT = 68;

struct Move {
    int from;
    int to;
    char promo = 0;  // превращение пешки: 'Q', 'R', 'B' или 'N' (0 - без превращения)
};

const int MATE_SCORE = 100000;
const int INF = 1000000;

const int DR_ALL[8] = {-1, -1, -1, 0, 0, 1, 1, 1};
const int DC_ALL[8] = {-1, 0, 1, -1, 1, -1, 0, 1};
const int KN_DR[8] = {-2, -2, -1, -1, 1, 1, 2, 2};
const int KN_DC[8] = {-1, 1, -2, 2, -2, 2, -1, 1};

// Позиционные бонусы (точка зрения белых, row 0 = восьмая горизонталь).
const int PAWN_PST[64] = {
     0,   0,   0,   0,   0,   0,   0,   0,
    50,  50,  50,  50,  50,  50,  50,  50,
    10,  10,  20,  30,  30,  20,  10,  10,
     5,   5,  10,  25,  25,  10,   5,   5,
     0,   0,   0,  20,  20,   0,   0,   0,
     5,  -5, -10,   0,   0, -10,  -5,   5,
     5,  10,  10, -20, -20,  10,  10,   5,
     0,   0,   0,   0,   0,   0,   0,   0};

const int KNIGHT_PST[64] = {
    -50, -40, -30, -30, -30, -30, -40, -50,
    -40, -20,   0,   0,   0,   0, -20, -40,
    -30,   0,  10,  15,  15,  10,   0, -30,
    -30,   5,  15,  20,  20,  15,   5, -30,
    -30,   0,  15,  20,  20,  15,   0, -30,
    -30,   5,  10,  15,  15,  10,   5, -30,
    -40, -20,   0,   5,   5,   0, -20, -40,
    -50, -40, -30, -30, -30, -30, -40, -50};

mt19937 rng(random_device{}());

bool isWhitePiece(char p) { return p >= 'A' && p <= 'Z'; }
bool isWall(char p) { return p == 'W' || p == 'w'; }  // стена: её не берут пешки, кузнечик через неё не прыгает
bool inside(int r, int c) { return r >= 0 && r < 8 && c >= 0 && c < 8; }

int pieceValue(char t) {  // t - заглавная буква фигуры
    switch (t) {
        case 'P': return 100;
        case 'N': return 320;
        case 'B': return 330;
        case 'R': return 500;
        case 'Q': return 900;
        case 'G': return 800;   // пегас (около 8 пешек)
        case 'J': return 200;   // кузнечик (2 пешки)
        case 'V': return 1200;  // валькирия (около 12 пешек)
        case 'C': return 850;   // кентавр (около 8,5 пешек)
        case 'H': return 350;   // хамелеон (около 3,5 пешек)
        case 'M': return 250;   // командир отряда (2,5 пешки)
        case 'Y': return 150;   // обратная пешка (1,5 пешки)
        case 'W': return 150;   // стена (1,5 пешки)
        default:  return 0;  // король
    }
}

int victimValue(char p) {
    if (p == '.') return 0;
    return pieceValue(static_cast<char>(toupper(static_cast<unsigned char>(p))));
}

// Рокировка: король или паладин на исходной клетке (колонка e) и ладья или кентавр в углу той же
// горизонтали. grant = true - выдать права по текущей расстановке, false - только отобрать утраченные.
void updateCastlingRights(Board& b, bool grant) {
    for (int s = 0; s < 2; s++) {
        bool white = (s == 0);
        int row = white ? 7 : 0;
        char k1 = white ? 'K' : 'k', k2 = white ? 'A' : 'a';
        char r1 = white ? 'R' : 'r', r2 = white ? 'C' : 'c';
        char castler = b[row * 8 + 4];
        for (int side = 0; side < 2; side++) {
            char partner = b[row * 8 + (side == 0 ? 0 : 7)];
            bool ok = (castler == k1 || castler == k2) && (partner == r1 || partner == r2);
            char& flag = b[CASTLE_BASE + s * 2 + side];
            if (grant) flag = ok ? 'x' : '.';
            else if (!ok) flag = '.';
        }
    }
}

Board startBoard() {
    const char* rows[8] = {
        "rnbqkbnr", "pppppppp", "........", "........",
        "........", "........", "PPPPPPPP", "RNBQKBNR"};
    Board b{};
    b.fill('.');
    for (int r = 0; r < 8; r++)
        for (int c = 0; c < 8; c++)
            b[r * 8 + c] = rows[r][c];
    updateCastlingRights(b, true);
    return b;
}

Board emptyBoard() {
    Board b{};
    b.fill('.');
    return b;
}

// Выполнить ход (без проверки легальности). Пешка, дошедшая до края, становится ферзём.
Board applyMove(const Board& b, Move m) {
    Board nb = b;
    char p = b[m.from];
    // Рокировка: король/паладин сдвигается на две клетки по горизонтали, ладья/кентавр перепрыгивает через него.
    if ((p == 'K' || p == 'k' || p == 'A' || p == 'a') && m.from / 8 == m.to / 8 &&
        std::abs(m.to % 8 - m.from % 8) == 2) {
        int partnerSq = (m.from / 8) * 8 + (m.to > m.from ? 7 : 0);
        nb[(m.from + m.to) / 2] = b[partnerSq];
        nb[partnerSq] = '.';
    }
    // Взятие на проходе: пешка уходит по диагонали на пустое поле, которое пересёк вражеский двойной ход,
    // а сама вражеская пешка снимается (она стоит на той же строке, что и ходящая пешка).
    bool pawnType = (p == 'P' || p == 'J' || p == 'p' || p == 'j');
    if (pawnType && m.from % 8 != m.to % 8 && b[m.to] == '.' &&
        b[EP_SLOT] == static_cast<char>('a' + m.to % 8) && m.to / 8 == (isWhitePiece(p) ? 2 : 5))
        nb[(m.from / 8) * 8 + m.to % 8] = '.';
    nb[m.to] = p;
    nb[m.from] = '.';
    nb[EP_SLOT] = '.';
    if (pawnType && std::abs(m.to - m.from) == 16)  // двойной ход пешки: открываем взятие на проходе
        nb[EP_SLOT] = static_cast<char>('a' + m.to % 8);
    if (m.promo != 0 && (p == 'P' || p == 'p' || p == 'J' || p == 'j' || p == 'H' || p == 'h' ||
                         p == 'Y' || p == 'y' || p == 'M' || p == 'm'))
        nb[m.to] = isWhitePiece(p) ? m.promo : static_cast<char>(tolower(static_cast<unsigned char>(m.promo)));
    else if (p == 'P' && m.to / 8 == 0) nb[m.to] = 'Q';
    else if (p == 'p' && m.to / 8 == 7) nb[m.to] = 'q';
    updateCastlingRights(nb, false);
    return nb;
}

// Ход пешки (или кузнечика). На последней горизонтали - варианты превращения:
// пешка - в ферзя, ладью, слона или коня; кузнечик - только в ладью, слона или коня.
void addPawnMove(vector<Move>& out, int from, int to, bool grasshopper) {
    if (to / 8 == 0 || to / 8 == 7) {
        if (grasshopper) {
            for (char pr : {'R', 'B', 'N'}) out.push_back({from, to, pr});
        } else {
            for (char pr : {'Q', 'R', 'B', 'N'}) out.push_back({from, to, pr});
        }
    } else {
        out.push_back({from, to});
    }
}

// Ход фигуры, которая может превращаться (обратная пешка, командир): на последней горизонтали - выбор фигуры.
void addPromotingMove(vector<Move>& out, int from, int to, bool white) {
    if (to / 8 == (white ? 0 : 7)) {  // только на дальней от своей стороны горизонтали
        for (char pr : {'Q', 'R', 'B', 'N'}) out.push_back({from, to, pr});
    } else {
        out.push_back({from, to});
    }
}

// Псевдолегальные ходы: не учитывают, остаётся ли свой король под шахом.
void genPseudo(const Board& b, bool white, vector<Move>& out) {
    for (int i = 0; i < 64; i++) {
        char p = b[i];
        if (p == '.' || isWhitePiece(p) != white) continue;

        int r = i / 8, c = i % 8;
        char t = static_cast<char>(toupper(static_cast<unsigned char>(p)));

        if (t == 'P' || t == 'J') {
            bool grass = (t == 'J');
            int dir = white ? -1 : 1;
            int startRow = white ? 6 : 1;
            int nr = r + dir;
            if (inside(nr, c) && b[nr * 8 + c] == '.') {
                addPawnMove(out, i, nr * 8 + c, grass);
                if (r == startRow && b[(r + 2 * dir) * 8 + c] == '.')
                    out.push_back({i, (r + 2 * dir) * 8 + c});
            } else if (grass && inside(nr, c) && inside(r + 2 * dir, c) && !isWall(b[nr * 8 + c]) &&
                       b[(r + 2 * dir) * 8 + c] == '.') {
                // Кузнечик: через одну фигуру на пути перепрыгивает на две клетки.
                addPawnMove(out, i, (r + 2 * dir) * 8 + c, grass);
            }
            for (int dc = -1; dc <= 1; dc += 2) {
                int nc = c + dc;
                if (!inside(nr, nc)) continue;
                char target = b[nr * 8 + nc];
                if (target != '.' && isWhitePiece(target) != white && !isWall(target))
                    addPawnMove(out, i, nr * 8 + nc, grass);
            }
            // Взятие на проходе: вражеская пешка только что дошла двойным ходом до соседней клетки.
            if (b[EP_SLOT] >= 'a' && b[EP_SLOT] <= 'h') {
                int epCol = b[EP_SLOT] - 'a';
                int epSq = nr * 8 + epCol;
                if (inside(nr, epCol) && std::abs(epCol - c) == 1 && b[epSq] == '.') {
                    char victim = b[r * 8 + epCol];
                    char vt = static_cast<char>(toupper(static_cast<unsigned char>(victim)));
                    if (victim != '.' && isWhitePiece(victim) != white && (vt == 'P' || vt == 'J'))
                        out.push_back({i, epSq});
                }
            }
        } else if (t == 'N' || t == 'G' || t == 'V' || t == 'C' || t == 'A') {  // конь (пегас, валькирия, кентавр и паладин тоже ходят как конь)
            for (int k = 0; k < 8; k++) {
                int nr = r + KN_DR[k], nc = c + KN_DC[k];
                if (!inside(nr, nc)) continue;
                char target = b[nr * 8 + nc];
                if (target == '.' || isWhitePiece(target) != white)
                    out.push_back({i, nr * 8 + nc});
            }
        } else if (t == 'K' || t == 'M') {  // командир ходит на соседнюю клетку, как король (но королём не является)
            for (int k = 0; k < 8; k++) {
                int nr = r + DR_ALL[k], nc = c + DC_ALL[k];
                if (!inside(nr, nc)) continue;
                char target = b[nr * 8 + nc];
                // Командир не ломает стену (стену берут только фигуры, отличные от пешек и командира).
                if (target == '.' || (isWhitePiece(target) != white && !(t == 'M' && isWall(target)))) {
                    if (t == 'M') addPromotingMove(out, i, nr * 8 + nc, white);
                    else out.push_back({i, nr * 8 + nc});
                }
            }
        }
        if (t == 'A') {  // паладин ходит ещё и как король (на соседнюю клетку)
            for (int k = 0; k < 8; k++) {
                int nr = r + DR_ALL[k], nc = c + DC_ALL[k];
                if (!inside(nr, nc)) continue;
                char target = b[nr * 8 + nc];
                if (target == '.' || isWhitePiece(target) != white)
                    out.push_back({i, nr * 8 + nc});
            }
        }
        if (t == 'B' || t == 'R' || t == 'Q' || t == 'G' || t == 'V' || t == 'C' || t == 'H' || t == 'W') {  // скользящие фигуры (пегас и хамелеон - как слон, валькирия - как ферзь, стена - по горизонтали)
            for (int k = 0; k < 8; k++) {
                bool diagonal = DR_ALL[k] != 0 && DC_ALL[k] != 0;
                if ((t == 'B' || t == 'G' || t == 'H') && !diagonal) continue;
                if (t == 'W' && DR_ALL[k] != 0) continue;  // стена ходит только влево и вправо
                if ((t == 'R' || t == 'C') && diagonal) continue;  // ладья и кентавр - только прямо
                int nr = r + DR_ALL[k], nc = c + DC_ALL[k];
                while (inside(nr, nc)) {
                    char target = b[nr * 8 + nc];
                    if (target == '.') {
                        out.push_back({i, nr * 8 + nc});
                    } else {
                        if (isWhitePiece(target) != white)
                            out.push_back({i, nr * 8 + nc});
                        break;
                    }
                    nr += DR_ALL[k];
                    nc += DC_ALL[k];
                }
            }
        }
        if (t == 'Y') {  // обратная пешка: ходит на одну клетку по диагонали только вперёд (на пустое поле),
                         // бьёт на одну клетку прямо вперёд
            int fwd = white ? -1 : 1;
            int nr = r + fwd;
            if (inside(nr, c) && b[nr * 8 + c] != '.' && isWhitePiece(b[nr * 8 + c]) != white && !isWall(b[nr * 8 + c]))
                addPromotingMove(out, i, nr * 8 + c, white);
            for (int dc = -1; dc <= 1; dc += 2) {
                int nc = c + dc;
                if (inside(nr, nc) && b[nr * 8 + nc] == '.')
                    addPromotingMove(out, i, nr * 8 + nc, white);
            }
        }
        if (t == 'H') {  // хамелеон ходит ещё и на одну клетку вперёд, как пешка (без взятия)
            int dir = white ? -1 : 1;
            int startRow = white ? 6 : 1;
            int nr = r + dir;
            if (inside(nr, c) && b[nr * 8 + c] == '.') {
                if (nr == 0 || nr == 7) {  // превращение, как у пешки
                    for (char pr : {'Q', 'R', 'B', 'N'}) out.push_back({i, nr * 8 + c, pr});
                } else {
                    out.push_back({i, nr * 8 + c});
                }
                if (r == startRow && b[(r + 2 * dir) * 8 + c] == '.')
                    out.push_back({i, (r + 2 * dir) * 8 + c});
            }
        }
    }
}

// Королевская фигура стороны: король (K) или паладин (A), на доске может быть только одна.
int findKing(const Board& b, bool white) {
    char king = white ? 'K' : 'k';
    char paladin = white ? 'A' : 'a';
    for (int i = 0; i < 64; i++)
        if (b[i] == king || b[i] == paladin) return i;
    return -1;
}

// Фигура p стороны white с буквой типа type (заглавной).
bool isKind(char p, bool white, char type) {
    return p == (white ? type : static_cast<char>(tolower(static_cast<unsigned char>(type))));
}

// Атакована ли клетка sq фигурами стороны byWhite. Ищем атакующих от клетки назад,
// без генерации всех ходов противника (это намного быстрее).
bool isSquareAttacked(const Board& b, int sq, bool byWhite) {
    int r = sq / 8, c = sq % 8;

    // Пешки: белая атакует вверх, значит бьёт её пешка с ряда r+1.
    int pr = byWhite ? r + 1 : r - 1;
    if (inside(pr, 0)) {
        for (int dc = -1; dc <= 1; dc += 2) {
            int pc = c + dc;
            if (inside(pr, pc) && (isKind(b[pr * 8 + pc], byWhite, 'P') || isKind(b[pr * 8 + pc], byWhite, 'J')))
                return true;
        }
    }
    // Обратная пешка бьёт прямо вперёд: атакует клетку, если стоит прямо позади неё.
    {
        int yr = byWhite ? r + 1 : r - 1;
        if (inside(yr, c) && isKind(b[yr * 8 + c], byWhite, 'Y')) return true;
    }

    // Прыгающие фигуры: конь, пегас, валькирия, кентавр.
    for (int k = 0; k < 8; k++) {
        int nr = r + KN_DR[k], nc = c + KN_DC[k];
        if (!inside(nr, nc)) continue;
        char p = b[nr * 8 + nc];
        if (isKind(p, byWhite, 'N') || isKind(p, byWhite, 'G') ||
            isKind(p, byWhite, 'V') || isKind(p, byWhite, 'C') || isKind(p, byWhite, 'A'))
            return true;
    }

    // Король (соседние клетки). Командир бьёт соседние клетки, кроме стены.
    bool wallHere = isWall(b[sq]);
    for (int k = 0; k < 8; k++) {
        int nr = r + DR_ALL[k], nc = c + DC_ALL[k];
        if (!inside(nr, nc)) continue;
        if (isKind(b[nr * 8 + nc], byWhite, 'K') || isKind(b[nr * 8 + nc], byWhite, 'A') ||
            (!wallHere && isKind(b[nr * 8 + nc], byWhite, 'M')))
            return true;
    }

    // Скользящие фигуры по лучам: диагонали (слон, пегас, ферзь, валькирия)
    // и прямые линии (ладья, кентавр, ферзь, валькирия).
    for (int k = 0; k < 8; k++) {
        bool diagonal = DR_ALL[k] != 0 && DC_ALL[k] != 0;
        int nr = r + DR_ALL[k], nc = c + DC_ALL[k];
        while (inside(nr, nc)) {
            char p = b[nr * 8 + nc];
            if (p != '.') {
                bool hit = diagonal
                               ? (isKind(p, byWhite, 'B') || isKind(p, byWhite, 'G') ||
                                  isKind(p, byWhite, 'Q') || isKind(p, byWhite, 'V') ||
                                  isKind(p, byWhite, 'H'))
                               : (isKind(p, byWhite, 'R') || isKind(p, byWhite, 'C') ||
                                  isKind(p, byWhite, 'Q') || isKind(p, byWhite, 'V') ||
                                  (DR_ALL[k] == 0 && isKind(p, byWhite, 'W')));
                if (hit) return true;
                break;
            }
            nr += DR_ALL[k];
            nc += DC_ALL[k];
        }
    }
    return false;
}

// Атакован ли король стороны white противником.
bool isInCheck(const Board& b, bool white) {
    int king = findKing(b, white);
    if (king < 0) return false;
    return isSquareAttacked(b, king, !white);
}

// Легальные ходы: после хода свой король не должен оказаться под шахом.
vector<Move> legalMoves(const Board& b, bool white) {
    vector<Move> pseudo, legal;
    genPseudo(b, white, pseudo);
    int king = findKing(b, white);
    for (const Move& m : pseudo) {
        Board nb = applyMove(b, m);
        int k = (king == m.from) ? m.to : king;  // если ходит король, его новая клетка
        if (k < 0 || !isSquareAttacked(nb, k, !white)) legal.push_back(m);
    }

    // Рокировка (король или паладин + ладья или кентавр). Нельзя, если король под шахом,
    // между фигурами есть кто-то или король проходит/становится на атакованную клетку.
    int row = white ? 7 : 0, home = row * 8 + 4;
    if (king == home) {
        for (int side = 0; side < 2; side++) {
            if (b[CASTLE_BASE + (white ? 0 : 2) + side] != 'x') continue;
            int step = side == 0 ? -1 : 1;
            int rookCol = side == 0 ? 0 : 7;
            bool clear = true;
            for (int c = 4 + step; c != rookCol; c += step)
                if (b[row * 8 + c] != '.') clear = false;
            if (!clear || isSquareAttacked(b, home, !white)) continue;
            Board through = b;
            through[home + step] = through[home];
            through[home] = '.';
            if (isSquareAttacked(through, home + step, !white)) continue;
            Board after = applyMove(b, Move{home, home + 2 * step});
            if (isSquareAttacked(after, home + 2 * step, !white)) continue;
            legal.push_back(Move{home, home + 2 * step});
        }
    }
    return legal;
}

// Оценка позиции с точки зрения белых (плюс - лучше белым).
int evaluate(const Board& b) {
    int score = 0;
    for (int i = 0; i < 64; i++) {
        char p = b[i];
        if (p == '.') continue;
        bool white = isWhitePiece(p);
        char t = static_cast<char>(toupper(static_cast<unsigned char>(p)));
        int idx = white ? i : (i ^ 56);  // для чёрных зеркалим таблицу по горизонтали
        int pst = 0;
        if (t == 'P') pst = PAWN_PST[idx];
        else if (t == 'N') pst = KNIGHT_PST[idx];
        int total = pieceValue(t) + pst;
        score += white ? total : -total;
    }
    return score;
}

// Сначала пробуем взятия самых дорогих фигур (помогает альфа-бета отсечению).
void orderMoves(const Board& b, vector<Move>& moves) {
    stable_sort(moves.begin(), moves.end(), [&](const Move& x, const Move& y) {
        return victimValue(b[x.to]) > victimValue(b[y.to]);
    });
}

// Поиск взятий на листьях перебора (борьба с "эффектом горизонта"): позиция с возможным
// взятием не оценивается статически, а досчитывается взятиями до спокойной позиции.
// Возвращает оценку с точки зрения стороны, которая ходит (как и negamax).
int qsearch(const Board& b, bool white, int alpha, int beta) {
    int stand = evaluate(b);
    int best = white ? stand : -stand;  // "стоять на месте": не брать ничего
    if (best >= beta) return best;
    if (best > alpha) alpha = best;
    vector<Move> caps;
    for (const Move& m : legalMoves(b, white))
        if (b[m.to] != '.') caps.push_back(m);
    orderMoves(b, caps);
    for (const Move& m : caps) {
        int score = -qsearch(applyMove(b, m), !white, -beta, -alpha);
        if (score > best) best = score;
        if (best > alpha) alpha = best;
        if (alpha >= beta) break;
    }
    return best;
}

// Негамакс с альфа-бета отсечением. Возвращает оценку с точки зрения стороны white.
int negamax(const Board& b, bool white, int depth, int alpha, int beta, int ply) {
    if (depth == 0) {  // лист перебора: досчитываем взятия
        return qsearch(b, white, alpha, beta);
    }
    vector<Move> moves = legalMoves(b, white);
    if (moves.empty()) {
        // Мат (чем раньше, тем хуже для проигравшего) или пат.
        return isInCheck(b, white) ? -(MATE_SCORE - ply) : 0;
    }
    orderMoves(b, moves);
    int best = -INF;
    for (const Move& m : moves) {
        int score = -negamax(applyMove(b, m), !white, depth - 1, -beta, -alpha, ply + 1);
        if (score > best) best = score;
        if (best > alpha) alpha = best;
        if (alpha >= beta) break;
    }
    return best;
}

// Лучший ход на заданную глубину. Среди равноценных выбирается случайный.
Move chooseBestMove(const Board& b, bool white, int depth) {
    vector<Move> moves = legalMoves(b, white);
    orderMoves(b, moves);

    int bestScore = -INF;
    vector<Move> candidates;
    for (const Move& m : moves) {
        // Окно (-INF, -(bestScore - 1)) даёт точную оценку для ходов не хуже лучшего.
        int score = -negamax(applyMove(b, m), !white, depth - 1, -INF, -(bestScore - 1), 1);
        if (score > bestScore) {
            bestScore = score;
            candidates.clear();
            candidates.push_back(m);
        } else if (score == bestScore) {
            candidates.push_back(m);
        }
    }
    uniform_int_distribution<size_t> pick(0, candidates.size() - 1);
    return candidates[pick(rng)];
}

// Ход бота: 1 - лёгкий, 2 - средний, 3 - трудный.
Move botMove(const Board& b, bool white, int level) {
    if (level == 1) {
        vector<Move> moves = legalMoves(b, white);
        uniform_int_distribution<size_t> pick(0, moves.size() - 1);
        return moves[pick(rng)];
    }
    int depth = (level == 2) ? 2 : 4;
    return chooseBestMove(b, white, depth);
}

// ======================= ОЦЕНКА ХОДОВ (как в chess.com) =======================

const int ANALYSIS_DEPTH = 5;  // глубина перебора для оценки каждого хода (полуходов)

// Метки ходов. G_NONE - метки нет.
enum Grade { G_NONE, G_BOOK, G_BRILLIANT, G_GREAT, G_BEST, G_GOOD,
             G_INACCURACY, G_MISTAKE, G_BLUNDER, G_MISS };

struct GradeStyle {
    const wchar_t* name;
    const wchar_t* symbol;
    COLORREF color;
};

GradeStyle gradeStyle(Grade g) {
    switch (g) {
        case G_BOOK:       return {L"Учебный", L"B", RGB(160, 110, 70)};
        case G_BRILLIANT:  return {L"Бриллиантовый", L"!!", RGB(27, 172, 169)};
        case G_GREAT:      return {L"Отличный", L"!", RGB(82, 139, 190)};
        case G_BEST:       return {L"Превосходный", L"★", RGB(150, 190, 70)};
        case G_GOOD:       return {L"Хороший", L"✓", RGB(120, 170, 90)};
        case G_INACCURACY: return {L"Неточность", L"?!", RGB(230, 190, 60)};
        case G_MISTAKE:    return {L"Ошибка", L"?", RGB(240, 140, 40)};
        case G_BLUNDER:    return {L"Зевок", L"??", RGB(220, 50, 50)};
        case G_MISS:       return {L"Пропуск выигрышной позиции", L"×", RGB(160, 80, 200)};
        default:           return {L"", L"", RGB(0, 0, 0)};
    }
}

// Ход в виде "e2e4".
wstring moveText(Move m) {
    wstring s;
    s += static_cast<wchar_t>(L'a' + m.from % 8);
    s += static_cast<wchar_t>(L'8' - m.from / 8);
    s += static_cast<wchar_t>(L'a' + m.to % 8);
    s += static_cast<wchar_t>(L'8' - m.to / 8);
    return s;
}

// Небольшая книга дебюта: учебные первые ходы (только из обычной стартовой позиции).
bool isBookMove(Move m) {
    static const wchar_t* book[] = {L"e2e4", L"d2d4", L"g1f3", L"c2c4", L"b1c3",
                                    L"e7e5", L"c7c5", L"e7e6", L"c7c6", L"d7d5", L"g8f6", L"d7d6"};
    wstring t = moveText(m);
    for (const wchar_t* item : book)
        if (t == item) return true;
    return false;
}

// Лучшая и вторая по силе оценки среди ходов (с точки зрения того, кто ходит).
// Альфа-бета: точны только эти две оценки, остальные отсекаются досрочно.
void analyzeRoot(const Board& b, bool white, int depth, int& best, int& second, Move& bestMove) {
    vector<Move> moves = legalMoves(b, white);
    orderMoves(b, moves);
    best = -INF;
    second = -INF;
    for (const Move& m : moves) {
        int score = -negamax(applyMove(b, m), !white, depth - 1, -INF, -second, 1);
        if (score > best) {
            second = best;
            best = score;
            bestMove = m;
        } else if (score > second) {
            second = score;
        }
    }
}

// Оценка сделанного хода m в позиции b (ход ещё не сделан).
Grade reviewMove(const Board& b, bool white, Move m) {
    int best = -INF, second = -INF, played = -INF;
    Move bestMove{};
    analyzeRoot(b, white, ANALYSIS_DEPTH, best, second, bestMove);

    // Точная оценка сыгранного хода. Если это лучший ход, его оценка уже известна.
    bool found = false;
    for (const Move& lm : legalMoves(b, white)) {
        if (lm.from == m.from && lm.to == m.to && lm.promo == m.promo) {
            bool isBest = lm.from == bestMove.from && lm.to == bestMove.to && lm.promo == bestMove.promo;
            played = isBest ? best : -negamax(applyMove(b, lm), !white, ANALYSIS_DEPTH - 1, -INF, INF, 1);
            found = true;
        }
    }
    if (!found) return G_NONE;
    if (second == -INF) second = best;  // единственный legal ход

    int loss = best - played;  // сколько пешечных сотых потеряно по сравнению с лучшим
    int gap = best - second;   // насколько лучший ход лучше второго

    // Жертва: фигура дороже взятой, и её реально может законно взять противник.
    // (Король не берёт защищённую фигуру, поэтому такой ход жертвой не считается.)
    Board after = applyMove(b, m);
    bool attacked = false;
    for (const Move& e : legalMoves(after, !white))
        if (e.to == m.to) { attacked = true; break; }
    int moved = pieceValue(static_cast<char>(toupper(static_cast<unsigned char>(b[m.from]))));
    bool sacrifice = attacked && moved >= victimValue(b[m.to]) + 300;
    // Как в chess.com: жертва не считается, если позиция и так полностью выиграна.
    int before = evaluate(b);
    if (!white) before = -before;
    bool alreadyWinning = before >= 600;

    if (loss <= 5) {
        if (sacrifice && gap >= 100 && !alreadyWinning) return G_BRILLIANT;
        if (gap >= 150) return G_GREAT;
        return G_BEST;
    }
    if (best >= 300 && played < 150) return G_MISS;  // выигрышная позиция упущена
    if (loss <= 25) return G_GOOD;
    if (loss <= 80) return G_INACCURACY;
    if (loss <= 200) return G_MISTAKE;
    return G_BLUNDER;
}

// ======================= ГРАФИЧЕСКИЙ ИНТЕРФЕЙС =======================

const int CELL = 80;          // размер клетки на игровом экране
const int BOARD_X = 20;       // левый верхний угол доски
const int BOARD_Y = 70;
const int ECELL = 60;         // размер клетки в редакторе
const int EDIT_X = 20;
const int EDIT_Y = 70;
const int CLIENT_W = 680;     // размер окна (внутренняя область)
const int CLIENT_H = 780;
const int BTN_Y = 15;
const int BTN_H = 40;
const UINT_PTR BOT_TIMER_ID = 1;
const UINT BOT_DELAY_MS = 500;  // бот ходит не раньше чем через полсекунды, чтобы ход игрока был виден

enum Screen { SCREEN_MODE, SCREEN_BOTSETUP, SCREEN_EDITOR, SCREEN_GAME, SCREEN_SETTINGS,
              SCREEN_AUTH, SCREEN_WAIT, SCREEN_ROOMS,
              SCREEN_ROOMSETUP, SCREEN_CHAT };

bool g_fullscreen = false;  // полноэкранный режим включён

// Разрешения экрана, которые поддерживает монитор (заполняются при запуске).
struct ResOption { int w, h; };
std::vector<ResOption> g_resolutions;
DEVMODEW g_origMode{};        // разрешение экрана до наших изменений
bool g_modeChanged = false;   // мы поменяли разрешение экрана
int g_selW = 0, g_selH = 0;   // выбранное разрешение (для подсветки в настройках)

const wchar_t* LEVEL_NAMES[3] = {L"Лёгкий", L"Средний", L"Трудный"};

// Палитра редактора: фигуры обеих сторон и ластик ('.').
const char PALETTE[31] = {'K', 'Q', 'R', 'B', 'N', 'P', 'G', 'V', 'C', 'A', 'J', 'H', 'M', 'Y', 'W',
                          'k', 'q', 'r', 'b', 'n', 'p', 'g', 'v', 'c', 'a', 'j', 'h', 'm', 'y', 'w', '.'};
const wchar_t* PALETTE_NAMES[31] = {
    L"Белый король", L"Белый ферзь", L"Белая ладья", L"Белый слон", L"Белый конь", L"Белая пешка",
    L"Белый пегас", L"Белая валькирия", L"Белый кентавр", L"Белый паладин", L"Белый кузнечик", L"Белый хамелеон",
    L"Белый командир", L"Белая обр. пешка", L"Белая стена",
    L"Чёрный король", L"Чёрный ферзь", L"Чёрная ладья", L"Чёрный слон", L"Чёрный конь", L"Чёрная пешка",
    L"Чёрный пегас", L"Чёрная валькирия", L"Чёрный кентавр", L"Чёрный паладин", L"Чёрный кузнечик", L"Чёрный хамелеон",
    L"Чёрный командир", L"Чёрная обр. пешка", L"Чёрная стена",
    L"Ластик"};

Screen g_screen = SCREEN_MODE;

// Настройки бота (экран "С ботом").
int g_menuLevel = 2;          // 1, 2 или 3
bool g_menuWhite = true;      // играть белыми

// Текущая партия.
bool g_vsBot = true;          // true - с ботом, false - вдвоём

// ----- Онлайн: состояние (сервер тот же, что у сайта, аккаунты общие) -----
bool g_online = false;        // текущая партия идёт через сервер
string g_token;               // токен входа (пусто - не вошли)
wstring g_nick;               // ник вошедшего игрока
wstring g_authNick, g_authPass;  // поля формы входа
int g_authField = 0;          // 0 - ник, 1 - пароль
bool g_authRegister = false;  // форма: регистрация или вход
wstring g_authMsg;            // ошибка на форме входа
wstring g_onlineMsg;          // сообщение на экранах онлайна
string g_resumeGameId;        // незаконченная партия (кнопка "Продолжить")
string g_waitRoomId;          // комната, в которую ждём соперника
string g_gameId;              // id текущей онлайн-партии
string g_drawOffer;           // предложение ничьи: "white"/"black" - чья сторона предложила, "" - нет
// ----- Админ-панель: состояние (логика и отрисовка ниже, у кнопки "Админ") -----
bool g_isAdmin = false;          // сервер подтвердил права администратора
bool g_control = false;          // режим контроля в текущей партии (сервер)
bool g_adminOpen = false;        // панель открыта
int g_adminField = 0;            // поле ввода: 0 - ник для бана, 1 - клетка для фигуры
wstring g_adminNick, g_adminSq;  // введённые ник и клетка
int g_adminPiece = 0;            // индекс выдаваемой фигуры в kAdminPieces
bool g_adminWhite = true;        // цвет выдаваемой фигуры
int g_adminResult = 0;           // итог партии: 0 - ничья, 1 - победа белых, 2 - победа чёрных
wstring g_adminMsg;              // результат последнего действия
wstring g_adminBans;             // список забаненных
const char kAdminPieces[] = "KQRBNPAVCMJHGYW";
size_t g_moveCount = 0;       // сколько ходов сервера уже повторено на доске
struct RoomInfo { string id, creator, kind, color, mode, joiner; };
vector<RoomInfo> g_rooms;     // список комнат с сервера

// ----- Чат (онлайн) -----
struct ChatMsg {
    long long id = 0;
    wstring nick, text;
    vector<string> reactNicks[5];  // кто поставил реакцию с номером 0..4 (ники в UTF-8)
};
const int CHAT_ROWS = 7, CHAT_ROW_H = 66;  // сколько сообщений видно и высота строки
const UINT_PTR CHAT_TIMER_ID = 3;
const UINT CHAT_POLL_MS = 2500;
const wchar_t* CHAT_EMOJI[5] = {L"❤️", L"\U0001F44D", L"\U0001F62D", L"\U0001F60E", L"\U0001F923"};
vector<ChatMsg> g_chat;        // последние сообщения, новые внизу
size_t g_chatOffset = 0;       // сколько последних сообщений пролистано вверх
wstring g_chatInput;           // набираемый текст
wstring g_chatMsg;             // ошибка или подсказка на экране чата
long long g_pickId = -1;       // сообщение, для которого открыта панель реакций (-1 - закрыта)
int g_pickX = 0, g_pickY = 0;  // где открыта панель (логические координаты)
long long g_chatSeen = 0;      // id последнего прочитанного сообщения
int g_chatUnread = 0;          // сколько непрочитанных - красный значок на кнопке чата
string g_chatKey;              // адрес загруженного чата: "games/<id>" или "rooms/<id>"
int g_level = 2;              // уровень бота в этой партии
bool g_playerWhite = true;    // цвет игрока против бота
Board g_startBoard;           // стартовая позиция партии
bool g_startWhite = true;     // кто ходит первым

Board g_board;
bool g_whiteToMove = true;
bool g_hasSel = false;        // выбрана ли фигура
int g_sel = -1;               // выбранная клетка
vector<Move> g_selMoves;      // легальные ходы выбранной фигуры
bool g_gameOver = false;
wstring g_status;
int g_lastFrom = -1;          // подсветка последнего хода (откуда)
int g_lastTo = -1;            // подсветка последнего хода (куда)
int g_checkSq = -1;           // клетка короля, которому шах (или -1)
Grade g_lastGrade = G_NONE;   // метка последнего хода
wstring g_reviewText;         // текст метки под доской
int g_ply = 0;                // сколько ходов сделано в партии
vector<pair<Board, bool>> g_history;  // все позиции партии (доска, чей ход) для повторов
vector<char> g_capturedByWhite;       // чёрные фигуры, которые взяли белые
vector<char> g_capturedByBlack;       // белые фигуры, которые взяли чёрные
bool g_startStandard = true;  // стартовая позиция - обычная (для книги дебютов)
bool g_promoPending = false;  // ждём выбор фигуры для превращения пешки
vector<Move> g_promoMoves;    // варианты превращения
const char PROMO_CHARS[4] = {'Q', 'R', 'B', 'N'};
int g_reviewId = 0;           // номер последней оценки хода (старые результаты игнорируются)
wstring g_reviewPrefix;       // начало текста о ходе: "Ход белых e2e4"

// Кнопка выбора фигуры при превращении (центр доски, 4 клетки в ряд).
RECT promoRect(int i) {
    return RECT{BOARD_X + (2 + i) * CELL, BOARD_Y + 3 * CELL, BOARD_X + (3 + i) * CELL, BOARD_Y + 4 * CELL};
}

// Редактор кастомной позиции.
Board g_editBoard;
bool g_editWhite = true;      // кто ходит первым
int g_palSel = 0;             // выбранная фигура в палитре
const int PAL_COUNT = 31;     // всего строк в палитре (фигуры и ластик)
const int PAL_VISIBLE = 12;   // сколько строк видно сразу
int g_palScroll = 0;          // первая видимая строка палитры
int g_wheelAcc = 0;           // накопленный поворот колёсика мыши
wstring g_editMsg;
bool g_editOnline = false;     // редактор открыт для создания онлайн-комнаты
bool g_editEach = false;       // онлайн: каждый ставит свою половину доски
bool g_editZoneWhite = true;   // онлайн: цвет создателя (его половина доски)
bool g_roomEach = false;       // настройка новой комнаты: режим расстановки
bool g_roomWhite = true;       // настройка новой комнаты: цвет создателя
bool g_roomCasual = true;      // настройка новой комнаты: обычная катка (иначе кастомная)
int g_roomScroll = 0;          // первая видимая строка списка комнат
// Живая кастомная комната: доска общая, оба игрока ставят фигуры и отмечают "готово".
bool g_live = false;               // открыта живая комната
string g_liveId, g_liveSide;       // комната и сторона: "creator" или "joiner"
string g_liveCreator, g_liveJoiner;  // ники создателя и соперника ("" - соперника ещё нет)
int g_liveVersion = -1;            // версия состояния комнаты (растёт на сервере)
bool g_liveReadyCreator = false, g_liveReadyJoiner = false;
// Ошибка проверки доски при "Готово": сервер сбрасывает готовность у обоих, а сообщение должно остаться видимым.
wstring g_liveError;

// ---------- Кнопки ----------
RECT modeButton(int i) { return RECT{140, 190 + i * 70, 540, 240 + i * 70}; }  // 0 бот, 1 вдвоём, 2 кастом, 3 настройки, 4 онлайн
// Кнопки разрешений: две колонки, до 4 строк.
RECT settingsResButton(int i) {
    int col = i % 2, row = i / 2;
    return RECT{60 + col * 300, 220 + row * 60, 320 + col * 300, 270 + row * 60};
}
RECT settingsFullButton() { return RECT{140, 490, 540, 550}; }
RECT settingsLangButton() { return RECT{140, 655, 540, 705}; }
RECT settingsBackButton() { return RECT{140, 580, 540, 640}; }

RECT menuLevelButton(int i) {
    int x = 40 + i * 210;
    return RECT{x, 190, x + 190, 250};
}
RECT menuColorButton(int i) {  // 0 - белые, 1 - чёрные
    int x = 40 + i * 310;
    return RECT{x, 330, x + 290, 390};
}
RECT menuStartButton() { return RECT{190, 450, 490, 520}; }
RECT setupBackButton() { return RECT{190, 560, 490, 600}; }

RECT backButton() { return RECT{20, BTN_Y, 180, BTN_Y + BTN_H}; }
RECT newGameButton() { return RECT{480, BTN_Y, 660, BTN_Y + BTN_H}; }

// Кнопка v-й видимой строки палитры (крупнее, чем раньше).
RECT paletteButton(int v) { return RECT{504, 70 + v * 40, 668, 107 + v * 40}; }
RECT edClearButton() { return RECT{20, 580, 160, 616}; }
RECT edStdButton() { return RECT{175, 580, 315, 616}; }
RECT edTurnButton() { return RECT{330, 580, 500, 616}; }
RECT edBackButton() { return RECT{510, 580, 660, 616}; }
RECT edWithBotButton() { return RECT{20, 626, 330, 662}; }
RECT edWithFriendButton() { return RECT{350, 626, 660, 662}; }
RECT edCreateRoomButton() { return RECT{20, 626, 660, 662}; }  // онлайн: "Создать комнату" вместо игры с ботом/вдвоём

bool hit(const RECT& rc, POINT pt) { return PtInRect(&rc, pt) != 0; }

// Индекс клетки доски, которая стоит на экранной позиции (r, c).
// Против бота, играя чёрными, доска перевёрнута: чёрные внизу.
int viewSquare(int r, int c) {
    return ((g_vsBot || g_online) && !g_playerWhite) ? (7 - r) * 8 + (7 - c) : r * 8 + c;
}

// Может ли человек сейчас двигать и за кого (онлайн: только за свой цвет, когда ход его).
bool canHumanMove() { return !g_gameOver && ((!g_vsBot && !g_online) || g_whiteToMove == g_playerWhite); }
bool humanSide() { return (g_vsBot || g_online) ? g_playerWhite : g_whiteToMove; }

wstring trs(const wchar_t* s);  // перевод на текущий язык (определена у drawText)
void saveLang();                // сохранить выбор языка (определена у sessionPath)

void updateStatus() {
    g_checkSq = isInCheck(g_board, g_whiteToMove) ? findKing(g_board, g_whiteToMove) : -1;
    vector<Move> legal = legalMoves(g_board, g_whiteToMove);

    if (legal.empty()) {
        g_gameOver = true;
        if (g_checkSq < 0) {
            g_status = L"Пат! Ничья.";
        } else if (!g_vsBot) {
            g_status = g_whiteToMove ? L"Мат! Победили чёрные." : L"Мат! Победили белые.";
        } else {
            g_status = (g_whiteToMove == g_playerWhite) ? L"Мат! Бот победил." : L"Мат! Вы победили!";
        }
        return;
    }

    // Троекратное повторение позиции (с тем же ходящим) - ничья.
    g_history.push_back({g_board, g_whiteToMove});
    int repeats = 0;
    for (const auto& pos : g_history)
        if (pos.first == g_board && pos.second == g_whiteToMove) repeats++;
    if (repeats >= 3) {
        g_gameOver = true;
        g_status = L"Ничья: троекратное повторение позиции.";
        return;
    }

    // Недостаточно материала для мата: только короли и не больше одной лёгкой фигуры.
    int minors = 0;
    bool onlyMinors = true;
    for (int i = 0; i < 64; i++) {  // только клетки доски, без служебных флагов рокировки
        char p = g_board[i];
        if (p == '.') continue;
        char t = static_cast<char>(toupper(static_cast<unsigned char>(p)));
        if (t == 'K') continue;
        if (t == 'N' || t == 'B') minors++;
        else onlyMinors = false;
    }
    if (onlyMinors && minors <= 1) {
        g_gameOver = true;
        g_status = trs(L"Ничья: недостаточно фигур для мата.");
        return;
    }
    // Осталось две фигуры, и обе - короли или паладины: ничья.
    int left = 0;
    bool onlyKingsPaladins = true;
    for (int i = 0; i < 64; i++) {
        char p = g_board[i];
        if (p == '.') continue;
        char t = static_cast<char>(toupper(static_cast<unsigned char>(p)));
        left++;
        if (t != 'K' && t != 'A') onlyKingsPaladins = false;
    }
    if (left == 2 && onlyKingsPaladins) {
        g_gameOver = true;
        g_status = trs(L"Ничья: недостаточно фигур для мата.");
        return;
    }

    if (!g_vsBot) {
        g_status = trs(g_whiteToMove ? L"Ход белых" : L"Ход чёрных");
        g_status += (g_checkSq >= 0) ? trs(L". Шах!") : wstring(L".");
    } else if (g_whiteToMove != g_playerWhite) {
        g_status = trs(L"Бот думает...");
    } else {
        g_status = (g_checkSq >= 0) ? trs(L"Ваш ход. Шах!") : trs(L"Ваш ход.");
    }
}

void resetGame(HWND hwnd) {
    KillTimer(hwnd, BOT_TIMER_ID);
    g_board = g_startBoard;
    g_startStandard = (g_startBoard == startBoard());
    g_lastGrade = G_NONE;
    g_reviewText.clear();
    g_ply = 0;
    ++g_reviewId;  // результаты оценок прошлой партии больше не применяются
    g_promoPending = false;
    g_promoMoves.clear();
    g_whiteToMove = g_startWhite;
    g_lastFrom = -1;
    g_lastTo = -1;
    g_hasSel = false;
    g_selMoves.clear();
    g_gameOver = false;
    g_history.clear();
    g_capturedByWhite.clear();
    g_capturedByBlack.clear();
    updateStatus();
    if (g_vsBot && !g_gameOver && g_whiteToMove != g_playerWhite)
        SetTimer(hwnd, BOT_TIMER_ID, BOT_DELAY_MS, nullptr);
    InvalidateRect(hwnd, nullptr, FALSE);
}

void startGame(HWND hwnd) {
    g_online = false;
    g_level = g_menuLevel;
    g_playerWhite = g_menuWhite;
    g_screen = SCREEN_GAME;
    resetGame(hwnd);
}

// Проверка кастомной позиции перед стартом. Возвращает true, если позиция допустима.
bool validateEditPosition() {
    bool anyPiece = false;
    for (int i = 0; i < 64; i++)  // только клетки доски
        if (g_editBoard[i] != '.') anyPiece = true;
    if (!anyPiece) {
        g_editMsg = L"Поставьте хотя бы одну фигуру.";
        return false;
    }
    if (findKing(g_editBoard, true) < 0) {
        g_editMsg = L"Поставьте белого короля или паладина - без королевской фигуры начать нельзя.";
        return false;
    }
    if (findKing(g_editBoard, false) < 0) {
        g_editMsg = L"Поставьте чёрного короля или паладина - без королевской фигуры начать нельзя.";
        return false;
    }
    if (isInCheck(g_editBoard, !g_editWhite)) {
        g_editMsg = L"Король противника уже под шахом - такая позиция невозможна.";
        return false;
    }
    return true;
}

// Оставить на доске только фигуры своей половины и своего цвета (онлайн, режим "каждый свою половину").
void keepOwnHalf(Board& b, bool white) {
    for (int sq = 0; sq < 64; sq++) {
        bool own = white ? sq >= 32 : sq < 32;
        if (!own || (b[sq] != '.' && isWhitePiece(b[sq]) != white)) b[sq] = '.';
    }
}

// Палитра: в режиме "каждый свою половину" только фигуры своего цвета и ластик.
vector<int> palIndices() {
    vector<int> out;
    bool filter = g_editOnline && g_editEach;
    for (int i = 0; i < PAL_COUNT; i++) {
        char p = PALETTE[i];
        if (filter && p != '.' && isWhitePiece(p) != g_editZoneWhite) continue;
        out.push_back(i);
    }
    return out;
}

// Прокрутка списка: палитры в редакторе или списка комнат.
void scrollList(int dir) {
    if (g_screen == SCREEN_ROOMS) {
        int maxScroll = std::max(0, static_cast<int>(g_rooms.size()) - 6);
        g_roomScroll = std::clamp(g_roomScroll + dir, 0, maxScroll);
    } else {
        int maxScroll = std::max(0, static_cast<int>(palIndices().size()) - PAL_VISIBLE);
        g_palScroll = std::clamp(g_palScroll + dir, 0, maxScroll);
    }
}

// Отметка "готово" у меня (в живой комнате).
bool liveMineReady() { return g_liveSide == "creator" ? g_liveReadyCreator : g_liveReadyJoiner; }

// В режиме "каждый свою половину" менять можно только свою половину доски.
bool canEditSquare(int sq) { return !(g_editOnline && g_editEach) || (g_editZoneWhite ? sq >= 32 : sq < 32); }

// Постановка фигуры из палитры на клетку редактора.
void placeOnEditor(int sq) {
    char p = PALETTE[g_palSel];
    g_editMsg.clear();
    if (g_editOnline && g_editEach) {
        bool ownSquare = g_editZoneWhite ? sq >= 32 : sq < 32;
        if (!ownSquare) { g_editMsg = L"Ставьте фигуры только в своей половине доски."; return; }
        if (p != '.' && isWhitePiece(p) != g_editZoneWhite) {
            g_editMsg = L"В своей половине доски - только фигуры вашего цвета.";
            return;
        }
    }
    if ((p == 'P' || p == 'p' || p == 'J' || p == 'j') && (sq / 8 == 0 || sq / 8 == 7)) {
        g_editMsg = L"Пешки нельзя ставить на первую и последнюю горизонталь.";
        return;
    }
    // Королевская фигура одна на сторону: король или паладин (паладин заменяет короля).
    if (p == 'K' || p == 'k' || p == 'A' || p == 'a') {
        bool white = isWhitePiece(p);
        int royal = findKing(g_editBoard, white);
        if (royal >= 0 && royal != sq) {
            g_editMsg = L"У этой стороны уже есть король или паладин - больше одной такой фигуры нельзя.";
            return;
        }
    }
    g_editBoard[sq] = p;
}

const UINT WM_REVIEW_DONE = WM_APP + 1;  // оценка хода готова (wParam - номер, lParam - метка)

// Задача оценки хода: передаётся в фоновый поток (копия позиции, чтобы не делить данные).
struct ReviewJob {
    HWND hwnd;
    Board board;
    bool white;
    Move move;
    int id;
};

DWORD WINAPI reviewThread(LPVOID param) {
    ReviewJob* job = static_cast<ReviewJob*>(param);
    Grade g = reviewMove(job->board, job->white, job->move);
    PostMessageW(job->hwnd, WM_REVIEW_DONE, static_cast<WPARAM>(job->id), static_cast<LPARAM>(g));
    delete job;
    return 0;
}

// Запускает оценку хода в фоне. Пока она считается, игра не зависает.
void recordMove(HWND hwnd, const Board& b, bool white, Move m) {
    // Запоминаем взятую фигуру для панелей по бокам доски.
    if (b[m.to] != '.') (white ? g_capturedByWhite : g_capturedByBlack).push_back(b[m.to]);
    wstring prefix = trs(white ? L"Ход белых" : L"Ход чёрных") + L" " + moveText(m);
    int id = ++g_reviewId;
    int ply = g_ply++;
    g_reviewPrefix = prefix;
    g_reviewText = prefix + trs(L": анализ...");
    g_lastGrade = G_NONE;

    if (g_startStandard && ply <= 1 && isBookMove(m)) {  // учебный ход из книги дебютов
        g_lastGrade = G_BOOK;
        g_reviewText = prefix + L": " + gradeStyle(G_BOOK).name;
        return;
    }

    ReviewJob* job = new ReviewJob{hwnd, b, white, m, id};
    HANDLE th = CreateThread(nullptr, 0, reviewThread, job, 0, nullptr);
    if (th) {
        CloseHandle(th);
    } else {  // поток не создался - считаем здесь
        Grade g = reviewMove(job->board, job->white, job->move);
        g_lastGrade = g;
        g_reviewText = prefix + L": " + gradeStyle(g).name;
        delete job;
    }
}

void sendOnlineMove(HWND hwnd, Move m);  // онлайн-ход: отправка на сервер (определена ниже)
void resignOnline();                     // сдача (выход из партии)
void enterOnlineMenu(HWND hwnd);         // меню онлайна (определена ниже)
void openRooms();                        // список комнат с сервера (определена ниже)
void createLiveRoom(HWND hwnd);          // создание кастомной комнаты с живой доской (определена ниже)
void enterLive(HWND hwnd, const string& body, const string& side);  // открыть живую комнату (определена ниже)
void liveButtons(HWND hwnd, POINT pt);   // кнопки живой комнаты (определена ниже)
void sendLiveEdit(HWND hwnd, const string& json);  // правка доски в живой комнате (определена ниже)
void livePoll(HWND hwnd);                // опрос живой комнаты (определена ниже)
void stopLive(HWND hwnd);                // выход из живой комнаты без запроса к серверу (определена ниже)
void leaveLive(HWND hwnd);               // выход из живой комнаты (определена ниже)

// Выполнить ход игрока (оценка, ход, смена хода, запуск бота).
void playHumanMove(HWND hwnd, Move m) {
    if (g_online) {  // онлайн: ход уйдёт на сервер, доска обновится по его ответу
        sendOnlineMove(hwnd, m);
        return;
    }
    recordMove(hwnd, g_board, g_whiteToMove, m);
    g_board = applyMove(g_board, m);
    g_lastFrom = m.from;
    g_lastTo = m.to;
    g_hasSel = false;
    g_selMoves.clear();
    g_whiteToMove = !g_whiteToMove;
    updateStatus();
    if (g_vsBot && !g_gameOver) SetTimer(hwnd, BOT_TIMER_ID, BOT_DELAY_MS, nullptr);
}

// Клик по клетке доски на игровом экране (sq - индекс клетки в массиве доски).
void onBoardClick(HWND hwnd, int sq) {
    // Режим контроля (админ): выбираем и ходим любой фигурой, в том числе вражеской. Ход проверяет сервер.
    const bool ctl = g_online && g_control && g_isAdmin;
    if (ctl ? g_gameOver : !canHumanMove()) return;
    bool side = humanSide();

    // Если фигура выбрана и клик по допустимой клетке - делаем ход.
    if (g_hasSel) {
        vector<Move> matches;
        for (const Move& m : g_selMoves)
            if (m.to == sq) matches.push_back(m);
        if (matches.size() == 1) {
            playHumanMove(hwnd, matches[0]);
            return;
        }
        if (matches.size() > 1) {  // превращение пешки - игрок выбирает фигуру
            g_promoPending = true;
            g_promoMoves = matches;
            return;
        }
    }

    // Иначе: выбираем свою фигуру или снимаем выбор.
    if (g_board[sq] != '.' && (ctl || isWhitePiece(g_board[sq]) == side)) {
        const bool mover = ctl ? isWhitePiece(g_board[sq]) : side;  // в контроле ходит сторона самой фигуры
        g_sel = sq;
        g_hasSel = true;
        g_selMoves.clear();
        for (const Move& m : legalMoves(g_board, mover))
            if (m.from == sq) g_selMoves.push_back(m);
    } else {
        g_hasSel = false;
        g_selMoves.clear();
    }
}

void doBotMove(HWND hwnd) {
    if (g_gameOver) return;  // защита: у бота нет ходов (мат или пат)
    Move m = botMove(g_board, g_whiteToMove, g_level);
    recordMove(hwnd, g_board, g_whiteToMove, m);
    g_board = applyMove(g_board, m);
    g_lastFrom = m.from;
    g_lastTo = m.to;
    g_whiteToMove = !g_whiteToMove;
    updateStatus();
    InvalidateRect(hwnd, nullptr, FALSE);
}

// Юникод-символы шахматных фигур. Белые - контурные, чёрные - закрашенные.
const wchar_t* pieceGlyph(char p) {
    switch (p) {
        case 'K': return L"♔";
        case 'Q': return L"♕";
        case 'R': return L"♖";
        case 'B': return L"♗";
        case 'N': return L"♘";
        case 'P': return L"♙";
        case 'k': return L"♚";
        case 'q': return L"♛";
        case 'r': return L"♜";
        case 'b': return L"♝";
        case 'n': return L"♞";
        case 'p': return L"♟";
    }
    return L"";
}

// ----- Язык интерфейса: русский (по умолчанию) или English. Словарь по точному русскому тексту. -----
// Строки, собранные из кусков, переводятся по частям через trs().
bool g_english = false;  // сохраняется в %APPDATA%\ChessGui\lang.txt

const std::map<wstring, wstring>& enText() {
    static const std::map<wstring, wstring> m = {
        {L"Учебный", L"Book"}, {L"Бриллиантовый", L"Brilliant"}, {L"Отличный", L"Great"},
        {L"Превосходный", L"Best"}, {L"Хороший", L"Good"}, {L"Неточность", L"Inaccuracy"},
        {L"Ошибка", L"Mistake"}, {L"Зевок", L"Blunder"}, {L"Пропуск выигрышной позиции", L"Missed win"},
        {L"Лёгкий", L"Easy"}, {L"Средний", L"Medium"}, {L"Трудный", L"Hard"},
        {L"Белый король", L"White King"}, {L"Белый ферзь", L"White Queen"}, {L"Белая ладья", L"White Rook"},
        {L"Белый слон", L"White Bishop"}, {L"Белый конь", L"White Knight"}, {L"Белая пешка", L"White Pawn"},
        {L"Белый пегас", L"White Pegasus"}, {L"Белая валькирия", L"White Valkyrie"}, {L"Белый кентавр", L"White Centaur"},
        {L"Белый паладин", L"White Paladin"}, {L"Белый кузнечик", L"White Grasshopper"}, {L"Белый хамелеон", L"White Chameleon"},
        {L"Белый командир", L"White Commander"}, {L"Белая обр. пешка", L"White reverse pawn"}, {L"Белая стена", L"White Wall"},
        {L"Чёрный король", L"Black King"}, {L"Чёрный ферзь", L"Black Queen"}, {L"Чёрная ладья", L"Black Rook"},
        {L"Чёрный слон", L"Black Bishop"}, {L"Чёрный конь", L"Black Knight"}, {L"Чёрная пешка", L"Black Pawn"},
        {L"Чёрный пегас", L"Black Pegasus"}, {L"Чёрная валькирия", L"Black Valkyrie"}, {L"Чёрный кентавр", L"Black Centaur"},
        {L"Чёрный паладин", L"Black Paladin"}, {L"Чёрный кузнечик", L"Black Grasshopper"}, {L"Чёрный хамелеон", L"Black Chameleon"},
        {L"Чёрный командир", L"Black Commander"}, {L"Чёрная обр. пешка", L"Black reverse pawn"}, {L"Чёрная стена", L"Black Wall"},
        {L"Ластик", L"Eraser"},
        {L"Пат! Ничья.", L"Stalemate! Draw."}, {L"Мат! Победили чёрные.", L"Checkmate! Black wins."},
        {L"Мат! Победили белые.", L"Checkmate! White wins."}, {L"Мат! Бот победил.", L"Checkmate! The bot wins."},
        {L"Мат! Вы победили!", L"Checkmate! You win!"}, {L"Мат! Вы проиграли.", L"Checkmate! You lost."},
        {L"Ничья: троекратное повторение позиции.", L"Draw: threefold repetition."},
        {L"Ничья: недостаточно фигур для мата.", L"Draw: insufficient material."},
        {L"Ход белых", L"White to move"}, {L"Ход чёрных", L"Black to move"}, {L". Шах!", L". Check!"},
        {L"Бот думает...", L"The bot is thinking..."}, {L"Ваш ход. Шах!", L"Your move. Check!"}, {L"Ваш ход.", L"Your move."},
        {L"Ход соперника. Шах!", L"Opponent's move. Check!"}, {L"Ход соперника.", L"Opponent's move."},
        {L": анализ...", L": analysing..."},
        {L"Поставьте хотя бы одну фигуру.", L"Place at least one piece."},
        {L"Поставьте белого короля или паладина - без королевской фигуры начать нельзя.",
         L"Place a white king or paladin - the game cannot start without a royal piece."},
        {L"Поставьте чёрного короля или паладина - без королевской фигуры начать нельзя.",
         L"Place a black king or paladin - the game cannot start without a royal piece."},
        {L"Король противника уже под шахом - такая позиция невозможна.", L"The opponent's king is already in check - such a position is impossible."},
        {L"Ставьте фигуры только в своей половине доски.", L"Place pieces only on your half of the board."},
        {L"В своей половине доски - только фигуры вашего цвета.", L"Your half of the board - only pieces of your colour."},
        {L"Пешки нельзя ставить на первую и последнюю горизонталь.", L"Pawns cannot be placed on the first or last rank."},
        {L"У этой стороны уже есть король или паладин - больше одной такой фигуры нельзя.",
         L"This side already has a king or paladin - only one is allowed."},
        {L"ШАХМАТЫ", L"CHESS"}, {L"С ботом", L"vs Bot"}, {L"Вдвоём (на одном устройстве)", L"Two players (one device)"},
        {L"Кастомный режим", L"Custom mode"}, {L"Настройки", L"Settings"}, {L"Онлайн (против игроков)", L"Online (vs players)"},
        {L"НАСТРОЙКИ", L"SETTINGS"}, {L"Разрешение экрана", L"Screen resolution"},
        {L"Выйти из полноэкранного", L"Exit fullscreen"}, {L"Полноэкранный режим", L"Fullscreen"}, {L"Назад", L"Back"},
        {L"Игра с ботом", L"Play vs bot"}, {L"Уровень бота", L"Bot level"}, {L"Ваш цвет", L"Your colour"},
        {L"Белые", L"White"}, {L"Чёрные", L"Black"}, {L"Начать игру", L"Start game"},
        {L"Очистить", L"Clear"}, {L"Стандарт", L"Standard"}, {L"Ходят: белые", L"White to move"}, {L"Ходят: чёрные", L"Black to move"},
        {L"Снять готовность", L"Cancel ready"}, {L"Готово", L"Ready"}, {L"Создать комнату", L"Create room"},
        {L"Играть с ботом", L"Play vs bot"}, {L"Играть вдвоём", L"Play two players"}, {L"В меню", L"Menu"},
        {L"Новая игра", L"New game"}, {L"пока пусто", L"empty for now"}, {L"Перевес: +", L"Advantage: +"},
        {L"Взято белыми", L"Captured by white"}, {L"Взято чёрными", L"Captured by black"},
        {L"Монитор не поддерживает это разрешение.", L"The monitor does not support this resolution."},
        {L"Шахматы", L"Chess"}, {L"Нет связи с сервером.", L"No connection to the server."},
        {L"Нет связи с сервером. Проверьте интернет и попробуйте ещё раз.", L"No connection to the server. Check your internet and try again."},
        {L"Сессия истекла, войдите снова.", L"Session expired, please log in again."},
        {L"Соперник вышел из партии. Вы победили!", L"The opponent left the game. You win!"},
        {L"Вы вышли из партии: поражение.", L"You left the game: defeat."},
        {L"Вы сдались: поражение.", L"You resigned: defeat."},
        {L"Сдаться", L"Resign"}, {L"Да", L"Yes"}, {L"Нет", L"No"},
        {L"Предложить ничью", L"Offer draw"}, {L"Отозвать", L"Withdraw"}, {L"Принять", L"Accept"},
        {L"Отказаться", L"Decline"}, {L"Соперник предлагает ничью.", L"The opponent offers a draw."},
        {L"Вы предложили ничью. Ждём ответа соперника.", L"You offered a draw. Waiting for the opponent's answer."},
        {L"Ничья по соглашению.", L"Draw by agreement."},
        {L"Не удалось отправить предложение ничьи.", L"Could not send the draw offer."},
        {L"Фигура: ", L"Piece: "}, {L"Король", L"King"}, {L"Ферзь", L"Queen"}, {L"Ладья", L"Rook"},
        {L"Слон", L"Bishop"}, {L"Конь", L"Knight"}, {L"Пешка", L"Pawn"}, {L"Паладин", L"Paladin"},
        {L"Валькирия", L"Valkyrie"}, {L"Кентавр", L"Centaur"}, {L"Командир", L"Commander"},
        {L"Кузнечик", L"Grasshopper"}, {L"Хамелеон", L"Chameleon"}, {L"Пегас", L"Pegasus"},
        {L"Обратная пешка", L"Reverse pawn"}, {L"Стена", L"Wall"},
        {L"Сдаться и засчитать поражение?", L"Resign and count it as a defeat?"},
        {L"Выйти из партии? Это засчитается как поражение.", L"Leave the game? It counts as a defeat."},
        {L"Не удалось открыть партию.", L"Could not open the game."}, {L"Сервер не принял ход.", L"The server did not accept the move."},
        {L"Введите ник и пароль.", L"Enter nickname and password."}, {L"Не удалось войти.", L"Could not log in."},
        {L"Не удалось создать комнату.", L"Could not create the room."}, {L"Не удалось загрузить список.", L"Could not load the list."},
        {L"Ваша комната (нажмите, чтобы отменить)", L"Your room (tap to cancel)"},
        {L"Ваша комната (нажмите, чтобы открыть)", L"Your room (tap to open)"},
        {L"белые", L"white"}, {L"чёрные", L"black"}, {L"обычная", L"casual"}, {L"кастомная", L"custom"}, {L" · занята", L" · taken"},
        {L"Не удалось войти в комнату.", L"Could not join the room."}, {L"Комната уже закрыта.", L"The room is already closed."},
        {L"В этой комнате уже есть соперник.", L"This room already has an opponent."},
        {L"Не удалось загрузить чат.", L"Could not load the chat."}, {L"Напишите сообщение.", L"Write a message."},
        {L"Не удалось отправить сообщение.", L"Could not send the message."}, {L"Не удалось поставить реакцию.", L"Could not add the reaction."},
        {L"ЧАТ", L"CHAT"}, {L"Сообщений пока нет. Напишите первым!", L"No messages yet. Write the first one!"},
        {L"Напишите сообщение...", L"Write a message..."}, {L"Отправить", L"Send"},
        {L"Правая кнопка мыши по сообщению - поставить реакцию", L"Right-click a message to add a reaction"},
        {L"ВХОД В АККАУНТ", L"LOG IN"}, {L"Никнейм", L"Nickname"}, {L"Пароль", L"Password"},
        {L"Уже есть аккаунт? Войти", L"Already have an account? Log in"}, {L"Нет аккаунта? Регистрация", L"No account? Sign up"},
        {L"Зарегистрироваться", L"Sign up"}, {L"Войти", L"Log in"},
        {L"ЖДЁМ СОПЕРНИКА", L"WAITING FOR AN OPPONENT"},
        {L"Комната создана. Соперник увидит её в списке комнат", L"The room is created. The opponent will see it in the room list"},
        {L"на сайте или в приложении. Партия начнётся сама.", L"on the website or in the app. The game will start by itself."},
        {L"Отмена", L"Cancel"}, {L"КОМНАТЫ", L"ROOMS"}, {L"Открытых комнат пока нет", L"No open rooms yet"},
        {L"Обновить", L"Refresh"}, {L"Продолжить партию", L"Resume game"}, {L"Выйти из аккаунта", L"Log out"},
        {L"НОВАЯ КОМНАТА", L"NEW ROOM"}, {L"Обычная катка (стандартная расстановка)", L"Casual game (standard setup)"},
        {L"Кастомная катка", L"Custom game"}, {L"Как ставятся фигуры", L"How pieces are placed"},
        {L"Каждый ставит свою половину", L"Each places their own half"},
        {L"Общая: создатель задаёт всю доску", L"Shared: the creator sets the whole board"}, {L"Дальше", L"Next"},
        {L"Комната открыта. Соперник увидит её в списке комнат и сможет войти.",
         L"The room is open. The opponent will see it in the room list and can join."},
        {L"Соперник: ", L"Opponent: "}, {L"Оба готовы - партия начинается...", L"Both ready - the game is starting..."},
        {L"Вы готовы, ждём соперника.", L"You are ready, waiting for the opponent."},
        {L"Соперник готов. Нажмите «Готово», когда расстановка готова.", L"The opponent is ready. Press \"Ready\" when your setup is done."},
        {L"Ставьте фигуры вместе. Когда готовы - «Готово».", L"Place pieces together. When ready - press \"Ready\"."},
        {L"Комната закрыта: соперник вышел или комната отменена.", L"Room closed: the opponent left or the room was cancelled."},
        {L"Не удалось изменить расстановку.", L"Could not change the setup."}, {L"Ждём соперника.", L"Waiting for the opponent."},
        {L"Не удалось отметить готовность.", L"Could not mark ready."},
        {L"Язык: Русский", L"Language: English"},
    };
    return m;
}

// Текст на текущем языке (по точному совпадению со словарём; русский - как есть).
wstring trs(const wchar_t* s) {
    if (!g_english) return s;
    const auto& m = enText();
    auto it = m.find(s);
    return it != m.end() ? it->second : wstring(s);
}

void drawText(HDC hdc, RECT rc, const wchar_t* text, HFONT font, COLORREF color, UINT fmt) {
    HGDIOBJ old = SelectObject(hdc, font);
    SetTextColor(hdc, color);
    SetBkMode(hdc, TRANSPARENT);
    wstring shown = trs(text);
    DrawTextW(hdc, shown.c_str(), -1, &rc, fmt);
    SelectObject(hdc, old);
}

// Фигура: мягкая тень и заливка цветом стороны.
// Белые - светлая заливка с тёмным контуром, чёрные - тёмная заливка с серым контуром.
// Пегас (G) рисуется как конь с крыльями.
// Стена: ряды кирпичей (светлые у белых, тёмные у чёрных).
void drawWall(HDC hdc, RECT rc, bool white) {
    int w = rc.right - rc.left, h = rc.bottom - rc.top;
    COLORREF brick = white ? RGB(226, 214, 190) : RGB(86, 76, 66);
    COLORREF edge = white ? RGB(196, 182, 156) : RGB(52, 45, 38);  // контур того же тона, без резкого контраста
    HBRUSH brush = CreateSolidBrush(brick);
    HPEN pen = CreatePen(PS_SOLID, 2, edge);
    HGDIOBJ oldBrush = SelectObject(hdc, brush);
    HGDIOBJ oldPen = SelectObject(hdc, pen);
    const int rows = 4;
    int x0 = rc.left + static_cast<int>(0.06 * w), x1 = rc.left + static_cast<int>(0.94 * w);
    int y0 = rc.top + static_cast<int>(0.18 * h), y1 = rc.top + static_cast<int>(0.86 * h);
    int rowH = (y1 - y0) / rows;
    int brickW = (x1 - x0) / 2;
    for (int r = 0; r < rows; r++) {
        int top = y0 + r * rowH, bottom = top + rowH;
        int shift = (r % 2 == 0) ? 0 : brickW / 2;  // соседние ряды сдвинуты, как кирпичи
        for (int b = -1; b < 2; b++) {
            int bl = std::max(x0, x0 + shift + b * brickW);
            int br = std::min(x1, x0 + shift + (b + 1) * brickW);
            if (br > bl) Rectangle(hdc, bl, top, br, bottom);
        }
    }
    SelectObject(hdc, oldPen);
    SelectObject(hdc, oldBrush);
    DeleteObject(pen);
    DeleteObject(brush);
}

// ---------------- Векторные фигуры (GDI+) ----------------
// Каждая фигура рисуется в условном квадрате 100x100: тень на полу, контур, заливка с
// градиентом (блик сверху-слева, затенение снизу-справа) и мелкие детали.
// Цвет стороны: белые - светлые, чёрные - тёмные. Особые фигуры имеют свой цвет
// (валькирия красная, пегас жёлтый, кентавр голубой, паладин фиолетовый), а сторону
// показывает деталь: корона, крылья, крест.

namespace gp = Gdiplus;
using PF = Gdiplus::PointF;
using Shape = vector<std::unique_ptr<gp::GraphicsPath>>;

gp::Color rgbc(int r, int g, int b, int a = 255) {
    return gp::Color(static_cast<BYTE>(a), static_cast<BYTE>(r), static_cast<BYTE>(g), static_cast<BYTE>(b));
}

// pct > 0 - осветлить к белому, pct < 0 - затемнить к чёрному.
gp::Color shade(gp::Color c, int pct) {
    auto f = [&](int v) { return pct > 0 ? v + (255 - v) * pct / 100 : v + v * pct / 100; };
    return rgbc(f(c.GetR()), f(c.GetG()), f(c.GetB()), c.GetA());
}

void addEllipse(Shape& s, float x, float y, float w, float h) {
    s.emplace_back(new gp::GraphicsPath());
    s.back()->AddEllipse(x, y, w, h);
}

void addPoly(Shape& s, const vector<PF>& pts) {
    s.emplace_back(new gp::GraphicsPath());
    s.back()->AddPolygon(pts.data(), static_cast<int>(pts.size()));
}

// Контур (двойной толщины, половина скрыта заливкой), диагональный градиент и
// «цилиндрическое» освещение: блик слева, тень справа.
void paintShape(gp::Graphics& g, const Shape& s, gp::Color base, gp::Color edge, float pw, bool white) {
    if (s.empty()) return;
    gp::Pen pen(edge, pw * 2);
    pen.SetLineJoin(gp::LineJoinRound);
    gp::RectF all;
    bool first = true;
    for (const auto& path : s) {
        g.DrawPath(&pen, path.get());
        gp::RectF b;
        path->GetBounds(&b);
        if (first) { all = b; first = false; }
        else gp::RectF::Union(all, all, b);
    }
    gp::LinearGradientBrush brush(all, shade(base, white ? 14 : 40), shade(base, white ? -20 : -32),
                                  gp::LinearGradientModeForwardDiagonal);
    gp::LinearGradientBrush light(gp::PointF(all.X, 0), gp::PointF(all.X + all.Width, 0),
                                  rgbc(0, 0, 0, 70), rgbc(0, 0, 0, 0));
    gp::Color cols[5] = {rgbc(0, 0, 0, 40), rgbc(255, 255, 255, white ? 120 : 80), rgbc(255, 255, 255, 0),
                         rgbc(0, 0, 0, 0), rgbc(0, 0, 0, 70)};
    gp::REAL pos[5] = {0.0f, 0.26f, 0.48f, 0.62f, 1.0f};
    light.SetInterpolationColors(cols, pos, 5);
    for (const auto& path : s) {
        g.FillPath(&brush, path.get());
        g.SetClip(path.get(), gp::CombineModeReplace);
        g.FillRectangle(&light, all.X - 2, all.Y - 2, all.Width + 4, all.Height + 4);
        g.ResetClip();
    }
}
void line(gp::Graphics& g, gp::Color c, float w, float x1, float y1, float x2, float y2) {
    gp::Pen pen(c, w);
    pen.SetStartCap(gp::LineCapRound);
    pen.SetEndCap(gp::LineCapRound);
    g.DrawLine(&pen, x1, y1, x2, y2);
}

void dot(gp::Graphics& g, gp::Color c, float cx, float cy, float r) {
    gp::SolidBrush br(c);
    g.FillEllipse(&br, cx - r, cy - r, 2 * r, 2 * r);
}

gp::GraphicsPath* newPath(Shape& s) {
    s.emplace_back(new gp::GraphicsPath());
    return s.back().get();
}

void addRoundRect(Shape& s, float x, float y, float w, float h, float r) {
    gp::GraphicsPath* p = newPath(s);
    p->AddArc(x, y, 2 * r, 2 * r, 180, 90);
    p->AddArc(x + w - 2 * r, y, 2 * r, 2 * r, 270, 90);
    p->AddArc(x + w - 2 * r, y + h - 2 * r, 2 * r, 2 * r, 0, 90);
    p->AddArc(x, y + h - 2 * r, 2 * r, 2 * r, 90, 90);
    p->CloseFigure();
}

// Колоколообразное тело: сверху шириной 2*top, снизу 2*bot, на высоте y0..y1.
void addBell(Shape& s, float y0, float y1, float top, float bot, float bulge) {
    gp::GraphicsPath* p = newPath(s);
    float yc = y0 + (y1 - y0) * 0.55f;
    p->AddBezier(50 - top, y0, 50 - top, yc, 50 - bot + bulge, yc + (y1 - yc) * 0.35f, 50 - bot, y1);
    p->AddLine(50 - bot, y1, 50 + bot, y1);
    p->AddBezier(50 + bot, y1, 50 + bot - bulge, yc + (y1 - yc) * 0.35f, 50 + top, yc, 50 + top, y0);
    p->CloseFigure();
}

void addBase(Shape& s) {
    addRoundRect(s, 21, 80, 58, 12, 4);
    addRoundRect(s, 26, 74, 48, 9, 3);
}

void pawnShape(Shape& s) {
    addEllipse(s, 37, 14, 26, 26);
    addBell(s, 36, 80, 8, 24, 2);
    addRoundRect(s, 31, 34, 38, 8, 4);
    addBase(s);
}

void bishopShape(Shape& s) {
    gp::GraphicsPath* h = newPath(s);  // митра
    h->AddBezier(50.f, 7.f, 62.f, 15.f, 67.f, 28.f, 62.f, 39.f);
    h->AddBezier(62.f, 39.f, 58.f, 47.f, 42.f, 47.f, 38.f, 39.f);
    h->AddBezier(38.f, 39.f, 33.f, 28.f, 38.f, 15.f, 50.f, 7.f);
    h->CloseFigure();
    addEllipse(s, 45.5f, 1.5f, 9, 9);
    addBell(s, 42, 80, 8, 24, 2);
    addRoundRect(s, 31, 41, 38, 8, 4);
    addBase(s);
}

void rookShape(Shape& s) {
    addPoly(s, {{28, 10}, {28, 26}, {34, 32}, {36, 62}, {30, 72}, {30, 78}, {70, 78}, {70, 72}, {64, 62},
                {66, 32}, {72, 26}, {72, 10}, {60, 10}, {60, 19}, {56, 19}, {56, 10}, {44, 10},
                {44, 19}, {40, 19}, {40, 10}});
    addRoundRect(s, 29, 24, 42, 7, 3);
    addBase(s);
}

void queenShape(Shape& s) {
    addPoly(s, {{26, 24}, {32, 44}, {38, 18}, {44, 42}, {50, 14}, {56, 42}, {62, 18}, {68, 44}, {74, 24},
                {70, 56}, {30, 56}});
    for (float x : {26.f, 38.f, 50.f, 62.f, 74.f}) {
        float y = (x == 50.f) ? 12.f : (x == 38.f || x == 62.f) ? 16.f : 22.f;
        addEllipse(s, x - 4.5f, y - 4.5f, 9, 9);
    }
    addBell(s, 52, 80, 18, 24, 1);
    addRoundRect(s, 29, 52, 42, 8, 4);
    addBase(s);
}

void kingShape(Shape& s) {
    addPoly(s, {{46, 1}, {54, 1}, {54, 7}, {61, 7}, {61, 14}, {54, 14}, {54, 24}, {46, 24}, {46, 14},
                {39, 14}, {39, 7}, {46, 7}});
    gp::GraphicsPath* d = newPath(s);  // купол
    d->AddBezier(33.f, 50.f, 28.f, 32.f, 40.f, 22.f, 50.f, 22.f);
    d->AddBezier(50.f, 22.f, 60.f, 22.f, 72.f, 32.f, 67.f, 50.f);
    d->CloseFigure();
    addBell(s, 48, 80, 16, 24, 2);
    addRoundRect(s, 29, 47, 42, 8, 4);
    addBase(s);
}

// Конь, смотрит влево: плавный профиль головы и шеи.
void knightShape(Shape& s) {
    gp::GraphicsPath* p = newPath(s);
    p->AddLine(27.f, 78.f, 31.f, 70.f);
    p->AddBezier(31.f, 70.f, 34.f, 60.f, 44.f, 58.f, 45.f, 48.f);   // грудь и передняя линия шеи
    p->AddBezier(45.f, 48.f, 40.f, 48.f, 33.f, 54.f, 27.f, 57.f);   // нижняя челюсть
    p->AddBezier(27.f, 57.f, 20.f, 60.f, 15.f, 54.f, 19.f, 47.f);   // морда
    p->AddBezier(19.f, 47.f, 22.f, 40.f, 29.f, 36.f, 34.f, 27.f);   // лоб
    p->AddBezier(34.f, 27.f, 36.f, 20.f, 37.f, 14.f, 38.f, 6.f);    // к уху
    p->AddBezier(38.f, 6.f, 44.f, 9.f, 47.f, 12.f, 50.f, 16.f);     // ухо
    p->AddBezier(50.f, 16.f, 66.f, 18.f, 76.f, 36.f, 77.f, 56.f);   // загривок и спина
    p->AddBezier(77.f, 56.f, 78.f, 66.f, 75.f, 72.f, 75.f, 78.f);
    p->CloseFigure();
    addBase(s);
}

void knightDetails(gp::Graphics& g, gp::Color edge, float pw) {
    dot(g, edge, 33.5f, 31.5f, 2.8f);                 // глаз
    dot(g, rgbc(255, 255, 255, 200), 34.2f, 30.6f, 0.9f);
    dot(g, edge, 20.5f, 51.f, 1.5f);                  // ноздря
    line(g, edge, pw * 0.7f, 22.f, 57.f, 29.f, 55.f);  // рот
    gp::Pen mane(edge, pw * 0.8f);
    mane.SetStartCap(gp::LineCapRound);
    mane.SetEndCap(gp::LineCapRound);
    g.DrawBezier(&mane, 44.f, 18.f, 58.f, 22.f, 66.f, 36.f, 67.f, 52.f);  // грива
    g.DrawBezier(&mane, 41.f, 26.f, 52.f, 30.f, 58.f, 40.f, 58.f, 52.f);
}
// Крылья пегаса: дальнее темнее и смещено, ближнее светлее, с перьями.
void drawWingsShape(gp::Graphics& g, bool white, float pw, bool nearWingPass) {
    const vector<PF> wing = {{50, 52}, {64, 26}, {94, 3}, {84, 22}, {97, 25}, {83, 40}, {91, 46}, {70, 60}, {56, 64}};
    vector<PF> farWing;
    for (auto p : wing) farWing.push_back(PF(p.X - 10, p.Y + 4));
    gp::Color nearC = white ? rgbc(250, 250, 246) : rgbc(46, 46, 52);
    gp::Color farC = white ? rgbc(206, 204, 196) : rgbc(24, 24, 28);
    gp::Color edge = white ? rgbc(52, 46, 40) : rgbc(12, 12, 14);
    Shape a, b;
    addPoly(a, farWing);
    addPoly(b, wing);
    if (!nearWingPass) { paintShape(g, a, farC, edge, pw, white); return; }
    paintShape(g, b, nearC, edge, pw, white);
    gp::Color feather = white ? rgbc(150, 146, 138) : rgbc(120, 120, 130);
    line(g, feather, pw * 0.7f, 62, 44, 84, 20);
    line(g, feather, pw * 0.7f, 66, 50, 90, 38);
}

void drawCrownShape(gp::Graphics& g, bool white, float pw) {
    Shape s;
    addPoly(s, {{28, 22}, {28, 8}, {39, 15}, {47, 1}, {55, 15}, {66, 8}, {66, 22}});
    paintShape(g, s, white ? rgbc(250, 250, 246) : rgbc(30, 30, 34), rgbc(70, 20, 20), pw, white);
}

void drawCrossShape(gp::Graphics& g, bool white, float pw) {
    Shape s;
    addPoly(s, {{48, -2}, {56, -2}, {56, 4}, {63, 4}, {63, 11}, {56, 11}, {56, 24}, {48, 24}, {48, 11},
                {41, 11}, {41, 4}, {48, 4}});
    paintShape(g, s, white ? rgbc(250, 250, 246) : rgbc(30, 30, 34), rgbc(50, 15, 80), pw, white);
}

void drawLegsShape(gp::Graphics& g, gp::Color base, gp::Color edge, float pw, bool white) {
    const double leg[8][2] = {{0.40, 0.66}, {0.18, 0.72}, {0.06, 0.82}, {0.16, 0.92},
                              {0.24, 0.90}, {0.16, 0.84}, {0.28, 0.76}, {0.44, 0.80}};
    vector<PF> l, r;
    for (auto& q : leg) {
        l.push_back(PF(static_cast<float>(q[0] * 100), static_cast<float>(q[1] * 100)));
        r.push_back(PF(static_cast<float>((1.0 - q[0]) * 100), static_cast<float>(q[1] * 100)));
    }
    Shape s;
    addPoly(s, l);
    addPoly(s, r);
    paintShape(g, s, base, edge, pw, white);
}

void drawStar(gp::Graphics& g, float cx, float cy, float outer, gp::Color fill, gp::Color edge) {
    const double PI = 3.14159265358979;
    vector<PF> pts;
    for (int i = 0; i < 10; i++) {
        double rad = (i % 2 == 0) ? outer : outer * 0.45;
        double ang = -PI / 2 + i * PI / 5;
        pts.push_back(PF(static_cast<float>(cx + rad * std::cos(ang)), static_cast<float>(cy + rad * std::sin(ang))));
    }
    gp::SolidBrush br(fill);
    gp::Pen pen(edge, 1.2f);
    pen.SetLineJoin(gp::LineJoinRound);
    g.FillPolygon(&br, pts.data(), 10);
    g.DrawPolygon(&pen, pts.data(), 10);
}

void drawQuestion(gp::Graphics& g) {
    gp::FontFamily fam(L"Segoe UI");
    gp::Font font(&fam, 30.f, gp::FontStyleBold, gp::UnitPixel);
    gp::StringFormat fmt;
    fmt.SetAlignment(gp::StringAlignmentCenter);
    fmt.SetLineAlignment(gp::StringAlignmentCenter);
    gp::SolidBrush sh(rgbc(20, 20, 60));
    gp::SolidBrush mark(rgbc(60, 140, 245));
    g.DrawString(L"?", 1, &font, gp::RectF(31, 15, 40, 28), &fmt, &sh);
    g.DrawString(L"?", 1, &font, gp::RectF(30, 14, 40, 28), &fmt, &mark);
}

void drawAuraRings(gp::Graphics& g) {
    const struct { float inset; gp::Color color; } rings[] = {
        {3, rgbc(150, 235, 120)}, {10, rgbc(90, 200, 70)}};
    for (const auto& ring : rings) {
        gp::Pen pen(ring.color, 2.2f);
        g.DrawEllipse(&pen, ring.inset, ring.inset, 100 - 2 * ring.inset, 100 - 2 * ring.inset);
    }
}

// Фигура рисуется в квадрат по центру клетки.
// Рисует фигуру в ячейке w x h (пиксели), начало координат - левый верхний угол ячейки.
// Вызывается только из drawPiece, который хранит готовые картинки (см. кэш ниже).
void renderPiece(gp::Graphics& g, char p, float w, float h) {
    bool white = isWhitePiece(p);
    char up = static_cast<char>(toupper(static_cast<unsigned char>(p)));

    float side = std::min(w, h) * 0.94f;
    g.TranslateTransform((w - side) / 2, (h - side) / 2);
    g.ScaleTransform(side / 100, side / 100);
    float pw = std::max(2.0f, 130.0f / side);  // видимая толщина контура в условных единицах

    // Базовые цвета стороны.
    gp::Color base = white ? rgbc(247, 245, 238) : rgbc(70, 68, 68);
    gp::Color edge = white ? rgbc(52, 46, 40) : rgbc(14, 14, 14);
    switch (up) {
        case 'V': base = rgbc(214, 48, 48);  edge = rgbc(84, 14, 14); break;       // красная
        case 'G': base = rgbc(244, 202, 48); edge = rgbc(110, 80, 10); break;      // жёлтый
        case 'C': base = white ? rgbc(140, 200, 255) : rgbc(30, 80, 172);          // голубой
                  edge = white ? rgbc(30, 70, 130) : rgbc(8, 28, 78); break;
        case 'A': base = rgbc(150, 74, 202); edge = rgbc(58, 18, 92); break;       // фиолетовый
        case 'J': base = white ? rgbc(176, 228, 136) : rgbc(40, 96, 42); edge = rgbc(22, 54, 22); break;
        case 'H': base = white ? rgbc(204, 240, 168) : rgbc(36, 86, 50); edge = rgbc(20, 52, 26); break;
    }

    // Мелкие детали (глаз, прорезь слона): на чёрных обычных фигурах светлые.
    bool plainBlack = !white && std::string("KQRBNPMY").find(up) != std::string::npos;
    gp::Color detail = plainBlack ? rgbc(210, 210, 210) : edge;

    // Тень на полу.
    gp::SolidBrush floor(rgbc(0, 0, 0, 55));
    g.FillEllipse(&floor, 16.f, 85.f, 68.f, 9.f);

    Shape s;
    switch (up) {
        case 'K': kingShape(s); paintShape(g, s, base, edge, pw, white); break;
        case 'Q': queenShape(s); paintShape(g, s, base, edge, pw, white); break;
        case 'R': rookShape(s); paintShape(g, s, base, edge, pw, white); break;
        case 'B': bishopShape(s); paintShape(g, s, base, edge, pw, white);
                  line(g, detail, pw * 0.9f, 46, 35, 56, 20); break;
        case 'N': knightShape(s); paintShape(g, s, base, edge, pw, white); knightDetails(g, detail, pw); break;
        case 'P': case 'M': case 'Y': pawnShape(s); paintShape(g, s, base, edge, pw, white); break;
        case 'G':
            drawWingsShape(g, white, pw, false);
            knightShape(s); paintShape(g, s, base, edge, pw, white); knightDetails(g, edge, pw);
            drawWingsShape(g, white, pw, true);
            break;
        case 'V':
            knightShape(s); paintShape(g, s, base, edge, pw, white); knightDetails(g, edge, pw);
            { gp::GraphicsState cs = g.Save(); g.TranslateTransform(-1.f, 0.f); drawCrownShape(g, white, pw); g.Restore(cs); }
            break;
        case 'A':
            knightShape(s); paintShape(g, s, base, edge, pw, white); knightDetails(g, edge, pw);
            { gp::GraphicsState cs = g.Save(); g.TranslateTransform(-8.f, 4.f); drawCrossShape(g, white, pw); g.Restore(cs); }
            break;
        case 'C': {
            // Кентавр: голова коня над башней.
            addPoly(s, {{30, 54}, {70, 54}, {72, 70}, {80, 80}, {80, 91}, {20, 91}, {20, 80}, {28, 70}});
            addPoly(s, {{26, 50}, {74, 50}, {74, 58}, {26, 58}});
            paintShape(g, s, base, edge, pw, white);
            gp::GraphicsState st = g.Save();
            g.TranslateTransform(19.6f, 1.0f);
            g.ScaleTransform(0.64f, 0.64f);
            Shape horse;
            knightShape(horse);
            horse.pop_back();  // без собственной подставки
            horse.pop_back();
            paintShape(g, horse, base, edge, pw / 0.64f * 0.8f, white);
            knightDetails(g, edge, pw / 0.64f * 0.8f);
            g.Restore(st);
            break;
        }
        case 'J':
            drawLegsShape(g, base, edge, pw, white);
            pawnShape(s); paintShape(g, s, base, edge, pw, white);
            line(g, edge, pw, 45, 20, 32, 3);
            line(g, edge, pw, 55, 20, 68, 3);
            break;
        case 'H':
            drawAuraRings(g);
            bishopShape(s); paintShape(g, s, base, edge, pw, white);
            line(g, edge, pw * 0.9f, 45, 36, 56, 20);
            {
                gp::Color spot = white ? rgbc(110, 180, 80) : rgbc(120, 200, 100);
                dot(g, spot, 44, 66, 3.4f);
                dot(g, spot, 57, 70, 3.4f);
                dot(g, spot, 50, 56, 2.6f);
            }
            break;
    }
    if (up == 'M') drawStar(g, 50, 28, 11, rgbc(224, 32, 32), rgbc(90, 0, 0));
    if (up == 'Y') drawQuestion(g);
}

// Кэш картинок фигур: ключ - фигура и размер в пикселях. Раньше каждая фигура заново строила
// десятки контуров и градиентов на каждой перерисовке, из-за этого кастомные партии с 30+ ферзями тормозили.
std::map<std::tuple<char, int, int>, std::unique_ptr<gp::Bitmap>> g_pieceCache;

void drawPiece(HDC hdc, RECT rc, char p, HFONT) {
    if (p == '.') return;
    if (isWall(p)) {
        drawWall(hdc, rc, isWhitePiece(p));
        return;
    }
    POINT corner[2] = {{rc.left, rc.top}, {rc.right, rc.bottom}};
    LPtoDP(hdc, corner, 2);  // GDI+ рисует в пикселях устройства, учитываем масштаб режима отображения
    int x = corner[0].x, y = corner[0].y;
    int w = corner[1].x - corner[0].x, h = corner[1].y - corner[0].y;
    if (w <= 0 || h <= 0) return;

    auto key = std::make_tuple(p, w, h);
    auto it = g_pieceCache.find(key);
    if (it == g_pieceCache.end()) {
        if (g_pieceCache.size() > 300) g_pieceCache.clear();  // после смены размера окна старые картинки не нужны
        auto bmp = std::make_unique<gp::Bitmap>(w, h, PixelFormat32bppARGB);
        {
            gp::Graphics bg(bmp.get());
            bg.Clear(gp::Color(0, 0, 0, 0));
            bg.SetSmoothingMode(gp::SmoothingModeAntiAlias);
            bg.SetTextRenderingHint(gp::TextRenderingHintAntiAlias);
            renderPiece(bg, p, static_cast<float>(w), static_cast<float>(h));
        }
        it = g_pieceCache.emplace(key, std::move(bmp)).first;
    }

    int savedDc = SaveDC(hdc);
    SetMapMode(hdc, MM_TEXT);  // GDI+ сам работает в пикселях
    {
        gp::Graphics g(hdc);
        g.DrawImage(it->second.get(), x, y, w, h);
    }
    RestoreDC(hdc, savedDc);
}

void fillRect(HDC hdc, const RECT& rc, COLORREF color) {
    HBRUSH brush = CreateSolidBrush(color);
    FillRect(hdc, &rc, brush);
    DeleteObject(brush);
}

// Скруглённый прямоугольник с заливкой и контуром.
void roundRect(HDC hdc, RECT rc, COLORREF fill, COLORREF edge, int radius) {
    HBRUSH brush = CreateSolidBrush(fill);
    HPEN pen = CreatePen(PS_SOLID, 1, edge);
    HGDIOBJ oldBrush = SelectObject(hdc, brush);
    HGDIOBJ oldPen = SelectObject(hdc, pen);
    RoundRect(hdc, rc.left, rc.top, rc.right, rc.bottom, radius, radius);
    SelectObject(hdc, oldPen);
    SelectObject(hdc, oldBrush);
    DeleteObject(pen);
    DeleteObject(brush);
}

// Кнопка: тень, объёмная заливка, светлая полоса сверху и подпись.
void drawButton(HDC hdc, RECT rc, const wchar_t* text, bool selected, HFONT font) {
    RECT shadow = rc;
    OffsetRect(&shadow, 0, 4);
    roundRect(hdc, shadow, RGB(16, 14, 12), RGB(16, 14, 12), 14);
    roundRect(hdc, rc, selected ? RGB(108, 140, 78) : RGB(88, 82, 76),
              selected ? RGB(62, 88, 40) : RGB(54, 50, 46), 14);
    RECT light{rc.left + 10, rc.top + 3, rc.right - 10, rc.top + 7};
    COLORREF lightColor = selected ? RGB(158, 192, 118) : RGB(128, 120, 111);
    roundRect(hdc, light, lightColor, lightColor, 4);
    drawText(hdc, rc, text, font, RGB(255, 255, 255), DT_CENTER | DT_VCENTER | DT_SINGLELINE);
}

struct Fonts {
    HFONT button, piece, editPiece, palPiece, status, title, label, small;
};

HFONT makeFont(int height, const wchar_t* face, int weight = FW_NORMAL) {
    return CreateFontW(height, 0, 0, 0, weight, FALSE, FALSE, FALSE,
                       DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                       CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, face);
}

// Значок оценки в правом верхнем углу клетки хода.
void drawBadge(HDC hdc, RECT cell, Grade g) {
    GradeStyle st = gradeStyle(g);
    const int rad = 14;
    int cx = cell.right - rad - 2;
    int cy = cell.top + rad + 2;
    HBRUSH brush = CreateSolidBrush(st.color);
    HPEN pen = CreatePen(PS_SOLID, 1, RGB(25, 25, 25));
    HGDIOBJ oldBrush = SelectObject(hdc, brush);
    HGDIOBJ oldPen = SelectObject(hdc, pen);
    Ellipse(hdc, cx - rad, cy - rad, cx + rad, cy + rad);
    SelectObject(hdc, oldPen);
    SelectObject(hdc, oldBrush);
    DeleteObject(pen);
    DeleteObject(brush);

    HFONT font = makeFont(-15, L"Segoe UI Symbol", FW_BOLD);
    RECT tr{cx - rad, cy - rad, cx + rad, cy + rad};
    drawText(hdc, tr, st.symbol, font, RGB(255, 255, 255), DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    DeleteObject(font);
}

void paintMode(HDC hdc, const Fonts& f) {
    const UINT center = DT_CENTER | DT_VCENTER | DT_SINGLELINE;
    RECT title{0, 60, CLIENT_W, 150};
    RECT titleShadow = title;
    OffsetRect(&titleShadow, 4, 4);
    drawText(hdc, titleShadow, L"ШАХМАТЫ", f.title, RGB(14, 12, 10), center);
    drawText(hdc, title, L"ШАХМАТЫ", f.title, RGB(240, 217, 181), center);
    // Золотые линии под заголовком и внизу, ряд декоративных фигур.
    fillRect(hdc, RECT{190, 150, 490, 153}, RGB(176, 142, 84));
    const char row[6] = {'N', 'B', 'Q', 'k', 'b', 'n'};
    for (int i = 0; i < 6; i++) {
        int x = 130 + i * 84;
        drawPiece(hdc, RECT{x, 620, x + 70, 690}, row[i], f.editPiece);
    }
    fillRect(hdc, RECT{190, 712, 490, 715}, RGB(176, 142, 84));

    drawButton(hdc, modeButton(0), L"С ботом", false, f.button);
    drawButton(hdc, modeButton(1), L"Вдвоём (на одном устройстве)", false, f.button);
    drawButton(hdc, modeButton(2), L"Кастомный режим", false, f.button);
    drawButton(hdc, modeButton(3), L"Настройки", false, f.button);
    drawButton(hdc, modeButton(4), L"Онлайн (против игроков)", false, f.button);
}

void paintSettings(HDC hdc, const Fonts& f) {
    const UINT center = DT_CENTER | DT_VCENTER | DT_SINGLELINE;
    RECT title{0, 60, CLIENT_W, 150};
    drawText(hdc, title, L"НАСТРОЙКИ", f.title, RGB(240, 217, 181), center);

    RECT label{0, 170, CLIENT_W, 210};
    drawText(hdc, label, L"Разрешение экрана", f.label, RGB(220, 215, 205), center);
    for (size_t i = 0; i < g_resolutions.size(); i++) {
        wchar_t text[32];
        wsprintfW(text, L"%d x %d", g_resolutions[i].w, g_resolutions[i].h);
        bool sel = g_modeChanged && g_resolutions[i].w == g_selW && g_resolutions[i].h == g_selH;
        drawButton(hdc, settingsResButton(static_cast<int>(i)), text, sel, f.button);
    }

    drawButton(hdc, settingsFullButton(),
               g_fullscreen ? L"Выйти из полноэкранного" : L"Полноэкранный режим", false, f.button);
    drawButton(hdc, settingsLangButton(), g_english ? L"Language: English" : L"Язык: Русский", false, f.button);
    drawButton(hdc, settingsBackButton(), L"Назад", false, f.button);
}

void paintBotSetup(HDC hdc, const Fonts& f) {
    const UINT center = DT_CENTER | DT_VCENTER | DT_SINGLELINE;

    RECT title{0, 40, CLIENT_W, 110};
    drawText(hdc, title, L"Игра с ботом", f.title, RGB(240, 217, 181), center);

    RECT l1{0, 150, CLIENT_W, 180};
    drawText(hdc, l1, L"Уровень бота", f.label, RGB(220, 220, 220), center);
    for (int i = 0; i < 3; i++)
        drawButton(hdc, menuLevelButton(i), LEVEL_NAMES[i], g_menuLevel == i + 1, f.button);

    RECT l2{0, 290, CLIENT_W, 320};
    drawText(hdc, l2, L"Ваш цвет", f.label, RGB(220, 220, 220), center);
    drawButton(hdc, menuColorButton(0), L"Белые", g_menuWhite, f.button);
    drawButton(hdc, menuColorButton(1), L"Чёрные", !g_menuWhite, f.button);

    drawButton(hdc, menuStartButton(), L"Начать игру", true, f.button);
    drawButton(hdc, setupBackButton(), L"Назад", false, f.button);
}

RECT chatButton();                        // кнопка чата (определена в блоке чата ниже)
void drawChatIcon(HDC hdc, int cx, int cy);
void drawChatBadge(HDC hdc);
void openChat(HWND hwnd);

// Живая комната: чёрный видит доску со своей стороны (его клетки внизу). Клетка на экране -> индекс доски.
int editView(int r, int c) { return (g_live && !g_editZoneWhite) ? (7 - r) * 8 + (7 - c) : r * 8 + c; }

void paintEditor(HDC hdc, const Fonts& f) {
    const UINT center = DT_CENTER | DT_VCENTER | DT_SINGLELINE;

    // Клетки и фигуры.
    for (int r = 0; r < 8; r++) {
        for (int c = 0; c < 8; c++) {
            int sq = editView(r, c);
            RECT cell{EDIT_X + c * ECELL, EDIT_Y + r * ECELL,
                      EDIT_X + (c + 1) * ECELL, EDIT_Y + (r + 1) * ECELL};
            bool light = (r + c) % 2 == 0;
            fillRect(hdc, cell, light ? RGB(240, 217, 181) : RGB(181, 136, 99));
            if (g_editBoard[sq] != '.')
                drawPiece(hdc, cell, g_editBoard[sq], f.editPiece);
        }
    }

    // Кнопка чата в живой комнате (чат между создателем и соперником).
    if (g_live) { drawButton(hdc, chatButton(), L"", false, f.button); drawChatIcon(hdc, 610, 35); drawChatBadge(hdc); }

    // Палитра.
    const vector<int> list = palIndices();
    for (int v = 0; v < PAL_VISIBLE && g_palScroll + v < static_cast<int>(list.size()); v++) {
        int i = list[g_palScroll + v];
        RECT rc = paletteButton(v);
        fillRect(hdc, rc, g_palSel == i ? RGB(118, 150, 86) : RGB(80, 76, 72));
        RECT glyphRc{rc.left, rc.top, rc.left + 40, rc.bottom};
        RECT nameRc{rc.left + 42, rc.top, rc.right, rc.bottom};
        if (PALETTE[i] != '.') {
            drawPiece(hdc, glyphRc, PALETTE[i], f.palPiece);
        } else {
            drawText(hdc, glyphRc, L"×", f.button, RGB(255, 255, 255), center);
        }
        drawText(hdc, nameRc, PALETTE_NAMES[i], f.small, RGB(255, 255, 255),
                 DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    }

    drawButton(hdc, edClearButton(), L"Очистить", false, f.button);
    if (!g_live) drawButton(hdc, edStdButton(), L"Стандарт", false, f.button);
    drawButton(hdc, edTurnButton(), g_editWhite ? L"Ходят: белые" : L"Ходят: чёрные", false, f.button);
    drawButton(hdc, edBackButton(), L"Назад", false, f.button);
    if (g_editOnline) {
        drawButton(hdc, edCreateRoomButton(),
                   g_live ? (liveMineReady() ? L"Снять готовность" : L"Готово") : L"Создать комнату", true, f.button);
    } else {
        drawButton(hdc, edWithBotButton(), L"Играть с ботом", true, f.button);
        drawButton(hdc, edWithFriendButton(), L"Играть вдвоём", true, f.button);
    }

    RECT msg{20, 680, 660, 720};
    drawText(hdc, msg, g_editMsg.c_str(), f.label, RGB(255, 220, 120),
             DT_LEFT | DT_VCENTER | DT_SINGLELINE);
}

// Окно подтверждения в партии: 0 - нет, 1 - выход в меню, 2 - сдача.
int g_confirmKind = 0;
RECT surrenderButton() { return RECT{330, BTN_Y, 470, BTN_Y + BTN_H}; }
RECT drawOfferButton() { return RECT{186, BTN_Y, 324, BTN_Y + BTN_H}; }  // между "В меню" и "Сдаться"
RECT confirmBox() { return RECT{60, 250, 620, 430}; }
RECT confirmYesButton() { return RECT{150, 340, 320, 395}; }
RECT confirmNoButton() { return RECT{360, 340, 530, 395}; }

void paintGame(HDC hdc, const Fonts& f) {
    drawButton(hdc, backButton(), L"В меню", false, f.button);
    if (!g_online) drawButton(hdc, newGameButton(), L"Новая игра", false, f.button);
    else {
        if (!g_gameOver) {
            drawButton(hdc, surrenderButton(), L"Сдаться", false, f.button);
            const string mySide = g_playerWhite ? "white" : "black";
            if (g_drawOffer.empty()) drawButton(hdc, drawOfferButton(), L"Предложить ничью", false, f.small);
            else if (g_drawOffer == mySide) drawButton(hdc, drawOfferButton(), L"Отозвать", false, f.button);
        }
        drawButton(hdc, chatButton(), L"", false, f.button);
        drawChatIcon(hdc, 610, 35);
        drawChatBadge(hdc);
    }

    for (int r = 0; r < 8; r++) {
        for (int c = 0; c < 8; c++) {
            int sq = viewSquare(r, c);
            RECT cell{BOARD_X + c * CELL, BOARD_Y + r * CELL,
                      BOARD_X + (c + 1) * CELL, BOARD_Y + (r + 1) * CELL};

            bool light = (r + c) % 2 == 0;
            COLORREF color = light ? RGB(240, 217, 181) : RGB(181, 136, 99);
            if (sq == g_lastFrom || sq == g_lastTo) color = RGB(246, 246, 105);  // последний ход - жёлтый
            if (g_hasSel && sq == g_sel) color = RGB(130, 190, 240);             // выбранная фигура - голубая
            if (sq == g_checkSq) color = RGB(230, 60, 60);                       // король под шахом - красный
            fillRect(hdc, cell, color);

            if (g_board[sq] != '.')
                drawPiece(hdc, cell, g_board[sq], f.piece);

            for (const Move& m : g_selMoves) {
                if (m.to != sq) continue;
                int cx = (cell.left + cell.right) / 2;
                int cy = (cell.top + cell.bottom) / 2;
                HBRUSH dot = CreateSolidBrush(RGB(90, 110, 70));
                HGDIOBJ oldBrush = SelectObject(hdc, dot);
                HGDIOBJ oldPen = SelectObject(hdc, GetStockObject(NULL_PEN));
                Ellipse(hdc, cx - 12, cy - 12, cx + 12, cy + 12);
                SelectObject(hdc, oldPen);
                SelectObject(hdc, oldBrush);
                DeleteObject(dot);
            }
        }
    }

    // Окно выбора фигуры при превращении пешки.
    if (g_promoPending) {
        RECT panel{BOARD_X + 2 * CELL - 6, BOARD_Y + 3 * CELL - 6,
                   BOARD_X + 6 * CELL + 6, BOARD_Y + 4 * CELL + 6};
        fillRect(hdc, panel, RGB(40, 40, 40));
        for (size_t i = 0; i < g_promoMoves.size() && i < 4; i++) {
            RECT rc = promoRect(static_cast<int>(i));
            fillRect(hdc, rc, RGB(235, 230, 220));
            char ch = g_promoMoves[i].promo;
            if (!g_whiteToMove) ch = static_cast<char>(tolower(static_cast<unsigned char>(ch)));
            drawPiece(hdc, rc, ch, f.piece);
        }
    }

    // Значок оценки последнего хода - на его клетке назначения.
    if (g_lastGrade != G_NONE && g_lastTo >= 0) {
        for (int r = 0; r < 8; r++) {
            for (int c = 0; c < 8; c++) {
                if (viewSquare(r, c) != g_lastTo) continue;
                RECT cell{BOARD_X + c * CELL, BOARD_Y + r * CELL,
                          BOARD_X + (c + 1) * CELL, BOARD_Y + (r + 1) * CELL};
                drawBadge(hdc, cell, g_lastGrade);
            }
        }
    }

    RECT st{20, BOARD_Y + 8 * CELL + 6, CLIENT_W - 20, BOARD_Y + 8 * CELL + 36};
    drawText(hdc, st, g_status.c_str(), f.status, RGB(255, 255, 255),
             DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    RECT rv{20, BOARD_Y + 8 * CELL + 38, CLIENT_W - 20, BOARD_Y + 8 * CELL + 64};
    drawText(hdc, rv, g_reviewText.c_str(), f.label, RGB(230, 220, 170),
             DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    if (g_confirmKind != 0) {  // окно подтверждения поверх партии
        RECT box = confirmBox();
        RECT shadow = box;
        OffsetRect(&shadow, 0, 4);
        roundRect(hdc, shadow, RGB(16, 14, 12), RGB(16, 14, 12), 18);
        roundRect(hdc, box, RGB(40, 37, 34), RGB(40, 37, 34), 18);
        RECT msg{box.left + 20, box.top + 20, box.right - 20, box.top + 85};
        const wchar_t* text = g_confirmKind == 1 ? L"Выйти из партии? Это засчитается как поражение."
            : g_confirmKind == 3 ? L"Соперник предлагает ничью."
            : L"Сдаться и засчитать поражение?";
        drawText(hdc, msg, text, f.status, RGB(255, 255, 255),
                 DT_CENTER | DT_VCENTER | DT_WORDBREAK);
        const bool offer = g_confirmKind == 3;
        drawButton(hdc, confirmYesButton(), offer ? L"Принять" : L"Да", true, f.button);
        drawButton(hdc, confirmNoButton(), offer ? L"Отказаться" : L"Нет", false, f.button);
    }
}

// Экраны онлайна (определены ниже, в разделе "ОНЛАЙН").
void paintAuth(HDC hdc, const Fonts& f);
void paintWait(HDC hdc, const Fonts& f);
void paintRooms(HDC hdc, const Fonts& f);
void paintRoomSetup(HDC hdc, const Fonts& f);
void paintChat(HDC hdc, const Fonts& f);

void drawAdminOverlay(HDC hdc, const Fonts& f);  // оверлей админ-панели (определён ниже)

void paint(HDC hdc, int w, int h) {
    fillRect(hdc, RECT{0, 0, w, h}, RGB(49, 46, 43));

    Fonts f{makeFont(-20, L"Segoe UI"),
            makeFont(-62, L"Segoe UI Symbol"),
            makeFont(-46, L"Segoe UI Symbol"),
            makeFont(-28, L"Segoe UI Symbol"),
            makeFont(-24, L"Segoe UI"),
            makeFont(-56, L"Segoe UI", FW_BOLD),
            makeFont(-22, L"Segoe UI"),
            makeFont(-15, L"Segoe UI")};

    switch (g_screen) {
        case SCREEN_MODE:     paintMode(hdc, f); break;
        case SCREEN_BOTSETUP: paintBotSetup(hdc, f); break;
        case SCREEN_EDITOR:   paintEditor(hdc, f); break;
        case SCREEN_GAME:     paintGame(hdc, f); break;
        case SCREEN_SETTINGS: paintSettings(hdc, f); break;
        case SCREEN_AUTH:     paintAuth(hdc, f); break;
        case SCREEN_WAIT:     paintWait(hdc, f); break;
        case SCREEN_ROOMS:    paintRooms(hdc, f); break;
        case SCREEN_ROOMSETUP: paintRoomSetup(hdc, f); break;
        case SCREEN_CHAT:     paintChat(hdc, f); break;
    }
    drawAdminOverlay(hdc, f);  // кнопка "Админ" и панель поверх любого экрана

    DeleteObject(f.button);
    DeleteObject(f.piece);
    DeleteObject(f.editPiece);
    DeleteObject(f.palPiece);
    DeleteObject(f.status);
    DeleteObject(f.title);
    DeleteObject(f.label);
    DeleteObject(f.small);
}

// Обработка клика на экране главного меню (режим).
void clickMode(HWND hwnd, POINT pt) {
    if (hit(modeButton(0), pt)) {  // с ботом
        g_vsBot = true;
        g_startBoard = startBoard();
        g_startWhite = true;
        g_screen = SCREEN_BOTSETUP;
    } else if (hit(modeButton(1), pt)) {  // вдвоём
        g_vsBot = false;
        g_startBoard = startBoard();
        g_startWhite = true;
        startGame(hwnd);
    } else if (hit(modeButton(2), pt)) {  // кастомный режим
        g_editOnline = false;
        g_screen = SCREEN_EDITOR;
    } else if (hit(modeButton(3), pt)) {  // настройки
        g_screen = SCREEN_SETTINGS;
    } else if (hit(modeButton(4), pt)) {  // онлайн: без входа - экран входа, иначе меню онлайна
        if (g_token.empty()) g_screen = SCREEN_AUTH;
        else enterOnlineMenu(hwnd);
    }
}

void clickBotSetup(HWND hwnd, POINT pt) {
    for (int i = 0; i < 3; i++)
        if (hit(menuLevelButton(i), pt)) g_menuLevel = i + 1;
    for (int i = 0; i < 2; i++)
        if (hit(menuColorButton(i), pt)) g_menuWhite = (i == 0);
    if (hit(menuStartButton(), pt)) startGame(hwnd);
    if (hit(setupBackButton(), pt)) g_screen = SCREEN_MODE;
}

void clickEditor(HWND hwnd, POINT pt, int x, int y) {
    const vector<int> list = palIndices();
    for (int v = 0; v < PAL_VISIBLE && g_palScroll + v < static_cast<int>(list.size()); v++)
        if (hit(paletteButton(v), pt)) g_palSel = list[g_palScroll + v];

    if (g_live && hit(chatButton(), pt)) { openChat(hwnd); return; }
    if (g_live) {
        liveButtons(hwnd, pt);
    } else if (hit(edClearButton(), pt)) {
        g_editBoard = emptyBoard();
        g_editMsg.clear();
    } else if (hit(edStdButton(), pt)) {
        g_editBoard = startBoard();
        g_editMsg.clear();
    } else if (hit(edTurnButton(), pt)) {
        g_editWhite = !g_editWhite;
    } else if (hit(edBackButton(), pt)) {
        g_screen = SCREEN_MODE;
    } else if (hit(edWithBotButton(), pt)) {
        if (validateEditPosition()) {
            g_vsBot = true;
            g_startBoard = g_editBoard; updateCastlingRights(g_startBoard, true);
            g_startWhite = g_editWhite;
            g_screen = SCREEN_BOTSETUP;
        }
    } else if (hit(edWithFriendButton(), pt)) {
        if (validateEditPosition()) {
            g_vsBot = false;
            g_startBoard = g_editBoard; updateCastlingRights(g_startBoard, true);
            g_startWhite = g_editWhite;
            startGame(hwnd);
        }
    }

    if (x >= EDIT_X && y >= EDIT_Y && x < EDIT_X + 8 * ECELL && y < EDIT_Y + 8 * ECELL) {
        int col = (x - EDIT_X) / ECELL;
        int row = (y - EDIT_Y) / ECELL;
        int sq = editView(row, col);
        char before = g_editBoard[sq];
        placeOnEditor(sq);
        if (g_live && g_editBoard[sq] != before)  // живая комната: изменение сразу уходит на сервер
            sendLiveEdit(hwnd, string("{\"ops\":[{\"sq\":") + to_string(sq) + ",\"p\":\"" +
                               string(1, g_editBoard[sq]) + "\"}]}");
    }
}

// Клик в окне выбора фигуры при превращении (или мимо - отмена).
void handlePromoClick(HWND hwnd, POINT pt) {
    g_promoPending = false;
    for (size_t i = 0; i < g_promoMoves.size() && i < 4; i++) {
        if (hit(promoRect(static_cast<int>(i)), pt)) {
            Move chosen = g_promoMoves[i];
            g_promoMoves.clear();
            playHumanMove(hwnd, chosen);
            return;
        }
    }
    g_promoMoves.clear();
}

// Полноэкранный режим. Вся картинка рисуется в логических координатах 680x780,
// а при растягивании окна масштабируется (с сохранением пропорций и полями по краям).
RECT g_windowedRect{};
// Обычное окно: можно растягивать за края и разворачивать кнопкой в углу.
const DWORD WINDOWED_STYLE = WS_OVERLAPPEDWINDOW;

struct View {
    int offX, offY;  // где начинается логическая область в клиентской области окна
    int dw, dh;      // её размер в пикселях
};

// Фон окна: тёмная шашечная текстура (вместо чёрных полос по бокам).
void drawBackdrop(HDC hdc, int w, int h) {
    fillRect(hdc, RECT{0, 0, w, h}, RGB(26, 23, 21));
    const int S = 120;
    for (int y = 0; y < h; y += S)
        for (int x = 0; x < w; x += S)
            if (((x / S) + (y / S)) % 2 == 0)
                fillRect(hdc, RECT{x, y, x + S, y + S}, RGB(32, 29, 27));
}

// Золотая рамка вокруг игрового поля.
void drawCanvasFrame(HDC hdc, const View& v) {
    RECT out{v.offX - 2, v.offY - 2, v.offX + v.dw + 2, v.offY + v.dh + 2};
    HBRUSH brush = CreateSolidBrush(RGB(150, 118, 72));
    FrameRect(hdc, &out, brush);
    InflateRect(&out, -1, -1);
    FrameRect(hdc, &out, brush);
    DeleteObject(brush);
}

int sumValue(const vector<char>& pieces) {
    int s = 0;
    for (char p : pieces) s += pieceValue(static_cast<char>(toupper(static_cast<unsigned char>(p))));
    return s;
}

// Панель взятых фигур: заголовок, сетка фигур (сильные сверху) и перевес.
void drawCapturedPanel(HDC hdc, RECT rc, const wchar_t* title, vector<char> pieces, const wstring& balance) {
    roundRect(hdc, rc, RGB(44, 40, 36), RGB(96, 80, 56), 18);
    HFONT head = makeFont(-22, L"Segoe UI", FW_BOLD);
    HFONT small = makeFont(-17, L"Segoe UI");
    HFONT glyph = makeFont(-80, L"Segoe UI Symbol");
    RECT tr{rc.left + 14, rc.top + 10, rc.right - 14, rc.top + 40};
    drawText(hdc, tr, title, head, RGB(240, 217, 181), DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    std::sort(pieces.begin(), pieces.end(), [](char a, char b) {
        return victimValue(a) > victimValue(b);
    });
    const int cell = 112;
    int cols = std::max(1, static_cast<int>(rc.right - rc.left - 20) / cell);
    for (size_t i = 0; i < pieces.size(); i++) {
        int x = rc.left + 10 + (static_cast<int>(i) % cols) * cell;
        int y = rc.top + 50 + (static_cast<int>(i) / cols) * cell;
        drawPiece(hdc, RECT{x, y, x + cell, y + cell}, pieces[i], glyph);
    }
    if (pieces.empty()) {
        RECT none{rc.left + 14, rc.top + 50, rc.right - 14, rc.top + 90};
        drawText(hdc, none, L"пока пусто", small, RGB(150, 140, 125), DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    }
    if (!balance.empty()) {
        RECT br{rc.left + 14, rc.bottom - 44, rc.right - 14, rc.bottom - 12};
        drawText(hdc, br, balance.c_str(), head, RGB(230, 220, 170), DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    }
    DeleteObject(glyph);
    DeleteObject(small);
    DeleteObject(head);
}

// Столы по бокам доски во время игры: слева - что взяли белые, справа - что взяли чёрные.
void drawSidePanels(HDC hdc, const View& v, int w, int h) {
    int leftW = v.offX;
    int rightX = v.offX + v.dw;
    int rightW = w - rightX;
    if (leftW < 150 || rightW < 150) return;  // окно слишком узкое - панелей нет
    (void)h;

    int diff = sumValue(g_capturedByWhite) - sumValue(g_capturedByBlack);  // >0 - перевес белых
    auto pawns = [](int value) {
        int t = std::abs(value) / 10;  // десятые доли пешки
        return std::to_wstring(t / 10) + L"," + std::to_wstring(t % 10);
    };
    wstring leftBal = diff > 0 ? trs(L"Перевес: +") + pawns(diff) : L"";
    wstring rightBal = diff < 0 ? trs(L"Перевес: +") + pawns(diff) : L"";

    RECT lp{12, v.offY, leftW - 12, v.offY + v.dh};
    RECT rp{rightX + 12, v.offY, w - 12, v.offY + v.dh};
    drawCapturedPanel(hdc, lp, L"Взято белыми", g_capturedByWhite, leftBal);
    drawCapturedPanel(hdc, rp, L"Взято чёрными", g_capturedByBlack, rightBal);
}

View currentView(int w, int h) {
    // Масштаб подбираем так, чтобы поле целиком влезло в окно.
    int dw = w, dh = h;
    if (w * CLIENT_H > h * CLIENT_W) dw = h * CLIENT_W / CLIENT_H;
    else dh = w * CLIENT_H / CLIENT_W;
    return View{(w - dw) / 2, (h - dh) / 2, dw, dh};
}

// Переводит координаты клика из окна в логические координаты поля.
// Возвращает false, если клик пришёлся на чёрную полосу по краям.
bool toLogical(HWND hwnd, int x, int y, POINT& out) {
    RECT rc;
    GetClientRect(hwnd, &rc);
    View v = currentView(rc.right, rc.bottom);
    int lx = x - v.offX, ly = y - v.offY;
    if (lx < 0 || ly < 0 || lx >= v.dw || ly >= v.dh) return false;
    out.x = lx * CLIENT_W / v.dw;
    out.y = ly * CLIENT_H / v.dh;
    return true;
}

// Полноэкранный режим: окно без рамки на весь монитор.
void goFullscreen(HWND hwnd) {
    MONITORINFO mi{};
    mi.cbSize = sizeof(mi);
    if (!GetMonitorInfoW(MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST), &mi)) return;
    if (!g_fullscreen) {
        GetWindowRect(hwnd, &g_windowedRect);
        // Меняем только рамку окна, флаг WS_VISIBLE сохраняем, иначе окно перестаёт перерисовываться.
        LONG_PTR cur = GetWindowLongPtrW(hwnd, GWL_STYLE);
        SetWindowLongPtrW(hwnd, GWL_STYLE, (cur & ~static_cast<LONG_PTR>(WINDOWED_STYLE)) | WS_POPUP);
        g_fullscreen = true;
    }
    SetWindowPos(hwnd, HWND_TOP, mi.rcMonitor.left, mi.rcMonitor.top,
                 mi.rcMonitor.right - mi.rcMonitor.left,
                 mi.rcMonitor.bottom - mi.rcMonitor.top,
                 SWP_FRAMECHANGED | SWP_NOOWNERZORDER);
}

// Возвращает прежнее разрешение экрана, если мы его меняли.
void restoreDisplayMode() {
    if (g_modeChanged) {
        ChangeDisplaySettingsExW(nullptr, nullptr, nullptr, 0, nullptr);
        g_modeChanged = false;
    }
}

void leaveFullscreen(HWND hwnd) {
    restoreDisplayMode();
    LONG_PTR cur = GetWindowLongPtrW(hwnd, GWL_STYLE);
    SetWindowLongPtrW(hwnd, GWL_STYLE, (cur & ~static_cast<LONG_PTR>(WS_POPUP)) | WINDOWED_STYLE);
    SetWindowPos(hwnd, nullptr, g_windowedRect.left, g_windowedRect.top,
                 g_windowedRect.right - g_windowedRect.left,
                 g_windowedRect.bottom - g_windowedRect.top,
                 SWP_FRAMECHANGED | SWP_NOZORDER);
    g_fullscreen = false;
}

void toggleFullscreen(HWND hwnd) {
    if (g_fullscreen) leaveFullscreen(hwnd);
    else goFullscreen(hwnd);
    // Сразу перерисовать окно в новом размере, не дожидаясь очереди сообщений.
    RedrawWindow(hwnd, nullptr, nullptr, RDW_INVALIDATE | RDW_UPDATENOW | RDW_FRAME);
}

// Меняет разрешение экрана и переходит в полноэкранный режим.
void setDisplayResolution(HWND hwnd, int w, int h) {
    if (!g_modeChanged) {
        g_origMode = DEVMODEW{};
        g_origMode.dmSize = sizeof(DEVMODEW);
        EnumDisplaySettingsW(nullptr, ENUM_CURRENT_SETTINGS, &g_origMode);
    }
    DEVMODEW dm = g_origMode;
    dm.dmPelsWidth = w;
    dm.dmPelsHeight = h;
    dm.dmFields = DM_PELSWIDTH | DM_PELSHEIGHT;
    if (ChangeDisplaySettingsExW(nullptr, &dm, nullptr, CDS_FULLSCREEN, nullptr) != DISP_CHANGE_SUCCESSFUL) {
        MessageBoxW(hwnd, L"Монитор не поддерживает это разрешение.", L"Шахматы", MB_OK | MB_ICONWARNING);
        return;
    }
    g_modeChanged = true;
    g_selW = w;
    g_selH = h;
    goFullscreen(hwnd);
    RedrawWindow(hwnd, nullptr, nullptr, RDW_INVALIDATE | RDW_UPDATENOW | RDW_FRAME);
}

// Список разрешений: из режимов монитора, 32 бита на пиксель, без повторов, от большего к меньшему.
void loadResolutions() {
    DEVMODEW dm{};
    dm.dmSize = sizeof(dm);
    std::vector<ResOption> found;
    for (DWORD i = 0; EnumDisplaySettingsW(nullptr, i, &dm); i++) {
        if (dm.dmBitsPerPel < 32 || dm.dmPelsWidth < 800) continue;
        int w = static_cast<int>(dm.dmPelsWidth), h = static_cast<int>(dm.dmPelsHeight);
        bool dup = false;
        for (const ResOption& r : found)
            if (r.w == w && r.h == h) dup = true;
        if (!dup) found.push_back(ResOption{w, h});
    }
    std::sort(found.begin(), found.end(),
              [](const ResOption& a, const ResOption& b) { return a.w * a.h > b.w * b.h; });
    if (found.size() > 8) found.resize(8);
    g_resolutions = found;
}

// Клик на экране настроек.
void clickSettings(HWND hwnd, POINT pt) {
    for (size_t i = 0; i < g_resolutions.size(); i++) {
        if (hit(settingsResButton(static_cast<int>(i)), pt))
            setDisplayResolution(hwnd, g_resolutions[i].w, g_resolutions[i].h);
    }
    if (hit(settingsFullButton(), pt)) toggleFullscreen(hwnd);
    if (hit(settingsLangButton(), pt)) { g_english = !g_english; saveLang(); InvalidateRect(hwnd, nullptr, FALSE); }
    if (hit(settingsBackButton(), pt)) g_screen = SCREEN_MODE;
}
// ======================= ОНЛАЙН =======================
// Сервер тот же, что у сайта (аккаунты и партии общие). Ходы проверяет сервер,
// а мы повторяем его ходы на своей доске. Ответы сервера - JSON известного вида.

const wchar_t* API_HOST = L"chess-online.chess-server.workers.dev";
const UINT_PTR ONLINE_TIMER_ID = 2;
const UINT ONLINE_POLL_MS = 2500;  // как часто спрашивать сервер (ожидание, партия)
const UINT ONLINE_EDIT_POLL_MS = 1500;  // в живой комнате: как часто смотреть, что поставил соперник

struct HttpReply {
    int status = 0;  // HTTP-код; 0 - нет связи
    string body;
};

struct OnlineView {  // состояние партии, как его отдаёт сервер
    Board board{}, start{};
    bool startWhite = true, whiteToMove = true, over = false;
    int lastFrom = -1, lastTo = -1, checkSq = -1;
    string you, winner, reason;
    bool control = false;  // режим контроля (админ может ходить вражескими фигурами)
    string drawOffer;      // предложение ничьи: "white" / "black" - чья сторона предложила, "" - нет
    vector<string> moves;
};

string toU8(const wstring& w) {
    if (w.empty()) return string();
    int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    string s(n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), &s[0], n, nullptr, nullptr);
    return s;
}

wstring fromU8(const string& s) {
    if (s.empty()) return wstring();
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    wstring w(n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), &w[0], n);
    return w;
}

// Экранирование строки для JSON (ник и пароль могут содержать кавычки или обратный слэш).
string jsonEscape(const string& s) {
    string out;
    for (char c : s) {
        if (c == '"' || c == '\\') out += '\\';
        out += c;
    }
    return out;
}

// Позиция значения ключа "key": (после двоеточия и пробелов), начиная с from.
size_t findValue(const string& s, const string& key, size_t from = 0) {
    string pat = "\"" + key + "\":";
    size_t p = s.find(pat, from);
    if (p == string::npos) return string::npos;
    p += pat.size();
    while (p < s.size() && s[p] == ' ') p++;
    return p;
}

string jsonString(const string& s, const string& key, size_t from = 0) {
    size_t p = findValue(s, key, from);
    if (p == string::npos || p >= s.size() || s[p] != '"') return string();  // null или нет ключа
    string out;
    for (p++; p < s.size() && s[p] != '"'; p++) {
        if (s[p] == '\\' && p + 1 < s.size()) p++;
        out += s[p];
    }
    return out;
}

int jsonInt(const string& s, const string& key, int def = 0, size_t from = 0) {
    size_t p = findValue(s, key, from);
    if (p == string::npos || p >= s.size()) return def;
    if (!(s[p] == '-' || isdigit(static_cast<unsigned char>(s[p])))) return def;
    return atoi(s.c_str() + p);
}

bool jsonBool(const string& s, const string& key, bool def = false, size_t from = 0) {
    size_t p = findValue(s, key, from);
    if (p == string::npos) return def;
    if (s.compare(p, 4, "true") == 0) return true;
    if (s.compare(p, 5, "false") == 0) return false;
    return def;
}

// Массив строк: "key":["a","b",...]
vector<string> jsonStringArray(const string& s, const string& key) {
    vector<string> out;
    size_t p = findValue(s, key);
    if (p == string::npos || p >= s.size() || s[p] != '[') return out;
    for (p++; p < s.size() && s[p] != ']'; p++) {
        if (s[p] != '"') continue;
        string item;
        for (p++; p < s.size() && s[p] != '"'; p++) item += s[p];
        out.push_back(item);
    }
    return out;
}

// Один HTTPS-запрос к серверу. token - для входа, json - тело запроса.
HttpReply httpCall(const wchar_t* verb, const string& path, const string& token, const string& json) {
    HttpReply out;
    HINTERNET session = WinHttpOpen(L"ChessGui/1.0", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                                    WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!session) return out;
    WinHttpSetTimeouts(session, 5000, 5000, 5000, 10000);
    HINTERNET conn = WinHttpConnect(session, API_HOST, INTERNET_DEFAULT_HTTPS_PORT, 0);
    HINTERNET req = nullptr;
    if (conn) {
        wstring wpath(path.begin(), path.end());
        req = WinHttpOpenRequest(conn, verb, wpath.c_str(), nullptr, WINHTTP_NO_REFERER,
                                 WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE);
    }
    if (req) {
        wstring headers = L"Content-Type: application/json\r\n";
        if (!token.empty()) headers += L"Authorization: Bearer " + wstring(token.begin(), token.end()) + L"\r\n";
        BOOL sent = WinHttpSendRequest(req, headers.c_str(), static_cast<DWORD>(-1L),
                                       json.empty() ? nullptr : const_cast<char*>(json.data()),
                                       static_cast<DWORD>(json.size()), static_cast<DWORD>(json.size()), 0);
        if (sent && WinHttpReceiveResponse(req, nullptr)) {
            DWORD code = 0, size = sizeof(code);
            WinHttpQueryHeaders(req, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                                WINHTTP_HEADER_NAME_BY_INDEX, &code, &size, WINHTTP_NO_HEADER_INDEX);
            out.status = static_cast<int>(code);
            DWORD avail = 0;
            while (WinHttpQueryDataAvailable(req, &avail) && avail > 0) {
                vector<char> buf(avail);
                DWORD got = 0;
                if (!WinHttpReadData(req, buf.data(), avail, &got)) break;
                out.body.append(buf.data(), got);
            }
        }
    }
    if (req) WinHttpCloseHandle(req);
    if (conn) WinHttpCloseHandle(conn);
    WinHttpCloseHandle(session);
    return out;
}

// Текст ошибки из ответа сервера (поле "error") или запасной текст.
wstring errorText(const HttpReply& r, const wchar_t* fallback) {
    if (r.status == 0) return L"Нет связи с сервером.";
    string e = jsonString(r.body, "error");
    return e.empty() ? wstring(fallback) : fromU8(e);
}

// ----- Сохранение входа: %APPDATA%\ChessGui\session.txt (токен и ник) -----
wstring sessionPath() {
    wchar_t buf[MAX_PATH];
    DWORD n = GetEnvironmentVariableW(L"APPDATA", buf, MAX_PATH);
    if (n == 0 || n >= MAX_PATH) return wstring();
    wstring dir = wstring(buf) + L"\\ChessGui";
    CreateDirectoryW(dir.c_str(), nullptr);
    return dir + L"\\session.txt";
}

void saveSession() {
    wstring p = sessionPath();
    if (p.empty()) return;
    HANDLE h = CreateFileW(p.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return;
    string data = g_token + "\n" + toU8(g_nick) + "\n";
    DWORD written = 0;
    WriteFile(h, data.data(), static_cast<DWORD>(data.size()), &written, nullptr);
    CloseHandle(h);
}

void loadSession() {
    wstring p = sessionPath();
    if (p.empty()) return;
    HANDLE h = CreateFileW(p.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) return;
    char buf[512];
    DWORD got = 0;
    ReadFile(h, buf, sizeof(buf) - 1, &got, nullptr);
    CloseHandle(h);
    string s(buf, got);
    size_t nl = s.find('\n');
    if (nl == string::npos) return;
    g_token = s.substr(0, nl);
    string nick = s.substr(nl + 1);
    size_t end = nick.find_first_of("\r\n");
    if (end != string::npos) nick = nick.substr(0, end);
    g_nick = fromU8(nick);
}

// ----- Язык интерфейса: %APPDATA%\ChessGui\lang.txt ("en" или "ru") -----
wstring langPath() {
    wstring p = sessionPath();
    if (p.empty()) return p;
    return p.substr(0, p.find_last_of(L'\\')) + L"\\lang.txt";
}

void saveLang() {
    wstring p = langPath();
    if (p.empty()) return;
    HANDLE h = CreateFileW(p.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return;
    string data = g_english ? "en" : "ru";
    DWORD written = 0;
    WriteFile(h, data.data(), static_cast<DWORD>(data.size()), &written, nullptr);
    CloseHandle(h);
}

void loadLang() {
    wstring p = langPath();
    if (p.empty()) return;
    HANDLE h = CreateFileW(p.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) return;
    char buf[16];
    DWORD got = 0;
    ReadFile(h, buf, sizeof(buf) - 1, &got, nullptr);
    CloseHandle(h);
    g_english = got >= 2 && buf[0] == 'e' && buf[1] == 'n';
}

void clearSession() {
    g_token.clear();
    g_nick.clear();
    wstring p = sessionPath();
    if (!p.empty()) DeleteFileW(p.c_str());
}

// Сервер не принял токен (истёк или выход с другого устройства) - снова экран входа.
bool expired(const HttpReply& r) {
    if (r.status != 401) return false;
    clearSession();
    g_screen = SCREEN_AUTH;
    g_authMsg = L"Сессия истекла, войдите снова.";
    return true;
}

// ----- Ход и состояние партии -----
int sqFromText(const string& t, size_t i) {  // "e2" -> индекс клетки доски
    return (8 - (t[i + 1] - '0')) * 8 + (t[i] - 'a');
}

OnlineView parseView(const string& body) {
    OnlineView v;
    vector<string> b = jsonStringArray(body, "board");
    for (size_t i = 0; i < 68 && i < b.size(); i++) v.board[i] = b[i].empty() ? '.' : b[i][0];
    vector<string> st = jsonStringArray(body, "start");
    for (size_t i = 0; i < 68 && i < st.size(); i++) v.start[i] = st[i].empty() ? '.' : st[i][0];
    v.startWhite = jsonBool(body, "startWhite", true);
    v.whiteToMove = jsonBool(body, "whiteToMove", true);
    v.over = jsonBool(body, "over", false);
    v.lastFrom = jsonInt(body, "lastFrom", -1);
    v.lastTo = jsonInt(body, "lastTo", -1);
    v.checkSq = jsonInt(body, "checkSq", -1);
    v.you = jsonString(body, "you");
    v.winner = jsonString(body, "winner");
    v.reason = jsonString(body, "reason");
    v.moves = jsonStringArray(body, "moves");
    v.control = jsonBool(body, "control");
    v.drawOffer = jsonString(body, "drawOffer");
    // Взятие на проходе сервер не передаёт: выводим его из последнего хода (двойной ход пешки).
    v.board[EP_SLOT] = '.';
    if (v.lastFrom >= 0 && v.lastTo >= 0 && std::abs(v.lastTo - v.lastFrom) == 16) {
        char moved = v.board[v.lastTo];
        if (moved == 'P' || moved == 'p' || moved == 'J' || moved == 'j')
            v.board[EP_SLOT] = static_cast<char>('a' + v.lastTo % 8);
    }
    return v;
}

wstring onlineStatusText(const OnlineView& v) {
    string side = g_playerWhite ? "white" : "black";
    if (v.over) {
        if (v.reason == "admin") return v.winner.empty() ? L"Партию завершил администратор: ничья."
            : (v.winner == side ? L"Партию завершил администратор: вы победили." : L"Партию завершил администратор: поражение.");
        if (v.reason == "checkmate") return v.winner == side ? L"Мат! Вы победили!" : L"Мат! Вы проиграли.";
        if (v.reason == "resign") return v.winner == side ? L"Соперник вышел из партии. Вы победили!"
                                                          : L"Вы вышли из партии: поражение.";
        if (v.reason == "stalemate") return L"Пат! Ничья.";
        if (v.reason == "repetition") return L"Ничья: троекратное повторение позиции.";
        if (v.reason == "agreement") return L"Ничья по соглашению.";
        return L"Ничья: недостаточно фигур для мата.";
    }
    if (!v.drawOffer.empty()) {
        if (v.drawOffer == side) return L"Вы предложили ничью. Ждём ответа соперника.";
        return L"Соперник предлагает ничью.";
    }
    bool mine = v.whiteToMove == g_playerWhite;
    if (mine) return v.checkSq >= 0 ? L"Ваш ход. Шах!" : L"Ваш ход.";
    return v.checkSq >= 0 ? L"Ход соперника. Шах!" : L"Ход соперника.";
}

// Догоняет доску по ходам сервера и берёт итоговое состояние из его ответа.
void syncOnline(HWND hwnd, const OnlineView& v) {
    const auto before = g_moveCount;  // сколько ходов было до опроса
    for (size_t i = g_moveCount; i < v.moves.size(); i++) {
        const string& t = v.moves[i];
        int from = sqFromText(t, 0), to = sqFromText(t, 2);
        char promo = t.size() > 4 ? t[4] : 0;
        bool found = false;
        for (const Move& m : legalMoves(g_board, g_whiteToMove)) {
            if (m.from == from && m.to == to && m.promo == promo) {
                recordMove(hwnd, g_board, g_whiteToMove, m);
                g_board = applyMove(g_board, m);
                g_whiteToMove = !g_whiteToMove;
                found = true;
                break;
            }
        }
        if (!found) break;  // расхождение - дальше берём доску сервера
    }
    g_board = v.board;
    g_whiteToMove = v.whiteToMove;
    g_moveCount = v.moves.size();
    g_lastFrom = v.lastFrom;
    g_lastTo = v.lastTo;
    g_checkSq = v.checkSq;
    g_control = v.control;
    g_gameOver = v.over;
    g_drawOffer = v.drawOffer;
    // Соперник предложил ничью - открываем окно "Принять / Отказаться" (не перебивая другие окна).
    const string mySide = g_playerWhite ? "white" : "black";
    bool opponentOffer = !v.over && !v.drawOffer.empty() && v.drawOffer != mySide;
    if (opponentOffer && g_confirmKind == 0) g_confirmKind = 3;
    if (g_confirmKind == 3 && !opponentOffer) g_confirmKind = 0;
    // Выбор фигуры сбрасываем только когда ходы действительно изменились.
    // Иначе каждый опрос сервера (раз в 2.5 с) сбивал бы выбранную фигуру и выбор превращения.
    if (v.moves.size() != before) {
        g_hasSel = false;
        g_selMoves.clear();
        g_promoPending = false;
        g_promoMoves.clear();
    }
    g_status = onlineStatusText(v);
}

// Открывает онлайн-партию по id и показывает экран партии.
void enterOnlineGame(HWND hwnd, const string& gameId) {
    if (gameId.empty()) return;
    HttpReply r = httpCall(L"GET", "/api/games/" + gameId, g_token, "");
    if (expired(r)) return;
    if (r.status != 200) { g_onlineMsg = errorText(r, L"Не удалось открыть партию."); return; }
    OnlineView v = parseView(r.body);

    g_gameId = gameId;
    g_online = true;
    g_vsBot = false;
    g_playerWhite = (v.you == "white");
    g_startBoard = v.start;
    g_startWhite = v.startWhite;
    g_startStandard = false;   // книгу дебютов онлайн не используем
    g_board = v.start;
    g_whiteToMove = v.startWhite;
    g_moveCount = 0;
    g_ply = 0;
    g_history.clear();
    g_capturedByWhite.clear();
    g_capturedByBlack.clear();
    g_lastGrade = G_NONE;
    g_reviewText.clear();
    g_hasSel = false;
    g_selMoves.clear();
    g_promoPending = false;
    g_promoMoves.clear();
    g_gameOver = false;
    g_lastFrom = -1;
    g_lastTo = -1;
    ++g_reviewId;
    g_onlineMsg.clear();
    syncOnline(hwnd, v);
    g_screen = SCREEN_GAME;
    SetTimer(hwnd, ONLINE_TIMER_ID, ONLINE_POLL_MS, nullptr);
    SetTimer(hwnd, CHAT_TIMER_ID, CHAT_POLL_MS, nullptr);  // чат партии: новые сообщения и значок
}

void sendOnlineMove(HWND hwnd, Move m) {
    g_hasSel = false;
    g_selMoves.clear();
    g_promoPending = false;
    g_promoMoves.clear();
    string promo = m.promo ? string(1, m.promo) : string();
    string json = "{\"from\":" + to_string(m.from) + ",\"to\":" + to_string(m.to) + ",\"promo\":\"" + promo + "\"}";
    HttpReply r = httpCall(L"POST", "/api/games/" + g_gameId + "/move", g_token, json);
    if (expired(r)) return;
    if (r.status == 200) syncOnline(hwnd, parseView(r.body));
    else g_status = errorText(r, L"Сервер не принял ход.");
}

// Выход из партии во время игры = поражение (как на сайте).
void resignOnline() {
    if (!g_online || g_gameOver || g_gameId.empty() || g_token.empty()) return;
    httpCall(L"POST", "/api/games/" + g_gameId + "/resign", g_token, "");
    g_gameOver = true;
}

// Ничья по соглашению: action - "offer" (предложить), "accept" (принять), "decline" (отказаться или отозвать).
void sendDrawAction(HWND hwnd, const char* action) {
    if (!g_online || g_gameOver || g_gameId.empty() || g_token.empty()) return;
    HttpReply r = httpCall(L"POST", "/api/games/" + g_gameId + "/draw/" + action, g_token, "");
    if (expired(r)) return;
    if (r.status == 200) syncOnline(hwnd, parseView(r.body));
    else g_status = errorText(r, L"Не удалось отправить предложение ничьи.");
}

void leaveOnlineGame(HWND hwnd) {
    resignOnline();
    g_online = false;
    g_gameId.clear();
    enterOnlineMenu(hwnd);
}

// Опрос сервера: ожидание соперника или ходы соперника.
void onlinePoll(HWND hwnd) {
    if (g_token.empty()) return;
    if (g_screen == SCREEN_WAIT) {
        HttpReply r = httpCall(L"GET", "/api/status", g_token, "");
        if (expired(r) || r.status != 200) return;
        string gid = jsonString(r.body, "gameId");
        if (!gid.empty()) enterOnlineGame(hwnd, gid);
    } else if (g_live && g_screen == SCREEN_EDITOR) {
        livePoll(hwnd);
    } else if (g_screen == SCREEN_GAME && g_online && !g_gameOver) {
        HttpReply r = httpCall(L"GET", "/api/games/" + g_gameId, g_token, "");
        if (expired(r) || r.status != 200) return;
        syncOnline(hwnd, parseView(r.body));
    }
}

// ----- Меню онлайна и комнаты -----
void enterOnlineMenu(HWND hwnd) {
    KillTimer(hwnd, ONLINE_TIMER_ID);
    g_onlineMsg.clear();
    g_resumeGameId.clear();
    if (g_token.empty()) { g_screen = SCREEN_AUTH; return; }
    HttpReply r = httpCall(L"GET", "/api/status", g_token, "");
    if (expired(r)) return;
    if (r.status != 200) {
        g_onlineMsg = errorText(r, L"Нет связи с сервером.");
        g_screen = SCREEN_ROOMS;
        return;
    }
    g_resumeGameId = jsonString(r.body, "gameId");
    string roomId = jsonString(r.body, "roomId");
    if (g_resumeGameId.empty() && !roomId.empty()) {  // открыта моя комната
        // Кастомная комната (своя или где я соперник) - сразу возвращаемся к общей доске.
        HttpReply d = httpCall(L"GET", "/api/rooms/" + roomId, g_token, "");
        if (expired(d)) return;
        if (d.status == 200 && jsonString(d.body, "kind") == "custom") {
            enterLive(hwnd, d.body, fromU8(jsonString(d.body, "creator")) == g_nick ? "creator" : "joiner");
            return;
        }
        g_waitRoomId = roomId;
        g_screen = SCREEN_WAIT;
        SetTimer(hwnd, ONLINE_TIMER_ID, ONLINE_POLL_MS, nullptr);
        return;
    }
    g_screen = SCREEN_ROOMS;
    openRooms();  // онлайн сразу открывает список комнат
}

void refreshAdmin();  // проверка прав администратора (определена ниже)
void doAuth(HWND hwnd) {
    string nick = toU8(g_authNick), pass = toU8(g_authPass);
    if (nick.empty() || pass.empty()) { g_authMsg = L"Введите ник и пароль."; return; }
    string json = "{\"nick\":\"" + jsonEscape(nick) + "\",\"password\":\"" + jsonEscape(pass) + "\"}";
    HttpReply r = httpCall(L"POST", g_authRegister ? "/api/register" : "/api/login", "", json);
    if (r.status != 200 && r.status != 201) {
        g_authMsg = errorText(r, L"Не удалось войти.");
        return;
    }
    g_token = jsonString(r.body, "token");
    g_nick = fromU8(jsonString(r.body, "nick"));
    g_authPass.clear();
    g_authMsg.clear();
    saveSession();
    refreshAdmin();
    enterOnlineMenu(hwnd);
}

void logout(HWND hwnd) {
    KillTimer(hwnd, ONLINE_TIMER_ID);
    if (!g_token.empty()) httpCall(L"POST", "/api/logout", g_token, "");
    clearSession();
    g_isAdmin = false;
    g_adminOpen = false;
    g_authNick.clear();
    g_authPass.clear();
    g_authMsg.clear();
    g_screen = SCREEN_AUTH;
}

// ----- Админ-панель (оверлей): кнопка "Админ" открывает и закрывает панель поверх экрана -----
// Права проверяет сервер (/api/admin/me). Бан - в списке ников, остальное - в онлайн-партии.
bool isAdminGameSection() { return g_screen == SCREEN_GAME && g_online; }
RECT adminButton() { return RECT{560, CLIENT_H - 40, 670, CLIENT_H - 8}; }
RECT adminPanel() { return RECT{30, 110, 650, 700}; }
RECT adminNickField() { return RECT{60, 200, 620, 246}; }
RECT adminBanButton() { return RECT{60, 262, 320, 308}; }
RECT adminUnbanButton() { return RECT{360, 262, 620, 308}; }
RECT adminPieceButton() { return RECT{60, 200, 300, 246}; }

// Название фигуры для админ-панели (подпись рядом с буквой). Тексты переводятся через trs().
const wchar_t* adminPieceName(char letter) {
    switch (toupper(static_cast<unsigned char>(letter))) {
        case 'K': return L"Король";
        case 'Q': return L"Ферзь";
        case 'R': return L"Ладья";
        case 'B': return L"Слон";
        case 'N': return L"Конь";
        case 'P': return L"Пешка";
        case 'A': return L"Паладин";
        case 'V': return L"Валькирия";
        case 'C': return L"Кентавр";
        case 'M': return L"Командир";
        case 'J': return L"Кузнечик";
        case 'H': return L"Хамелеон";
        case 'G': return L"Пегас";
        case 'Y': return L"Обратная пешка";
        case 'W': return L"Стена";
    }
    return L"";
}

// Длинная подпись не должна вылезать из кнопки: если по ширине не влезает, берём мелкий шрифт.
HFONT adminLabelFont(HDC hdc, const wstring& text, const Fonts& f) {
    SIZE sz{};
    HGDIOBJ old = SelectObject(hdc, f.button);
    GetTextExtentPoint32W(hdc, text.c_str(), static_cast<int>(text.size()), &sz);
    SelectObject(hdc, old);
    return sz.cx <= 220 ? f.button : f.small;
}
RECT adminColorButton() { return RECT{320, 200, 470, 246}; }
RECT adminSqField() { return RECT{490, 200, 620, 246}; }
RECT adminPlaceButton() { return RECT{60, 262, 320, 308}; }
RECT adminRemoveButton() { return RECT{360, 262, 620, 308}; }
RECT adminSkipButton() { return RECT{60, 364, 320, 410}; }
RECT adminControlButton() { return RECT{360, 364, 620, 410}; }
RECT adminResultButton() { return RECT{60, 466, 400, 512}; }
RECT adminEndButton() { return RECT{420, 466, 620, 512}; }

void refreshAdmin() {
    g_isAdmin = false;
    if (g_token.empty()) return;
    HttpReply r = httpCall(L"GET", "/api/admin/me", g_token, "");
    g_isAdmin = r.status == 200 && jsonBool(r.body, "admin");
}

// Список забаненных ников с сервера (показывается в панели).
void loadAdminBans() {
    HttpReply r = httpCall(L"GET", "/api/admin/bans", g_token, "");
    if (r.status != 200) { g_adminBans = errorText(r, L"Не удалось загрузить список."); return; }
    wstring out;
    size_t p = 0;
    while ((p = r.body.find("\"nick\":\"", p)) != string::npos) {
        p += 8;
        string nick;
        while (p < r.body.size() && r.body[p] != '"') nick += r.body[p++];
        if (!out.empty()) out += L", ";
        out += fromU8(nick);
    }
    g_adminBans = out.empty() ? L"Пусто" : out;
}

void toggleAdmin() {
    g_adminOpen = !g_adminOpen;
    g_adminMsg.clear();
    if (!g_adminOpen) return;
    g_adminField = isAdminGameSection() ? 1 : 0;
    if (!isAdminGameSection()) loadAdminBans();
}

// Клетка "e4" -> индекс клетки (как в записи ходов сервера). -1 - неверный ввод.
int parseAdminSquare() {
    if (g_adminSq.size() != 2) return -1;
    wchar_t f = g_adminSq[0];
    if (f >= L'A' && f <= L'H') f = static_cast<wchar_t>(f - L'A' + L'a');
    wchar_t r = g_adminSq[1];
    if (f < L'a' || f > L'h' || r < L'1' || r > L'8') return -1;
    return (8 - (r - L'0')) * 8 + (f - L'a');
}

void adminBan(bool ban) {
    string nick = toU8(g_adminNick);
    if (nick.empty()) { g_adminMsg = L"Введите ник."; return; }
    HttpReply r = httpCall(L"POST", ban ? "/api/admin/ban" : "/api/admin/unban", g_token,
                           "{\"nick\":\"" + jsonEscape(nick) + "\"}");
    if (expired(r)) return;
    if (r.status != 200) { g_adminMsg = errorText(r, L"Не удалось выполнить."); return; }
    g_adminMsg = (ban ? L"Забанен: " : L"Разбанен: ") + g_adminNick;
    loadAdminBans();
}

// Действие администратора в текущей партии. Ответ - состояние партии, как при обычном опросе.
void adminGameAction(HWND hwnd, const string& json) {
    if (!g_online || g_gameId.empty()) return;
    HttpReply r = httpCall(L"POST", "/api/admin/games/" + g_gameId + "/action", g_token, json);
    if (expired(r)) return;
    if (r.status != 200) { g_adminMsg = errorText(r, L"Действие не выполнено."); return; }
    syncOnline(hwnd, parseView(r.body));
    g_adminMsg = L"Готово.";
}

void handleAdminChar(wchar_t c) {
    if (!g_adminOpen) return;
    wstring& field = (g_adminField == 0) ? g_adminNick : g_adminSq;
    size_t limit = (g_adminField == 0) ? 16 : 2;
    if (c == L'\b') { if (!field.empty()) field.pop_back(); }
    else if (c >= 32 && field.size() < limit) field.push_back(c);
}

// Клик по кнопке "Админ" и по панели. true - клик обработан (на экран под панелью не уходит).
bool clickAdmin(HWND hwnd, POINT pt) {
    if (g_isAdmin && hit(adminButton(), pt)) { toggleAdmin(); return true; }
    if (!g_adminOpen) return false;
    if (!hit(adminPanel(), pt)) return true;
    if (isAdminGameSection()) {
        const int pieces = static_cast<int>(sizeof(kAdminPieces) - 1);
        if (hit(adminPieceButton(), pt)) {
            g_adminPiece = (g_adminPiece + 1) % pieces;
        } else if (hit(adminColorButton(), pt)) {
            g_adminWhite = !g_adminWhite;
        } else if (hit(adminSqField(), pt)) {
            g_adminField = 1;
        } else if (hit(adminPlaceButton(), pt) || hit(adminRemoveButton(), pt)) {
            const bool place = hit(adminPlaceButton(), pt);
            int sq = parseAdminSquare();
            if (sq < 0) { g_adminMsg = L"Укажите клетку, например e4."; return true; }
            if (place) {
                adminGameAction(hwnd, "{\"type\":\"place\",\"sq\":" + to_string(sq) + ",\"piece\":\"" +
                                      string(1, kAdminPieces[g_adminPiece]) + "\",\"color\":\"" +
                                      (g_adminWhite ? "white" : "black") + "\"}");
            } else {
                adminGameAction(hwnd, "{\"type\":\"remove\",\"sq\":" + to_string(sq) + "}");
            }
        } else if (hit(adminSkipButton(), pt)) {
            adminGameAction(hwnd, "{\"type\":\"skip\"}");
        } else if (hit(adminControlButton(), pt)) {
            adminGameAction(hwnd, string("{\"type\":\"control\",\"on\":") + (g_control ? "false" : "true") + "}");
        } else if (hit(adminResultButton(), pt)) {
            g_adminResult = (g_adminResult + 1) % 3;
        } else if (hit(adminEndButton(), pt)) {
            static const char* results[] = {"draw", "white", "black"};
            adminGameAction(hwnd, string("{\"type\":\"end\",\"result\":\"") + results[g_adminResult] + "\"}");
        }
    } else {
        if (hit(adminNickField(), pt)) g_adminField = 0;
        else if (hit(adminBanButton(), pt)) adminBan(true);
        else if (hit(adminUnbanButton(), pt)) adminBan(false);
    }
    return true;
}

void drawAdminField(HDC hdc, RECT rc, const wstring& text, bool focused, HFONT font, const wchar_t* hint) {
    roundRect(hdc, rc, RGB(33, 30, 27), focused ? RGB(200, 160, 90) : RGB(96, 80, 58), 10);
    RECT inner{rc.left + 12, rc.top, rc.right - 12, rc.bottom};
    if (text.empty()) {
        drawText(hdc, inner, hint, font, RGB(140, 130, 110), DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    } else {
        wstring shown = focused ? text + L"_" : text;
        drawText(hdc, inner, shown.c_str(), font, RGB(240, 217, 181), DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    }
}

void drawAdminOverlay(HDC hdc, const Fonts& f) {
    if (!g_isAdmin) return;
    drawButton(hdc, adminButton(), L"Админ", g_adminOpen, f.button);
    if (!g_adminOpen) return;
    const COLORREF text = RGB(240, 217, 181);
    const COLORREF muted = RGB(201, 180, 142);
    roundRect(hdc, adminPanel(), RGB(45, 41, 37), RGB(96, 80, 58), 18);
    drawText(hdc, RECT{60, 120, 620, 165}, L"Админ-панель", f.label, text, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    if (isAdminGameSection()) {
        drawText(hdc, RECT{60, 170, 620, 194}, L"ФИГУРЫ И ПАРТИЯ", f.small, muted, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        const char pc = kAdminPieces[g_adminPiece];
        wstring piece = trs(L"Фигура: ") + trs(adminPieceName(pc)) + L" (" + static_cast<wchar_t>(pc) + L")";
        drawButton(hdc, adminPieceButton(), piece.c_str(), false, adminLabelFont(hdc, piece, f));
        drawButton(hdc, adminColorButton(), g_adminWhite ? L"Белая" : L"Чёрная", false, f.button);
        drawAdminField(hdc, adminSqField(), g_adminSq, g_adminField == 1, f.button, L"e4");
        drawButton(hdc, adminPlaceButton(), L"Выдать фигуру", false, f.button);
        drawButton(hdc, adminRemoveButton(), L"Удалить на клетке", false, f.button);
        drawButton(hdc, adminSkipButton(), L"Пропустить ход", false, f.button);
        drawButton(hdc, adminControlButton(), g_control ? L"Контроль: вкл" : L"Контроль: выкл", g_control, f.button);
        static const wchar_t* results[] = {L"Итог: ничья", L"Итог: победа белых", L"Итог: победа чёрных"};
        drawButton(hdc, adminResultButton(), results[g_adminResult], false, f.button);
        drawButton(hdc, adminEndButton(), L"Завершить", false, f.button);
    } else {
        drawText(hdc, RECT{60, 170, 620, 194}, L"БАН ПО НИКУ", f.small, muted, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        drawAdminField(hdc, adminNickField(), g_adminNick, g_adminField == 0, f.button, L"Ник");
        drawButton(hdc, adminBanButton(), L"Забанить", false, f.button);
        drawButton(hdc, adminUnbanButton(), L"Разбанить", false, f.button);
        drawText(hdc, RECT{60, 330, 620, 354}, L"ЗАБАНЕНЫ", f.small, muted, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        drawText(hdc, RECT{60, 356, 620, 440}, g_adminBans.c_str(), f.small, muted, DT_LEFT | DT_WORDBREAK);
    }
    drawText(hdc, RECT{60, 600, 620, 660}, g_adminMsg.c_str(), f.label, RGB(207, 232, 176), DT_LEFT | DT_WORDBREAK);
}

// Обычная катка: создаём комнату со стандартной расстановкой и ждём соперника.
void createCasual(HWND hwnd, bool white) {
    g_onlineMsg.clear();
    string color = white ? "white" : "black";
    string json = "{\"kind\":\"casual\",\"color\":\"" + color + "\",\"startWhite\":true}";
    HttpReply r = httpCall(L"POST", "/api/rooms", g_token, json);
    if (expired(r)) return;
    if (r.status != 200 && r.status != 201) { g_onlineMsg = errorText(r, L"Не удалось создать комнату."); return; }
    g_waitRoomId = jsonString(r.body, "id");
    g_screen = SCREEN_WAIT;
    SetTimer(hwnd, ONLINE_TIMER_ID, ONLINE_POLL_MS, nullptr);
}

void openRooms() {
    g_onlineMsg.clear();
    HttpReply r = httpCall(L"GET", "/api/rooms", g_token, "");
    if (expired(r)) return;
    if (r.status != 200) { g_onlineMsg = errorText(r, L"Не удалось загрузить список."); return; }
    g_rooms.clear();
    size_t p = 0;
    while ((p = r.body.find("\"id\":\"", p)) != string::npos) {
        RoomInfo room;
        room.id = jsonString(r.body, "id", p);
        room.creator = jsonString(r.body, "creator", p);
        room.kind = jsonString(r.body, "kind", p);
        room.color = jsonString(r.body, "creatorColor", p);
        room.mode = jsonString(r.body, "mode", p);
        room.joiner = jsonString(r.body, "joiner", p);
        g_rooms.push_back(room);
        p += 6;
    }
    g_roomScroll = 0;
    g_screen = SCREEN_ROOMS;
}

// Моя комната: я её создал или я в ней соперник.
bool isMyRoom(const RoomInfo& r) {
    return fromU8(r.creator) == g_nick || (!r.joiner.empty() && fromU8(r.joiner) == g_nick);
}

wstring roomLabel(const RoomInfo& r) {
    if (isMyRoom(r))
        return r.kind == "casual" ? L"Ваша комната (нажмите, чтобы отменить)" : L"Ваша комната (нажмите, чтобы открыть)";
    wstring color = trs((r.color == "white") ? L"белые" : L"чёрные");
    wstring kind = trs((r.kind == "casual") ? L"обычная" : L"кастомная");
    wstring text = fromU8(r.creator) + L" · " + color + L" · " + kind;
    if (!r.joiner.empty()) text += trs(L" · занята");
    return text;
}

// Вход в комнату из списка (или отмена своей комнаты).
void joinRoomAt(HWND hwnd, size_t i) {
    RoomInfo room = g_rooms[i];
    g_onlineMsg.clear();
    bool creatorIsMe = fromU8(room.creator) == g_nick;
    if (room.kind == "casual") {
        if (creatorIsMe) {  // своя обычная комната - отмена
            HttpReply d = httpCall(L"DELETE", "/api/rooms/" + room.id, g_token, "");
            if (expired(d)) return;
            openRooms();
            return;
        }
        HttpReply r = httpCall(L"POST", "/api/rooms/" + room.id + "/join", g_token, "{}");
        if (expired(r)) return;
        if (r.status != 200) { g_onlineMsg = errorText(r, L"Не удалось войти в комнату."); return; }
        enterOnlineGame(hwnd, jsonString(r.body, "gameId"));
        return;
    }
    // Кастомная комната: открываем общую доску - свою или свободную (там ждёт соперника).
    bool joinerIsMe = !room.joiner.empty() && fromU8(room.joiner) == g_nick;
    if (creatorIsMe || joinerIsMe) {
        HttpReply d = httpCall(L"GET", "/api/rooms/" + room.id, g_token, "");
        if (expired(d)) return;
        if (d.status != 200) { g_onlineMsg = errorText(d, L"Комната уже закрыта."); return; }
        enterLive(hwnd, d.body, creatorIsMe ? "creator" : "joiner");
        return;
    }
    if (!room.joiner.empty()) { g_onlineMsg = L"В этой комнате уже есть соперник."; return; }
    HttpReply r = httpCall(L"POST", "/api/rooms/" + room.id + "/join", g_token, "{}");
    if (expired(r)) return;
    if (r.status != 200) { g_onlineMsg = errorText(r, L"Не удалось войти в комнату."); return; }
    enterLive(hwnd, r.body, "joiner");
}

// ----- Чат: загрузка, отправка, реакции -----
// Разбор ответа GET /api/chat: массив объектов {id, nick, text, t, reactions:{"0":[ники],...}}.
void parseChat(const string& body) {
    vector<ChatMsg> out;
    size_t p = 0;
    while ((p = body.find("\"id\":", p)) != string::npos) {
        size_t next = body.find("\"id\":", p + 5);
        string part = body.substr(p, next == string::npos ? string::npos : next - p);
        ChatMsg m;
        m.id = jsonInt(part, "id");
        m.nick = fromU8(jsonString(part, "nick"));
        m.text = fromU8(jsonString(part, "text"));
        size_t rp = part.find("\"reactions\":");
        for (int k = 0; k < 5 && rp != string::npos; k++) {
            string key = "\"" + to_string(k) + "\":[";
            size_t q = part.find(key, rp);
            if (q == string::npos) continue;
            for (size_t j = q + key.size(); j < part.size() && part[j] != ']'; j++) {
                if (part[j] != '"') continue;
                string item;
                for (j++; j < part.size() && part[j] != '"'; j++) item += part[j];
                m.reactNicks[k].push_back(item);
            }
        }
        out.push_back(m);
        if (next == string::npos) break;
        p = next;
    }
    g_chat = out;
    if (g_chatOffset > g_chat.size()) g_chatOffset = g_chat.size();
}

// Адрес чата в API: партия (games/<id>) или живая комната в расстановке (rooms/<id>). Пусто - чата нет.
string chatBase() {
    if (g_online && !g_gameId.empty()) return "games/" + g_gameId;
    if (g_live && !g_liveId.empty()) return "rooms/" + g_liveId;
    return "";
}

// Всё загруженное считается прочитанным (открыт экран чата).
void markChatSeen() {
    if (!g_chat.empty()) g_chatSeen = g_chat.back().id;
    g_chatUnread = 0;
}

// Сколько сообщений новее последнего прочитанного.
void updateUnread() {
    g_chatUnread = 0;
    for (const ChatMsg& m : g_chat)
        if (m.id > g_chatSeen) g_chatUnread++;
}

void chatFetch() {
    string base = chatBase();
    if (base.empty()) return;
    if (g_chatKey != base) {  // другая партия или комната - чат с нуля
        g_chatKey = base;
        g_chat.clear();
        g_chatSeen = 0;
        g_chatUnread = 0;
        g_chatOffset = 0;
    }
    HttpReply r = httpCall(L"GET", "/api/" + base + "/chat", g_token, "");
    if (expired(r)) return;
    if (r.status != 200) { g_chatMsg = errorText(r, L"Не удалось загрузить чат."); return; }
    parseChat(r.body);
    g_chatMsg.clear();
    if (g_screen == SCREEN_CHAT) markChatSeen();
    else updateUnread();
}

// Чат открывается из онлайн-партии и из живой комнаты (расстановка).
void openChat(HWND hwnd) {
    if (chatBase().empty()) return;
    g_screen = SCREEN_CHAT;
    g_chatOffset = 0;
    g_pickId = -1;
    g_chatMsg.clear();
    chatFetch();
    InvalidateRect(hwnd, nullptr, FALSE);
}

// Опрос раз в 2.5 с, пока идёт онлайн-партия: обновляет список и красный значок непрочитанных.
// Когда партии уже нет - таймер снимаем и чат забываем (он нигде не сохраняется).
void chatPoll(HWND hwnd) {
    if (chatBase().empty()) {  // партии и комнаты нет - чат не нужен, таймер снимаем
        KillTimer(hwnd, CHAT_TIMER_ID);
        g_chat.clear();
        g_chatUnread = 0;
        g_chatSeen = 0;
        g_chatKey.clear();
        return;
    }
    chatFetch();
    InvalidateRect(hwnd, nullptr, FALSE);
}

void chatSend() {
    size_t a = g_chatInput.find_first_not_of(L' ');
    if (a == wstring::npos) { g_chatMsg = L"Напишите сообщение."; return; }
    size_t b = g_chatInput.find_last_not_of(L' ');
    wstring text = g_chatInput.substr(a, b - a + 1);
    HttpReply r = httpCall(L"POST", "/api/" + chatBase() + "/chat", g_token, "{\"text\":\"" + jsonEscape(toU8(text)) + "\"}");
    if (expired(r)) return;
    if (r.status != 201 && r.status != 200) { g_chatMsg = errorText(r, L"Не удалось отправить сообщение."); return; }
    g_chatInput.clear();
    g_chatOffset = 0;
    chatFetch();
}

void chatReact(long long id, int index) {
    string body = "{\"id\":" + to_string(id) + ",\"index\":" + to_string(index) + "}";
    HttpReply r = httpCall(L"POST", "/api/" + chatBase() + "/chat/react", g_token, body);
    if (expired(r)) return;
    if (r.status != 200) { g_chatMsg = errorText(r, L"Не удалось поставить реакцию."); return; }
    chatFetch();
}

// Ввод текста: Enter - отправить, Backspace - стереть (как в форме входа).
void handleChatChar(wchar_t c) {
    if (g_screen != SCREEN_CHAT) return;
    if (c == L'\r') chatSend();
    else if (c == L'\b') { if (!g_chatInput.empty()) g_chatInput.pop_back(); }
    else if (c >= 32 && g_chatInput.size() < 200) g_chatInput.push_back(c);
}

// ----- Чат: геометрия и отрисовка -----
RECT chatButton() { return RECT{560, BTN_Y, 660, BTN_Y + BTN_H}; }
RECT chatListArea() { return RECT{20, 110, 660, 110 + CHAT_ROWS * CHAT_ROW_H}; }
RECT chatRowRect(int v) { return RECT{20, 110 + v * CHAT_ROW_H, 660, 110 + (v + 1) * CHAT_ROW_H - 4}; }
RECT chatInputRect() { return RECT{20, 592, 500, 642}; }
RECT chatSendButton() { return RECT{510, 592, 660, 642}; }
RECT chatPickerRect() {
    int px = std::clamp(g_pickX - 150, 10, CLIENT_W - 310);
    int py = g_pickY - 66;
    if (py < 100) py = g_pickY + 10;
    return RECT{px, py, px + 300, py + 52};
}
RECT chatEmojiRect(int i) {
    RECT p = chatPickerRect();
    return RECT{p.left + 6 + i * 58, p.top + 4, p.left + 6 + i * 58 + 54, p.bottom - 4};
}

// Индекс сообщения в строке v (новые внизу); -1 - строки нет.
int chatIndexAtRow(int v) {
    int end = static_cast<int>(g_chat.size()) - static_cast<int>(g_chatOffset);
    int i = end - CHAT_ROWS + v;
    return (i < 0 || i >= end) ? -1 : i;
}

void chatScroll(int dir) {
    int maxOff = std::max(0, static_cast<int>(g_chat.size()) - CHAT_ROWS);
    g_chatOffset = static_cast<size_t>(std::clamp(static_cast<int>(g_chatOffset) + dir, 0, maxOff));
}

// Значок "сообщение": белое облачко с тремя точками.
void drawChatIcon(HDC hdc, int cx, int cy) {
    HBRUSH white = CreateSolidBrush(RGB(255, 255, 255));
    HPEN whitePen = CreatePen(PS_SOLID, 1, RGB(255, 255, 255));
    HGDIOBJ oldBrush = SelectObject(hdc, white);
    HGDIOBJ oldPen = SelectObject(hdc, whitePen);
    RoundRect(hdc, cx - 15, cy - 12, cx + 15, cy + 8, 12, 12);
    POINT tail[3] = {{cx - 7, cy + 6}, {cx - 10, cy + 16}, {cx + 3, cy + 6}};
    Polygon(hdc, tail, 3);
    SelectObject(hdc, oldPen);
    SelectObject(hdc, oldBrush);
    DeleteObject(whitePen);
    DeleteObject(white);
    HBRUSH dots = CreateSolidBrush(RGB(88, 82, 76));
    HPEN dotPen = CreatePen(PS_SOLID, 1, RGB(88, 82, 76));
    oldBrush = SelectObject(hdc, dots);
    oldPen = SelectObject(hdc, dotPen);
    for (int dx = -8; dx <= 8; dx += 8) Ellipse(hdc, cx + dx - 3, cy - 6, cx + dx + 3, cy);
    SelectObject(hdc, oldPen);
    SelectObject(hdc, oldBrush);
    DeleteObject(dotPen);
    DeleteObject(dots);
}

// Красный значок с числом непрочитанных сообщений в углу кнопки чата.
void drawChatBadge(HDC hdc) {
    if (g_chatUnread <= 0) return;
    HBRUSH red = CreateSolidBrush(RGB(220, 38, 38));
    HGDIOBJ oldBrush = SelectObject(hdc, red);
    HGDIOBJ oldPen = SelectObject(hdc, GetStockObject(NULL_PEN));
    Ellipse(hdc, 640, 10, 664, 34);
    SelectObject(hdc, oldPen);
    SelectObject(hdc, oldBrush);
    DeleteObject(red);
    HFONT font = makeFont(-16, L"Segoe UI", FW_BOLD);
    wstring label = g_chatUnread > 99 ? L"99+" : to_wstring(g_chatUnread);
    drawText(hdc, RECT{640, 10, 664, 34}, label.c_str(), font, RGB(255, 255, 255), DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    DeleteObject(font);
}

void paintChat(HDC hdc, const Fonts& f) {
    const UINT center = DT_CENTER | DT_VCENTER | DT_SINGLELINE;
    const UINT left = DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS;
    const UINT right = DT_RIGHT | DT_VCENTER | DT_SINGLELINE;
    HFONT emojiFont = makeFont(-18, L"Segoe UI Emoji");
    drawButton(hdc, backButton(), L"Назад", false, f.button);
    drawText(hdc, RECT{0, 60, CLIENT_W, 130}, L"ЧАТ", f.title, RGB(240, 217, 181), center);

    roundRect(hdc, chatListArea(), RGB(31, 28, 25), RGB(84, 72, 58), 10);
    if (g_chat.empty())
        drawText(hdc, chatListArea(), L"Сообщений пока нет. Напишите первым!", f.label, RGB(138, 126, 110), center);
    for (int v = 0; v < CHAT_ROWS; v++) {
        int idx = chatIndexAtRow(v);
        if (idx < 0) continue;
        const ChatMsg& m = g_chat[idx];
        RECT row = chatRowRect(v);
        roundRect(hdc, row, m.nick == g_nick ? RGB(77, 106, 55) : RGB(58, 52, 47), RGB(84, 72, 58), 8);
        RECT headRc{row.left + 10, row.top + 3, row.right - 10, row.top + 27};
        drawText(hdc, headRc, m.nick.c_str(), f.small, RGB(200, 185, 156), left);
        wstring react;  // реакции справа в шапке: эмодзи и сколько человек поставили
        for (int k = 0; k < 5; k++) {
            if (m.reactNicks[k].empty()) continue;
            react += CHAT_EMOJI[k];
            react += L" " + std::to_wstring(m.reactNicks[k].size()) + L"  ";
        }
        if (!react.empty()) drawText(hdc, headRc, react.c_str(), emojiFont, RGB(255, 230, 150), right);
        drawText(hdc, RECT{row.left + 10, row.top + 27, row.right - 10, row.bottom - 2}, m.text.c_str(),
                 f.button, RGB(255, 255, 255), left);
    }

    RECT in = chatInputRect();
    roundRect(hdc, in, RGB(52, 48, 44), RGB(176, 142, 84), 10);
    wstring shown;
    if (g_chatInput.empty()) shown = L"Напишите сообщение...";
    else shown = (g_chatInput.size() > 38 ? g_chatInput.substr(g_chatInput.size() - 38) : g_chatInput) + L"|";
    drawText(hdc, RECT{in.left + 12, in.top, in.right - 8, in.bottom}, shown.c_str(), f.button,
             g_chatInput.empty() ? RGB(138, 126, 110) : RGB(255, 255, 255), left);
    drawButton(hdc, chatSendButton(), L"Отправить", true, f.button);
    if (!g_chatMsg.empty())
        drawText(hdc, RECT{20, 650, 660, 690}, g_chatMsg.c_str(), f.label, RGB(255, 220, 120), center);
    drawText(hdc, RECT{20, 700, 660, 730}, L"Правая кнопка мыши по сообщению - поставить реакцию", f.small,
             RGB(160, 150, 135), center);

    if (g_pickId >= 0) {  // панель реакций поверх сообщения
        HFONT pickFont = makeFont(-28, L"Segoe UI Emoji");
        roundRect(hdc, chatPickerRect(), RGB(45, 41, 37), RGB(96, 80, 56), 22);
        for (int i = 0; i < 5; i++)
            drawText(hdc, chatEmojiRect(i), CHAT_EMOJI[i], pickFont, RGB(255, 255, 255), DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        DeleteObject(pickFont);
    }
    DeleteObject(emojiFont);
}

// Правая кнопка по сообщению открывает панель реакций над ним.
void chatRightClick(POINT pt) {
    g_pickId = -1;
    for (int v = 0; v < CHAT_ROWS; v++) {
        int idx = chatIndexAtRow(v);
        if (idx >= 0 && hit(chatRowRect(v), pt)) {
            g_pickId = g_chat[idx].id;
            g_pickX = pt.x;
            g_pickY = pt.y;
            return;
        }
    }
}

void clickChat(HWND hwnd, POINT pt) {
    if (g_pickId >= 0) {
        for (int i = 0; i < 5; i++) {
            if (hit(chatEmojiRect(i), pt)) {
                long long id = g_pickId;
                g_pickId = -1;
                chatReact(id, i);
                return;
            }
        }
        g_pickId = -1;  // клик мимо панели только закрывает её
        return;
    }
    if (hit(backButton(), pt)) {
        g_screen = g_live ? SCREEN_EDITOR : SCREEN_GAME;  // назад - к комнате или партии, откуда открыли чат
        InvalidateRect(hwnd, nullptr, FALSE);
    } else if (hit(chatSendButton(), pt)) {
        chatSend();
    }
}

// ----- Экраны онлайна: отрисовка -----
RECT authNickRect() { return RECT{190, 240, 490, 290}; }
RECT authPassRect() { return RECT{190, 330, 490, 380}; }
RECT authToggleButton() { return RECT{190, 400, 490, 450}; }
RECT authSubmitButton() { return RECT{190, 470, 490, 530}; }
RECT authBackButton() { return RECT{190, 550, 490, 600}; }
RECT waitCancelButton() { return RECT{190, 420, 490, 480}; }
RECT roomRowButton(int i) { return RECT{60, 120 + i * 70, 620, 180 + i * 70}; }
RECT roomsNewButton() { return RECT{60, 545, 340, 600}; }
RECT roomsRefreshButton() { return RECT{360, 545, 620, 600}; }
RECT roomsResumeButton() { return RECT{60, 610, 340, 650}; }
RECT roomsLogoutButton() { return RECT{360, 610, 620, 650}; }
RECT roomSetupKindButton() { return RECT{140, 190, 540, 250}; }
RECT roomSetupModeButton() { return RECT{140, 290, 540, 350}; }
// Расположение зависит от типа: у обычной катки выбора расстановки нет, цвет поднимается выше.
RECT roomSetupColorButton() { return g_roomCasual ? RECT{140, 290, 540, 350} : RECT{140, 410, 540, 470}; }
RECT roomSetupNextButton() { return g_roomCasual ? RECT{190, 380, 490, 440} : RECT{190, 500, 490, 560}; }

void paintAuth(HDC hdc, const Fonts& f) {
    const UINT center = DT_CENTER | DT_VCENTER | DT_SINGLELINE;
    const UINT left = DT_LEFT | DT_VCENTER | DT_SINGLELINE;
    drawText(hdc, RECT{0, 60, CLIENT_W, 130}, L"ВХОД В АККАУНТ", f.title, RGB(240, 217, 181), center);

    drawText(hdc, RECT{190, 212, 490, 236}, L"Никнейм", f.label, RGB(220, 220, 220), left);
    RECT nickRc = authNickRect();
    roundRect(hdc, nickRc, g_authField == 0 ? RGB(78, 72, 66) : RGB(52, 48, 44), RGB(176, 142, 84), 10);
    drawText(hdc, RECT{202, 240, 478, 290}, g_authNick.c_str(), f.label, RGB(255, 255, 255), left);

    drawText(hdc, RECT{190, 302, 490, 326}, L"Пароль", f.label, RGB(220, 220, 220), left);
    RECT passRc = authPassRect();
    roundRect(hdc, passRc, g_authField == 1 ? RGB(78, 72, 66) : RGB(52, 48, 44), RGB(176, 142, 84), 10);
    wstring masked(g_authPass.size(), L'*');
    drawText(hdc, RECT{202, 330, 478, 380}, masked.c_str(), f.label, RGB(255, 255, 255), left);

    drawButton(hdc, authToggleButton(),
               g_authRegister ? L"Уже есть аккаунт? Войти" : L"Нет аккаунта? Регистрация", false, f.button);
    drawButton(hdc, authSubmitButton(),
               g_authRegister ? L"Зарегистрироваться" : L"Войти", true, f.button);
    drawButton(hdc, authBackButton(), L"Назад", false, f.button);
    if (!g_authMsg.empty())
        drawText(hdc, RECT{20, 620, 660, 660}, g_authMsg.c_str(), f.label, RGB(255, 220, 120), center);
}

void paintWait(HDC hdc, const Fonts& f) {
    const UINT center = DT_CENTER | DT_VCENTER | DT_SINGLELINE;
    drawText(hdc, RECT{0, 200, CLIENT_W, 260}, L"ЖДЁМ СОПЕРНИКА", f.title, RGB(240, 217, 181), center);
    drawText(hdc, RECT{20, 300, 660, 335}, L"Комната создана. Соперник увидит её в списке комнат", f.label,
             RGB(220, 220, 220), center);
    drawText(hdc, RECT{20, 335, 660, 370}, L"на сайте или в приложении. Партия начнётся сама.", f.label,
             RGB(220, 220, 220), center);
    drawButton(hdc, waitCancelButton(), L"Отмена", false, f.button);
    if (!g_onlineMsg.empty())
        drawText(hdc, RECT{20, 520, 660, 560}, g_onlineMsg.c_str(), f.label, RGB(255, 220, 120), center);
}

void paintRooms(HDC hdc, const Fonts& f) {
    const UINT center = DT_CENTER | DT_VCENTER | DT_SINGLELINE;
    drawButton(hdc, backButton(), L"Назад", false, f.button);
    drawText(hdc, RECT{0, 60, CLIENT_W, 130}, L"КОМНАТЫ", f.title, RGB(240, 217, 181), center);
    if (g_rooms.empty())
        drawText(hdc, RECT{20, 260, 660, 300}, L"Открытых комнат пока нет", f.label, RGB(200, 190, 170), center);
    for (size_t v = 0; v < 6 && g_roomScroll + v < g_rooms.size(); v++) {
        const RoomInfo& room = g_rooms[g_roomScroll + v];
        drawButton(hdc, roomRowButton(static_cast<int>(v)), roomLabel(room).c_str(), isMyRoom(room), f.button);
    }
    drawButton(hdc, roomsNewButton(), L"Создать комнату", true, f.button);
    drawButton(hdc, roomsRefreshButton(), L"Обновить", false, f.button);
    if (!g_resumeGameId.empty()) drawButton(hdc, roomsResumeButton(), L"Продолжить партию", true, f.button);
    drawButton(hdc, roomsLogoutButton(), L"Выйти из аккаунта", false, f.button);
    if (!g_onlineMsg.empty())
        drawText(hdc, RECT{20, 660, 660, 700}, g_onlineMsg.c_str(), f.label, RGB(255, 220, 120), center);
}

// ----- Экраны онлайна: клики и ввод с клавиатуры -----
void clickAuth(HWND hwnd, POINT pt) {
    if (hit(authNickRect(), pt)) g_authField = 0;
    else if (hit(authPassRect(), pt)) g_authField = 1;
    else if (hit(authToggleButton(), pt)) { g_authRegister = !g_authRegister; g_authMsg.clear(); }
    else if (hit(authSubmitButton(), pt)) doAuth(hwnd);
    else if (hit(authBackButton(), pt)) g_screen = SCREEN_MODE;
}

void clickWait(HWND hwnd, POINT pt) {
    if (hit(waitCancelButton(), pt)) {
        KillTimer(hwnd, ONLINE_TIMER_ID);
        httpCall(L"DELETE", "/api/rooms/" + g_waitRoomId, g_token, "");
        enterOnlineMenu(hwnd);
    }
}

void clickRooms(HWND hwnd, POINT pt) {
    if (hit(backButton(), pt)) { g_screen = SCREEN_MODE; return; }
    if (hit(roomsNewButton(), pt)) {
        g_onlineMsg.clear();
        g_roomEach = false;
        g_roomWhite = true;
        g_roomCasual = true;
        g_screen = SCREEN_ROOMSETUP;
        return;
    }
    if (hit(roomsRefreshButton(), pt)) { openRooms(); return; }
    if (!g_resumeGameId.empty() && hit(roomsResumeButton(), pt)) { enterOnlineGame(hwnd, g_resumeGameId); return; }
    if (hit(roomsLogoutButton(), pt)) { logout(hwnd); return; }
    for (size_t v = 0; v < 6 && g_roomScroll + v < g_rooms.size(); v++) {
        if (hit(roomRowButton(static_cast<int>(v)), pt)) { joinRoomAt(hwnd, g_roomScroll + v); return; }
    }
}

// ----- Создание кастомной комнаты (как на сайте: общая расстановка или каждый свою половину) -----
void paintRoomSetup(HDC hdc, const Fonts& f) {
    const UINT center = DT_CENTER | DT_VCENTER | DT_SINGLELINE;
    drawButton(hdc, backButton(), L"Назад", false, f.button);
    drawText(hdc, RECT{0, 60, CLIENT_W, 130}, L"НОВАЯ КОМНАТА", f.title, RGB(240, 217, 181), center);
    drawButton(hdc, roomSetupKindButton(), g_roomCasual ? L"Обычная катка (стандартная расстановка)" : L"Кастомная катка",
               false, f.button);
    if (!g_roomCasual) {
        drawText(hdc, RECT{20, 258, 660, 286}, L"Как ставятся фигуры", f.label, RGB(220, 220, 220), center);
        drawButton(hdc, roomSetupModeButton(),
                   g_roomEach ? L"Каждый ставит свою половину" : L"Общая: создатель задаёт всю доску", false, f.button);
        drawText(hdc, RECT{20, 378, 660, 406}, L"Ваш цвет", f.label, RGB(220, 220, 220), center);
    } else {
        drawText(hdc, RECT{20, 258, 660, 286}, L"Ваш цвет", f.label, RGB(220, 220, 220), center);
    }
    drawButton(hdc, roomSetupColorButton(), g_roomWhite ? L"Белые" : L"Чёрные", false, f.button);
    drawButton(hdc, roomSetupNextButton(), g_roomCasual ? L"Создать комнату" : L"Дальше", true, f.button);
    if (!g_onlineMsg.empty())
        drawText(hdc, RECT{20, 620, 660, 660}, g_onlineMsg.c_str(), f.label, RGB(255, 220, 120), center);
}

void clickRoomSetup(HWND hwnd, POINT pt) {
    if (hit(backButton(), pt)) { openRooms(); return; }
    if (hit(roomSetupKindButton(), pt)) { g_roomCasual = !g_roomCasual; return; }
    if (!g_roomCasual && hit(roomSetupModeButton(), pt)) { g_roomEach = !g_roomEach; return; }
    if (hit(roomSetupColorButton(), pt)) { g_roomWhite = !g_roomWhite; return; }
    if (hit(roomSetupNextButton(), pt)) {
        if (g_roomCasual) createCasual(hwnd, g_roomWhite);
        else createLiveRoom(hwnd);
    }
}

// ----- Живая кастомная комната: доска общая, ставят оба игрока, "готово" у каждого своё -----
// Состояние с сервера: расстановка, цвет хода, отметки готовности. Старые ответы (меньшая версия) пропускаем.
wstring liveMessage() {
    if (g_liveJoiner.empty()) return L"Комната открыта. Соперник увидит её в списке комнат и сможет войти.";
    wstring who = trs(L"Соперник: ") + fromU8(g_liveSide == "creator" ? g_liveJoiner : g_liveCreator) + L". ";
    bool mine = liveMineReady();
    bool other = g_liveSide == "creator" ? g_liveReadyJoiner : g_liveReadyCreator;
    if (mine && other) return who + trs(L"Оба готовы - партия начинается...");
    if (mine) return who + trs(L"Вы готовы, ждём соперника.");
    if (other) return who + trs(L"Соперник готов. Нажмите «Готово», когда расстановка готова.");
    return who + trs(L"Ставьте фигуры вместе. Когда готовы - «Готово».");
}

void applyLive(const string& body) {
    int version = jsonInt(body, "version", -1);
    if (version < g_liveVersion || version == g_liveVersion) return;
    g_liveVersion = version;
    string squares = jsonString(body, "squares");
    if (squares.size() == 64)
        for (int sq = 0; sq < 64; sq++) g_editBoard[sq] = squares[sq];
    g_editWhite = jsonBool(body, "startWhite", true);
    g_liveCreator = jsonString(body, "creator");
    g_liveJoiner = jsonString(body, "joiner");
    size_t rp = body.find("\"ready\"");
    if (rp == string::npos) rp = 0;
    g_liveReadyCreator = jsonBool(body, "creator", false, rp);
    g_liveReadyJoiner = jsonBool(body, "joiner", false, rp);
    g_editMsg = g_liveError.empty() ? liveMessage() : g_liveError;
}

void enterLive(HWND hwnd, const string& body, const string& side) {
    g_live = true;
    g_liveId = jsonString(body, "id");
    g_liveSide = side;
    g_liveVersion = -1;
    g_editOnline = true;
    g_editEach = jsonString(body, "mode") == "each";
    bool creatorWhite = jsonString(body, "creatorColor") == "white";
    g_editZoneWhite = (side == "creator") ? creatorWhite : !creatorWhite;
    g_palSel = palIndices().front();
    g_palScroll = 0;
    g_onlineMsg.clear();
    g_editBoard = emptyBoard();
    g_liveError.clear();
    SetTimer(hwnd, CHAT_TIMER_ID, CHAT_POLL_MS, nullptr);  // чат комнаты: сообщения и значок
    applyLive(body);
    g_screen = SCREEN_EDITOR;
    SetTimer(hwnd, ONLINE_TIMER_ID, ONLINE_EDIT_POLL_MS, nullptr);
}

void stopLive(HWND hwnd) {
    g_live = false;
    KillTimer(hwnd, ONLINE_TIMER_ID);
}

// Комната закрыта: либо партия уже началась (открываем её), либо соперник/создатель вышел.
void liveClosed(HWND hwnd) {
    stopLive(hwnd);
    HttpReply s = httpCall(L"GET", "/api/status", g_token, "");
    string gid = jsonString(s.body, "gameId");
    if (!gid.empty()) { enterOnlineGame(hwnd, gid); return; }
    openRooms();
    g_onlineMsg = L"Комната закрыта: соперник вышел или комната отменена.";
}

void livePoll(HWND hwnd) {
    HttpReply r = httpCall(L"GET", "/api/rooms/" + g_liveId, g_token, "");
    if (expired(r)) { stopLive(hwnd); return; }
    if (r.status == 200) applyLive(r.body);
    else if (r.status == 404) liveClosed(hwnd);
}

// Отправка правки доски (ops) или смены цвета хода на сервер.
void sendLiveEdit(HWND hwnd, const string& json) {
    if (!g_live) return;
    g_liveError.clear();
    HttpReply r = httpCall(L"POST", "/api/rooms/" + g_liveId + "/edit", g_token, json);
    if (expired(r)) { stopLive(hwnd); return; }
    if (r.status == 200) applyLive(r.body);
    else if (r.status == 404) liveClosed(hwnd);
    else g_editMsg = errorText(r, L"Не удалось изменить расстановку.");
}

// Кнопка "Готово": когда оба готовы, сервер проверяет доску и начинает партию.
void toggleReadyLive(HWND hwnd) {
    if (!g_live) return;
    if (g_liveJoiner.empty()) { g_editMsg = L"Ждём соперника."; return; }
    g_liveError.clear();
    HttpReply r = httpCall(L"POST", "/api/rooms/" + g_liveId + "/ready", g_token,
                           liveMineReady() ? "{\"ready\":false}" : "{\"ready\":true}");
    if (expired(r)) { stopLive(hwnd); return; }
    if (r.status == 200) {
        string gid = jsonString(r.body, "gameId");
        if (!gid.empty()) { stopLive(hwnd); enterOnlineGame(hwnd, gid); return; }
        applyLive(r.body);
    } else if (r.status == 404) {
        liveClosed(hwnd);
    } else {
        // Например, неверная расстановка: сервер сбросил готовность у обоих, причину показываем и держим.
        g_liveError = errorText(r, L"Не удалось отметить готовность.");
        g_editMsg = g_liveError;
    }
}

// Очистка: убираем свои фигуры (в общей расстановке - все).
void liveClear(HWND hwnd) {
    string ops;
    for (int sq = 0; sq < 64; sq++) {
        if (!canEditSquare(sq) || g_editBoard[sq] == '.') continue;
        if (!ops.empty()) ops += ",";
        ops += "{\"sq\":" + to_string(sq) + ",\"p\":\".\"}";
    }
    if (!ops.empty()) sendLiveEdit(hwnd, "{\"ops\":[" + ops + "]}");
}

void liveButtons(HWND hwnd, POINT pt) {
    if (hit(edCreateRoomButton(), pt)) toggleReadyLive(hwnd);
    else if (hit(edTurnButton(), pt)) sendLiveEdit(hwnd, g_editWhite ? "{\"startWhite\":false}" : "{\"startWhite\":true}");
    else if (hit(edClearButton(), pt)) liveClear(hwnd);
    else if (hit(edBackButton(), pt)) leaveLive(hwnd);
}

// Выход из своей или чужой живой комнаты: создатель закрывает комнату, соперник освобождает место.
void leaveLive(HWND hwnd) {
    string id = g_liveId;
    stopLive(hwnd);
    httpCall(L"DELETE", "/api/rooms/" + id, g_token, "");
    openRooms();
}

// Создание кастомной комнаты: комната появляется в списке сразу, а создатель ставит фигуры.
void createLiveRoom(HWND hwnd) {
    g_onlineMsg.clear();
    string json = string("{\"kind\":\"custom\",\"mode\":\"") + (g_roomEach ? "each" : "agreed") +
                  "\",\"color\":\"" + (g_roomWhite ? "white" : "black") + "\",\"startWhite\":true}";
    HttpReply r = httpCall(L"POST", "/api/rooms", g_token, json);
    if (expired(r)) return;
    if (r.status != 200 && r.status != 201) { g_onlineMsg = errorText(r, L"Не удалось создать комнату."); return; }
    HttpReply d = httpCall(L"GET", "/api/rooms/" + jsonString(r.body, "id"), g_token, "");
    if (expired(d)) return;
    if (d.status != 200) { g_onlineMsg = errorText(d, L"Комната уже закрыта."); return; }
    enterLive(hwnd, d.body, "creator");
}

// Ввод в форму входа: Tab - переключить поле, Enter - войти, Backspace - стереть.
void handleAuthChar(HWND hwnd, wchar_t c) {
    if (g_screen != SCREEN_AUTH) return;
    wstring& field = (g_authField == 0) ? g_authNick : g_authPass;
    size_t limit = (g_authField == 0) ? 16 : 40;
    if (c == L'\t') g_authField = 1 - g_authField;
    else if (c == L'\r') doAuth(hwnd);
    else if (c == L'\b') { if (!field.empty()) field.pop_back(); }
    else if (c >= 32 && field.size() < limit) field.push_back(c);
}

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_PAINT: {
            // Весь кадр собираем в памяти (размер окна), на экран копируем один раз.
            // Так не появляется промежуточный чёрный кадр и не мерцает.
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hwnd, &ps);
            RECT rc;
            GetClientRect(hwnd, &rc);
            int w = rc.right, h = rc.bottom;
            HDC frame = CreateCompatibleDC(hdc);
            HBITMAP frameBmp = CreateCompatibleBitmap(hdc, w, h);
            HGDIOBJ oldFrame = SelectObject(frame, frameBmp);
            drawBackdrop(frame, w, h);
            // Поле в логическом размере 680x780 растягиваем с сохранением пропорций.
            HDC mem = CreateCompatibleDC(hdc);
            View v = currentView(w, h);
            HBITMAP bmp = CreateCompatibleBitmap(hdc, v.dw, v.dh);
            HGDIOBJ oldBmp = SelectObject(mem, bmp);
            // Рисуем сразу в реальном размере (без растягивания готовой картинки): логические
            // координаты 680x1000 масштабирует режим отображения, поэтому всё чёткое.
            SetMapMode(mem, MM_ANISOTROPIC);
            SetWindowExtEx(mem, CLIENT_W, CLIENT_H, nullptr);
            SetViewportExtEx(mem, v.dw, v.dh, nullptr);
            paint(mem, CLIENT_W, CLIENT_H);
            SetMapMode(mem, MM_TEXT);
            BitBlt(frame, v.offX, v.offY, v.dw, v.dh, mem, 0, 0, SRCCOPY);
            drawCanvasFrame(frame, v);
            if (g_screen == SCREEN_GAME) drawSidePanels(frame, v, w, h);
            SelectObject(mem, oldBmp);
            DeleteObject(bmp);
            DeleteDC(mem);
            // Один раз копируем готовый кадр на экран.
            BitBlt(hdc, 0, 0, w, h, frame, 0, 0, SRCCOPY);
            SelectObject(frame, oldFrame);
            DeleteObject(frameBmp);
            DeleteDC(frame);
            EndPaint(hwnd, &ps);
            return 0;
        }
        case WM_MOUSEWHEEL:
            // Колёсико прокручивает палитру в редакторе и список комнат (вниз - список вниз).
            if (g_screen == SCREEN_CHAT) {  // колёсико листает сообщения (вверх - старее)
                g_wheelAcc += GET_WHEEL_DELTA_WPARAM(wp);
                while (g_wheelAcc >= WHEEL_DELTA) { g_wheelAcc -= WHEEL_DELTA; chatScroll(1); }
                while (g_wheelAcc <= -WHEEL_DELTA) { g_wheelAcc += WHEEL_DELTA; chatScroll(-1); }
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            if (g_screen == SCREEN_EDITOR || g_screen == SCREEN_ROOMS) {
                g_wheelAcc += GET_WHEEL_DELTA_WPARAM(wp);
                while (g_wheelAcc <= -WHEEL_DELTA) { g_wheelAcc += WHEEL_DELTA; scrollList(1); }
                while (g_wheelAcc >= WHEEL_DELTA) { g_wheelAcc -= WHEEL_DELTA; scrollList(-1); }
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            return 0;
        case WM_SIZE:
            // Окно изменило размер (растянули или развернули) - перерисовать поле.
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        case WM_KEYDOWN:
            if (wp == VK_F11) {
                toggleFullscreen(hwnd);
            } else if (wp == VK_ESCAPE && g_fullscreen) {
                toggleFullscreen(hwnd);
            }
            return 0;
        case WM_SYSKEYDOWN:
            if (wp == VK_RETURN) {  // Alt+Enter
                toggleFullscreen(hwnd);
                return 0;
            }
            break;
        case WM_RBUTTONDOWN: {
            // Правая кнопка на сообщении в чате - панель реакций.
            POINT pt{};
            if (g_screen == SCREEN_CHAT &&
                toLogical(hwnd, static_cast<short>(LOWORD(lp)), static_cast<short>(HIWORD(lp)), pt)) {
                chatRightClick(pt);
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            return 0;
        }
        case WM_LBUTTONDOWN: {
            POINT pt{};
            if (!toLogical(hwnd, static_cast<short>(LOWORD(lp)), static_cast<short>(HIWORD(lp)), pt)) {
                return 0;  // клик по чёрной полосе
            }
            if (clickAdmin(hwnd, pt)) {  // кнопка "Админ" и панель имеют приоритет над экраном
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
            int x = pt.x;
            int y = pt.y;

            switch (g_screen) {
                case SCREEN_MODE:
                    clickMode(hwnd, pt);
                    break;
                case SCREEN_BOTSETUP:
                    clickBotSetup(hwnd, pt);
                    break;
                case SCREEN_EDITOR:
                    clickEditor(hwnd, pt, x, y);
                    break;
                case SCREEN_SETTINGS:
                    clickSettings(hwnd, pt);
                    break;
                case SCREEN_AUTH:
                    clickAuth(hwnd, pt);
                    break;
                case SCREEN_WAIT:
                    clickWait(hwnd, pt);
                    break;
                case SCREEN_ROOMS:
                    clickRooms(hwnd, pt);
                    break;
                case SCREEN_ROOMSETUP:
                    clickRoomSetup(hwnd, pt);
                    break;
                case SCREEN_CHAT:
                    clickChat(hwnd, pt);
                    break;
                case SCREEN_GAME:
                    if (g_confirmKind != 0) {  // окно подтверждения перехватывает все клики
                        if (hit(confirmYesButton(), pt)) {
                            int kind = g_confirmKind;
                            g_confirmKind = 0;
                            if (kind == 1) {
                                KillTimer(hwnd, BOT_TIMER_ID);
                                leaveOnlineGame(hwnd);  // сдача и возврат в меню онлайна
                            } else if (kind == 3) {
                                sendDrawAction(hwnd, "accept");  // соперник предложил ничью - принимаем
                            } else {
                                resignOnline();
                                g_status = L"Вы сдались: поражение.";
                            }
                        } else if (hit(confirmNoButton(), pt)) {
                            if (g_confirmKind == 3) sendDrawAction(hwnd, "decline");  // отказываемся от ничьи
                            g_confirmKind = 0;
                        }
                    } else if (g_promoPending) {
                        handlePromoClick(hwnd, pt);
                    } else if (hit(backButton(), pt)) {
                        if (g_online && !g_gameOver) {
                            g_confirmKind = 1;  // в онлайн-партии спрашиваем перед выходом
                        } else {
                            KillTimer(hwnd, BOT_TIMER_ID);
                            if (g_online) leaveOnlineGame(hwnd);  // сдача и возврат в меню онлайна
                            else g_screen = SCREEN_MODE;
                        }
                    } else if (g_online && !g_gameOver && hit(surrenderButton(), pt)) {
                        g_confirmKind = 2;
                    } else if (g_online && !g_gameOver && hit(drawOfferButton(), pt) &&
                               (g_drawOffer.empty() || g_drawOffer == (g_playerWhite ? "white" : "black"))) {
                        sendDrawAction(hwnd, g_drawOffer.empty() ? "offer" : "decline");  // предложить или отозвать
                    } else if (g_online && hit(chatButton(), pt)) {
                        openChat(hwnd);
                    } else if (!g_online && hit(newGameButton(), pt)) {
                        resetGame(hwnd);
                    } else if (x >= BOARD_X && y >= BOARD_Y &&
                               x < BOARD_X + 8 * CELL && y < BOARD_Y + 8 * CELL) {
                        int col = (x - BOARD_X) / CELL;
                        int row = (y - BOARD_Y) / CELL;
                        onBoardClick(hwnd, viewSquare(row, col));
                    }
                    break;
            }
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }
        case WM_TIMER:
            if (wp == CHAT_TIMER_ID) {
                chatPoll(hwnd);
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
            if (wp == ONLINE_TIMER_ID) {
                onlinePoll(hwnd);
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
            if (wp == BOT_TIMER_ID) {
                KillTimer(hwnd, BOT_TIMER_ID);
                UpdateWindow(hwnd);  // сначала показать "Бот думает...", потом считать
                if (g_screen == SCREEN_GAME && g_vsBot && !g_gameOver && g_whiteToMove != g_playerWhite)
                    doBotMove(hwnd);
            }
            return 0;
        case WM_CHAR:
            if (g_adminOpen) {  // пока открыта админ-панель, ввод идёт только в её поля
                handleAdminChar(static_cast<wchar_t>(wp));
            } else {
                handleAuthChar(hwnd, static_cast<wchar_t>(wp));
                handleChatChar(static_cast<wchar_t>(wp));
            }
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        case WM_CLOSE:
            // Закрыли окно во время онлайн-партии - это сдача. Потом окно закрывается как обычно.
            if (g_live) {  // закрыли окно в живой комнате - комната закрывается
                httpCall(L"DELETE", "/api/rooms/" + g_liveId, g_token, "");
                g_live = false;
            }
            if (g_online) resignOnline();
            break;
        case WM_REVIEW_DONE:
            // Пришла оценка хода. Применяем, только если это оценка последнего хода.
            if (static_cast<int>(wp) == g_reviewId) {
                Grade g = static_cast<Grade>(static_cast<int>(lp));
                g_lastGrade = g;
                g_reviewText = g_reviewPrefix + L": " + gradeStyle(g).name;
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            return 0;
        case WM_DESTROY:
            restoreDisplayMode();  // вернуть разрешение экрана при выходе
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

int WINAPI WinMain(HINSTANCE hInst, HINSTANCE, LPSTR, int nShow) {
    // Без этого Windows растягивает окно на экранах с масштабом 125%/150%, и полноэкранный режим
    // выглядит неправильно. С этой строкой размеры окна и экрана считаются в настоящих пикселях.
    SetProcessDPIAware();
    loadResolutions();
    loadSession();  // вход сохраняется между запусками (как на сайте)
    refreshAdmin();  // администратор видит кнопку "Админ"
    loadLang();     // язык интерфейса тоже

    Gdiplus::GdiplusStartupInput gdiplusInput;
    ULONG_PTR gdiplusToken = 0;
    Gdiplus::GdiplusStartup(&gdiplusToken, &gdiplusInput, nullptr);

    WNDCLASSW wc{};
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInst;
    wc.lpszClassName = L"ChessWindowClass";
    wc.hCursor = LoadCursorA(nullptr, IDC_ARROW);
    if (!RegisterClassW(&wc)) return 0;

    DWORD style = WINDOWED_STYLE;
    // По умолчанию окно 1920x1080, но не больше рабочей области экрана (без панели задач).
    RECT work{};
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
    RECT rc = {0, 0, 1920, 1080};
    AdjustWindowRect(&rc, style, FALSE);
    int ww = std::min<int>(rc.right - rc.left, work.right - work.left);
    int wh = std::min<int>(rc.bottom - rc.top, work.bottom - work.top);
    int wx = work.left + (work.right - work.left - ww) / 2;
    int wy = work.top + (work.bottom - work.top - wh) / 2;
    HWND hwnd = CreateWindowW(L"ChessWindowClass", L"Шахматы", style, wx, wy, ww, wh,
                              nullptr, nullptr, hInst, nullptr);
    if (!hwnd) return 0;

    g_startBoard = startBoard();
    g_board = g_startBoard;
    g_editBoard = emptyBoard();
    ShowWindow(hwnd, nShow);
    UpdateWindow(hwnd);

    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    Gdiplus::GdiplusShutdown(gdiplusToken);
    return static_cast<int>(msg.wParam);
}
