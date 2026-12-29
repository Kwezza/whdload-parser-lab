/*
 * Bounded candidate verification for the production catalogue v2 writer.
 * The file is never copied wholesale: the header, variant stream and largest
 * payload section are the only project-owned buffers retained at once.
 */
#include "catalogue.h"
#include "memory.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define V2_HEADER_SIZE 192UL
#define V2_SECTIONS 10U

static WHDF_CatalogueCode v2_verify_extensions(
    FILE *file, const unsigned long *offsets, const unsigned long *lengths,
    unsigned long variant_count)
{
    unsigned char *variants = NULL, *extensions = NULL, *bits = NULL;
    unsigned char *referenced = NULL;
    unsigned long *record_offsets = NULL, *record_lengths = NULL;
    unsigned char padding;
    unsigned long bitmap_bytes, cursor = 4, records, index, reference, bit;
    unsigned long size, raw_size, old_count = 0, unique_seen = 0;
    unsigned long next_unique = 0;
    WHDF_CatalogueCode code = WHDF_CAT_FORMAT;
    if (lengths[3])
        variants = (unsigned char *)whdf_malloc(lengths[3]);
    extensions = (unsigned char *)whdf_malloc(lengths[8]);
    bitmap_bytes = ((lengths[8] + 1UL) / 2UL + 7UL) / 8UL;
    bits = (unsigned char *)whdf_calloc(bitmap_bytes, 1);
    referenced = (unsigned char *)whdf_calloc(bitmap_bytes, 1);
    if ((lengths[3] && !variants) || !extensions || (bitmap_bytes &&
        (!bits || !referenced))) {
        code = WHDF_CAT_MEMORY;
        goto done;
    }
    if (fseek(file, (long)offsets[3], SEEK_SET) != 0 ||
        (lengths[3] &&
         fread(variants, 1, (size_t)lengths[3], file) != lengths[3]) ||
        fseek(file, (long)offsets[8], SEEK_SET) != 0 ||
        fread(extensions, 1, (size_t)lengths[8], file) != lengths[8]) {
        code = WHDF_CAT_IO;
        goto done;
    }
    records = whdf_be32(extensions);
    if (records > 0xffffffffUL / 4UL) goto done;
    record_offsets = (unsigned long *)whdf_malloc(records * 4UL);
    record_lengths = (unsigned long *)whdf_malloc(records * 4UL);
    if (records && (!record_offsets || !record_lengths)) {
        code = WHDF_CAT_MEMORY;
        goto done;
    }
    while (cursor < lengths[8]) {
        unsigned int facts;
        if (records == old_count)
            break;
        if (cursor > lengths[8] - 6UL || (cursor & 1UL))
            goto done;
        facts = whdf_be16(extensions + cursor);
        if (facts > (0xffffffffUL - 6UL) / 13UL)
            goto done;
        raw_size = 6UL + facts * 13UL;
        size = (raw_size + 1UL) & ~1UL;
        if (size > lengths[8] - cursor)
            goto done;
        if ((size > raw_size) && extensions[cursor + raw_size] != 0)
            goto done;
        bit = cursor >> 1;
        bits[bit >> 3] |= (unsigned char)(1U << (bit & 7U));
        record_offsets[old_count] = cursor;
        record_lengths[old_count] = raw_size;
        cursor += size;
        ++old_count;
    }
    while (cursor < lengths[8]) {
        padding = extensions[cursor++];
        if (padding)
            goto done;
    }
    if (old_count != records)
        goto done;
    for (index = 0; index < variant_count; ++index) {
        reference = whdf_be32(variants + index * 12UL + 8);
        if (reference == 0xffffffffUL)
            continue;
        if (reference >= lengths[8] || (reference & 1UL))
            goto done;
        bit = reference >> 1;
        if (!(bits[bit >> 3] & (unsigned char)(1U << (bit & 7U))))
            goto done;
        if (!(referenced[bit >> 3] &
              (unsigned char)(1U << (bit & 7U)))) {
            if (next_unique >= records ||
                reference != record_offsets[next_unique])
                goto done;
            ++next_unique;
        }
        referenced[bit >> 3] |= (unsigned char)(1U << (bit & 7U));
        ++unique_seen;
    }
    if (next_unique != records || (!records && unique_seen))
        goto done;
    for (index = 0; index < records; ++index) {
        unsigned long prior;
        bit = record_offsets[index] >> 1;
        if (!(referenced[bit >> 3] &
              (unsigned char)(1U << (bit & 7U))))
            goto done;
        for (prior = 0; prior < index; ++prior) {
            if (record_lengths[index] == record_lengths[prior] &&
                memcmp(extensions + record_offsets[index],
                       extensions + record_offsets[prior],
                       (size_t)record_lengths[index]) == 0)
                goto done;
        }
    }
    code = WHDF_CAT_OK;
done:
    whdf_free(bits);
    whdf_free(referenced);
    whdf_free(record_offsets);
    whdf_free(record_lengths);
    whdf_free(extensions);
    whdf_free(variants);
    return code;
}

WHDF_CatalogueCode whdf_catalogue_v2_verify(const char *path)
{
    FILE *file = NULL;
    unsigned char header[V2_HEADER_SIZE], buffer[4096];
    unsigned long offsets[V2_SECTIONS], lengths[V2_SECTIONS];
    unsigned long file_size, expected = V2_HEADER_SIZE, stored, absolute = 0;
    unsigned long crc = 0xffffffffUL, value;
    unsigned int section, section_count, bit;
    size_t count, index;
    long position;
    WHDF_CatalogueCode code = WHDF_CAT_FORMAT;
    if (!path)
        return WHDF_CAT_ARGUMENT;
    file = fopen(path, "rb");
    if (!file)
        return WHDF_CAT_IO;
    if (fseek(file, 0, SEEK_END) != 0 ||
        (position = ftell(file)) < 0 ||
        fseek(file, 0, SEEK_SET) != 0) {
        code = WHDF_CAT_IO;
        goto done;
    }
    file_size = (unsigned long)position;
    if (file_size < sizeof(header) ||
        fread(header, 1, sizeof(header), file) != sizeof(header) ||
        memcmp(header, "WHDFV2\0\0", 8) != 0 ||
        whdf_be16(header + 8) != 2 ||
        whdf_be16(header + 10) != 1 ||
        whdf_be16(header + 12) != V2_HEADER_SIZE ||
        whdf_be32(header + 16) != file_size ||
        (section_count = whdf_be16(header + 14)) != V2_SECTIONS)
        goto done;
    if (whdf_be32(header + 56) != 1 || whdf_be32(header + 60) != 0 ||
        whdf_be32(header + 68) != 0 ||
        whdf_be32(header + 44) != whdf_be32(header + 48))
        goto done;
    for (section = 0; section < V2_SECTIONS; ++section) {
        unsigned long offset, length;
        unsigned long base = 72UL + section * 12UL;
        if (whdf_be16(header + base) != section + 1 ||
            whdf_be16(header + base + 2) != 1)
            goto done;
        offset = whdf_be32(header + base + 4);
        length = whdf_be32(header + base + 8);
        if ((offset & 3UL) || offset < expected ||
            offset > file_size || length > file_size - offset)
            goto done;
        if (fseek(file, (long)expected, SEEK_SET) != 0)
            goto io;
        while (expected < offset) {
            if (fread(&buffer[0], 1, 1, file) != 1) goto io;
            if (buffer[0]) goto done;
            ++expected;
        }
        offsets[section] = offset;
        lengths[section] = length;
        expected = offset + length;
    }
    if (expected != file_size || lengths[1] & 1UL ||
        whdf_be32(header + 40) > 0xffffffffUL / 4UL ||
        whdf_be32(header + 44) > 0xffffffffUL / 12UL ||
        lengths[2] != whdf_be32(header + 40) * 4UL ||
        lengths[3] != whdf_be32(header + 44) * 12UL ||
        lengths[9] < 4 || lengths[8] < 4)
        goto done;
    code = v2_verify_extensions(file, offsets, lengths,
                                 whdf_be32(header + 44));
    if (code != WHDF_CAT_OK)
        goto done;
    stored = whdf_be32(header + 64);
    if (fseek(file, 0, SEEK_SET) != 0)
        goto io;
    while ((count = fread(buffer, 1, sizeof(buffer), file)) != 0) {
        for (index = 0; index < count; ++index) {
            value = absolute + index >= 64 && absolute + index <= 67 ?
                    0 : buffer[index];
            crc ^= value;
            for (bit = 0; bit < 8; ++bit)
                crc = (crc >> 1) ^
                    ((0UL - (crc & 1UL)) & 0xedb88320UL);
        }
        absolute += (unsigned long)count;
    }
    if (ferror(file))
        goto io;
    if (absolute != file_size || (crc ^ 0xffffffffUL) != stored) {
        code = WHDF_CAT_INTEGRITY;
        goto done;
    }
    code = WHDF_CAT_OK;
    goto done;
io:
    code = WHDF_CAT_IO;
done:
    if (fclose(file) != 0 && code == WHDF_CAT_OK)
        code = WHDF_CAT_IO;
    return code;
}
