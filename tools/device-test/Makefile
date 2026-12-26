# Cross-compilation Makefile for aarch64 device tests
# Usage: make -f tools/device-test/Makefile
# Requires: aarch64-linux-gnu-gcc, device libs in /tmp/opencode/device-lib

DEVICE_LIB ?= /tmp/opencode/device-lib
CC = aarch64-linux-gnu-gcc
CFLAGS = -O2 -Wall -I/usr/include -I$(DEVICE_LIB)/include
LDFLAGS = -L$(DEVICE_LIB) -Wl,-rpath-link,$(DEVICE_LIB)
LDLIBS = -lSDL2 -lGLESv2 -lEGL -lm -lpthread -ldl

TARGETS = sdl-gles-test shader-bench

all: $(TARGETS)

sdl-gles-test: sdl-gles-test.c
	$(CC) $(CFLAGS) -o $@ $< $(LDFLAGS) $(LDLIBS)

shader-bench: shader-bench.c
	$(CC) $(CFLAGS) -o $@ $< $(LDFLAGS) $(LDLIBS)

clean:
	rm -f $(TARGETS)

.PHONY: all clean
