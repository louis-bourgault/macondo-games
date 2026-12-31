#include "program.h"
#include "fs.h"
#include "lfs.h"
#include <limits.h>
#include <stdio.h>
#include <string.h>

#define PROGRAM_PATH_MAX 258

typedef struct {
    bool active;
    uint32_t id;
    lfs_file_t file;
    char filename[PROGRAM_PATH_MAX];
    const char *temp_path;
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
    int remove_error = lfs_remove(&lfs, upload.temp_path);
    upload.active = false;
    return close_error < 0 ? close_error : (remove_error < 0 ? remove_error : error);
}

// Code files live directly in the filesystem root.  Restricting this API to
// Python identifiers prevents the sync clients from reading or deleting image
// data, temporary files, or arbitrary LittleFS paths.
static bool valid_code_filename(const char *filename) {
    if (filename == NULL || filename[0] == '\0') {
        return false;
    }
    size_t len = strlen(filename);
    if (len <= 3 || len > 255 || strcmp(filename + len - 3, ".py") != 0) {
        return false;
    }
    for (size_t i = 0; i < len - 3; i++) {
        char c = filename[i];
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
              c == '_' || (i != 0 && c >= '0' && c <= '9'))) {
            return false;
        }
    }
    return true;
}

static int code_path(const char *filename, char *path, size_t capacity) {
    if (!valid_code_filename(filename) || capacity < strlen(filename) + 2) {
        return LFS_ERR_INVAL;
    }
    path[0] = '/';
    strcpy(path + 1, filename);
    return 0;
}

static bool valid_image_filename(const char *filename) {
    if (filename == NULL || filename[0] == '\0' || strcmp(filename, ".") == 0 ||
        strcmp(filename, "..") == 0 || strlen(filename) > 252) {
        return false;
    }
    for (size_t i = 0; filename[i] != '\0'; i++) {
        char c = filename[i];
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
              (c >= '0' && c <= '9') || c == '_' || c == '-' ||
              (i != 0 && c == '.'))) {
            return false;
        }
    }
    return true;
}

static int invalidate_manifest(void) {
    int err = lfs_remove(&lfs, PROGRAM_MANIFEST_PATH);
    return err == LFS_ERR_NOENT ? 0 : err;
}

// Count published assets, including files left over from an interrupted sync.
static int count_assets_in(const char *path, bool images, unsigned *count) {
    lfs_dir_t dir;
    int err = lfs_dir_open(&lfs, &dir, path);
    if (err == LFS_ERR_NOENT) return 0;
    if (err < 0) return err;
    struct lfs_info info;
    while ((err = lfs_dir_read(&lfs, &dir, &info)) > 0) {
        if (info.type == LFS_TYPE_REG &&
            (images ? strcmp(info.name, ".ferret-upload.tmp") != 0 : valid_code_filename(info.name))) {
            (*count)++;
        }
    }
    int close_err = lfs_dir_close(&lfs, &dir);
    return err < 0 ? err : close_err;
}

static int check_asset_limit(const char *path) {
    struct lfs_info info;
    int err = lfs_stat(&lfs, path, &info);
    if (err == 0) return 0;
    if (err != LFS_ERR_NOENT) return err;
    unsigned count = 0;
    err = count_assets_in("/", false, &count);
    if (err < 0) return err;
    err = count_assets_in("/img", true, &count);
    if (err < 0) return err;
    return count >= MAX_MANIFEST_ENTRIES ? LFS_ERR_NOSPC : 0;
}

// file_begin is also used for raw RGB565 assets. These use a distinct,
// non-listable namespace so the Python source manifest and delete operation
// can never reach them.
static int upload_path(const char *filename, char *path, size_t capacity,
                       const char **temp_path, uint32_t *max_size) {
    if (filename != NULL && strcmp(filename, PROGRAM_MANIFEST_PATH) == 0 &&
        strlen(filename) + 1 <= capacity) {
        strcpy(path, filename);
        *temp_path = "/.ferret-upload.tmp";
        *max_size = PROGRAM_MANIFEST_MAX;
        return 0;
    }
    if (valid_code_filename(filename)) {
        if (code_path(filename, path, capacity) < 0) {
            return LFS_ERR_INVAL;
        }
        *temp_path = "/.ferret-upload.tmp";
        *max_size = PROGRAM_MAX_FILE_SIZE;
        return 0;
    }
    static const char image_prefix[] = "/img/";
    if (filename != NULL && strncmp(filename, image_prefix, sizeof(image_prefix) - 1) == 0 &&
        valid_image_filename(filename + sizeof(image_prefix) - 1) &&
        strlen(filename) + 1 <= capacity) {
        int err = lfs_mkdir(&lfs, "/img");
        if (err < 0 && err != LFS_ERR_EXIST) {
            return err;
        }
        strcpy(path, filename);
        *temp_path = "/img/.ferret-upload.tmp";
        // The editor restricts dimensions to 240x240 RGB565.
        *max_size = 240u * 240u * 2u;
        return 0;
    }
    return LFS_ERR_INVAL;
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
    char path[PROGRAM_PATH_MAX];
    const char *temp_path;
    uint32_t max_size;
    if (upload.active) {
        return LFS_ERR_EXIST;
    }
    if (upload_id == NULL ||
        upload_path(filename, path, sizeof(path), &temp_path, &max_size) < 0 ||
        expected_size > max_size) {
        return LFS_ERR_INVAL;
    }
    if (strcmp(path, PROGRAM_MANIFEST_PATH) != 0) {
        int err = check_asset_limit(path);
        if (err < 0) return err;
    }
    // Never truncate the published file until all decoded bytes have arrived.
    // The only in-progress file is hidden from the Python-file manifest.
    int err = lfs_file_open(&lfs, &upload.file, temp_path,
                            LFS_O_WRONLY | LFS_O_CREAT | LFS_O_TRUNC);
    if (err < 0) {
        return err;
    }

    upload.id = allocate_upload_id();
    strcpy(upload.filename, path);
    upload.temp_path = temp_path;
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
        return abort_upload(LFS_ERR_INVAL);
    }
    int err = lfs_file_close(&lfs, &upload.file);
    upload.active = false;
    if (err < 0) {
        lfs_remove(&lfs, upload.temp_path);
        return err;
    }
    if (strcmp(upload.filename, PROGRAM_MANIFEST_PATH) != 0) {
        err = invalidate_manifest();
        if (err < 0) {
            lfs_remove(&lfs, upload.temp_path);
            return err;
        }
    }
    err = lfs_rename(&lfs, upload.temp_path, upload.filename);
    if (err < 0) {
        lfs_remove(&lfs, upload.temp_path);
    }
    return err;
}

int file_cancel(uint32_t upload_id) {
    if (!upload.active || upload.id != upload_id) {
        return LFS_ERR_BADF;
    }
    return abort_upload(0);
}

int file_manifest(char *buffer, size_t capacity) {
    if (buffer == NULL || capacity == 0) {
        return LFS_ERR_INVAL;
    }
    lfs_file_t file;
    int err = lfs_file_open(&lfs, &file, PROGRAM_MANIFEST_PATH, LFS_O_RDONLY);
    if (err == LFS_ERR_NOENT) return 0;
    if (err < 0) return err;
    lfs_soff_t size = lfs_file_size(&lfs, &file);
    if (size < 0 || (size_t)size > capacity) {
        lfs_file_close(&lfs, &file);
        return size < 0 ? (int)size : LFS_ERR_NOSPC;
    }
    lfs_ssize_t read = lfs_file_read(&lfs, &file, buffer, (lfs_size_t)size);
    err = lfs_file_close(&lfs, &file);
    if (read < 0) return (int)read;
    if (err < 0) return err;
    return read == size ? (int)read : LFS_ERR_IO;
}

int file_delete(const char *filename) {
    char path[PROGRAM_PATH_MAX];
    int err = code_path(filename, path, sizeof(path));
    if (err < 0) {
        return err;
    }
    err = invalidate_manifest();
    if (err < 0) return err;
    return lfs_remove(&lfs, path);
}
