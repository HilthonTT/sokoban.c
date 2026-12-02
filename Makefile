TARGET   := sokobani
BUILD    ?= debug
CC       ?= cc
PREFIX   ?= /usr/local
WERROR   ?= 0
CAPTURE  ?= 0

# Windows builds use MinGW-w64, natively (MSYS2) or as a cross compiler,
# e.g. make CC=x86_64-w64-mingw32-gcc.
ifneq ($(findstring mingw,$(shell $(CC) -dumpmachine 2>/dev/null)),)
  WINDOWS := 1
  EXE     := .exe
endif

SRC_DIR   := src
TEST_DIR  := tests
FRONT_DIR := $(SRC_DIR)/frontend
BUILD_DIR := build/$(BUILD)$(if $(filter 1,$(CAPTURE)),-capture)$(if $(WINDOWS),-windows)

# Everything under src/ except main.c and src/frontend/ is plain C without
# raylib and is linked into the tests.
SRCS       := $(shell find $(SRC_DIR) -name '*.c')
FRONT_SRCS := $(SRC_DIR)/main.c $(wildcard $(FRONT_DIR)/*.c)
ifeq ($(CAPTURE),1)
  FRONT_SRCS += tools/capture.c
endif
ALL_SRCS   := $(sort $(SRCS) $(FRONT_SRCS))
OBJS       := $(ALL_SRCS:%.c=$(BUILD_DIR)/%.o)
FRONT_OBJS := $(FRONT_SRCS:%.c=$(BUILD_DIR)/%.o)
LIB_OBJS   := $(filter-out $(FRONT_OBJS),$(OBJS))
TEST_SRCS := $(wildcard $(TEST_DIR)/*.c)
TEST_OBJS := $(TEST_SRCS:%.c=$(BUILD_DIR)/%.o)
TEST_BINS := $(TEST_OBJS:.o=$(EXE))
DEPS      := $(OBJS:.o=.d) $(TEST_OBJS:.o=.d)
BIN       := $(BUILD_DIR)/$(TARGET)$(EXE)

WARNINGS := -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wsign-conversion \
            -Wstrict-prototypes -Wmissing-prototypes -Wold-style-definition \
            -Wformat=2 -Wundef -Wcast-align -Wwrite-strings -Wpointer-arith \
            -Wnull-dereference -Wdouble-promotion

CPPFLAGS += -I$(SRC_DIR) -MMD -MP
CFLAGS   += -std=c11 $(WARNINGS)
LDFLAGS  +=
LDLIBS   +=

# The solver runs on a background thread.
ifndef WINDOWS
  LDLIBS += -pthread
endif

ifeq ($(BUILD),debug)
  CFLAGS += -O0 -g3
else ifeq ($(BUILD),release)
  CPPFLAGS += -DNDEBUG
  CFLAGS   += -O2
else ifeq ($(BUILD),sanitize)
  CFLAGS  += -O1 -g3 -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all
  LDFLAGS += -fsanitize=address,undefined
else
  $(error Unknown BUILD '$(BUILD)', expected debug, release or sanitize)
endif

RAYLIB_VERSION := 5.5
RAYLIB_DIR     := build/deps/raylib-$(RAYLIB_VERSION)$(if $(WINDOWS),-windows)
RAYLIB_URL     := https://github.com/raysan5/raylib/archive/refs/tags/$(RAYLIB_VERSION).tar.gz
UNAME_S        := $(shell uname -s)

ifeq ($(if $(WINDOWS),,$(shell pkg-config --exists raylib 2>/dev/null && echo yes)),yes)
  RAYLIB_CFLAGS := $(shell pkg-config --cflags raylib)
  RAYLIB_LIBS   := $(shell pkg-config --libs raylib)
  RAYLIB_DEP    :=
  RAYLIB_HEADER :=
else
  RAYLIB_CFLAGS := -isystem $(RAYLIB_DIR)/src
  RAYLIB_DEP    := $(RAYLIB_DIR)/src/libraylib.a
  RAYLIB_HEADER := $(RAYLIB_DIR)/src/raylib.h
  ifdef WINDOWS
    RAYLIB_LIBS := $(RAYLIB_DEP) -lopengl32 -lgdi32 -lwinmm
  else ifeq ($(UNAME_S),Darwin)
    RAYLIB_LIBS := $(RAYLIB_DEP) -framework CoreVideo -framework IOKit \
                   -framework Cocoa -framework GLUT -framework OpenGL
  else
    RAYLIB_LIBS := $(RAYLIB_DEP) -lGL -lm -lpthread -ldl -lrt -lX11
  endif
endif

# Link the MinGW runtime statically so the .exe needs no extra DLLs, and
# make release builds GUI programs that open without a console window.
ifdef WINDOWS
  LDFLAGS += -static
  ifeq ($(BUILD),release)
    LDFLAGS += -mwindows
  endif
endif

ifeq ($(WERROR),1)
  CFLAGS += -Werror
endif

FORMAT_FILES := $(shell find $(SRC_DIR) $(TEST_DIR) tools -name '*.[ch]' 2>/dev/null)

.PHONY: all run test fuzz media social-preview site format format-check tidy install uninstall clean help raylib

all: $(BIN)

$(BIN): $(OBJS) $(RAYLIB_DEP)
	$(CC) $(LDFLAGS) $(OBJS) $(RAYLIB_LIBS) $(LDLIBS) -o $@

GEN_DIR       := $(BUILD_DIR)/gen
ASSETS        := $(sort $(wildcard assets/fonts/*.ttf assets/sprites/*.png \
                   assets/ui/*.png assets/sounds/*.ogg))
EMBED_HEADERS := $(GEN_DIR)/assets_data.h

# Writes every asset as a C byte array named ASSET_<FILE_NAME>, so
# assets/ui/star.png becomes ASSET_STAR_PNG.
$(GEN_DIR)/assets_data.h: $(ASSETS)
	@mkdir -p $(@D)
	@for f in $(ASSETS); do \
	  name=$$(basename "$$f" | tr 'a-z' 'A-Z' | tr -c 'A-Z0-9\n' '_'); \
	  echo "static const unsigned char ASSET_$$name[] = {"; \
	  od -An -v -tx1 "$$f" | sed -e 's/\([0-9a-f][0-9a-f]\)/0x\1,/g'; \
	  echo '};'; \
	done > $@

$(FRONT_OBJS): CPPFLAGS += -I$(FRONT_DIR) $(RAYLIB_CFLAGS) -I$(GEN_DIR)
$(FRONT_OBJS): $(EMBED_HEADERS) | $(RAYLIB_HEADER)

ifeq ($(CAPTURE),1)
  $(FRONT_OBJS): CPPFLAGS += -DSOKOBANI_CAPTURE -Itools -isystem $(RAYLIB_DIR)/src/external
endif

raylib: $(RAYLIB_DEP)

$(RAYLIB_DIR)/src/raylib.h:
	@mkdir -p $(RAYLIB_DIR)
	curl -fsSL $(RAYLIB_URL) | tar xz -C $(RAYLIB_DIR) --strip-components=1
	@touch $@

$(RAYLIB_DIR)/src/libraylib.a: | $(RAYLIB_DIR)/src/raylib.h
	$(MAKE) -C $(RAYLIB_DIR)/src MAKEFLAGS= CC=$(CC) PLATFORM=PLATFORM_DESKTOP \
		RAYLIB_BUILD_MODE=RELEASE \
		$(if $(WINDOWS),OS=Windows_NT PLATFORM_SHELL=sh AR=$(patsubst %gcc,%ar,$(patsubst %gcc.exe,%ar.exe,$(CC))))

$(BUILD_DIR)/%.o: %.c
	@mkdir -p $(@D)
	$(CC) $(CPPFLAGS) $(CFLAGS) -c $< -o $@

$(TEST_BINS): %$(EXE): %.o $(LIB_OBJS)
	$(CC) $(LDFLAGS) $^ $(LDLIBS) -o $@

run: $(BIN)
	./$(BIN)

test: $(TEST_BINS)
	@set -e; for t in $(TEST_BINS); do echo "==> $$t"; ./$$t; done

# Fuzz tests: each harness in tests/fuzz feeds random input to a parser
# (levels, level files, saved progress and settings) under ASan and UBSan.
# Needs clang. New interesting inputs collect in build/fuzz/corpus, and any
# crashing input is saved in build/fuzz.
FUZZ_CC    ?= clang
FUZZ_TIME  ?= 60
FUZZ_DIR   := build/fuzz
FUZZ_SRCS  := $(wildcard $(TEST_DIR)/fuzz/fuzz_*.c)
FUZZ_BINS  := $(FUZZ_SRCS:$(TEST_DIR)/fuzz/%.c=$(FUZZ_DIR)/%)
LIB_SRCS   := $(filter-out $(FRONT_SRCS),$(SRCS))
FUZZ_FLAGS := -std=c11 -g -O1 -fsanitize=fuzzer,address,undefined \
              -fno-sanitize-recover=all -I$(SRC_DIR)

$(FUZZ_DIR)/%: $(TEST_DIR)/fuzz/%.c $(TEST_DIR)/fuzz/fuzz_common.h $(LIB_SRCS) \
               $(wildcard $(SRC_DIR)/*.h)
	@mkdir -p $(@D)
	$(FUZZ_CC) $(FUZZ_FLAGS) $< $(LIB_SRCS) -pthread -o $@

fuzz: $(FUZZ_BINS)
	@set -e; for f in $(FUZZ_BINS); do \
	  name=$$(basename $$f); \
	  mkdir -p $(FUZZ_DIR)/corpus/$$name; \
	  echo "==> $$name"; \
	  (cd $(FUZZ_DIR) && ./$$name -max_total_time=$(FUZZ_TIME) -max_len=8192 \
	    -print_final_stats=1 -artifact_prefix=$(CURDIR)/$(FUZZ_DIR)/$$name- \
	    corpus/$$name $(CURDIR)/$(TEST_DIR)/fuzz/seeds/$$name); \
	done

# Re-records the README screenshots and GIFs into docs/ by driving a capture
# build of the game with scripts. Needs a display.
MEDIA_DIR := build/media

media:
	$(MAKE) CAPTURE=1 BUILD=release
	@mkdir -p $(MEDIA_DIR)
	python3 tools/media/make_scripts.py $(MEDIA_DIR) docs
	@for s in screenshots auto_move solver; do \
	  ./build/release-capture/$(TARGET) --capture $(MEDIA_DIR)/$$s.txt || exit 1; \
	done

# Renders the GitHub social preview into docs/. Needs a display.
social-preview: | $(RAYLIB_HEADER)
	@mkdir -p build
	$(CC) -std=c11 -O2 tools/social_preview.c $(RAYLIB_CFLAGS) $(RAYLIB_LIBS) -o build/social_preview
	./build/social_preview docs/social_preview.png docs/favicon.png

# Assembles the GitHub Pages site into build/site from site/, the game's
# fonts, sprites and UI textures, and the media in docs/.
SITE_DIR := build/site

site:
	rm -rf $(SITE_DIR)
	mkdir -p $(SITE_DIR)/assets $(SITE_DIR)/media
	cp -r site/. $(SITE_DIR)/
	cp -r assets/fonts assets/ui assets/sprites $(SITE_DIR)/assets/
	cp docs/*.png docs/*.gif $(SITE_DIR)/media/

format:
	clang-format -i $(FORMAT_FILES)

format-check:
	clang-format --dry-run --Werror $(FORMAT_FILES)

tidy: $(EMBED_HEADERS) | $(RAYLIB_HEADER)
	clang-tidy $(SRCS) $(TEST_SRCS) -- $(filter-out -MMD -MP,$(CPPFLAGS)) -I$(FRONT_DIR) $(RAYLIB_CFLAGS) -I$(GEN_DIR) -std=c11

install: $(BIN)
	install -d $(DESTDIR)$(PREFIX)/bin
	install -m 755 $(BIN) $(DESTDIR)$(PREFIX)/bin/$(TARGET)

uninstall:
	rm -f $(DESTDIR)$(PREFIX)/bin/$(TARGET)

clean:
	rm -rf build

help:
	@echo "Targets: all run test fuzz media social-preview site raylib format format-check tidy install uninstall clean"
	@echo "Variables: BUILD=debug|release|sanitize CC=<compiler> WERROR=1 PREFIX=<path> CAPTURE=1 FUZZ_TIME=<seconds>"

-include $(DEPS)
