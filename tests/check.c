#include "check.h"

int check_failures;

static char *path_in(const char *dir, const char *name, const char *ext)
{
    static char path[512];
    snprintf(path, sizeof(path), "%s/%s%s", dir, name, ext);
    return path;
}

uint8_t *read_fixture(const char *name, size_t *len)
{
    const char *path = path_in(FIXTURE_DIR, name, "");
    FILE *f = fopen(path, "rb");
    if (!f) {
        fprintf(stderr, "cannot open fixture %s\n", path);
        exit(2);
    }
    fseek(f, 0, SEEK_END);
    *len = (size_t)ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t *buf = malloc(*len);
    if (fread(buf, 1, *len, f) != *len) {
        fprintf(stderr, "short read on %s\n", path);
        exit(2);
    }
    fclose(f);
    return buf;
}

void check_snapshot(const char *name, const char *text)
{
    const char *path = path_in(SNAPSHOT_DIR, name, ".txt");
    const char *update = getenv("UPDATE_SNAPSHOTS");
    if (update && strcmp(update, "1") == 0) {
        FILE *f = fopen(path, "wb");
        fputs(text, f);
        fclose(f);
        return;
    }
    FILE *f = fopen(path, "rb");
    if (!f) {
        fprintf(stderr, "missing snapshot %s; run with UPDATE_SNAPSHOTS=1\n", path);
        check_failures++;
        return;
    }
    static char stored[65536];
    size_t n = fread(stored, 1, sizeof(stored) - 1, f);
    stored[n] = '\0';
    fclose(f);
    if (strcmp(stored, text) != 0) {
        fprintf(stderr, "snapshot %s differs. actual:\n%s", path, text);
        check_failures++;
    }
}
