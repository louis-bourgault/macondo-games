#ifndef PROGRAM_H
#define PROGRAM_H

#include <stddef.h>
#include <stdint.h>

// This is deliberately smaller than LittleFS's theoretical per-file limit.
// It is the limit supported by the editor and keeps a single source file from
// consuming the device's filesystem.
#define PROGRAM_MAX_FILE_SIZE (16u * 1024u)
#define MAX_MANIFEST_ENTRIES 32u
#define PROGRAM_MANIFEST_MAX 12288u
#define PROGRAM_MANIFEST_PATH "/.editor-manifest.txt"

int file_begin(const char *filename, uint32_t expected_size, uint32_t *upload_id);
int file_write(uint32_t upload_id, uint32_t offset, const uint8_t *data, size_t length);
int file_end(uint32_t upload_id);
int file_cancel(uint32_t upload_id);
int file_manifest(char *buffer, size_t capacity);
int file_delete(const char *filename);

#endif
