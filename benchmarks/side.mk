.PHONY: side
side: selector
	$(CC) $(CFLAGS) -Isrc/catalogue -Ibuild/e1f3 -DSELECTOR -DSIDE -c benchmarks/preferences.c -o $(BUILD)/side.o
	$(CC) $(LDFLAGS) $(filter-out $(BUILD)/src/catalogue/reader_v2.o $(BUILD)/src/catalogue/search_v2.o,$(SEARCH_V2_TEST_ENGINE)) $(BUILD)/preference_reader.o $(BUILD)/side.o -o $(BUILD)/restore$(EXT)

.PHONY: recent
recent: side
	$(CC) $(CFLAGS) -Isrc/catalogue -Ibuild/e1f3 -DSELECTOR -DSIDE -DRETURN_MAP -c benchmarks/preferences.c -o $(BUILD)/recent.o
	$(CC) $(LDFLAGS) $(filter-out $(BUILD)/src/catalogue/reader_v2.o $(BUILD)/src/catalogue/search_v2.o,$(SEARCH_V2_TEST_ENGINE)) $(BUILD)/preference_reader.o $(BUILD)/recent.o -o $(BUILD)/recent$(EXT)
