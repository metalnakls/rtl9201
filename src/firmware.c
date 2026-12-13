#include "rtl.h"

#include <CommonCrypto/CommonDigest.h>
#include <stdlib.h>
#include <string.h>

// The code and signed header identify the tested release. Serial numbers,
// settings outside the LED field and complete device images are never shipped.
const Profile rtl9201_vb = {
    .header_hash = "646f54b7fb1dded698ede886b8e48c9b61fed31dad9bf41e4267f962c2f5bc1c",
    .code_hash   = "acb6ab125edaddfca073ac00b361b0c951b8c090271dc8433dd47a835f7dc06c"
};
static const uint8_t version[20] = {
    1,0,0,0, 34,0,0,0, 29,0,0,0, 0xb8,0x27,0x2c,0x7b, 1,0xfe,0x34,1
};
static const uint8_t chip[4] = {0x13,0x60,0x85,0};

void digest(const uint8_t *bytes, size_t count, char out[HASH_LEN + 1]) {
    const char hex[] = "0123456789abcdef";
    uint8_t hash[CC_SHA256_DIGEST_LENGTH];
    CC_SHA256(bytes, (CC_LONG)count, hash);
    for (size_t i = 0; i < sizeof(hash); i++) {
        out[i * 2] = hex[hash[i] >> 4];
        out[i * 2 + 1] = hex[hash[i] & 15];
    }
    out[HASH_LEN] = 0;
}

static void progress(Session *s, const char *text) {
    if (s->progress) s->progress(text);
}

static bool cancelled(Session *s, Error *e) {
    if (!s->cancel || !*s->cancel) return false;
    fail(e, "Cancelled before programming.");
    return true;
}

static bool vendor(Bus *bus, bool input, uint8_t sub, uint32_t address,
                   uint8_t *data, size_t size, Error *e) {
    uint8_t cdb[16] = {input ? 0xe2 : 0xe3, 0, 0, 0, sub};
    for (int i = 0; i < 4; ++i) {
        cdb[8+i] = (uint8_t)(address >> (8*i));
        cdb[12+i] = (uint8_t)(size >> (8*i));
    }
    Status status = command(bus, cdb, sizeof(cdb), input, data, size, e);
    if (status == CHECK_CONDITION)
        return fail(e, "Bridge rejected command %02x/%02x.", cdb[0], sub);
    return status == GOOD;
}

static uint64_t big_endian(const uint8_t *p, unsigned n) {
    uint64_t value = 0;
    for (unsigned i = 0; i < n; ++i) value = value << 8 | p[i];
    return value;
}

static bool check_media(Session *s, Error *e) {
    Bus *bus = s->bus;
    const uint8_t inquiry[6] = {0x12,0,0,0,36,0};
    uint8_t id[36] = {0};
    Status status = command(bus, inquiry, sizeof(inquiry), true, id, sizeof(id), e);
    if (status == PROTOCOL_ERROR) return false;
    if (status != GOOD || id[0] != 0)
        return fail(e, "Unexpected storage interface. Nothing was written.");
    if (s->media.bytes) {
        // READ CAPACITY(16) works above 2 TiB. Only the first 16 bytes are
        // needed. Never send a block write, TRIM or an ATA pass-through.
        const uint8_t read_capacity[16] = {0x9e,0x10,0,0,0,0,0,0,0,0,0,0,0,16,0,0};
        uint8_t result[16] = {0};
        status = command(bus, read_capacity, 16, true, result, sizeof(result), e);
        if (status == PROTOCOL_ERROR) return false;
        uint64_t last = big_endian(result, 8);
        uint64_t block = big_endian(result + 8, 4);
        if (status != GOOD || !block || block != s->media.block ||
            s->media.bytes % block || last != s->media.bytes / block - 1)
            return fail(e, "The disk changed or is not ready. No flash write was attempted.");
        return true;
    }
    if (s->media.block || memcmp(id+8, "Realtek RTL9201         ", 24))
        return fail(e, "The disk changed during USB capture. Try again.");

    // A disconnected SATA target on this firmware rejects READ CAPACITY(10).
    // A timeout, malformed status or an arbitrary SCSI error is not proof.
    const uint8_t capacity[10] = {0x25}, sense[6] = {3,0,0,0,18,0};
    uint8_t buf[18] = {0};
    status = command(bus, capacity, sizeof(capacity), true, buf, 8, e);
    if (status == PROTOCOL_ERROR) return false;
    if (status == GOOD) return fail(e, "A disk responded. Remove it before using this tool.");
    status = command(bus, sense, sizeof(sense), true, buf, sizeof(buf), e);
    if (status == PROTOCOL_ERROR) return false;
    if (status != GOOD || (buf[0] & 0x7f) != 0x70 || buf[7] < 6 || buf[13] != 0 ||
        !(((buf[2] & 15) == 5 && buf[12] == 0x20) ||
          ((buf[2] & 15) == 2 && buf[12] == 0x3a)))
        return fail(e, "Could not verify an empty SATA bay (sense %02x/%02x/%02x).",
                    buf[2] & 15, buf[12], buf[13]);
    return true;
}

static bool identify(Bus *bus, Error *e) {
    uint8_t v[sizeof(version)], mode, flash[4];
    if (!vendor(bus, true, 0xa5, 0, v, sizeof(v), e)) return false;
    if (memcmp(v, version, sizeof(v)))
        return fail(e, "Unsupported firmware %u.%u.%u. Expected the tested 1.34.29 build.",
                    v[0], v[4], v[8]);
    if (!vendor(bus, true, 0xa6, 0, &mode, 1, e)) return false;
    if (mode != 1) return fail(e, "Bridge is not running its main firmware.");
    if (!vendor(bus, true, 0xc2, 0, flash, sizeof(flash), e)) return false;
    if (memcmp(chip, flash, sizeof(chip))) return fail(e, "Unsupported flash chip.");
    return true;
}

static bool read_region(Session *s, size_t offset, size_t count, uint8_t *out,
                        bool verifying, Error *e) {
    if (offset > FLASH_SIZE || count > FLASH_SIZE - offset || count % PAGE)
        return fail(e, "Invalid flash range.");
    for (size_t i = 0; i < count; i += PAGE) {
        if (!verifying && cancelled(s, e)) return false;
        uint32_t addr = 0xac000000u + (uint32_t)(offset + i);
        if (!vendor(s->bus, true, 0x92, addr, out + i, PAGE, e)) return false;
    }
    return true;
}

static bool zeros(const uint8_t *data, size_t n) {
    for (size_t i = 0; i < n; ++i) if (data[i]) return false;
    return true;
}

// The RTL9201 parser uses a tag-specific field width. In particular 0x19
// consumes 15 bytes. A search for the byte pair 09 03 can hit string data.
static bool led_offset(const Profile *profile, const uint8_t *image, size_t *led, Error *e) {
    char hash[HASH_LEN+1];
    digest(image + HEADER, CONFIG - HEADER, hash);
    if (strcmp(hash, profile->header_hash)) return fail(e, "Unrecognized firmware header.");
    digest(image + CODE, CODE_SIZE, hash);
    if (strcmp(hash, profile->code_hash)) return fail(e, "Firmware code hash does not match.");
    bool seen[256] = {0};
    size_t i = CONFIG, end = HEADER + SECTOR;
    while (i < end && image[i]) {
        uint8_t tag = image[i++];
        if (seen[tag] || i == end) return fail(e, "Duplicate or truncated setting %02x.", tag);
        seen[tag] = true;
        const uint8_t *v = image + i;
        size_t n = 1;
        switch (tag) {
            case 3: case 4: n = 2; break;
            case 5: case 6: case 7: n = v[0]; break;
            case 8: case 9: case 0x15: case 0x21: case 0x23: break;
            case 0x19: n = 15; break;
            default: return fail(e, "Unverified board setting %02x.", tag);
        }
        if (!n || n > end - i) return fail(e, "Invalid setting length.");
        if ((tag == 3 && (v[0] != 0xda || v[1] != 0x0b)) ||
            (tag == 4 && (v[0] != 1 || v[1] != 0x92)))
            return fail(e, "USB identity mismatch inside the settings.");
        if (tag >= 5 && tag <= 7 && (n < 4 || n % 2 || n > 64 || v[1] != 3))
            return fail(e, "Invalid USB string descriptor.");
        if (tag == 9) {
            if (v[0] != 3 && v[0] != 0) return fail(e, "Unverified LED output mask.");
            *led = i;
        }
        if (tag == 0x19 && (v[0] != 8 || !zeros(v + 1, 14)))
            return fail(e, "Unsupported LED wiring profile.");
        i += n;
    }
    if (i == end || !zeros(image + i, end - i) ||
        !seen[3] || !seen[4] || !seen[9] || !seen[0x19])
        return fail(e, "Incomplete RTL9201 settings. No changes made.");
    return true;
}

static Outcome execute(Session *s, bool on, bool dry_run, uint8_t *first, uint8_t *other, Error *e) {
    if (cancelled(s, e) || !check_media(s, e) || !identify(s->bus, e)) return FAILED;
    progress(s, "I'm checking your case");
    if (!read_region(s, 0, FLASH_SIZE, first, false, e) ||
        !read_region(s, 0, FLASH_SIZE, other, false, e)) return FAILED;
    if (memcmp(first, other, FLASH_SIZE)) {
        fail(e, "Flash reads disagree. No changes made.");
        return FAILED;
    }
    size_t led = 0;
    if (!led_offset(s->profile, first, &led, e)) return FAILED;
    const uint8_t target = on ? 3 : 0;
    if (first[led] == target) return ALREADY_SET;
    if (dry_run) return WOULD_CHANGE;
    char before[HASH_LEN+1], after[HASH_LEN+1];
    digest(first, FLASH_SIZE, before);
    other[led] = target;
    digest(other, FLASH_SIZE, after);
    if (cancelled(s, e) || !s->save(first, before, after, e)) return FAILED;

    // Check the same connection and settings again after durable local storage.
    uint8_t sector[SECTOR];
    if (!identify(s->bus, e) || !check_media(s, e) ||
        !read_region(s, HEADER, SECTOR, sector, false, e)) return FAILED;
    if (memcmp(sector, first + HEADER, SECTOR)) {
        fail(e, "Settings changed during backup.");
        return FAILED;
    }
    if (cancelled(s, e)) return FAILED;
    progress(s, "I'm changing the LED. Stay plugged in");
    uint8_t header[96];
    if (!vendor(s->bus, true, 0x92, 0xac004000u, header, sizeof(header), e)) return FAILED;
    if (memcmp(header, first + HEADER, sizeof(header))) {
        fail(e, "Header changed before programming.");
        return FAILED;
    }
    if (cancelled(s, e)) return FAILED;
    // The target address is latched separately. The data command uses address 0.
    // After this point finish verification even if the user pressed Ctrl-C.
    uint8_t address[4] = {0,0x40,0,0xac};
    if (!vendor(s->bus, false, 0x10, 0xac004000u, address, sizeof(address), e))
        return FAILED;
    if (!vendor(s->bus, false, 0x11, 0, other + HEADER, SECTOR, e)) return UNCERTAIN;
    progress(s, "I'm checking every byte");
    if (!read_region(s, 0, FLASH_SIZE, first, true, e)) return UNCERTAIN;
    digest(first, FLASH_SIZE, before);
    if (memcmp(first, other, FLASH_SIZE) || strcmp(before, after)) {
        fail(e, "Full flash verification failed.");
        return UNCERTAIN;
    }
    return VERIFIED;
}

Outcome set_led(Session *s, bool on, bool dry_run, Error *e) {
    uint8_t *images = malloc(2 * FLASH_SIZE);
    if (!images) {
        fail(e, "Could not allocate memory for verification.");
        return FAILED;
    }
    Outcome outcome = execute(s, on, dry_run, images, images + FLASH_SIZE, e);
    free(images);
    return outcome;
}
