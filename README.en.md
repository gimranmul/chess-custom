# Chess with custom pieces

**Play in the browser (online play and chat):** https://chess-online.chess-server.workers.dev/

Chess for Windows (C++, WinAPI) and Android with custom pieces. Besides the standard pieces there are several unofficial ones: Pegasus, Valkyrie, Centaur, Paladin, Grasshopper, Chameleon, Commander, Reverse Pawn and Wall. In custom mode you can set up any position and play it against a bot or against a friend on the same device.

Online play is available on the website, in the Windows version and in the Android version: sign-in or registration, a list of rooms, a casual match or a custom room (both players set up the board together), in-game chat with reactions, resignation and leaving a game with confirmation, and draw offers.

Русская версия: [README.md](README.md).

## Download and run

**Windows.** Open the [releases page](../../releases) and download `chess_gui.exe`. Run it. No installation needed. Works on Windows only.

**Android.** Download `chess-android-debug.apk` from the [android-v1.2.0 release](../../releases/tag/android-v1.2.0) and install it on your phone (allow installation from this source). The Android source code is in the `android/` folder.

The website needs no installation: open https://chess-online.chess-server.workers.dev/ in a browser.

## Game modes

- **Against the bot.** Three levels: easy (random moves), medium (searches 2 half-moves ahead), hard (searches 4 half-moves ahead). You can choose to play White or Black.
- **Two players.** Two people take turns on one device.
- **Custom mode.** Place pieces from the palette, choose who moves first, then play against a friend or the bot. The rules are described below.
- **Online.** Sign in or register, then either:
  - **Casual match:** create a room with the standard starting position, or join a room someone else created. Your colour is chosen when you create the room.
  - **Custom room:** create a room, invite an opponent, and set up the board together. Either you set up the whole board, or each player sets up their own half (you choose this when you create the room). Press **Ready** when the position is finished. The game starts once both players are ready.

## Controls

- Click your piece (it is highlighted blue), then click the square you want to move it to. Legal squares are marked with green dots.
- The last move is highlighted in yellow. A king in check is highlighted in red.
- **F11** or **Alt+Enter** toggles full screen; **Esc** leaves it. The board scales with the window.
- **Settings** (main menu): choose a screen resolution supported by your monitor. The game then switches to that resolution and opens full screen. The button "Exit full screen" restores the previous resolution. (Windows only.)
- **Menu** returns to the mode selection. **New game** restarts the game with the same settings.
- **Online game:** **Surrender** asks for confirmation. **Offer draw** sends a draw offer to your opponent. Leaving the game asks for confirmation and counts as a loss.
- **Custom mode:** pick a piece in the palette on the right, then click a square to place it. The eraser removes a piece. Buttons at the bottom: clear the board, standard setup, choose who moves first.

## Draw offers (online)

- Press **Offer draw**. Your opponent sees "Opponent offers a draw" with **Accept** and **Decline** buttons.
- While your offer is open, you see "Waiting for the opponent's answer" and can press **Withdraw** to cancel it.
- Any move cancels an open offer.
- Accepting ends the game as a draw by agreement.

## Move evaluation

After every move (yours and the bot's) the program evaluates it 5 half-moves ahead and shows a badge on the square the move went to:

| Badge | Grade | Meaning |
|---|---|---|
| `!!` | Brilliant | The best move; it sacrifices a piece and is almost the only good one |
| `!` | Great | The best move; almost all others are worse |
| `★` | Excellent | The best move |
| `✓` | Good | Almost as good as the best move |
| `?!` | Inaccuracy | A small loss |
| `?` | Mistake | A noticeable loss |
| `??` | Blunder | A serious loss |
| `×` | Missed win | A winning position was thrown away |
| `B` | Book | A move from a small opening book |

The evaluation is approximate: it is weaker than real chess engines and can be wrong in complicated positions.

## Pieces

Values are given in pawns (pawn = 1).

| Piece | Letter (White / Black) | How it moves | Value |
|---|---|---|---|
| King | K / k | One square in any direction | — (required) |
| Queen | Q / q | Straight and diagonal, any distance | 9 |
| Rook | R / r | Straight, any distance | 5 |
| Bishop | B / b | Diagonal, any distance | 3.3 |
| Knight | N / n | L-shape (jumps over pieces) | 3.2 |
| Pawn | P / p | One square forward, two from the starting rank. Captures diagonally. Promotes. Can capture en passant | 1 |
| **Pegasus** | G / g | Like a knight and a bishop at the same time | 8 |
| **Valkyrie** | V / v | Like a queen and a knight at the same time | 12 |
| **Centaur** | C / c | Like a rook and a knight at the same time | 8.5 |
| **Paladin** | A / a | Like a king and a knight at the same time. Replaces the king | — (as a king) |
| **Grasshopper** | J / j | Like a pawn, but can jump over one piece on its way and move two squares. Promotes. Can capture en passant | 2 |
| **Chameleon** | H / h | Like a bishop, plus one square forward like a pawn (no capture; two squares from the starting rank). Promotes like a pawn | 3.5 |
| **Commander** | M / m | Like a king: one square in any direction. Not a king: there can be several, and it can be captured | 2.5 |
| **Reverse pawn** | Y / y | One square diagonally forward onto an empty square. Captures one square straight ahead. Never moves backward. Promotes | 1.5 |
| **Wall** | W / w | Moves and captures horizontally (left and right, any distance). Does not move forward or backward. Pawns cannot capture it; the grasshopper cannot jump over it | 1.5 |

From the centre of the board a Pegasus attacks 21 squares, a Valkyrie 35, a Centaur 22.

### Promotion

- A pawn that reaches the last rank becomes a queen, rook, bishop or knight. The player chooses in a pop-up window.
- A grasshopper can become a rook, bishop or knight (not a queen). Chameleons and reverse pawns promote like pawns.

### En passant

Pawns and grasshoppers can capture en passant: right after an opponent's pawn moves two squares and lands next to your pawn, you can capture it as if it had moved one square. The option is available only on the very next move.

### Custom mode rules

- Each side may have **only one royal piece**: a king or a paladin. So a king and a paladin of the same colour cannot be placed together, and there cannot be two kings or two paladins.
- A game cannot start without a royal piece for each side.
- Pawns and grasshoppers cannot be placed on the first or last rank.
- A game cannot start if the opponent's king is already in check, because that position is impossible.
- Any number of pieces of either colour can be placed (except royal pieces).

### Draws

- Threefold repetition is a draw.
- If only kings and/or a single minor piece remain, and checkmate is impossible, the game is a draw.
- If only two pieces remain and both are kings or paladins, the game is a draw.
- Stalemate is a draw.
- Draws can also be agreed online (see above).

## Admin panel (website and Windows)

Only the site administrators see the **Admin** button. Ordinary players do not.

- **Menu:** ban or unban a player by nickname, and see the list of banned players.
- **During an online game:** give yourself any piece (with its name shown in the list, including the Wall), remove a piece from a square, skip a turn, switch **control mode** (you can then move any piece, including the opponent's), force the game to end as a draw or a win.

## Limitations

- Castling is not supported in the Windows and Android apps. The online server still applies castling if it was made on the website.
- The Android version has no resolution settings; language switching (Russian / English) is in its settings.

## Building from source

**Windows.** You need [MinGW-w64](https://www.mingw-w64.org/) (g++ and windres) in your PATH. In the project folder run:

```bat
build.bat
```

This produces `chess_gui.exe`.

**Android.** Open the `android/` folder in Android Studio and run the app on a device or an emulator. Minimum Android version: 7.0 (API 24).

## Files

- `okak.cpp` - all of the Windows code: engine and interface.
- `chess.ico`, `chess.rc` - application icon.
- `build.bat` - Windows build script.
- `android/` - Android app (Kotlin): engine, interface, networking.
