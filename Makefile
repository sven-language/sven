CC ?= gcc
STATIC ?= 0
BUILD_MODE := $(if $(filter 1,$(STATIC)),static,dynamic)
OS := $(shell uname -s)
ARCH := $(if $(filter arm64 aarch64,$(shell uname -m)),arm64,x86_64)
CXXLIB := -lstdc++
EXE :=
CVC5_FLAVOR := static
ifeq ($(OS),Darwin)
CVC5_OS := macOS
CXXLIB := -lc++
else ifneq (,$(findstring MINGW,$(OS)))
CVC5_OS := Win64
CVC5_FLAVOR := shared
CVC5_SHARED := 1
RUNTIME_DLLS := libcvc5.dll libc++.dll
EXE := .exe
SYSLIBS := -lpsapi -lws2_32
CFLAGS_OS := -D__USE_MINGW_ANSI_STDIO=1
else
CVC5_OS := Linux
endif
CVC5_PACKAGE := cvc5-$(CVC5_OS)-$(ARCH)-$(CVC5_FLAVOR)
LLVM_CONFIG ?= $(firstword $(shell command -v llvm-config-23 /opt/homebrew/opt/llvm/bin/llvm-config \
               /usr/local/opt/llvm/bin/llvm-config llvm-config 2>/dev/null))
CVC5_VERSION := 1.5.0
CVC5 ?= $(if $(wildcard third_party/cvc5),third_party/cvc5,/opt/cvc5)
PREFIX ?= /usr/local

CFLAGS = -std=c11 -O2 -g -Wall -Wextra -Wno-unused-parameter -Wno-switch -D_GNU_SOURCE -DCVC5_STATIC_DEFINE $(CFLAGS_OS) \
         -I$(CVC5)/include $(filter-out -std=%,$(shell $(LLVM_CONFIG) --cflags))
ifeq ($(CVC5_SHARED),1)
CVC5_LIBS = $(CVC5)/lib/libcvc5.dll.a
else
CVC5_LIBS = $(CVC5)/lib/libcvc5.a $(wildcard $(CVC5)/lib/libpicpolyxx.a) $(CVC5)/lib/libpicpoly.a \
            $(CVC5)/lib/libcadical.a $(CVC5)/lib/libmpfr.a $(CVC5)/lib/libgmpxx.a $(CVC5)/lib/libgmp.a
endif
LLVM_COMPONENTS := core support native passes
ifeq ($(STATIC),1)
LLVM_LIBS = $(shell $(LLVM_CONFIG) --link-static --ldflags --libs $(LLVM_COMPONENTS))
ifeq ($(OS),Linux)
LDFLAGS += -static
LDLIBS = $(CVC5_LIBS) $(LLVM_LIBS) $(CXXLIB) -lm -lpthread -ldl -lrt -lz -lzstd $(SYSLIBS)
else ifneq (,$(findstring MINGW,$(OS)))
LDFLAGS += -static-libgcc -static-libstdc++
CXXLIB := $(shell $(CC) -print-file-name=libstdc++.a)
LLVM_LIBS += $(shell $(LLVM_CONFIG) --link-static --system-libs)
LDLIBS = $(CVC5_LIBS) $(LLVM_LIBS) $(CXXLIB) -lm -lpthread -lz $(SYSLIBS)
else
ZSTD_PREFIX := $(shell brew --prefix zstd 2>/dev/null)
ZSTD_STATIC := $(wildcard $(ZSTD_PREFIX)/lib/libzstd.a)
ifneq ($(ZSTD_STATIC),)
ZSTD_LIB := $(ZSTD_STATIC)
else
ZSTD_LIB := -L$(ZSTD_PREFIX)/lib -lzstd
endif
LLVM_LIBS += $(ZSTD_LIB)
LDLIBS = $(CVC5_LIBS) $(LLVM_LIBS) $(CXXLIB) -lm -lpthread -lz $(SYSLIBS)
endif
else
LDLIBS = $(CVC5_LIBS) $(shell $(LLVM_CONFIG) --ldflags --libs --system-libs) \
         $(CXXLIB) -lm -lpthread -lz $(SYSLIBS)
endif

SOURCES := $(wildcard src/*.c src/verify/*.c)
OBJECTS := $(SOURCES:src/%.c=obj/%.o)

sven$(EXE): $(OBJECTS) .$(BUILD_MODE)-mode
	$(CC) $(LDFLAGS) $(OBJECTS) $(LDLIBS) -o $@
ifneq (,$(RUNTIME_DLLS))
	cp $(addprefix $(CVC5)/bin/,$(RUNTIME_DLLS)) .
endif

obj/%.o: src/%.c $(wildcard src/*.h src/verify/*.h)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

.static-mode .dynamic-mode:
	@rm -f .static-mode .dynamic-mode
	@touch $@

static:
	@$(MAKE) STATIC=1 sven$(EXE)

dynamic:
	@$(MAKE) STATIC=0 sven$(EXE)

test: sven$(EXE)
	tests/run.sh

install: sven$(EXE)
	mkdir -p $(DESTDIR)$(PREFIX)/bin $(DESTDIR)$(PREFIX)/lib/sven/std
	install -m755 sven$(EXE) $(DESTDIR)$(PREFIX)/bin/
	install -m644 lib/std/*.sven $(DESTDIR)$(PREFIX)/lib/sven/std/

cvc5:
	mkdir -p third_party
	curl -sSL -o third_party/cvc5.zip https://github.com/cvc5/cvc5/releases/download/cvc5-$(CVC5_VERSION)/$(CVC5_PACKAGE).zip
	unzip -q third_party/cvc5.zip -d third_party
	mv third_party/$(CVC5_PACKAGE) third_party/cvc5
	rm third_party/cvc5.zip

clean:
	rm -rf obj sven sven.exe $(RUNTIME_DLLS) .static-mode .dynamic-mode

.PHONY: test install cvc5 clean static dynamic
