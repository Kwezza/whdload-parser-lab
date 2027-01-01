# Use the same debug selector with a restricted memory backend.
.PHONY: pressure
pressure: recent
	$(CC) $(CFLAGS) -Dmalloc=reserve_slot -Dfree=release_slot -c src/core/memory.c -o $(BUILD)/restricted.o
	$(CC) $(CFLAGS) -c benchmarks/qualify_heap.c -o $(BUILD)/qualify_heap.o
	$(CC) $(LDFLAGS) $(PRESSURE_LDFLAGS) $(filter-out $(MEMORY) $(BUILD)/src/catalogue/reader_v2.o $(BUILD)/src/catalogue/search_v2.o,$(SEARCH_V2_TEST_ENGINE)) $(BUILD)/preference_reader.o $(BUILD)/recent.o $(BUILD)/qualify_heap.o $(BUILD)/restricted.o -o $(BUILD)/pressure$(EXT)
