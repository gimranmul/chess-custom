// Шахматы (графический интерфейс, Windows API).
// Режимы:
//   С ботом   : уровни Лёгкий / Средний / Трудный, выбор цвета
//   Вдвоём    : двое играют по очереди на одном устройстве
//   Кастомный : расстановка фигур вручную (не больше одного короля каждого цвета),
//               затем игра вдвоём или с ботом
// Кликните фигуру, затем клетку, куда её нужно поставить. Пешка превращается в ферзя.
// Не реализованы рокировка и взятие на проходе.

#include <windows.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <random>
#include <string>
#include <vector>

#ifdef _MSC_VER
#pragma execution_character_set("utf-8")
#endif

using namespace std;

// ======================= ШАХМАТНЫЙ ДВИЖОК =======================

// Доска: 64 клетки, индекс = row * 8 + col.
// row 0 - восьмая горизонталь (верх), row 7 - первая (низ).
// Белые фигуры - заглавные буквы, чёрные - строчные, '.' - пустая клетка.
using Board = array<char, 64>;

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

Board startBoard() {
    const char* rows[8] = {
        "rnbqkbnr", "pppppppp", "........", "........",
        "........", "........", "PPPPPPPP", "RNBQKBNR"};
    Board b{};
    for (int r = 0; r < 8; r++)
        for (int c = 0; c < 8; c++)
            b[r * 8 + c] = rows[r][c];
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
    nb[m.to] = p;
    nb[m.from] = '.';
    if (m.promo != 0 && (p == 'P' || p == 'p' || p == 'J' || p == 'j' || p == 'H' || p == 'h' ||
                         p == 'Y' || p == 'y' || p == 'M' || p == 'm'))
        nb[m.to] = isWhitePiece(p) ? m.promo : static_cast<char>(tolower(static_cast<unsigned char>(m.promo)));
    else if (p == 'P' && m.to / 8 == 0) nb[m.to] = 'Q';
    else if (p == 'p' && m.to / 8 == 7) nb[m.to] = 'q';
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
void addPromotingMove(vector<Move>& out, int from, int to) {
    if (to / 8 == 0 || to / 8 == 7) {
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
                    if (t == 'M') addPromotingMove(out, i, nr * 8 + nc);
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
                addPromotingMove(out, i, nr * 8 + c);
            for (int dc = -1; dc <= 1; dc += 2) {
                int nc = c + dc;
                if (inside(nr, nc) && b[nr * 8 + nc] == '.')
                    addPromotingMove(out, i, nr * 8 + nc);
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

enum Screen { SCREEN_MODE, SCREEN_BOTSETUP, SCREEN_EDITOR, SCREEN_GAME, SCREEN_SETTINGS };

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

// ---------- Кнопки ----------
RECT modeButton(int i) { return RECT{140, 200 + i * 90, 540, 260 + i * 90}; }  // 0 бот, 1 вдвоём, 2 кастом, 3 настройки
// Кнопки разрешений: две колонки, до 4 строк.
RECT settingsResButton(int i) {
    int col = i % 2, row = i / 2;
    return RECT{60 + col * 300, 220 + row * 60, 320 + col * 300, 270 + row * 60};
}
RECT settingsFullButton() { return RECT{140, 490, 540, 550}; }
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

bool hit(const RECT& rc, POINT pt) { return PtInRect(&rc, pt) != 0; }

// Индекс клетки доски, которая стоит на экранной позиции (r, c).
// Против бота, играя чёрными, доска перевёрнута: чёрные внизу.
int viewSquare(int r, int c) {
    return (g_vsBot && !g_playerWhite) ? (7 - r) * 8 + (7 - c) : r * 8 + c;
}

// Может ли человек сейчас двигать и за кого.
bool canHumanMove() { return !g_gameOver && (!g_vsBot || g_whiteToMove == g_playerWhite); }
bool humanSide() { return g_vsBot ? g_playerWhite : g_whiteToMove; }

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
    for (char p : g_board) {
        if (p == '.') continue;
        char t = static_cast<char>(toupper(static_cast<unsigned char>(p)));
        if (t == 'K') continue;
        if (t == 'N' || t == 'B') minors++;
        else onlyMinors = false;
    }
    if (onlyMinors && minors <= 1) {
        g_gameOver = true;
        g_status = L"Ничья: недостаточно фигур для мата.";
        return;
    }

    if (!g_vsBot) {
        g_status = g_whiteToMove ? L"Ход белых" : L"Ход чёрных";
        g_status += (g_checkSq >= 0) ? L". Шах!" : L".";
    } else if (g_whiteToMove != g_playerWhite) {
        g_status = L"Бот думает...";
    } else {
        g_status = (g_checkSq >= 0) ? L"Ваш ход. Шах!" : L"Ваш ход.";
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
    g_level = g_menuLevel;
    g_playerWhite = g_menuWhite;
    g_screen = SCREEN_GAME;
    resetGame(hwnd);
}

// Проверка кастомной позиции перед стартом. Возвращает true, если позиция допустима.
bool validateEditPosition() {
    bool anyPiece = false;
    for (char p : g_editBoard)
        if (p != '.') anyPiece = true;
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

// Постановка фигуры из палитры на клетку редактора.
void placeOnEditor(int sq) {
    char p = PALETTE[g_palSel];
    g_editMsg.clear();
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
    wstring prefix = wstring(white ? L"Ход белых " : L"Ход чёрных ") + moveText(m);
    int id = ++g_reviewId;
    int ply = g_ply++;
    g_reviewPrefix = prefix;
    g_reviewText = prefix + L": анализ...";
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

// Выполнить ход игрока (оценка, ход, смена хода, запуск бота).
void playHumanMove(HWND hwnd, Move m) {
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
    if (!canHumanMove()) return;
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
    if (g_board[sq] != '.' && isWhitePiece(g_board[sq]) == side) {
        g_sel = sq;
        g_hasSel = true;
        g_selMoves.clear();
        for (const Move& m : legalMoves(g_board, side))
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

void drawText(HDC hdc, RECT rc, const wchar_t* text, HFONT font, COLORREF color, UINT fmt) {
    HGDIOBJ old = SelectObject(hdc, font);
    SetTextColor(hdc, color);
    SetBkMode(hdc, TRANSPARENT);
    DrawTextW(hdc, text, -1, &rc, fmt);
    SelectObject(hdc, old);
}

// Крылья пегаса: два крыла, оба смотрят вверх-вправо, туда же, где грива.
// Дальнее крыло темнее и чуть смещено, ближнее - светлее, с перьями.
void drawWings(HDC hdc, RECT rc, bool white) {
    int w = rc.right - rc.left, h = rc.bottom - rc.top;
    auto toPoint = [&](double fx, double fy) {
        POINT p{rc.left + static_cast<LONG>(fx * w), rc.top + static_cast<LONG>(fy * h)};
        return p;
    };
    // Контур крыла в долях клетки: передний край, кончик и зубцы перьев на заднем крае.
    const double wing[9][2] = {
        {0.50, 0.52}, {0.64, 0.26}, {0.94, 0.03}, {0.84, 0.22}, {0.97, 0.25},
        {0.83, 0.40}, {0.91, 0.46}, {0.70, 0.60}, {0.56, 0.64}};

    POINT farWing[9], nearWing[9];
    for (int i = 0; i < 9; i++) {
        farWing[i] = toPoint(wing[i][0] - 0.10, wing[i][1] + 0.04);
        nearWing[i] = toPoint(wing[i][0], wing[i][1]);
    }

    HBRUSH farBrush = CreateSolidBrush(white ? RGB(206, 200, 186) : RGB(55, 55, 60));
    HBRUSH nearBrush = CreateSolidBrush(white ? RGB(246, 244, 236) : RGB(96, 96, 104));
    HPEN pen = CreatePen(PS_SOLID, 1, white ? RGB(60, 50, 40) : RGB(190, 190, 190));
    HGDIOBJ oldBrush = SelectObject(hdc, farBrush);
    HGDIOBJ oldPen = SelectObject(hdc, pen);

    Polygon(hdc, farWing, 9);
    SelectObject(hdc, nearBrush);
    Polygon(hdc, nearWing, 9);

    // Линии перьев на ближнем крыле.
    POINT f1 = toPoint(0.62, 0.44), f2 = toPoint(0.84, 0.20);
    POINT f3 = toPoint(0.66, 0.50), f4 = toPoint(0.90, 0.38);
    MoveToEx(hdc, f1.x, f1.y, nullptr);
    LineTo(hdc, f2.x, f2.y);
    MoveToEx(hdc, f3.x, f3.y, nullptr);
    LineTo(hdc, f4.x, f4.y);

    SelectObject(hdc, oldPen);
    SelectObject(hdc, oldBrush);
    DeleteObject(pen);
    DeleteObject(farBrush);
    DeleteObject(nearBrush);
}

// Золотая корона валькирии над головой коня.
void drawCrown(HDC hdc, RECT rc) {
    int w = rc.right - rc.left, h = rc.bottom - rc.top;
    const double crown[7][2] = {
        {0.34, 0.24}, {0.34, 0.10}, {0.45, 0.18}, {0.53, 0.02},
        {0.61, 0.18}, {0.72, 0.10}, {0.72, 0.24}};
    POINT pts[7];
    for (int i = 0; i < 7; i++) {
        pts[i].x = rc.left + static_cast<LONG>(crown[i][0] * w);
        pts[i].y = rc.top + static_cast<LONG>(crown[i][1] * h);
    }
    HBRUSH brush = CreateSolidBrush(RGB(232, 186, 60));
    HPEN pen = CreatePen(PS_SOLID, 1, RGB(110, 70, 10));
    HGDIOBJ oldBrush = SelectObject(hdc, brush);
    HGDIOBJ oldPen = SelectObject(hdc, pen);
    Polygon(hdc, pts, 7);
    SelectObject(hdc, oldPen);
    SelectObject(hdc, oldBrush);
    DeleteObject(pen);
    DeleteObject(brush);
}

// Голова коня над башней ладьи (кентавр).
void drawCentaurHead(HDC hdc, RECT rc, bool white) {
    int h = rc.bottom - rc.top;
    HFONT headFont = CreateFontW(-static_cast<int>(h * 0.5), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                                 DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                 CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI Symbol");
    RECT head = rc;
    head.top = rc.top - static_cast<LONG>(h * 0.10);
    head.bottom = rc.top + static_cast<LONG>(h * 0.52);
    const UINT fmt = DT_CENTER | DT_VCENTER | DT_SINGLELINE;
    drawText(hdc, head, pieceGlyph('n'), headFont, white ? RGB(250, 248, 240) : RGB(45, 42, 40), fmt);
    drawText(hdc, head, pieceGlyph('N'), headFont, white ? RGB(40, 30, 20) : RGB(190, 185, 175), fmt);
    DeleteObject(headFont);
}

// Золотой крест на голове паладина.
void drawCross(HDC hdc, RECT rc) {
    int w = rc.right - rc.left, h = rc.bottom - rc.top;
    const double cross[12][2] = {
        {0.495, 0.02}, {0.545, 0.02}, {0.545, 0.08}, {0.59, 0.08}, {0.59, 0.13}, {0.545, 0.13},
        {0.545, 0.22}, {0.495, 0.22}, {0.495, 0.13}, {0.45, 0.13}, {0.45, 0.08}, {0.495, 0.08}};
    POINT pts[12];
    for (int i = 0; i < 12; i++) {
        pts[i].x = rc.left + static_cast<LONG>(cross[i][0] * w);
        pts[i].y = rc.top + static_cast<LONG>(cross[i][1] * h);
    }
    HBRUSH brush = CreateSolidBrush(RGB(235, 200, 80));
    HPEN pen = CreatePen(PS_SOLID, 1, RGB(90, 60, 10));
    HGDIOBJ oldBrush = SelectObject(hdc, brush);
    HGDIOBJ oldPen = SelectObject(hdc, pen);
    Polygon(hdc, pts, 12);
    SelectObject(hdc, oldPen);
    SelectObject(hdc, oldBrush);
    DeleteObject(pen);
    DeleteObject(brush);
}

// Лапки кузнечика по бокам пешки (рисуются под фигурой).
void drawLegs(HDC hdc, RECT rc) {
    int w = rc.right - rc.left, h = rc.bottom - rc.top;
    auto toPt = [&](double fx, double fy) {
        POINT p{rc.left + static_cast<LONG>(fx * w), rc.top + static_cast<LONG>(fy * h)};
        return p;
    };
    // Задняя нога с коленом: бедро от туловища, колено наружу, стопа вниз.
    const double leg[8][2] = {{0.40, 0.66}, {0.18, 0.72}, {0.06, 0.82}, {0.16, 0.92},
                              {0.24, 0.90}, {0.16, 0.84}, {0.28, 0.76}, {0.44, 0.80}};
    POINT left[8], right[8];
    for (int i = 0; i < 8; i++) {
        left[i] = toPt(leg[i][0], leg[i][1]);
        right[i] = toPt(1.0 - leg[i][0], leg[i][1]);
    }
    HBRUSH brush = CreateSolidBrush(RGB(110, 170, 60));
    HPEN pen = CreatePen(PS_SOLID, 1, RGB(30, 60, 20));
    HGDIOBJ oldBrush = SelectObject(hdc, brush);
    HGDIOBJ oldPen = SelectObject(hdc, pen);
    Polygon(hdc, left, 8);
    Polygon(hdc, right, 8);
    SelectObject(hdc, oldPen);
    SelectObject(hdc, oldBrush);
    DeleteObject(pen);
    DeleteObject(brush);
}

// Усики кузнечика на голове.
void drawAntennae(HDC hdc, RECT rc) {
    HPEN pen = CreatePen(PS_SOLID, 2, RGB(30, 60, 20));
    HGDIOBJ oldPen = SelectObject(hdc, pen);
    int w = rc.right - rc.left, h = rc.bottom - rc.top;
    auto at = [&](double fx, double fy) {
        return POINT{rc.left + static_cast<LONG>(fx * w), rc.top + static_cast<LONG>(fy * h)};
    };
    POINT a1 = at(0.42, 0.24), a2 = at(0.30, 0.04);
    POINT b1 = at(0.58, 0.24), b2 = at(0.70, 0.04);
    MoveToEx(hdc, a1.x, a1.y, nullptr);
    LineTo(hdc, a2.x, a2.y);
    MoveToEx(hdc, b1.x, b1.y, nullptr);
    LineTo(hdc, b2.x, b2.y);
    SelectObject(hdc, oldPen);
    DeleteObject(pen);
}

// Красная звёздочка на голове командира отряда.
void drawCommanderStar(HDC hdc, RECT rc) {
    int w = rc.right - rc.left, h = rc.bottom - rc.top;
    const double PI = 3.14159265358979;
    double cx = rc.left + 0.5 * w, cy = rc.top + 0.22 * h;
    double outer = 0.13 * h, inner = outer * 0.45;
    POINT pts[10];
    for (int i = 0; i < 10; i++) {
        double rad = (i % 2 == 0) ? outer : inner;
        double ang = -PI / 2 + i * PI / 5;
        pts[i] = POINT{static_cast<LONG>(cx + rad * std::cos(ang)), static_cast<LONG>(cy + rad * std::sin(ang))};
    }
    HBRUSH brush = CreateSolidBrush(RGB(220, 30, 30));
    HPEN pen = CreatePen(PS_SOLID, 1, RGB(90, 0, 0));
    HGDIOBJ oldBrush = SelectObject(hdc, brush);
    HGDIOBJ oldPen = SelectObject(hdc, pen);
    Polygon(hdc, pts, 10);
    SelectObject(hdc, oldPen);
    SelectObject(hdc, oldBrush);
    DeleteObject(pen);
    DeleteObject(brush);
}

// Вопросительный знак на голове обратной пешки (вместо звёздочки командира).
void drawQuestionMark(HDC hdc, RECT rc) {
    int w = rc.right - rc.left, h = rc.bottom - rc.top;
    int cx = rc.left + w / 2, cy = rc.top + static_cast<int>(0.22 * h);
    HFONT font = CreateFontW(-static_cast<int>(0.42 * h), 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
                             DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                             CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
    const UINT fmt = DT_CENTER | DT_VCENTER | DT_SINGLELINE;
    RECT shadow{cx - w / 4 + 1, cy - h / 4 + 1, cx + w / 4 + 1, cy + h / 4 + 1};
    RECT mark{cx - w / 4, cy - h / 4, cx + w / 4, cy + h / 4};
    drawText(hdc, shadow, L"?", font, RGB(20, 20, 60), fmt);
    drawText(hdc, mark, L"?", font, RGB(40, 120, 235), fmt);
    DeleteObject(font);
}

// Узор хамелеона: тёмные пятнышки на теле и небольшой блик.
void drawChameleonSkin(HDC hdc, RECT rc, bool white) {
    int w = rc.right - rc.left, h = rc.bottom - rc.top;
    auto dot = [&](double fx, double fy, int r, COLORREF color) {
        int cx = rc.left + static_cast<int>(fx * w), cy = rc.top + static_cast<int>(fy * h);
        HBRUSH brush = CreateSolidBrush(color);
        HGDIOBJ oldBrush = SelectObject(hdc, brush);
        HGDIOBJ oldPen = SelectObject(hdc, GetStockObject(NULL_PEN));
        Ellipse(hdc, cx - r, cy - r, cx + r + 1, cy + r + 1);
        SelectObject(hdc, oldPen);
        SelectObject(hdc, oldBrush);
        DeleteObject(brush);
    };
    COLORREF spot = white ? RGB(110, 180, 80) : RGB(120, 200, 100);
    dot(0.42, 0.62, 3, spot);
    dot(0.58, 0.66, 3, spot);
    dot(0.50, 0.46, 2, spot);
    dot(0.44, 0.30, 2, white ? RGB(255, 255, 255) : RGB(190, 240, 160));  // блик
}

// Зелёная аура вокруг хамелеона: два тонких кольца.
void drawAura(HDC hdc, RECT rc) {
    int w = rc.right - rc.left, h = rc.bottom - rc.top;
    HGDIOBJ oldBrush = SelectObject(hdc, GetStockObject(NULL_BRUSH));
    const struct { double inset; COLORREF color; } rings[] = {
        {0.04, RGB(150, 235, 120)},
        {0.12, RGB(90, 200, 70)}};
    for (const auto& ring : rings) {
        HPEN pen = CreatePen(PS_SOLID, 2, ring.color);
        HGDIOBJ oldPen = SelectObject(hdc, pen);
        int dx = static_cast<int>(ring.inset * w), dy = static_cast<int>(ring.inset * h);
        Ellipse(hdc, rc.left + dx, rc.top + dy, rc.right - dx, rc.bottom - dy);
        SelectObject(hdc, oldPen);
        DeleteObject(pen);
    }
    SelectObject(hdc, oldBrush);
}

// Фигура с объёмом: тень, заливка и контур.
// Белые - светлая заливка с тёмным контуром, чёрные - тёмная заливка с серым контуром.
// Пегас (G) рисуется как конь с крыльями.
// Стена: ряды кирпичей (светлые у белых, тёмные у чёрных).
void drawWall(HDC hdc, RECT rc, bool white) {
    int w = rc.right - rc.left, h = rc.bottom - rc.top;
    COLORREF brick = white ? RGB(226, 214, 190) : RGB(86, 76, 66);
    COLORREF edge = white ? RGB(60, 48, 34) : RGB(20, 16, 12);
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

void drawPiece(HDC hdc, RECT rc, char p, HFONT font) {
    if (p == '.') return;
    if (isWall(p)) {
        drawWall(hdc, rc, isWhitePiece(p));
        return;
    }
    bool white = isWhitePiece(p);
    char upper = static_cast<char>(toupper(static_cast<unsigned char>(p)));
    bool pegasus = (upper == 'G');
    bool valkyrie = (upper == 'V');
    bool centaur = (upper == 'C');
    bool paladin = (upper == 'A');
    bool grass = (upper == 'J');
    bool chameleon = (upper == 'H');
    bool commander = (upper == 'M');
    bool reversePawn = (upper == 'Y');
    char base = (grass || commander || reversePawn) ? 'P' : chameleon ? 'B' : ((pegasus || valkyrie || paladin) ? 'N' : (centaur ? 'R' : upper));  // внешний вид
    // Заливка - закрашенный символ фигуры, контур - контурный символ.
    const wchar_t* fill = pieceGlyph(static_cast<char>(tolower(static_cast<unsigned char>(base))));
    const wchar_t* outline = pieceGlyph(base);
    const UINT fmt = DT_CENTER | DT_VCENTER | DT_SINGLELINE;

    if (pegasus) drawWings(hdc, rc, white);
    if (grass) drawLegs(hdc, rc);
    if (chameleon) drawAura(hdc, rc);

    RECT shadow = rc;
    OffsetRect(&shadow, 2, 3);
    drawText(hdc, shadow, fill, font, RGB(20, 15, 10), fmt);
    // Кузнечик - зелёный: светло-зелёный у белых, тёмно-зелёный у чёрных.
    COLORREF bodyColor = grass ? (white ? RGB(190, 230, 160) : RGB(40, 85, 35))
                       : chameleon ? (white ? RGB(205, 240, 170) : RGB(35, 80, 45))
                       : (white ? RGB(250, 248, 240) : RGB(45, 42, 40));
    drawText(hdc, rc, fill, font, bodyColor, fmt);
    drawText(hdc, rc, outline, font, white ? RGB(40, 30, 20) : RGB(190, 185, 175), fmt);
    if (valkyrie) drawCrown(hdc, rc);
    if (chameleon) drawChameleonSkin(hdc, rc, white);
    if (commander) drawCommanderStar(hdc, rc);
    if (reversePawn) drawQuestionMark(hdc, rc);
    if (grass) drawAntennae(hdc, rc);
    if (centaur) drawCentaurHead(hdc, rc, white);
    if (paladin) drawCross(hdc, rc);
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

void paintEditor(HDC hdc, const Fonts& f) {
    const UINT center = DT_CENTER | DT_VCENTER | DT_SINGLELINE;

    // Клетки и фигуры.
    for (int r = 0; r < 8; r++) {
        for (int c = 0; c < 8; c++) {
            int sq = r * 8 + c;
            RECT cell{EDIT_X + c * ECELL, EDIT_Y + r * ECELL,
                      EDIT_X + (c + 1) * ECELL, EDIT_Y + (r + 1) * ECELL};
            bool light = (r + c) % 2 == 0;
            fillRect(hdc, cell, light ? RGB(240, 217, 181) : RGB(181, 136, 99));
            if (g_editBoard[sq] != '.')
                drawPiece(hdc, cell, g_editBoard[sq], f.editPiece);
        }
    }

    // Палитра.
    for (int v = 0; v < PAL_VISIBLE; v++) {
        int i = g_palScroll + v;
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
    drawButton(hdc, edStdButton(), L"Стандарт", false, f.button);
    drawButton(hdc, edTurnButton(), g_editWhite ? L"Ходят: белые" : L"Ходят: чёрные", false, f.button);
    drawButton(hdc, edBackButton(), L"Назад", false, f.button);
    drawButton(hdc, edWithBotButton(), L"Играть с ботом", true, f.button);
    drawButton(hdc, edWithFriendButton(), L"Играть вдвоём", true, f.button);

    RECT msg{20, 680, 660, 720};
    drawText(hdc, msg, g_editMsg.c_str(), f.label, RGB(255, 220, 120),
             DT_LEFT | DT_VCENTER | DT_SINGLELINE);
}

void paintGame(HDC hdc, const Fonts& f) {
    drawButton(hdc, backButton(), L"В меню", false, f.button);
    drawButton(hdc, newGameButton(), L"Новая игра", false, f.button);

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
}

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
    }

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
        g_screen = SCREEN_EDITOR;
    } else if (hit(modeButton(3), pt)) {  // настройки
        g_screen = SCREEN_SETTINGS;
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
    for (int v = 0; v < PAL_VISIBLE; v++)
        if (hit(paletteButton(v), pt)) g_palSel = g_palScroll + v;

    if (hit(edClearButton(), pt)) {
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
            g_startBoard = g_editBoard;
            g_startWhite = g_editWhite;
            g_screen = SCREEN_BOTSETUP;
        }
    } else if (hit(edWithFriendButton(), pt)) {
        if (validateEditPosition()) {
            g_vsBot = false;
            g_startBoard = g_editBoard;
            g_startWhite = g_editWhite;
            startGame(hwnd);
        }
    }

    if (x >= EDIT_X && y >= EDIT_Y && x < EDIT_X + 8 * ECELL && y < EDIT_Y + 8 * ECELL) {
        int col = (x - EDIT_X) / ECELL;
        int row = (y - EDIT_Y) / ECELL;
        placeOnEditor(row * 8 + col);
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
    wstring leftBal = diff > 0 ? L"Перевес: +" + pawns(diff) : L"";
    wstring rightBal = diff < 0 ? L"Перевес: +" + pawns(diff) : L"";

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
    if (hit(settingsBackButton(), pt)) g_screen = SCREEN_MODE;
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
            HBITMAP bmp = CreateCompatibleBitmap(hdc, CLIENT_W, CLIENT_H);
            HGDIOBJ oldBmp = SelectObject(mem, bmp);
            paint(mem, CLIENT_W, CLIENT_H);
            View v = currentView(w, h);
            SetStretchBltMode(frame, HALFTONE);
            SetBrushOrgEx(frame, 0, 0, nullptr);
            StretchBlt(frame, v.offX, v.offY, v.dw, v.dh, mem, 0, 0, CLIENT_W, CLIENT_H, SRCCOPY);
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
            // Колёсико прокручивает палитру в редакторе (вниз - список вниз).
            if (g_screen == SCREEN_EDITOR) {
                g_wheelAcc += GET_WHEEL_DELTA_WPARAM(wp);
                while (g_wheelAcc <= -WHEEL_DELTA) { g_wheelAcc += WHEEL_DELTA; g_palScroll++; }
                while (g_wheelAcc >= WHEEL_DELTA) { g_wheelAcc -= WHEEL_DELTA; g_palScroll--; }
                if (g_palScroll < 0) g_palScroll = 0;
                if (g_palScroll > PAL_COUNT - PAL_VISIBLE) g_palScroll = PAL_COUNT - PAL_VISIBLE;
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
        case WM_LBUTTONDOWN: {
            POINT pt{};
            if (!toLogical(hwnd, static_cast<short>(LOWORD(lp)), static_cast<short>(HIWORD(lp)), pt)) {
                return 0;  // клик по чёрной полосе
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
                case SCREEN_GAME:
                    if (g_promoPending) {
                        handlePromoClick(hwnd, pt);
                    } else if (hit(backButton(), pt)) {
                        KillTimer(hwnd, BOT_TIMER_ID);
                        g_screen = SCREEN_MODE;
                    } else if (hit(newGameButton(), pt)) {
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
            if (wp == BOT_TIMER_ID) {
                KillTimer(hwnd, BOT_TIMER_ID);
                UpdateWindow(hwnd);  // сначала показать "Бот думает...", потом считать
                if (g_screen == SCREEN_GAME && g_vsBot && !g_gameOver && g_whiteToMove != g_playerWhite)
                    doBotMove(hwnd);
            }
            return 0;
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
    return static_cast<int>(msg.wParam);
}
