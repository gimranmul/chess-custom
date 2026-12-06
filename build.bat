@echo off
rem Build chess_gui.exe (needs MinGW-w64 with g++ and windres in PATH)
windres chess.rc -O coff -o chess_res.o || goto :error
g++ -std=c++17 -O2 -static -mwindows okak.cpp chess_res.o -o chess_gui.exe -lgdi32 -luser32 -lgdiplus -lwinhttp || goto :error
echo Done: chess_gui.exe
goto :eof
:error
echo Build failed
exit /b 1

