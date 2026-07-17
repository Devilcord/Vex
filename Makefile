CC ?= gcc
CFLAGS ?= -O2 -Wall -Wextra -std=c11
SRC = src/lexer.c src/parser.c src/value.c src/env.c src/interpreter.c src/main.c
OUT ?= vex

ifeq ($(OS),Windows_NT)
    OUT := vex.exe
endif

all: $(OUT)

$(OUT): $(SRC) src/vex.h
	$(CC) $(CFLAGS) -o $(OUT) $(SRC) -lm

clean:
	rm -f vex vex.exe

.PHONY: all clean
