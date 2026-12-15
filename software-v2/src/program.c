#include "program.h"
#include "fs.h"
#include "lfs.h"

typedef struct {
    bool active;
    uint32_t id;
    lfs_file_t file;
    uint32_t expected_size;
    uint32_t received_size;
    // uint8_t cache[LFS_CACHE_SIZE];

} upload_state_t;

static upload_state_t upload;
static uint32_t next_upload_id = 1;


int file_begin(const char *filename, uint32_t expected_size) {
    if (upload.active) {
        return -1; // already an active upload
        //might change this to cancel the other one
    }
    upload.id = next_upload_id++;
    int err = lfs_file_open(&lfs, &upload.file, filename, LFS_O_WRONLY | LFS_O_CREAT | LFS_O_TRUNC);
    if (err < 0) {
        return err; 
    }
    upload.active = true;
    upload.expected_size = expected_size;
    upload.received_size = 0;

    return upload.id;
}

int file_write(uint32_t upload_id, uint32_t offset, )