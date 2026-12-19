CC ?= gcc
CFLAGS ?= -O2 -fPIC -shared -Wall $(shell pkg-config --cflags gtk4 pango)
LDFLAGS ?= $(shell pkg-config --libs gtk4 pango) -ldl
LIBDIR ?= $(HOME)/.local/lib/zunder-block-cursor

all: libzunder-block-cursor.so

libzunder-block-cursor.so: zunder-block-cursor.c
	$(CC) $(CFLAGS) -o $@ $< $(LDFLAGS)

install: all
	install -d "$(LIBDIR)"
	install -m 755 libzunder-block-cursor.so "$(LIBDIR)/libzunder-block-cursor.so"

clean:
	rm -f libzunder-block-cursor.so

.PHONY: all install clean
