#include "rtl.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

bool fail(Error *e, const char *format, ...) {
    va_list ap;
    va_start(ap, format);
    vsnprintf(e->text, sizeof(e->text), format, ap);
    va_end(ap);
    return false;
}

// Only the mass storage bulk-only alternate is usable. Endpoints on the UAS
// alternate must never be treated as a bulk-only request/response pair.
bool parse_endpoints(const uint8_t *raw, size_t n, Endpoints *out, Error *e) {
    if (n < 9 || raw[0] != 9 || raw[1] != 2 || n != (raw[2] | (size_t)raw[3] << 8) ||
        raw[4] != 1 || raw[5] != 1)
        return fail(e, "Unsupported USB configuration.");
    Endpoints ep = {.configuration = raw[5]};
    bool bot = false, found = false;
    for (size_t p = 9; p < n; ) {
        const uint8_t *item = raw + p;
        size_t length = item[0];
        if (length < 2 || length > n - p)
            return fail(e, "Truncated USB descriptor.");
        if (item[1] == 4) {
            if (length < 9 || item[2] != 0 || item[5] != 8 || item[6] != 6)
                return fail(e, "Unexpected USB interface.");
            bot = item[7] == 0x50;
            if (bot) {
                if (found || item[4] != 2)
                    return fail(e, "Ambiguous USB bulk interface.");
                ep.interface = item[2];
                ep.alternate = item[3];
                found = true;
            }
        } else if (bot && item[1] == 5) {
            if (length < 7 || (item[3] & 3) != 2 || !(item[2] & 15) || (item[2] & 0x70))
                return fail(e, "Invalid bulk endpoint.");
            uint8_t *address = (item[2] & 0x80) ? &ep.input : &ep.output;
            if (*address) return fail(e, "Duplicate bulk endpoint.");
            *address = item[2];
        }
        p += length;
    }
    if (!ep.input || !ep.output) return fail(e, "Missing USB bulk-only endpoints.");
    *out = ep;
    return true;
}

static uint32_t le32(const uint8_t *p) {
    return p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

static void put32(uint8_t *p, uint32_t x) {
    for (unsigned i = 0; i < 4; ++i) p[i] = (uint8_t)(x >> (8 * i));
}

// USB Mass Storage Bulk-Only Transport, sections 5–6. Never retry a command.
// A checked failure is distinct from a lost transaction or short successful I/O.
Status command(Bus *bus, const uint8_t *cdb, size_t len, bool input,
               uint8_t *data, size_t size, Error *e) {
    if (len < 1 || len > 16 || size > SECTOR || !size || !data) {
        fail(e, "Invalid command length.");
        return PROTOCOL_ERROR;
    }
    uint8_t cbw[31] = {'U','S','B','C'}, csw[13] = {0};
    uint32_t tag = ++bus->tag;
    put32(cbw + 4, tag);
    put32(cbw + 8, (uint32_t)size);
    cbw[12] = input ? 0x80 : 0;
    cbw[14] = (uint8_t)len;
    memcpy(cbw + 15, cdb, len);

    size_t n = 0;
    Transfer t = bus->bulk(bus->context, false, cbw, sizeof(cbw), &n, e);
    if (t == IO_FAILED) return PROTOCOL_ERROR;
    if (t != TRANSFER_OK || n != sizeof(cbw)) {
        fail(e, "USB command wrapper was not sent in full.");
        return PROTOCOL_ERROR;
    }

    size_t payload = 0;
    t = bus->bulk(bus->context, input, data, size, &payload, e);
    bool stalled = (t == STALLED);
    if (t == IO_FAILED) return PROTOCOL_ERROR;
    if (stalled && (!input || !bus->clear_input(bus->context, e))) {
        if (!input) fail(e, "USB output stalled.");
        return PROTOCOL_ERROR;
    }
    n = 0;
    t = bus->bulk(bus->context, true, csw, sizeof(csw), &n, e);
    if (t == STALLED && bus->clear_input(bus->context, e))
        t = bus->bulk(bus->context, true, csw, sizeof(csw), &n, e);
    if (t == IO_FAILED) return PROTOCOL_ERROR;
    if (t != TRANSFER_OK || n != sizeof(csw) || memcmp(csw, "USBS", 4) ||
        le32(csw + 4) != tag || le32(csw + 8) > size || csw[12] > 1) {
        fail(e, "Invalid USB command status.");
        return PROTOCOL_ERROR;
    }
    if (csw[12] == 1) return CHECK_CONDITION;
    if (stalled || payload != size || le32(csw + 8) != 0) {
        fail(e, "Incomplete USB data transfer (%zu of %zu bytes).", payload, size);
        return PROTOCOL_ERROR;
    }
    return GOOD;
}
