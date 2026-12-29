#ifndef WHDF_STAGE3B1_H
#define WHDF_STAGE3B1_H

#include <stddef.h>
#include <stdint.h>

#define STAGE3B1_MAGIC "S3B1"
#define STAGE3B1_VERSION 1UL

typedef struct Stage3B1Title {
    uint16_t raw_length;
    uint16_t display_kind;
    uint16_t display_length;
    uint16_t reserved;
    const unsigned char *raw;
    const unsigned char *display_payload;
} Stage3B1Title;

typedef struct Stage3B1Exception {
    uint32_t title_index;
    uint16_t prefix;
    uint8_t kind;
    uint8_t reserved;
} Stage3B1Exception;

typedef struct Stage3B1Fixture {
    unsigned char *storage;
    size_t storage_length;
    uint32_t title_count;
    uint32_t exception_count;
    Stage3B1Title *titles;
    Stage3B1Exception *exceptions;
    uint32_t *masks;
} Stage3B1Fixture;

typedef struct Stage3B1Counters {
    uint32_t title_visits;
    uint32_t prefix_bytes;
    uint32_t insertion_checks;
    uint32_t insertion_positions;
    uint32_t literal_comparisons;
    uint32_t exception_visits;
    uint32_t full_normalisations;
    uint32_t allocations;
    uint32_t bytes_reconstructed;
} Stage3B1Counters;

int stage3b1_normalise(unsigned char *output, const unsigned char *input,
                       size_t length, size_t capacity, size_t *normalised_length);
int stage3b1_prefix(const unsigned char *input, size_t length, uint16_t *prefix);
int stage3b1_display(const Stage3B1Title *title, unsigned char *output,
                     size_t capacity, size_t *output_length);
uint32_t stage3b1_character_mask(const unsigned char *normalised, size_t length);

#endif
