CC = cc
CFLAGS = -O2 -Wall -Wextra -pedantic -std=c99

all: stage3b1.exe

stage3b1.exe: stage3b1.c stage3b1.h
	$(CC) $(CFLAGS) stage3b1.c -o $@

amiga:
	vc +aos68k -c99 -O2 -cpu=68000 -DAMIGA stage3b1.c -o stage3b1

clean:
	-del /q stage3b1.exe stage3b1 2>nul

.PHONY: all amiga clean
