# Include after Makefile. Never link the shipping search object here.
.PHONY: preference
preference: $(filter-out $(BUILD)/src/catalogue/reader_v2.o $(BUILD)/src/catalogue/search_v2.o,$(SEARCH_V2_TEST_ENGINE))
	$(PYTHON) tools/preference_build.py
	$(CC) $(CFLAGS) -Isrc/catalogue -Ibuild/e1f -c benchmarks/preferences.c -o $(BUILD)/preferences.o
	$(CC) $(CFLAGS) -Isrc/catalogue -c benchmarks/preference_reader.c -o $(BUILD)/preference_reader.o
	$(CC) $(LDFLAGS) $^ $(BUILD)/preference_reader.o $(BUILD)/preferences.o -o $(BUILD)/preferences$(EXT)

.PHONY: selector
selector: $(filter-out $(BUILD)/src/catalogue/reader_v2.o $(BUILD)/src/catalogue/search_v2.o,$(SEARCH_V2_TEST_ENGINE))
	$(PYTHON) tools/preference_build.py selector
	$(CC) $(CFLAGS) -Isrc/catalogue -Ibuild/e1f3 -DSELECTOR -c benchmarks/preferences.c -o $(BUILD)/selector.o
	$(CC) $(CFLAGS) -Isrc/catalogue -c benchmarks/preference_reader.c -o $(BUILD)/preference_reader.o
	$(CC) $(LDFLAGS) $^ $(BUILD)/preference_reader.o $(BUILD)/selector.o -o $(BUILD)/selector$(EXT)
