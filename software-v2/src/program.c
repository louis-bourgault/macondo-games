#include "program.h"
#include "fs.h"
#include "lfs.h"
#include <limits.h>

typedef struct {
    bool active;
    uint32_t id;
    lfs_file_t file;
    uint32_t expected_size;
    uint32_t received_size;
    uint8_t base64_quartet[4];
    uint8_t base64_quartet_len;
    bool base64_finished;
} upload_state_t;

static upload_state_t upload;
static uint32_t next_upload_id = 1;

static uint32_t allocate_upload_id(void) {
    uint32_t id = next_upload_id;
    next_upload_id = id == INT32_MAX ? 1 : id + 1;
    return id;
}

static int base64_value(uint8_t c) {
    if (c >= 'A' && c <= 'Z') {
        return c - 'A';
    }
    if (c >= 'a' && c <= 'z') {
        return c - 'a' + 26;
    }
    if (c >= '0' && c <= '9') {
        return c - '0' + 52;
    }
    if (c == '+') {
        return 62;
    }
    if (c == '/') {
        return 63;
    }
    if (c == '=') {
        return 64;
    }
    return -1;
}

static int abort_upload(int error) {
    int close_error = lfs_file_close(&lfs, &upload.file);
    upload.active = false;
    return close_error < 0 ? close_error : error;
}

static int write_decoded(const uint8_t *data, size_t length, uint32_t *written_total) {
    lfs_ssize_t written = lfs_file_write(&lfs, &upload.file, data, length);
    if (written < 0) {
        return (int)written;
    }
    upload.received_size += (uint32_t)written;
    *written_total += (uint32_t)written;
    return (size_t)written == length ? 0 : LFS_ERR_IO;
}

int file_begin(const char *filename, uint32_t expected_size, uint32_t *upload_id) {
    if (filename == NULL || filename[0] == '\0' || upload_id == NULL ||
        expected_size > LFS_FILE_MAX) {
        return LFS_ERR_INVAL;
    }
    if (upload.active) {
        return LFS_ERR_EXIST;
    }

    int err = lfs_file_open(&lfs, &upload.file, filename,
                            LFS_O_WRONLY | LFS_O_CREAT | LFS_O_TRUNC);
    if (err < 0) {
        return err;
    }

    upload.id = allocate_upload_id();
    upload.active = true;
    upload.expected_size = expected_size;
    upload.received_size = 0;
    upload.base64_quartet_len = 0;
    upload.base64_finished = false;
    *upload_id = upload.id;
    return 0;
}

int file_write(uint32_t upload_id, uint32_t offset, const uint8_t *data, size_t length) {
    if (!upload.active || upload.id != upload_id) {
        return LFS_ERR_BADF;
    }
    if (offset != upload.received_size || (data == NULL && length != 0)) {
        return LFS_ERR_INVAL;
    }
    if (upload.base64_finished && length != 0) {
        return abort_upload(LFS_ERR_INVAL);
    }

    uint8_t decoded[192];
    size_t decoded_len = 0;
    uint32_t written_total = 0;

    for (size_t i = 0; i < length; i++) {
        if (upload.base64_finished) {
            return abort_upload(LFS_ERR_INVAL);
        }
        int value = base64_value(data[i]);
        if (value < 0) {
            return abort_upload(LFS_ERR_INVAL);
        }
        upload.base64_quartet[upload.base64_quartet_len++] = (uint8_t)value;
        if (upload.base64_quartet_len != 4) {
            continue;
        }

        uint8_t a = upload.base64_quartet[0];
        uint8_t b = upload.base64_quartet[1];
        uint8_t c = upload.base64_quartet[2];
        uint8_t d = upload.base64_quartet[3];
        uint8_t decoded_count;

        if (a == 64 || b == 64) {
            return abort_upload(LFS_ERR_INVAL);
        } else if (c == 64) {
            if (d != 64 || (b & 0x0f) != 0) {
                return abort_upload(LFS_ERR_INVAL);
            }
            decoded_count = 1;
            upload.base64_finished = true;
        } else if (d == 64) {
            if ((c & 0x03) != 0) {
                return abort_upload(LFS_ERR_INVAL);
            }
            decoded_count = 2;
            upload.base64_finished = true;
        } else {
            decoded_count = 3;
        }

        uint32_t remaining = upload.expected_size - upload.received_size;
        if (decoded_len > remaining || decoded_count > remaining - decoded_len) {
            return abort_upload(LFS_ERR_FBIG);
        }

        decoded[decoded_len++] = (uint8_t)((a << 2) | (b >> 4));
        if (decoded_count >= 2) {
            decoded[decoded_len++] = (uint8_t)((b << 4) | (c >> 2));
        }
        if (decoded_count == 3) {
            decoded[decoded_len++] = (uint8_t)((c << 6) | d);
        }
        upload.base64_quartet_len = 0;

        if (decoded_len == sizeof(decoded)) {
            int err = write_decoded(decoded, decoded_len, &written_total);
            if (err < 0) {
                return abort_upload(err);
            }
            decoded_len = 0;
        }
    }

    if (decoded_len != 0) {
        int err = write_decoded(decoded, decoded_len, &written_total);
        if (err < 0) {
            return abort_upload(err);
        }
    }
    return (int)written_total;
}

int file_end(uint32_t upload_id) {
    if (!upload.active || upload.id != upload_id) {
        return LFS_ERR_BADF;
    }
    if (upload.base64_quartet_len != 0 ||
        upload.received_size != upload.expected_size) {
        return LFS_ERR_INVAL;
    }
    int err = lfs_file_close(&lfs, &upload.file);
    upload.active = false;
    return err;
}

int file_cancel(uint32_t upload_id) {
    if (!upload.active || upload.id != upload_id) {
        return LFS_ERR_BADF;
    }
    int err = lfs_file_close(&lfs, &upload.file);
    upload.active = false;
    return err;
}