#ifndef RIP_H
#define RIP_H

#include <windows.h>

#include "disc.h"
#include "fatx_name.h"
#include "layout.h"
#include "path.h"
#include "split.h"

enum rip_state {
    RIP_RUNNING,
    RIP_DONE,
    RIP_FAILED,
};

enum rip_error_kind {
    RIP_ERR_NONE,
    RIP_ERR_PATH_TOO_LONG,
    RIP_ERR_CREATE_DIR,
    RIP_ERR_EXISTS,
    RIP_ERR_FREE_SPACE_QUERY,
    RIP_ERR_NO_SPACE,
    RIP_ERR_CREATE_FILE,
    RIP_ERR_WRITE,
    RIP_ERR_WRITER_START,
    RIP_ERR_NO_MEMORY,
    RIP_ERR_DISC,
};

struct rip_error {
    enum rip_error_kind kind;
    DWORD win32;
    struct disc_error disc;
    struct byte_count needed;
    struct byte_count available;
};

/* Writes one buffer on its own thread while the next chunk is read. */
struct rip_writer {
    HANDLE thread;
    HANDLE ready;
    HANDLE done;
    bool busy;
    volatile bool quit;
    HANDLE file;
    const uint8_t *data;
    DWORD len;
    BOOL ok;
    DWORD error;
};

struct rip {
    struct disc *disc;
    const struct layout *layout;
    char dir[PATH_MAX_LEN];
    char stem[FATX_STEM_MAX + 1];
    struct byte_count total;
    struct byte_count done;
    struct split_part_count parts;
    struct split_part_index part;
    HANDLE file;
    struct rip_writer writer;
    /* Two write batches: one is filled from the disc while the writer holds the other. */
    uint8_t *batch[2];
    int buffer;
    struct byte_count buffered;
    /* Xbox security sectors, refused by the drive and written as zeros. */
    struct sector_count zero_filled;
    /* What this rip created, so cleanup never touches older files. */
    bool created_dir;
    uint32_t created_parts;
    DWORD start_tick;
    struct rip_error error;
};

/* Creates <root>\<stem> and the first part file. The layout describes the
 * image and must outlive the rip. */
struct rip_error rip_begin(struct rip *r, struct disc *disc, const struct layout *layout, const char *root,
                           const char *stem);

/* Copies one chunk. On RIP_FAILED the reason is in r->error. */
enum rip_state rip_step(struct rip *r);

/* Closes and deletes the folder and part files this rip created. */
void rip_abort(struct rip *r);

struct duration_ms rip_elapsed(const struct rip *r);

/* Full path of the part file at index. */
bool rip_part_path(const struct rip *r, struct split_part_index index, char *out, size_t cap);

void rip_describe(struct rip_error err, char *out, size_t cap);

#endif
