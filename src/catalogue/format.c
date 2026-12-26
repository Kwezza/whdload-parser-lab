/*
 * Portable catalogue primitives. All multi-byte catalogue fields are decoded
 * from bytes; this is both a vbcc/68000 portability boundary and an odd-address
 * guard. CRC32 uses the same reflected polynomial as the DAT convention.
 */
#include "catalogue.h"

unsigned int whdf_be16(const unsigned char *bytes)
{
    return ((unsigned int)bytes[0] << 8) | (unsigned int)bytes[1];
}

unsigned long whdf_be32(const unsigned char *bytes)
{
    return ((unsigned long)bytes[0] << 24) |
           ((unsigned long)bytes[1] << 16) |
           ((unsigned long)bytes[2] << 8) |
           (unsigned long)bytes[3];
}

void whdf_put_be16(unsigned char *bytes, unsigned int value)
{
    bytes[0] = (unsigned char)(value >> 8);
    bytes[1] = (unsigned char)value;
}

void whdf_put_be32(unsigned char *bytes, unsigned long value)
{
    bytes[0] = (unsigned char)(value >> 24);
    bytes[1] = (unsigned char)(value >> 16);
    bytes[2] = (unsigned char)(value >> 8);
    bytes[3] = (unsigned char)value;
}

unsigned long whdf_catalogue_crc32(const unsigned char *bytes, size_t length)
{
    unsigned long crc = 0xffffffffUL;
    size_t i;
    unsigned int bit;

    for (i = 0; i < length; ++i) {
        crc ^= bytes[i];
        for (bit = 0; bit < 8; ++bit)
            crc = (crc >> 1) ^ ((0UL - (crc & 1UL)) & 0xedb88320UL);
    }
    return crc ^ 0xffffffffUL;
}
