#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <signal.h>

enum {
    VENDOR = 0x0bda, PRODUCT = 0x9201, RELEASE = 0x221d,
    FLASH_SIZE = 512 * 1024, SECTOR = 4096, HEADER = 0x4000,
    CONFIG = 0x4800, CODE = 0x6000, CODE_SIZE = 0x70000,
    PAGE = 1024, HASH_LEN = 64
};

typedef struct { char text[512]; } Error;
bool fail(Error *, const char *, ...) __attribute__((format(printf, 2, 3)));

typedef enum { TRANSFER_OK, STALLED, IO_FAILED } Transfer;
typedef struct {
    void *context;
    Transfer (*bulk)(void *, bool input, uint8_t *, size_t, size_t *, Error *);
    bool (*clear_input)(void *, Error *);
    uint32_t tag;
} Bus;

typedef struct {
    uint8_t configuration, interface, alternate, input, output;
} Endpoints;
bool parse_endpoints(const uint8_t *, size_t, Endpoints *, Error *);

typedef enum { GOOD, CHECK_CONDITION, PROTOCOL_ERROR } Status;
Status command(Bus *, const uint8_t *, size_t, bool input, uint8_t *, size_t, Error *);

typedef struct {
    const char *header_hash;
    const char *code_hash;
} Profile;
extern const Profile rtl9201_vb;
void digest(const uint8_t *, size_t, char out[HASH_LEN + 1]);

// The caller passes a storage implementation, never a firmware file or address.
typedef bool (*SaveOriginal)(const uint8_t *, const char *, const char *, Error *);
typedef enum { FAILED, ALREADY_SET, WOULD_CHANGE, VERIFIED, UNCERTAIN } Outcome;
// Size and block size come from the physical whole IOMedia before USB capture.
// Both zero means the registry showed an empty enclosure.
typedef struct { uint64_t bytes; uint32_t block; } Media;
typedef struct {
    Bus *bus;
    const Profile *profile;
    SaveOriginal save;
    volatile sig_atomic_t *cancel;
    void (*progress)(const char *);
    Media media;
} Session;

Outcome set_led(Session *, bool on, bool dry_run, Error *);
bool save_at(int directory, const uint8_t *, const char *, const char *, Error *);
bool save_original(const uint8_t *, const char *, const char *, Error *);
