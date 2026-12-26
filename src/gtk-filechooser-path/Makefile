CC ?= cc
PACKAGES = gtk+-3.0
CPPFLAGS += $(shell pkg-config --cflags $(PACKAGES))
CFLAGS += -O2 -Wall -Wextra -Werror
LDLIBS += $(shell pkg-config --libs $(PACKAGES))
MOD_DIR = $(HOME)/.local/lib/gtk-3.0/modules
VER_DIR = $(HOME)/.local/lib/gtk-3.0/3.0.0/modules

.PHONY: all install clean
all: .build/libgtk-filechooser-path.so

.build:
	mkdir -p $@

.build/libgtk-filechooser-path.so: gtk-filechooser-path.c | .build
	$(CC) $(CPPFLAGS) $(CFLAGS) -shared -fPIC -o $@ $< $(LDLIBS)

install: all
	install -d "$(MOD_DIR)" "$(VER_DIR)"
	install -m 755 .build/libgtk-filechooser-path.so "$(MOD_DIR)/libgtk-filechooser-path.so.new"
	mv -f "$(MOD_DIR)/libgtk-filechooser-path.so.new" "$(MOD_DIR)/libgtk-filechooser-path.so"
	ln -sf ../../modules/libgtk-filechooser-path.so "$(VER_DIR)/libgtk-filechooser-path.so"

clean:
	rm -rf .build
