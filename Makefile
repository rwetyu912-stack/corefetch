CC      = musl-gcc
CFLAGS  = -Os -Wall -Wextra -std=c99 \
          -ffunction-sections -fdata-sections \
          -fno-asynchronous-unwind-tables -fno-unwind-tables
LDFLAGS = -static -s -Wl,--gc-sections
PREFIX  = /usr/local

all: corefetch

corefetch: main.c
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ $<

install: all
	install -Dm755 corefetch $(DESTDIR)$(PREFIX)/bin/corefetch

clean:
	rm -f corefetch

.PHONY: all install clean
