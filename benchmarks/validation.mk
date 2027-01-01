# Private links only. Include after Makefile, open.mk and preferences.mk.
.PHONY: validation validation-check
validation: open-trial selector
	$(PYTHON) tools/validation_trial.py
	$(CC) $(CFLAGS) -Isrc/catalogue -c build/e1g1a/prefix.c -o $(BUILD)/prefix.o
	$(CC) $(CFLAGS) -Isrc/catalogue -c build/e1g1a/fast.c -o $(BUILD)/fast.o
	$(CC) $(LDFLAGS) $(OPEN_COMMON) $(BUILD)/prefix.o $(BUILD)/plain.o -o $(BUILD)/prefix$(EXT)
	$(CC) $(LDFLAGS) $(OPEN_COMMON) $(BUILD)/fast.o $(BUILD)/plain.o -o $(BUILD)/fast$(EXT)
	$(CC) $(LDFLAGS) $(filter-out $(BUILD)/src/catalogue/reader_v2.o $(BUILD)/src/catalogue/search_v2.o,$(SEARCH_V2_TEST_ENGINE)) $(BUILD)/fast.o $(BUILD)/selector.o -o $(BUILD)/quick$(EXT)

validation-check: validation $(CATALOGUE_V2_READER_TEST) $(SEARCH_V2_TEST)
	$(CC) $(OPEN_COMMON) $(BUILD)/fast.o $(BUILD)/tests/catalogue_v2_reader_test.o -o $(BUILD)/reader_fast$(EXT)
	$(CC) $(filter-out $(BUILD)/src/catalogue/reader_v2.o,$(SEARCH_V2_TEST_ENGINE)) $(BUILD)/fast.o $(BUILD)/tests/search_v2_test.o -o $(BUILD)/search_fast$(EXT)
