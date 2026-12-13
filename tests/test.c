#include "rtl.h"

#include <assert.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static const uint8_t version[] = {1,0,0,0, 34,0,0,0, 29,0,0,0, 0xb8,0x27,0x2c,0x7b, 1,0xfe,0x34,1};
static const uint8_t chip[] = {0x13,0x60,0x85,0};
static uint8_t original[FLASH_SIZE], expected[FLASH_SIZE];
static Profile profile;
static char code[65], header[65];
static size_t led;
static volatile sig_atomic_t stopped;
static bool turn_on;
static Media media;

typedef enum {
    NORMAL, DISK, WRONG_NAME, SENSE, SHORT_SENSE, BOOT, RELEASE_BAD, FLASH_BAD,
    BAD_TAG, BAD_SIGNATURE, BAD_RESIDUE, BAD_CSW, BAD_LENGTH, WRITE_ERROR, SHORT_WRITE,
    STALL_IN, STALL_OUT, STALL_STATUS, BROKEN_READ, CHANGE_BETWEEN_READS,
    SAVE_FAIL, CHANGE_BEFORE_LATCH, WRONG_UNLOCK_HEADER, LATCH_FAIL,
    DROPPED_RESULT, CORRUPT_SECTOR, NEIGHBOR_CHANGED, AFTER_IO, READ_CANCEL,
    SAVE_CANCEL, WRITE_CANCEL, DISK_INSERTED, READ_CAP_STALL
} Fault;

static struct {
    uint8_t image[FLASH_SIZE], cbw[31], data[SECTOR];
    int step, status, saves, programs, latches, enables, inquiries, clears;
    unsigned reads;
    uint32_t tag;
    bool input, stalled;
    size_t length, residue;
    Fault fault;
} dev;

static uint32_t u32(const uint8_t *p) {
    return p[0] | (uint32_t)p[1]<<8 | (uint32_t)p[2]<<16 | (uint32_t)p[3]<<24;
}

static void fixture(void) {
    for (size_t i = 0; i < FLASH_SIZE; ++i) original[i] = (uint8_t)(i * 13 + i / 1024);
    memset(original + CONFIG, 0, HEADER + SECTOR - CONFIG);
    memcpy(original + HEADER + 0x4c, version, sizeof(version));
    // Include a misleading 09 03 pair in an unrelated USB descriptor.
    const uint8_t config[] = {
        3,0xda,0x0b,4,0x01,0x92, 7,6,3,9,3,'A',0, 0x15,10, 9,3,
        0x19,8,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0x21,1
    };
    memcpy(original + CONFIG, config, sizeof(config));
    led = CONFIG + 16;
    assert(original[led] == 3);
    memcpy(expected, original, FLASH_SIZE);
    expected[led] = 0;
    digest(original + HEADER, CONFIG - HEADER, header);
    digest(original + CODE, CODE_SIZE, code);
    profile = (Profile){header, code};
}

static void reset(Fault f) {
    memset(&dev, 0, sizeof(dev));
    memcpy(dev.image, original, FLASH_SIZE);
    dev.fault = f;
    stopped = 0;
}

static void prepare_data(void) {
    const uint8_t *c = dev.cbw + 15;
    uint32_t addr = u32(c + 8);
    Fault f = dev.fault;
    dev.status = 0;
    dev.residue = 0;
    memset(dev.data, 0, sizeof(dev.data));
    if (c[0] == 0x9e) {
        assert(media.bytes && c[1] == 0x10 && c[13] == 16 && dev.length == 16);
        uint64_t last = media.bytes / media.block - 1;
        if (f == DISK_INSERTED && dev.inquiries > 1) last++;
        for (int i = 0; i < 8; ++i) dev.data[7-i] = (uint8_t)(last >> (8*i));
        for (int i = 0; i < 4; ++i) dev.data[11-i] = (uint8_t)(media.block >> (8*i));
    } else if (c[0] == 0x12) {
        ++dev.inquiries;
        assert(dev.length == 36 && dev.cbw[14] == 6);
        memcpy(dev.data + 8, "Realtek RTL9201         ", 24);
        if (media.bytes || f == WRONG_NAME) memcpy(dev.data + 8, "ATA     ", 8);
    } else if (c[0] == 0x25) {
        assert(dev.length == 8 && dev.cbw[14] == 10);
        if (f != DISK && !(f == DISK_INSERTED && dev.inquiries > 1)) {
            dev.status = 1;
            dev.residue = dev.length;
        }
    } else if (c[0] == 0x03) {
        assert(dev.length == 18 && dev.cbw[14] == 6);
        dev.data[0] = 0x70;
        dev.data[2] = (f == SENSE) ? 4 : 5;
        dev.data[7] = (f == SHORT_SENSE) ? 4 : 10;
        dev.data[12] = 0x20;
    } else {
        assert(c[0] == 0xe2 && dev.cbw[14] == 16 && u32(c+12) == dev.length);
        switch (c[4]) {
            case 0xa5:
                assert(dev.length == sizeof(version) && !addr);
                memcpy(dev.data, version, sizeof(version));
                if (f == RELEASE_BAD) dev.data[8]++;
                break;
            case 0xa6:
                assert(dev.length == 1 && !addr);
                dev.data[0] = (f == BOOT) ? 2 : 1;
                break;
            case 0xc2:
                assert(dev.length == 4 && !addr);
                memcpy(dev.data, chip, 4);
                if (f == FLASH_BAD) dev.data[1] = 0;
                break;
            case 0x92: {
                uint32_t off = addr - 0xac000000u;
                assert(off <= FLASH_SIZE - dev.length);
                memcpy(dev.data, dev.image + off, dev.length);
                if (dev.length == 96) {
                    assert(dev.saves == 1 && addr == 0xac004000u && dev.inquiries == 2);
                    dev.enables++;
                    if (f == WRONG_UNLOCK_HEADER) dev.data[4] ^= 1;
                } else {
                    assert(dev.length == PAGE && off % PAGE == 0);
                    dev.reads++;
                    if (f == CHANGE_BETWEEN_READS && dev.reads == 720) dev.data[4] ^= 1;
                    if (f == CHANGE_BEFORE_LATCH && dev.saves) dev.data[4] ^= 1;
                    if (f == READ_CANCEL && dev.reads == 322) stopped = 1;
                }
                break;
            }
            default: assert(!"unexpected vendor read");
        }
    }
}

static Transfer bulk(void *ctx, bool in, uint8_t *data, size_t n, size_t *done, Error *e) {
    assert(ctx == &dev);
    Fault f = dev.fault;
    *done = 0;
    if (dev.step == 0) {
        assert(!in && n == 31 && !memcmp(data,"USBC",4) && data[13] == 0);
        assert(u32(data + 4) == ++dev.tag);
        assert(data[12] == 0 || data[12] == 0x80);
        dev.input = data[12] == 0x80;
        dev.length = u32(data + 8);
        assert(dev.length <= SECTOR && dev.length > 0);
        memcpy(dev.cbw,data,n);
        dev.step = 1;
        *done = n;
        if (f == BAD_LENGTH) --*done;
        return TRANSFER_OK;
    }
    const uint8_t *c = dev.cbw + 15;
    if (dev.step == 1) {
        assert(in == dev.input && n == dev.length);
        dev.step = 2;
        if (in) {
            prepare_data();
            if ((f == BROKEN_READ && dev.reads == 9) || (f == AFTER_IO && dev.programs)) {
                fail(e, "simulated read error");
                return IO_FAILED;
            }
            if (f == STALL_IN || (c[0] == 0x25 && f == READ_CAP_STALL)) return STALLED;
            *done = n - dev.residue;
            memcpy(data, dev.data, *done);
        } else {
            assert(c[0] == 0xe3 && dev.cbw[14] == 16 && dev.enables == 1 && dev.saves == 1);
            assert(u32(c + 12) == n);
            dev.status = 0;
            dev.residue = 0;
            if (c[4] == 0x10) {
                assert(n == 4 && u32(c+8) == 0xac004000u && u32(data) == 0xac004000u);
                assert(dev.latches++ == 0);
                if (f == LATCH_FAIL) dev.status = 1;
            } else {
                assert(c[4] == 0x11 && n == SECTOR && u32(c+8) == 0);
                assert(dev.latches == 1 && dev.programs++ == 0);
                assert(!memcmp(expected + HEADER, data, n));
                if (f == STALL_OUT) return STALLED;
                if (f == WRITE_ERROR) dev.status = 1;
                else memcpy(dev.image + HEADER, data, n);
                if (f == CORRUPT_SECTOR) dev.image[led] = 0x80;
                if (f == NEIGHBOR_CHANGED) dev.image[FLASH_SIZE-1] ^= 1;
                if (f == WRITE_CANCEL) stopped = 1;
            }
            *done = f == SHORT_WRITE && dev.programs ? n - 1 : n;
        }
        return TRANSFER_OK;
    }
    assert(dev.step == 2 && in && n == 13);
    if (f == STALL_STATUS && !dev.stalled) { dev.stalled = true; return STALLED; }
    if (f == DROPPED_RESULT && dev.programs) {
        fail(e, "lost status after write");
        return IO_FAILED;
    }
    memset(data,0,n);
    memcpy(data, "USBS", 4);
    memcpy(data + 4, dev.cbw + 4, 4);
    data[8] = (uint8_t)dev.residue;
    data[12] = (uint8_t)dev.status;
    if (f == BAD_TAG) data[4]++;
    if (f == BAD_SIGNATURE) data[1] = 0;
    if (f == BAD_RESIDUE) data[8] = 1;
    if (f == BAD_CSW) data[12] = 2;
    *done = n;
    dev.step = 0;
    return TRANSFER_OK;
}

static bool clear_input(void *ctx, Error *e) {
    (void)e;
    assert(ctx == &dev);
    ++dev.clears;
    return true;
}

static bool save(const uint8_t *image, const char *before, const char *after, Error *e) {
    assert(dev.enables == 0 && dev.programs == 0 && dev.reads == 1024);
    assert(!memcmp(image, original, FLASH_SIZE) && dev.saves++ == 0);
    char hash[65];
    digest(image, FLASH_SIZE, hash);
    assert(!strcmp(hash, before));
    digest(expected, FLASH_SIZE, hash);
    assert(!strcmp(hash, after));
    if (dev.fault == SAVE_CANCEL) stopped = 1;
    return dev.fault != SAVE_FAIL || fail(e, "simulated full volume");
}

static void expect(Outcome want, bool dry_run) {
    Bus bus = {&dev, bulk, clear_input, 0};
    Session session = {&bus, &profile, save, &stopped, NULL, media};
    Error error = {0};
    Outcome actual = set_led(&session, turn_on, dry_run, &error);
    if (actual != want)
        fprintf(stderr, "fault %d: wanted %d got %d (%s)\n",dev.fault,want,actual,error.text);
    assert(actual == want);
    if (want == VERIFIED) {
        assert(dev.enables == 1 && dev.latches == 1 && dev.programs == 1);
        assert(!memcmp(expected, dev.image, FLASH_SIZE));
        assert(dev.reads == 1540);
    } else if (want == ALREADY_SET || want == WOULD_CHANGE) {
        assert(!dev.saves && !dev.enables && !dev.latches && !dev.programs);
    } else {
        assert(*error.text);
        assert(dev.programs == (want == UNCERTAIN));
    }
}

static void test_endpoints(void) {
    uint8_t raw[] = {9,2,41,0,1,1,0,0x80,50,
                     9,4,0,0,2,8,6,80,0, 7,5,0x84,2,0,2,0, 7,5,3,2,0,2,0,
                     9,4,0,1,4,8,6,98,0};
    Endpoints ep;
    Error e = {0};
    assert(parse_endpoints(raw, sizeof(raw), &ep, &e));
    assert(ep.input == 0x84 && ep.output == 3 && !ep.alternate);
    for (size_t n = 0; n < sizeof(raw); ++n) assert(!parse_endpoints(raw, n, &ep, &e));
    raw[27] = 0x81;
    assert(!parse_endpoints(raw, sizeof(raw), &ep, &e));
    raw[27] = 3;
    raw[18] = 0;
    assert(!parse_endpoints(raw, sizeof(raw), &ep, &e));
    raw[18] = 7;
    raw[16] = 98;
    assert(!parse_endpoints(raw, sizeof(raw), &ep, &e));
    puts("PASS  USB descriptor selection and bounds");
}

static void test_recovery(void) {
    char dir[] = "build/recovery-test.XXXXXX";
    assert(mkdtemp(dir));
    int fd = open(dir,O_DIRECTORY|O_RDONLY);
    assert(fd >= 0);
    Error e = {0};
    char h[65], h2[65], name[144];
    digest(original, FLASH_SIZE, h);
    digest(expected, FLASH_SIZE, h2);
    snprintf(name, sizeof(name), "%s-to-%s.bin", h, h2);
    assert(save_at(fd, original, h, h2, &e));
    assert(save_at(fd, original, h, h2, &e));
    assert(!save_at(fd, original, h, "../escape", &e));
    int f = openat(fd, name, O_WRONLY);
    assert(f >= 0 && !ftruncate(f, 5) && !close(f));
    assert(!save_at(fd, original, h, h2, &e));
    assert(!unlinkat(fd, name, 0));
    assert(!symlinkat("not-a-file", fd, name));
    assert(!save_at(fd, original, h, h2, &e));
    assert(!unlinkat(fd, name, 0));
    assert(!close(fd) && !rmdir(dir));
    puts("PASS  recovery persistence, collisions and symlinks");
}

static void direction(void) {
    reset(NORMAL); expect(WOULD_CHANGE, true);
    reset(NORMAL); expect(VERIFIED, false);
    reset(NORMAL); memcpy(dev.image, expected, FLASH_SIZE); expect(ALREADY_SET, false);
}

static void reverse_pair(void) {
    for (size_t i = 0; i < FLASH_SIZE; ++i) {
        uint8_t tmp = original[i];
        original[i] = expected[i];
        expected[i] = tmp;
    }
    turn_on = !turn_on;
}

static void check_pair(void) {
    direction();
    reverse_pair();
    direction();
    reverse_pair();
}

int main(int argc, char **argv) {
    if (argc == 2 && !strcmp(argv[1],"--pair")) {
        assert(fread(original, 1, FLASH_SIZE, stdin) == FLASH_SIZE);
        assert(fread(expected, 1, FLASH_SIZE, stdin) == FLASH_SIZE);
        assert(getchar() == EOF);
        profile = rtl9201_vb;
        check_pair();
        puts("PASS  verified image pair with production profile");
        return 0;
    }
    assert(argc == 1);
    test_endpoints();
    fixture();
    test_recovery();
    check_pair();
    puts("PASS  one-byte transaction, no-write preview and repeat runs");
    Media examples[] = {{2000398934016, 512}, {500107862016, 512}, {16ull << 40, 4096}};
    for (size_t i = 0; i < sizeof(examples)/sizeof(*examples); ++i) {
        media = examples[i];
        check_pair();
        reset(DISK_INSERTED);
        expect(FAILED, false);
        assert(!dev.enables && !dev.latches);
    }
    media = (Media){0};
    puts("PASS  disks with 512 and 4096 byte sectors, large LBAs and disk swaps");
    for (Fault f = DISK; f <= READ_CAP_STALL; f++) {
        reset(f);
        bool applied = f == STALL_STATUS || f == READ_CAP_STALL || f == WRITE_CANCEL;
        bool uncertain = f == WRITE_ERROR || f == SHORT_WRITE || f == STALL_OUT ||
                         f == DROPPED_RESULT || f == CORRUPT_SECTOR ||
                         f == NEIGHBOR_CHANGED || f == AFTER_IO;
        expect(applied ? VERIFIED : (uncertain ? UNCERTAIN : FAILED), false);
        if (f == STALL_STATUS || f == READ_CAP_STALL) assert(dev.clears > 0);
    }
    puts("PASS  disk, identity, interruption, I/O and readback fault injection");
    size_t corrupt[] = {HEADER, CODE+100, CONFIG+1, CONFIG+4, CONFIG+7, CONFIG+8, led, led+1, led+2, led+3};
    for (size_t i = 0; i < sizeof(corrupt)/sizeof(corrupt[0]); ++i) {
        reset(NORMAL);
        dev.image[corrupt[i]] ^= 0xff;
        expect(FAILED, false);
        assert(dev.saves == 0 && dev.enables == 0);
    }
    reset(NORMAL); dev.image[led+17] = 9; expect(FAILED, false);
    reset(NORMAL); dev.image[led+1] = 0; expect(FAILED, false);
    reset(NORMAL); dev.image[HEADER+SECTOR-1] = 1; expect(FAILED, false);
    puts("PASS  unsupported identity, settings and corrupt images");
    return 0;
}
