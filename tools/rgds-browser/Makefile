CC ?= cc
PKG_CONFIG ?= pkg-config
PACKAGES = wpe-webkit-2.0 sdl2 SDL2_ttf
CFLAGS ?= -O2 -g
.PHONY: all test clean
all: rgds-browser
rgds-browser: browser.c display.c viewport.c adblock.c display.h viewport.h adblock.h
	$(CC) -std=c11 $(CFLAGS) -Wall -Wextra $(shell $(PKG_CONFIG) --cflags $(PACKAGES)) browser.c display.c viewport.c adblock.c -o $@ $(shell $(PKG_CONFIG) --libs $(PACKAGES))
test:
	$(CC) -std=c11 $(CFLAGS) -Wall -Wextra -Werror viewport.c test_viewport.c -o test-viewport
	./test-viewport
clean:
	rm -f rgds-browser test-viewport
