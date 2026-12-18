SHELL := /bin/bash
.DEFAULT_GOAL := all
.DELETE_ON_ERROR:
CC = gcc
CFLAGS ?= -Os
PREFIX ?= $(HOME)/.local
DESTDIR ?=
BINDIR := $(DESTDIR)$(PREFIX)/bin
LIBDIR := $(DESTDIR)$(PREFIX)/lib/sgcc
SRC ?= demo.sp
OUT ?= $(basename $(SRC))
OPT ?= -Os
COMMON := -ffunction-sections -fdata-sections
RUNTIME := rt.o audit.o hosted.o hosted-audit.o headless.o window.o
TOOLS := sparks1 sgcc
SUPPORT := sparks.specs tiny.ld $(RUNTIME)

.PHONY: all core test check verify fork run build asm object ir drive headless clean install help
all: core window.o
core: $(TOOLS) $(filter-out window.o,$(SUPPORT))
	@chmod +x sgcc

sparks1: sparks1.c rows.h parser.h gfx.h native.h types11.h lis.c lis.h
	$(CC) $(CPPFLAGS) $(CFLAGS) $(COMMON) sparks1.c lis.c $(LDFLAGS) -Wl,--gc-sections -lgccjit -o $@

audit.o hosted-audit.o: RTFLAGS += -DAUDIT
hosted.o hosted-audit.o: RTFLAGS += -DHOSTED
rt.o audit.o hosted.o hosted-audit.o: runtime.c faults.h
	$(CC) $(CPPFLAGS) $(CFLAGS) $(COMMON) -ffreestanding -fno-stack-protector -fno-pie $(RTFLAGS) -c $< -o $@
window.o: GFXFLAGS += -DSP_USE_SGR
headless.o window.o: graphics.c
	$(CC) $(CPPFLAGS) $(CFLAGS) $(COMMON) -fopenmp $(GFXFLAGS) -c $< -o $@

test check: all
	bash fault-test.sh
	bash types-test.sh
	bash systems-test.sh
	bash test.sh
	bash verify.sh
verify: all
	bash verify.sh
fork: all
	bash build-fork.sh
build: all
	./sgcc $(OPT) "$(SRC)" -o "$(OUT)"
run: all
	./sgcc run $(OPT) "$(SRC)" -o "$(OUT)"
object: core
	./sgcc -c $(OPT) "$(SRC)" -o "$(OUT).o"
asm: core
	./sgcc -S $(OPT) "$(SRC)" -o "$(OUT).s"
ir: core
	./sgcc --ir $(OPT) "$(SRC)" -o "$(OUT).ir"
drive: all
	./sgcc run drive.sp
headless: core
	./sgcc --headless run drive.sp -o drive-headless
install: all
	@if [[ -e "$(BINDIR)/sgcc" || -L "$(BINDIR)/sgcc" ]] && [[ "$$(readlink "$(BINDIR)/sgcc")" != ../lib/sgcc/sgcc ]]; then echo "Existing sgcc in $(BINDIR) left untouched. Choose another PREFIX." >&2; exit 1; fi
	install -d "$(LIBDIR)" "$(BINDIR)"
	install -m755 $(TOOLS) "$(LIBDIR)/"
	install -m644 $(SUPPORT) "$(LIBDIR)/"
	@if [[ -x sgcc-gcc ]]; then install -m755 sgcc-gcc "$(LIBDIR)/"; fi
	ln -sfnT ../lib/sgcc/sgcc "$(BINDIR)/sgcc"
clean:
	rm -f sparks1 classic-main.o spc $(RUNTIME)
help:
	@echo 'make | core | test | verify | fork | install | clean | drive | headless'
	@echo 'make run SRC=hello.sp OPT=-O2   (also build, asm, object, ir)'

# Link the repository's existing SPC with a new entry point.
CLASSIC ?= ../compiler/spc.c
CLASSIC_EXTRA ?= $(wildcard $(dir $(CLASSIC))lis.c)
CLASSIC_LIBS ?= -lm
classic-main.o: $(CLASSIC) $(wildcard $(dir $(CLASSIC))*.h)
	$(CC) $(CPPFLAGS) $(CFLAGS) -Dmain=spc_classic_main -c $(CLASSIC) -o $@
spc: spc-driver.c classic-main.o $(CLASSIC_EXTRA) | all
	$(CC) $(CPPFLAGS) $(CFLAGS) spc-driver.c classic-main.o $(CLASSIC_EXTRA) $(LDFLAGS) $(CLASSIC_LIBS) -o $@
.PHONY: test-spc
test-spc: spc
	@set -eu; tmp=$$(mktemp -d); trap 'rm -rf "$$tmp"' EXIT; \
	./spc --help > "$$tmp/help" 2>&1; grep -q -- '--native' "$$tmp/help"; \
	./spc hello.sp -o "$$tmp/classic"; "$$tmp/classic" | grep -Fx "Hello from Sparks!"; \
	./spc --native run hello.sp -o "$$tmp/greeting" | grep -Fx 'Hello from Sparks!'; \
	./spc --native --headless rows.sp -o "$$tmp/rows"; \
	OMP_NUM_THREADS=1 SP_FRAMES=1 SP_SNAPSHOT="$$tmp/one.ppm" "$$tmp/rows" | grep -Fx 8256; \
	OMP_NUM_THREADS=8 SP_FRAMES=1 SP_SNAPSHOT="$$tmp/eight.ppm" "$$tmp/rows" | grep -Fx 8256; \
	cmp "$$tmp/one.ppm" "$$tmp/eight.ppm"; echo 'PASS dual driver and parallel graphics'

.PHONY: test-tiny
test-tiny: spc
	@set -eu; tmp=$$(mktemp -d); trap 'rm -rf "$$tmp"' EXIT; \
	for casefile in hello demo memory types; do \
	  ./spc --native "$$casefile.sp" -o "$$tmp/base"; \
	  ./spc --native --tiny "$$casefile.sp" -o "$$tmp/small"; \
	  "$$tmp/base" > "$$tmp/a"; "$$tmp/small" > "$$tmp/b"; cmp "$$tmp/a" "$$tmp/b"; \
	  before=$$(wc -c < "$$tmp/base"); after=$$(wc -c < "$$tmp/small"); \
	  test "$$after" -lt "$$before"; echo "$$casefile $$before -> $$after bytes"; \
	  LC_ALL=C readelf -h "$$tmp/small" | grep -Eq 'Number of section headers: +0$$'; \
	  LC_ALL=C readelf -Wl "$$tmp/small" | grep -Eq 'GNU_STACK .* RW +0x'; \
	done; \
	if ./spc --native --tiny -c hello.sp -o "$$tmp/invalid"; then exit 1; fi; \
	if ./spc --native --tiny --headless rows.sp -o "$$tmp/invalid"; then exit 1; fi; \
	test ! -e "$$tmp/invalid"; echo 'PASS tiny console builds'
