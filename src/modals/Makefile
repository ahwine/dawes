CC ?= gcc
CFLAGS ?= -O2 -Wall -Wextra
PREFIX ?= $(HOME)/.local/bin

TARGETS = control-center display-osd emoji-picker hypr-modal-mgr media-player notification-center power-menu screen-recorder waypaper-toggle zunder
EXTRA_TARGETS = hypr-gamma-daemon

all: $(TARGETS) $(EXTRA_TARGETS)

wlr-gamma-control-unstable-v1-client-protocol.h: wlr-gamma-control-unstable-v1.xml
	wayland-scanner client-header $< $@

wlr-gamma-control-unstable-v1-protocol.c: wlr-gamma-control-unstable-v1.xml
	wayland-scanner private-code $< $@

hypr-gamma-daemon: hypr-gamma-daemon.c wlr-gamma-control-unstable-v1-client-protocol.h wlr-gamma-control-unstable-v1-protocol.c
	$(CC) $(CFLAGS) -I. -o $@ hypr-gamma-daemon.c wlr-gamma-control-unstable-v1-protocol.c -lwayland-client -lm

%: %.c
	$(CC) $(CFLAGS) -o $@ $<

install: all
	install -d "$(PREFIX)"
	for bin in $(TARGETS) $(EXTRA_TARGETS); do install -m 755 "$$bin" "$(PREFIX)/$$bin"; done
	ln -sf hypr-modal-mgr "$(PREFIX)/modal-close-all"
	ln -sf hypr-modal-mgr "$(PREFIX)/super-action"

clean:
	rm -f $(TARGETS) $(EXTRA_TARGETS) wlr-gamma-control-unstable-v1-client-protocol.h wlr-gamma-control-unstable-v1-protocol.c

.PHONY: all install clean
