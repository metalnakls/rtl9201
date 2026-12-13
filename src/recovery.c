#include "rtl.h"

#include <errno.h>
#include <fcntl.h>
#include <pwd.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static int private_child(int parent, const char *name, bool strict) {
    if (mkdirat(parent, name, 0700) && errno != EEXIST) return -1;
    int fd = openat(parent, name, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
    if (fd < 0) return -1;
    struct stat st;
    if (fstat(fd, &st) || st.st_uid != geteuid() || (st.st_mode & (strict ? 077 : 022))) {
        close(fd);
        errno = EPERM;
        return -1;
    }
    return fd;
}

static bool check_copy(int fd, const uint8_t *image) {
    struct stat st;
    if (fstat(fd, &st) || !S_ISREG(st.st_mode) || st.st_size != FLASH_SIZE ||
        st.st_nlink != 1 || st.st_uid != geteuid() || (st.st_mode & 077)) return false;
    uint8_t data[SECTOR];
    for (size_t i = 0; i < FLASH_SIZE; i += sizeof(data)) {
        ssize_t n = pread(fd, data, sizeof(data), (off_t)i);
        if (n != (ssize_t)sizeof(data) || memcmp(data, image + i, sizeof(data))) return false;
    }
    return true;
}

static void filename(char name[144], const char *before, const char *after) {
    snprintf(name, 144, "%s-to-%s.bin", before, after);
}

// One immutable original per transition. The two hashes in its name let a
// reader verify both versions without an extra copy of the proposed image.
bool save_at(int directory, const uint8_t *image, const char *before, const char *after, Error *e) {
    char name[144], computed[HASH_LEN+1];
    digest(image, FLASH_SIZE, computed);
    if (strcmp(before, computed) || strlen(after) != HASH_LEN ||
        strspn(after, "0123456789abcdef") != HASH_LEN)
        return fail(e, "Invalid recovery digest.");
    filename(name, before, after);
    int flags = O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK;
    int fd = openat(directory, name, flags | O_WRONLY | O_CREAT | O_EXCL, 0600);
    if (fd >= 0) {
        size_t used = 0;
        while (used < FLASH_SIZE) {
            ssize_t n = write(fd, image + used, FLASH_SIZE - used);
            if (n < 0 && errno == EINTR) continue;
            if (n <= 0) break;
            used += (size_t)n;
        }
        bool synced = used == FLASH_SIZE && fcntl(fd, F_FULLFSYNC) == 0;
        if (close(fd) || !synced || fsync(directory))
            return fail(e, "Could not persist the recovery file. Flash untouched.");
    } else if (errno != EEXIST) {
        return fail(e, "Cannot create recovery file (%s).", strerror(errno));
    }
    fd = openat(directory, name, flags | O_RDONLY);
    if (fd < 0) return fail(e, "Cannot reopen the recovery file.");
    bool ok = check_copy(fd, image);
    close(fd);
    if (!ok) return fail(e, "Recovery file is unsafe or incomplete. Flash untouched.");
    return true;
}

bool save_original(const uint8_t *image, const char *before, const char *after, Error *e) {
    struct passwd *owner = getpwuid(geteuid());
    if (!owner || geteuid() != 0) return fail(e, "Expected a root-owned recovery folder.");
    int dir = open(owner->pw_dir, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
    if (dir < 0) return fail(e, "Cannot open the local administrator home.");
    const char *components[] = {"Library", "Application Support", "rtl9201"};
    for (size_t i = 0; i < 3; ++i) {
        int sub = private_child(dir, components[i], i == 2);
        close(dir);
        if (sub < 0) return fail(e, "Cannot secure the recovery directory.");
        dir = sub;
    }
    bool ok = save_at(dir, image, before, after, e);
    close(dir);
    if (ok && !isatty(STDOUT_FILENO)) {
        char name[144];
        filename(name, before, after);
        fprintf(stderr, "Recovery image verified at %s/Library/Application Support/rtl9201/%s\n",
                owner->pw_dir, name);
    }
    return ok;
}
