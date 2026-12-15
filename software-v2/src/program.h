#ifndef PROGRAM_H
#define PROGRAM_H

#include <stddef.h>
#include <stdint.h>

int file_begin(const char *filename, uint32_t expected_size, uint32_t *upload_id);
int file_write(uint32_t upload_id, uint32_t offset, const uint8_t *data, size_t length);
int file_end(uint32_t upload_id);
int file_cancel(uint32_t upload_id);

#endif