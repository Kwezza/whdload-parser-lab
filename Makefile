# Portable core builds. Windows recipes use cmd; Python only creates directories
# and runs validation. Compiler and linker work stays in the selected toolchain.
SHELL := cmd.exe
.SHELLFLAGS := /C
.DEFAULT_GOAL := all
TARGET ?= host
MEMDEBUG ?= 0
MEMPROFILE ?= 0
PYTHON ?= python
HOST_CC ?= gcc
AMIGA_CC ?= vc

ifneq ($(filter $(MEMDEBUG),0 1),$(MEMDEBUG))
$(error MEMDEBUG must be 0 or 1)
endif
ifneq ($(filter $(MEMPROFILE),0 1),$(MEMPROFILE))
$(error MEMPROFILE must be 0 or 1)
endif
ifeq ($(MEMDEBUG)$(MEMPROFILE),11)
$(error MEMDEBUG and MEMPROFILE are mutually exclusive)
endif
MODE := release
ifeq ($(MEMDEBUG),1)
MODE := debug
endif
ifeq ($(MEMPROFILE),1)
MODE := profile
endif
BUILD := build/$(TARGET)/$(MODE)
DEFINES := -DWHDF_MEMDEBUG=$(MEMDEBUG) -DWHDF_MEMPROFILE=$(MEMPROFILE)
# Isolate experimental binary and object identities from ordinary builds.
ifdef SEARCH_TRIAL
BUILD := $(BUILD)/trial$(SEARCH_TRIAL)
DEFINES += -DWHDF_SEARCH_TRIAL=$(SEARCH_TRIAL)
endif
ifeq ($(TARGET),host)
CC := $(HOST_CC)
CFLAGS := -std=c99 -O2 -Wall -Wextra -Werror -pedantic -Iinclude $(DEFINES) -DWHDF_PLATFORM_AMIGA=0
EXT := .exe
LDFLAGS :=
else ifeq ($(TARGET),amiga)
CC := $(AMIGA_CC)
CFLAGS := +aos68k -c99 -cpu=68000 -O2 -Iinclude $(DEFINES) -DWHDF_PLATFORM_AMIGA=1
EXT :=
LDFLAGS := +aos68k -cpu=68000 -lamiga -lauto
else
$(error TARGET must be host or amiga)
endif

MEMORY := $(BUILD)/src/core/memory.o
CORE := $(MEMORY) $(BUILD)/src/core/log.o $(BUILD)/src/core/job.o
PARSER := $(MEMORY) $(BUILD)/src/parser/csv.o $(BUILD)/src/parser/definitions.o $(BUILD)/src/parser/filename.o $(BUILD)/src/parser/audit.o $(BUILD)/src/parser/dat.o
CATALOGUE := $(MEMORY) $(BUILD)/src/catalogue/io.o $(BUILD)/src/catalogue/format.o $(BUILD)/src/catalogue/reader.o
CATALOGUE_READER_V2 := $(MEMORY) $(BUILD)/src/catalogue/io.o $(BUILD)/src/catalogue/format.o $(BUILD)/src/catalogue/reader_v2.o
SEARCH := $(CATALOGUE) $(BUILD)/src/catalogue/search.o
ifeq ($(SEARCH_TRIAL),3)
ifneq ($(TARGET),amiga)
$(error SEARCH_TRIAL=3 requires TARGET=amiga)
endif
MATCH_OBJECT := $(BUILD)/src/catalogue/contains68k.o
$(MATCH_OBJECT): src/catalogue/contains68k.asm
	$(PYTHON) -c "from pathlib import Path; Path('$(@D)').mkdir(parents=True, exist_ok=True)"
	vasmm68k_mot -m68000 -Fhunk -o $@ $<
endif
SEARCH_V2 := $(CATALOGUE_READER_V2) $(BUILD)/src/catalogue/search_v2.o $(MATCH_OBJECT)
SEARCH_V2_TEST_ENGINE := $(MEMORY) $(BUILD)/src/catalogue/io.o $(BUILD)/src/catalogue/format.o $(BUILD)/src/catalogue/reader.o $(BUILD)/src/catalogue/reader_v2.o $(BUILD)/src/catalogue/search.o $(BUILD)/src/catalogue/search_v2.o $(MATCH_OBJECT)
CATALOGUE_BUILDER := $(CORE) $(BUILD)/src/catalogue/io.o $(BUILD)/src/catalogue/format.o $(BUILD)/src/catalogue/reader.o $(BUILD)/src/catalogue/builder.o $(BUILD)/src/catalogue/v2_verify.o $(BUILD)/src/parser/csv.o $(BUILD)/src/parser/definitions.o $(BUILD)/src/parser/filename.o $(BUILD)/src/parser/dat.o
PARSER_AUDIT := $(BUILD)/parser_audit$(EXT)
PARSER_TEST := $(BUILD)/parser_test$(EXT)
CLIENT := $(BUILD)/src/platform/cli_break.o
APP := $(BUILD)/catalogue$(EXT)
TEST := $(BUILD)/memory_test$(EXT)
JOB_TEST := $(BUILD)/job_test$(EXT)
BENCH := $(BUILD)/memory_bench$(EXT)
DIRECT := $(BUILD)/memory_direct$(EXT)
CATALOGUE_BUILD := $(BUILD)/catalogue_build$(EXT)
CATALOGUE_BUILD_V2 := $(BUILD)/catalogue_build_v2$(EXT)
CATALOGUE_TEST := $(BUILD)/catalogue_test$(EXT)
CATALOGUE_READ := $(BUILD)/catalogue_read$(EXT)
CATALOGUE_READ_V2 := $(BUILD)/catalogue_read_v2$(EXT)
CATALOGUE_V2_TEST := $(BUILD)/catalogue_v2_test$(EXT)
CATALOGUE_V2_READER_TEST := $(BUILD)/catalogue_v2_reader_test$(EXT)
CATALOGUE_V2_BENCH := $(BUILD)/catalogue_v2_bench$(EXT)
CATALOGUE_COMPARE_BENCH := $(BUILD)/catalogue_compare_bench$(EXT)
CATALOGUE_OPEN_PHASE_BENCH := $(BUILD)/catalogue_open_phase_bench$(EXT)
CATOLOGUE_OPEN_DIAG_V1 := $(BUILD)/src/catalogue/reader_open_diag.o
CATOLOGUE_OPEN_DIAG_V2 := $(BUILD)/src/catalogue/reader_v2_open_diag.o
CATALOGUE_SEARCH := $(BUILD)/catalogue_search$(EXT)
CATALOGUE_SEARCH_V2 := $(BUILD)/catalogue_search_v2$(EXT)
CATALOGUE_BROWSE := $(BUILD)/catalogue_browse$(EXT)
SEARCH_TEST := $(BUILD)/search_test$(EXT)
SEARCH_V2_TEST := $(BUILD)/search_v2_test$(EXT)
ALIAS_TEST := $(BUILD)/alias_preparation_test$(EXT)
SEARCH_BENCH := $(BUILD)/search_bench$(EXT)
SEARCH_COMPARE_BENCH := $(BUILD)/search_compare_bench$(EXT)

.PHONY: all test amiga-test benchmark verify regression source-check parser-test parser-audit catalogue-test catalogue-v2-test catalogue-v2-reader-test catalogue-v2-benchmark catalogue-compare-benchmark catalogue-open-phase-benchmark amiga-catalogue-open-phase-benchmark amiga-catalogue-v2 amiga-catalogue-v2-reader amiga-search-v2 search-test search-v2-test browse-test search-benchmark search-compare-benchmark search-benchmark-tools-test amiga-search-compare-benchmark alias-test
all: $(APP)

help:
	@echo catalogue v2: make TARGET=host catalogue-v2-test
	@echo catalogue v2 reader: make TARGET=host catalogue-v2-reader-test
	@echo catalogue v2 resident benchmark: make TARGET=host catalogue-v2-benchmark
	@echo catalogue v1/v2 comparator: make TARGET=host catalogue-compare-benchmark
	@echo catalogue v1/v2 open phases: make TARGET=host catalogue-open-phase-benchmark
	@echo catalogue v2 search: make TARGET=host search-v2-test
	@echo paired v1/v2 search benchmark: make TARGET=host search-compare-benchmark
	@echo resident browser: make TARGET=host browse-test
	@echo 68000 writer: make TARGET=amiga amiga-catalogue-v2
	@echo 68000 reader: make TARGET=amiga amiga-catalogue-v2-reader
	@echo 68000 search: make TARGET=amiga amiga-search-v2
	@echo 68000 paired search benchmark: make TARGET=amiga amiga-search-compare-benchmark

$(BUILD)/%.o: %.c $(wildcard include/*.h) $(wildcard src/parser/internal.h) Makefile
	@$(PYTHON) -c "from pathlib import Path; Path('$(@D)').mkdir(parents=True, exist_ok=True)"
	$(CC) $(CFLAGS) -c $< -o $@

$(CATOLOGUE_OPEN_DIAG_V1): src/catalogue/reader.c $(wildcard include/*.h) Makefile
	@$(PYTHON) -c "from pathlib import Path; Path('$(@D)').mkdir(parents=True, exist_ok=True)"
	$(CC) $(CFLAGS) -DWHDF_CATALOGUE_OPEN_DIAG=1 -c $< -o $@

$(CATOLOGUE_OPEN_DIAG_V2): src/catalogue/reader_v2.c $(wildcard include/*.h) Makefile
	@$(PYTHON) -c "from pathlib import Path; Path('$(@D)').mkdir(parents=True, exist_ok=True)"
	$(CC) $(CFLAGS) -DWHDF_CATALOGUE_OPEN_DIAG=1 -c $< -o $@

$(BUILD)/benchmarks/catalogue_open_phase_bench.o: benchmarks/catalogue_open_phase_bench.c $(wildcard include/*.h) Makefile
	@$(PYTHON) -c "from pathlib import Path; Path('$(@D)').mkdir(parents=True, exist_ok=True)"
	$(CC) $(CFLAGS) -DWHDF_CATALOGUE_OPEN_DIAG=1 -c $< -o $@

$(APP): $(CORE) $(CLIENT) $(BUILD)/src/cli/main.o
	$(CC) $(LDFLAGS) $^ -o $@

$(TEST): $(MEMORY) $(BUILD)/tests/memory_test.o
	$(CC) $(LDFLAGS) $^ -o $@

$(JOB_TEST): $(CORE) $(CLIENT) $(BUILD)/tests/job_test.o
	$(CC) $(LDFLAGS) $^ -o $@

$(PARSER_AUDIT): $(PARSER) $(BUILD)/src/core/log.o $(BUILD)/src/core/job.o $(CLIENT) $(BUILD)/src/cli/parser_audit.o
	$(CC) $(LDFLAGS) $^ -o $@

$(PARSER_TEST): $(PARSER) $(BUILD)/src/core/log.o $(BUILD)/src/core/job.o $(BUILD)/tests/parser_test.o
	$(CC) $(LDFLAGS) $^ -o $@

$(CATALOGUE_BUILD): $(CATALOGUE_BUILDER) $(CLIENT) $(BUILD)/src/cli/catalogue_build.o
	$(CC) $(LDFLAGS) $^ -o $@

$(CATALOGUE_BUILD_V2): $(CATALOGUE_BUILDER) $(CLIENT) $(BUILD)/src/cli/catalogue_build_v2.o
	$(CC) $(LDFLAGS) $^ -o $@

$(CATALOGUE_V2_TEST): $(CATALOGUE_BUILDER) $(BUILD)/tests/catalogue_v2_test.o
	$(CC) $(LDFLAGS) $^ -o $@

$(CATALOGUE_TEST): $(CATALOGUE_BUILDER) $(BUILD)/tests/catalogue_test.o
	$(CC) $(LDFLAGS) $^ -o $@

$(CATALOGUE_READ): $(CATALOGUE) $(BUILD)/src/cli/catalogue_read.o
	$(CC) $(LDFLAGS) $^ -o $@

$(CATALOGUE_READ_V2): $(CATALOGUE_READER_V2) $(BUILD)/src/cli/catalogue_read_v2.o
	$(CC) $(LDFLAGS) $^ -o $@

$(CATALOGUE_V2_READER_TEST): $(CATALOGUE_READER_V2) $(BUILD)/src/catalogue/v2_verify.o $(BUILD)/tests/catalogue_v2_reader_test.o
	$(CC) $(LDFLAGS) $^ -o $@

$(CATALOGUE_V2_BENCH): $(CATALOGUE_READER_V2) $(BUILD)/benchmarks/catalogue_v2_bench.o
	$(CC) $(LDFLAGS) $^ -o $@

$(CATALOGUE_COMPARE_BENCH): $(CATALOGUE) $(CATALOGUE_READER_V2) $(BUILD)/benchmarks/catalogue_compare_bench.o
	$(CC) $(LDFLAGS) $^ -o $@

$(CATALOGUE_OPEN_PHASE_BENCH): $(MEMORY) $(BUILD)/src/catalogue/io.o $(BUILD)/src/catalogue/format.o $(CATOLOGUE_OPEN_DIAG_V1) $(CATOLOGUE_OPEN_DIAG_V2) $(BUILD)/src/catalogue/v2_verify.o $(BUILD)/benchmarks/catalogue_open_phase_bench.o
	$(CC) $(LDFLAGS) $^ -o $@

$(CATALOGUE_SEARCH): $(SEARCH) $(BUILD)/src/cli/catalogue_search.o
	$(CC) $(LDFLAGS) $^ -o $@

$(CATALOGUE_SEARCH_V2): $(SEARCH_V2) $(BUILD)/src/cli/catalogue_search_v2.o
	$(CC) $(LDFLAGS) $^ -o $@

$(CATALOGUE_BROWSE): $(SEARCH_V2_TEST_ENGINE) $(CLIENT) $(BUILD)/src/cli/catalogue_browse.o
	$(CC) $(LDFLAGS) $^ -o $@

$(SEARCH_TEST): $(SEARCH) $(BUILD)/tests/search_test.o
	$(CC) $(LDFLAGS) $^ -o $@

$(SEARCH_V2_TEST): $(SEARCH_V2_TEST_ENGINE) $(BUILD)/tests/search_v2_test.o
	$(CC) $(LDFLAGS) $^ -o $@

$(ALIAS_TEST): $(SEARCH) $(BUILD)/tests/alias_preparation_test.o
	$(CC) $(LDFLAGS) $^ -o $@

$(SEARCH_BENCH): $(SEARCH) $(BUILD)/benchmarks/search_bench.o
	$(CC) $(LDFLAGS) $^ -o $@

$(SEARCH_COMPARE_BENCH): $(SEARCH_V2_TEST_ENGINE) $(BUILD)/benchmarks/search_compare_bench.o
	$(CC) $(LDFLAGS) $^ -o $@

$(BENCH): $(MEMORY) $(BUILD)/benchmarks/memory_bench.o
	$(CC) $(LDFLAGS) $^ -o $@

# The comparison intentionally bypasses the API, in this one benchmark only.
$(DIRECT): benchmarks/memory_bench.c include/memory.h Makefile
	@$(PYTHON) -c "from pathlib import Path; Path('$(@D)').mkdir(parents=True, exist_ok=True)"
	$(CC) $(CFLAGS) -DWHDF_DIRECT_BASELINE=1 $< -o $@

source-check:
	$(PYTHON) tools/verify.py source-check

parser-audit: $(PARSER_AUDIT)

catalogue-test: $(CATALOGUE_TEST) $(CATALOGUE_BUILD) $(CATALOGUE_READ)

catalogue-v2-test: $(CATALOGUE_BUILD_V2) $(CATALOGUE_V2_TEST)

search-test: $(SEARCH_TEST) $(ALIAS_TEST) $(CATALOGUE_BUILD) $(CATALOGUE_SEARCH)
search-v2-test: contains-test $(SEARCH_V2_TEST) $(CATALOGUE_BUILD) $(CATALOGUE_BUILD_V2) $(CATALOGUE_SEARCH_V2)
browse-test: $(CATALOGUE_BROWSE) $(CATALOGUE_BUILD) $(CATALOGUE_BUILD_V2)
search-benchmark: $(SEARCH_BENCH) $(CATALOGUE_BUILD)
search-compare-benchmark: $(SEARCH_COMPARE_BENCH)
search-benchmark-tools-test:
	$(PYTHON) -m unittest tests.test_search_benchmark_summary

ifeq ($(TARGET),host)
parser-test: $(PARSER_TEST) $(PARSER_AUDIT) source-check
	$(PYTHON) tools/parser_verify.py $(PARSER_TEST) $(PARSER_AUDIT) $(MODE)

test: $(TEST) $(JOB_TEST) $(APP) $(PARSER_TEST) $(PARSER_AUDIT) $(CATALOGUE_TEST) $(CATALOGUE_BUILD) $(CATALOGUE_READ) $(CATALOGUE_READ_V2) $(CATALOGUE_V2_READER_TEST) $(CATALOGUE_V2_TEST) $(CATALOGUE_BUILD_V2) $(SEARCH_TEST) $(ALIAS_TEST) $(CATALOGUE_SEARCH) $(SEARCH_V2_TEST) $(CATALOGUE_SEARCH_V2) $(CATALOGUE_BROWSE) $(SEARCH_BENCH) search-benchmark-tools-test source-check
	$(PYTHON) tools/verify.py run-tests $(TEST) $(MODE)
	$(PYTHON) tools/verify.py run-jobs $(JOB_TEST) $(APP)
	$(PYTHON) tools/parser_verify.py $(PARSER_TEST) $(PARSER_AUDIT) $(MODE)
	$(PYTHON) tools/catalogue_verify.py $(MODE)
	$(subst /,\,$(CATALOGUE_V2_TEST))
	$(subst /,\,$(CATALOGUE_V2_READER_TEST))
	$(PYTHON) tools/catalogue_v2_acceptance.py --writer $(CATALOGUE_BUILD_V2)
	$(PYTHON) tools/search_verify.py $(SEARCH_TEST) $(CATALOGUE_SEARCH) $(CATALOGUE_BUILD) $(ALIAS_TEST) $(MODE)
	$(PYTHON) tools/search_v2_verify.py $(SEARCH_V2_TEST) $(CATALOGUE_SEARCH_V2) $(CATALOGUE_BUILD_V2) $(CATALOGUE_BUILD) $(MODE)
	$(PYTHON) tools/catalogue_browse_verify.py $(CATALOGUE_BROWSE) $(CATALOGUE_BUILD_V2) $(CATALOGUE_BUILD) $(MODE)
catalogue-test: $(CATALOGUE_TEST) $(CATALOGUE_BUILD) $(CATALOGUE_READ) $(PARSER_AUDIT)
	$(PYTHON) tools/catalogue_verify.py $(MODE)
catalogue-v2-test: $(CATALOGUE_BUILD_V2) $(CATALOGUE_V2_TEST)
	$(subst /,\,$(CATALOGUE_V2_TEST))
	$(PYTHON) tools/catalogue_v2_acceptance.py
catalogue-v2-reader-test: $(CATALOGUE_V2_READER_TEST) $(CATALOGUE_READ_V2)
	$(subst /,\,$(CATALOGUE_V2_READER_TEST))
catalogue-v2-benchmark: $(CATALOGUE_V2_BENCH)
catalogue-compare-benchmark: $(CATALOGUE_COMPARE_BENCH)
catalogue-open-phase-benchmark: $(CATALOGUE_OPEN_PHASE_BENCH)
search-test: $(SEARCH_TEST) $(ALIAS_TEST) $(CATALOGUE_BUILD) $(CATALOGUE_SEARCH)
	$(PYTHON) tools/search_verify.py $(SEARCH_TEST) $(CATALOGUE_SEARCH) $(CATALOGUE_BUILD) $(ALIAS_TEST) $(MODE)
search-v2-test: contains-test $(SEARCH_V2_TEST) $(CATALOGUE_BUILD) $(CATALOGUE_BUILD_V2) $(CATALOGUE_SEARCH_V2)
	$(PYTHON) tools/search_v2_verify.py $(SEARCH_V2_TEST) $(CATALOGUE_SEARCH_V2) $(CATALOGUE_BUILD_V2) $(CATALOGUE_BUILD) $(MODE)
browse-test: $(CATALOGUE_BROWSE) $(CATALOGUE_BUILD) $(CATALOGUE_BUILD_V2)
	$(PYTHON) tools/catalogue_browse_verify.py $(CATALOGUE_BROWSE) $(CATALOGUE_BUILD_V2) $(CATALOGUE_BUILD) $(MODE)
benchmark: $(BENCH) $(DIRECT)
	$(PYTHON) tools/verify.py benchmark $(BENCH) $(DIRECT)
else
parser-test: $(PARSER_TEST) $(PARSER_AUDIT) source-check
	@echo Parser tests cross-compiled in $(BUILD); run on Amiga separately.

test: amiga-test
catalogue-v2-reader-test: $(CATALOGUE_V2_READER_TEST) $(CATALOGUE_READ_V2)
	@echo Cross-compiled 68000 reader test in $(BUILD); run on Amiga separately.
catalogue-v2-benchmark: $(CATALOGUE_V2_BENCH)
	@echo Cross-compiled 68000 reader benchmark in $(BUILD); run on Amiga separately.
catalogue-compare-benchmark: $(CATALOGUE_COMPARE_BENCH)
	@echo Cross-compiled 68000 comparator in $(BUILD); run on Amiga separately.
catalogue-open-phase-benchmark: $(CATALOGUE_OPEN_PHASE_BENCH)
amiga-catalogue-open-phase-benchmark: $(CATALOGUE_OPEN_PHASE_BENCH)
	@echo Cross-compiled 68000 ordinary-open phase benchmark in $(BUILD); run on Amiga separately.
amiga-test: $(TEST) $(JOB_TEST) $(APP) $(PARSER_TEST) $(PARSER_AUDIT) $(CATALOGUE_TEST) $(CATALOGUE_BUILD) $(CATALOGUE_READ) $(CATALOGUE_READ_V2) $(CATALOGUE_BUILD_V2) $(CATALOGUE_V2_READER_TEST) $(CATALOGUE_V2_TEST) $(SEARCH_TEST) $(ALIAS_TEST) $(CATALOGUE_SEARCH) $(SEARCH_V2_TEST) $(CATALOGUE_SEARCH_V2) $(CATALOGUE_BROWSE) $(SEARCH_BENCH) $(BENCH) $(DIRECT) source-check
	@echo Cross-compiled 68000 binaries in $(BUILD). Hardware execution is a separate check.
amiga-catalogue-v2: $(CATALOGUE_BUILD_V2)
	@echo Cross-compiled 68000 binaries in $(BUILD). Hardware execution is a separate check.
amiga-catalogue-v2-reader: $(CATALOGUE_V2_READER_TEST) $(CATALOGUE_READ_V2)
	@echo Cross-compiled 68000 reader binaries in $(BUILD). Hardware execution is a separate check.
amiga-search-v2: contains-test $(SEARCH_V2_TEST) $(CATALOGUE_SEARCH_V2)
	@echo Cross-compiled 68000 search binaries in $(BUILD). Hardware execution is a separate check.
amiga-search-compare-benchmark: $(SEARCH_COMPARE_BENCH)
	@echo Cross-compiled 68000 paired search benchmark in $(BUILD). Hardware execution is a separate check.
benchmark: $(BENCH) $(DIRECT)
	@echo Cross-compiled 68000 benchmarks in $(BUILD). Run on Amiga to measure.
endif

verify regression:
	$(PYTHON) tools/verify.py verify

.PHONY: search-cost
search-cost: $(BUILD)/search_cost$(EXT)

$(BUILD)/search_cost$(EXT): $(CATALOGUE_READER_V2) $(BUILD)/benchmarks/search_cost.o $(MATCH_OBJECT)
	$(CC) $(LDFLAGS) $^ -o $@

.PHONY: search-pairs
search-pairs: $(BUILD)/search_pairs$(EXT)

$(BUILD)/benchmarks/search_pairs.o $(BUILD)/benchmarks/search_cost.o: benchmarks/search_timer.h src/catalogue/search_v2.c src/catalogue/title_span.h
$(BUILD)/src/catalogue/search_v2.o $(BUILD)/src/catalogue/reader_v2.o: src/catalogue/title_span.h

$(BUILD)/search_pairs$(EXT): $(CATALOGUE_READER_V2) $(BUILD)/benchmarks/search_pairs.o $(MATCH_OBJECT)
	$(CC) $(LDFLAGS) $^ -o $@

.PHONY: contains-test
contains-test: $(BUILD)/contains_test$(EXT)
ifeq ($(TARGET),host)
	"$(BUILD)/contains_test$(EXT)"
endif

$(BUILD)/tests/contains_test.o: src/catalogue/search_v2.c src/catalogue/title_span.h

$(BUILD)/contains_test$(EXT): $(CATALOGUE_READER_V2) $(BUILD)/tests/contains_test.o $(MATCH_OBJECT)
	$(CC) $(LDFLAGS) $^ -o $@

# Private index code is shared by the engine and direct-include diagnostics.
$(BUILD)/src/catalogue/search_v2.o $(BUILD)/benchmarks/search_pairs.o $(BUILD)/benchmarks/search_cost.o $(BUILD)/tests/contains_test.o: src/catalogue/contains_index.h src/catalogue/index_file.h include/search_v2.h
$(BUILD)/src/cli/catalogue_browse.o $(BUILD)/tests/search_v2_test.o: include/search_v2.h

# Host-side independent comparison before installing an optional WIX file.
ifeq ($(TARGET),host)
.PHONY: index-check
index-check: $(BUILD)/index_check$(EXT)
$(BUILD)/src/cli/index_check.o: src/catalogue/search_v2.c src/catalogue/index_file.h src/catalogue/contains_index.h src/catalogue/title_span.h
$(BUILD)/index_check$(EXT): $(CATALOGUE_READER_V2) $(BUILD)/src/cli/index_check.o
	$(CC) $(LDFLAGS) $^ -o $@
$(BUILD)/index_file_test$(EXT): $(SEARCH_V2) $(BUILD)/tests/index_file_test.o
	$(CC) $(LDFLAGS) $^ -o $@
.PHONY: index-test
index-test: index-check $(BUILD)/index_file_test$(EXT) $(CATALOGUE_BROWSE) $(CATALOGUE_BUILD_V2)
	$(PYTHON) tools/index_verify.py $(BUILD)
endif
ifeq ($(TARGET),amiga)
.PHONY: gui-demo
gui-demo: $(BUILD)/WHDFetchDemo

$(BUILD)/WHDFetchDemo: $(SEARCH_V2) $(CLIENT) $(BUILD)/gui_demo/main.o
	$(CC) $(LDFLAGS) $^ -o $@

$(BUILD)/gui_demo/main.o: include/catalogue.h include/search.h include/search_v2.h include/memory.h
endif
