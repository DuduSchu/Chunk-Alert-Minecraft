#!/bin/sh
# Gera o ChunkAlert.exe no Linux com o MinGW-w64 (sem DLLs extras)
set -e
x86_64-w64-mingw32-windres ChunkAlert.rc -O coff -o icone.o
x86_64-w64-mingw32-g++ -std=c++17 -O2 -Wall -Wextra -D_WIN32_WINNT=0x0A00 -municode -mwindows -static -s \
	ChunkAlert.cpp icone.o -o ChunkAlert.exe -lgdiplus -lshell32 -lole32 -luuid -ladvapi32 -ldwmapi
rm icone.o
