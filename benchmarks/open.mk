# Matched v2 open trials. Link only the observed binary to the diagnostic reader.
OPEN_COMMON = $(filter-out $(BUILD)/src/catalogue/reader_v2.o,$(CATALOGUE_READER_V2)) $(BUILD)/src/catalogue/v2_verify.o
.PHONY: open-trial
open-trial: $(OPEN_COMMON) $(BUILD)/src/catalogue/reader_v2.o $(CATOLOGUE_OPEN_DIAG_V2)
	$(CC) $(CFLAGS) -c benchmarks/open_trial.c -o $(BUILD)/plain.o
	$(CC) $(LDFLAGS) $(OPEN_COMMON) $(BUILD)/src/catalogue/reader_v2.o $(BUILD)/plain.o -o $(BUILD)/plain$(EXT)
	$(CC) $(CFLAGS) -DWHDF_CATALOGUE_OPEN_DIAG=1 -c benchmarks/open_trial.c -o $(BUILD)/observed.o
	$(CC) $(LDFLAGS) $(OPEN_COMMON) $(CATOLOGUE_OPEN_DIAG_V2) $(BUILD)/observed.o -o $(BUILD)/observed$(EXT)

# Exercise the same observer during the host corruption and offline search suites.
.PHONY: open-check
open-check: $(CATALOGUE_V2_READER_TEST) $(SEARCH_V2_TEST) $(CATOLOGUE_OPEN_DIAG_V2)
	$(CC) $(CFLAGS) -DWHDF_CATALOGUE_OPEN_DIAG=1 -DOPEN_TEST_WRAP -c benchmarks/open_trial.c -o $(BUILD)/observe_test.o
	$(CC) $(OPEN_COMMON) $(CATOLOGUE_OPEN_DIAG_V2) $(BUILD)/observe_test.o $(BUILD)/tests/catalogue_v2_reader_test.o -Wl,--wrap=whdf_catalogue_v2_open -o $(BUILD)/reader_observed$(EXT)
	$(CC) $(filter-out $(BUILD)/src/catalogue/reader_v2.o,$(SEARCH_V2_TEST_ENGINE)) $(CATOLOGUE_OPEN_DIAG_V2) $(BUILD)/observe_test.o $(BUILD)/tests/search_v2_test.o -Wl,--wrap=whdf_catalogue_v2_open -o $(BUILD)/search_observed$(EXT)

# Extra clock calls are intentionally excluded from the main comparison.
.PHONY: open-calls
open-calls: $(OPEN_COMMON)
	$(CC) $(CFLAGS) -DOPEN_CALLS -DWHDF_CATALOGUE_OPEN_DIAG=1 -c benchmarks/open_trial.c -o $(BUILD)/calls.o
	$(CC) $(LDFLAGS) $^ $(BUILD)/calls.o -o $(BUILD)/calls$(EXT)
