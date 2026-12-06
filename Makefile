CC ?= cc
CFLAGS ?= -std=c11 -Wall -Wextra -Wpedantic -Werror
CPPFLAGS ?= -D_POSIX_C_SOURCE=200809L
LDFLAGS ?=
LDLIBS ?=

TARGET := vsh
DEBUG_TARGET := vsh-debug
RELEASE_TARGET := vsh-release

.PHONY: all debug release test clean

all: $(TARGET)

$(TARGET): vsh.c
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $< $(LDLIBS)

debug: $(DEBUG_TARGET)

$(DEBUG_TARGET): vsh.c
	$(CC) $(CPPFLAGS) -std=c11 -Wall -Wextra -Wpedantic -Werror -O0 -g3 $(LDFLAGS) -o $@ $< $(LDLIBS)

release: $(RELEASE_TARGET)

$(RELEASE_TARGET): vsh.c
	$(CC) $(CPPFLAGS) -std=c11 -Wall -Wextra -Wpedantic -Werror -O2 -DNDEBUG $(LDFLAGS) -o $@ $< $(LDLIBS)

test: $(TARGET) tests/test.sh
	tests/test.sh ./$(TARGET)

clean:
	rm -f $(TARGET) $(DEBUG_TARGET) $(RELEASE_TARGET)
