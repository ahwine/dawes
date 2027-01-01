CC ?= cc
PACKAGES = gtk+-3.0 exo-2 thunarx-3 libpng libudev udisks2
CPPFLAGS += $(shell pkg-config --cflags $(PACKAGES))
CFLAGS += -O2 -Wall -Wextra -Werror
LDLIBS += $(shell pkg-config --libs $(PACKAGES)) -lm
MODULE = $(HOME)/.local/lib/thunar-diskbar/libthunar-diskbar.so

.PHONY: all check install patched-thunar
all: .build/libthunar-diskbar.so

.build:
	mkdir -p $@

.build/libthunar-diskbar.so: thunar-diskbar.c clipboard-image.h file-progress.h usb-format.h | .build
	$(CC) $(CPPFLAGS) $(CFLAGS) -shared -fPIC -o $@ thunar-diskbar.c $(LDLIBS)

.build/test-clipboard-image: test-clipboard-image.c thunar-diskbar.c clipboard-image.h file-progress.h usb-format.h | .build
	$(CC) $(CPPFLAGS) $(CFLAGS) -o $@ test-clipboard-image.c $(LDLIBS)

.build/test-usb-format: test-usb-format.c thunar-diskbar.c clipboard-image.h file-progress.h usb-format.h | .build
	$(CC) $(CPPFLAGS) $(CFLAGS) -o $@ test-usb-format.c $(LDLIBS)

check: .build/test-clipboard-image .build/test-usb-format
	.build/test-clipboard-image
	.build/test-usb-format

# Rename atomically: the running daemon may still have the old inode mapped.
install: all
	install -m 755 .build/libthunar-diskbar.so $(MODULE).new
	mv -f $(MODULE).new $(MODULE)

patched-thunar:
	./build-patched-thunar
