CC ?= gcc
CFLAGS ?= -O2 -Wall -Wextra
PREFIX ?= $(HOME)/.local/bin

TARGETS = control-center display-osd emoji-picker hypr-modal-mgr media-player notification-center power-menu waypaper-toggle zunder

all: $(TARGETS)

%: %.c
	$(CC) $(CFLAGS) -o $@ $<

install: all
	install -d "$(PREFIX)"
	for bin in $(TARGETS); do install -m 755 "$$bin" "$(PREFIX)/$$bin"; done
	ln -sf hypr-modal-mgr "$(PREFIX)/modal-close-all"
	ln -sf hypr-modal-mgr "$(PREFIX)/super-action"

clean:
	rm -f $(TARGETS)

.PHONY: all install clean
