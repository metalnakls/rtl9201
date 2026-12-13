#import <Foundation/Foundation.h>
#import <IOKit/IOKitLib.h>
#import <IOKit/pwr_mgt/IOPMLib.h>
#import <IOKit/usb/IOUSBHostFamilyDefinitions.h>
#import <IOUSBHost/IOUSBHost.h>

#include "rtl.h"
#include <stdio.h>
#include <string.h>
#include <unistd.h>

static volatile sig_atomic_t interrupted;
static void interrupt(int signal_number) { interrupted = signal_number; }
static void message(const char *text) { fprintf(stderr, "%s\n", text); }

static bool usb_error(Error *e, const char *what, NSError *why) {
    return fail(e, "%s (%s).", what, why.localizedDescription.UTF8String ?: "USB error");
}

static id property(io_registry_entry_t entry, NSString *name) {
    return CFBridgingRelease(IORegistryEntryCreateCFProperty(
        entry, (__bridge CFStringRef)name, kCFAllocatorDefault, 0));
}

static bool matches(io_registry_entry_t entry, NSString *name, unsigned value) {
    id item = property(entry, name);
    return [item isKindOfClass:NSNumber.class] && [item unsignedIntValue] == value;
}

static bool empty_model(id product) {
    return [product isKindOfClass:NSString.class] &&
        [[product stringByTrimmingCharactersInSet:NSCharacterSet.whitespaceCharacterSet]
            isEqualToString:@"RTL9201"];
}

// Do this while Apple's storage driver still owns the interface. A disk which
// is unmounted or encrypted is still a disk. We never unmount or seize it.
static bool preflight(io_service_t device, Error *e) {
    mach_timespec_t timeout = {4, 0};
    if (IOServiceWaitQuiet(device, &timeout) != KERN_SUCCESS)
        return fail(e, "USB enumeration is still in progress. Try again when it settles.");
    if (!matches(device, @"bcdDevice", RELEASE) || !empty_model(property(device, @"USB Product Name")))
        return fail(e, "Unsupported RTL9201 USB revision or product.");

    io_iterator_t iter = IO_OBJECT_NULL;
    if (IORegistryEntryCreateIterator(device, kIOServicePlane, kIORegistryIterateRecursively,
                                      &iter) != KERN_SUCCESS)
        return fail(e, "Could not inspect attached storage.");
    unsigned interfaces = 0;
    bool disk = false, identified = false;
    io_service_t child;
    while ((child = IOIteratorNext(iter))) {
        if (IOObjectConformsTo(child, "IOUSBHostInterface")) {
            if (!matches(child, @"bInterfaceClass", 8) ||
                !matches(child, @"bInterfaceSubClass", 6) ||
                !matches(child, @"bInterfaceNumber", 0) ||
                !(matches(child, @"bInterfaceProtocol", 0x50) ||
                  matches(child, @"bInterfaceProtocol", 0x62))) disk = true;
            ++interfaces;
        }
        id model = property(child, @"Product Identification");
        if (model) {
            if (empty_model(model)) identified = true;
            else disk = true;
        }
        if (IOObjectConformsTo(child, "IOMedia") || property(child, @"BSD Name")) disk = true;
        IOObjectRelease(child);
        if (disk) break;
    }
    bool stable = IOIteratorIsValid(iter);
    IOObjectRelease(iter);
    if (disk)
        return fail(e, "Storage detected. Safely eject it and remove the disk from the case first.");
    if (!stable || interfaces != 1 || !identified)
        return fail(e, "macOS could not confirm one empty RTL9201 enclosure. USB was left alone.");
    return true;
}

static io_service_t find_case(Error *e) {
    io_iterator_t iter = IO_OBJECT_NULL;
    if (IOServiceGetMatchingServices(kIOMainPortDefault, IOServiceMatching("IOUSBHostDevice"),
                                     &iter) != KERN_SUCCESS) {
        fail(e, "Could not enumerate USB devices.");
        return IO_OBJECT_NULL;
    }
    io_service_t found = IO_OBJECT_NULL, device;
    unsigned count = 0;
    while ((device = IOIteratorNext(iter))) {
        if (matches(device, @"idVendor", VENDOR) && matches(device, @"idProduct", PRODUCT)) {
            ++count;
            if (!found) { found = device; continue; }
        }
        IOObjectRelease(device);
    }
    bool stable = IOIteratorIsValid(iter);
    IOObjectRelease(iter);
    if (stable && count == 1) return found;
    if (found) IOObjectRelease(found);
    if (!stable) fail(e, "USB devices changed during discovery. Try again.");
    else if (!count) fail(e, "No RTL9201 (0bda:9201) found. Connect a supported empty case.");
    else fail(e, "Multiple RTL9201 cases found. Connect just one empty case.");
    return IO_OBJECT_NULL;
}

// With matchInterfaces:NO the interface exists in the registry before it
// becomes a published service. Walk only the captured device's own children.
static IOUSBHostInterface *open_interface(io_service_t device, Error *e) {
    for (unsigned attempt = 0; attempt < 60 && !interrupted; ++attempt) {
        io_iterator_t children = IO_OBJECT_NULL;
        if (IORegistryEntryGetChildIterator(device, kIOServicePlane, &children) != KERN_SUCCESS)
            break;
        io_service_t child;
        while ((child = IOIteratorNext(children))) {
            if (IOObjectConformsTo(child, "IOUSBHostInterface") &&
                matches(child, @"bInterfaceNumber", 0) && matches(child, @"bInterfaceClass", 8)) {
                NSError *why = nil;
                IOUSBHostInterface *iface = [[IOUSBHostInterface alloc]
                    initWithIOService:child options:IOUSBHostObjectInitOptionsNone
                    queue:nil error:&why interestHandler:nil];
                IOObjectRelease(child);
                IOObjectRelease(children);
                if (!iface) usb_error(e, "Cannot open the USB interface", why);
                return iface;
            }
            IOObjectRelease(child);
        }
        IOObjectRelease(children);
        usleep(50000);
    }
    fail(e, "The bulk interface did not appear.");
    return nil;
}

typedef struct {
    __strong IOUSBHostPipe *input;
    __strong IOUSBHostPipe *output;
} Pipes;

static Transfer bulk(void *context, bool input, uint8_t *bytes, size_t length,
                     size_t *done, Error *e) {
    @autoreleasepool {
        Pipes *pipes = context;
        IOUSBHostPipe *pipe = input ? pipes->input : pipes->output;
        NSMutableData *data = [NSMutableData dataWithLength:length];
        if (!input) memcpy(data.mutableBytes, bytes, length);
        NSUInteger count = 0;
        NSError *why = nil;
        if (![pipe sendIORequestWithData:data bytesTransferred:&count
                       completionTimeout:15.0 error:&why]) {
            if ((uint32_t)why.code == (uint32_t)kUSBHostReturnPipeStalled) return STALLED;
            usb_error(e, input ? "USB read failed" : "USB write failed", why);
            return IO_FAILED;
        }
        if (count > length) {
            fail(e, "USB returned too much data.");
            return IO_FAILED;
        }
        if (input) memcpy(bytes, data.bytes, count);
        *done = count;
        return TRANSFER_OK;
    }
}

static bool clear_input(void *context, Error *e) {
    NSError *why = nil;
    IOUSBHostPipe *pipe = ((Pipes *)context)->input;
    return [pipe clearStallWithError:&why] || usb_error(e, "Cannot clear input stall", why);
}

static Outcome run_usb(io_service_t service, bool on, bool dry_run, Error *e) {
    NSError *why = nil;
    IOUSBHostDevice *device = [[IOUSBHostDevice alloc] initWithIOService:service
        options:IOUSBHostObjectInitOptionsDeviceCapture queue:nil error:&why interestHandler:nil];
    if (!device) {
        usb_error(e, "Cannot obtain exclusive access to the empty case", why);
        return FAILED;
    }
    IOUSBHostInterface *iface = nil;
    IOUSBHostPipe *input = nil, *output = nil;
    @try {
        const IOUSBDeviceDescriptor *desc = device.deviceDescriptor;
        if (!desc || desc->idVendor != VENDOR || desc->idProduct != PRODUCT ||
            desc->bcdDevice != RELEASE || desc->bNumConfigurations != 1) {
            fail(e, "USB identity changed during capture.");
            return FAILED;
        }
        const IOUSBConfigurationDescriptor *cfg = [device configurationDescriptorWithIndex:0
                                                                                      error:&why];
        Endpoints ep;
        if (!cfg) {
            usb_error(e, "Cannot read the USB configuration", why);
            return FAILED;
        }
        if (!parse_endpoints((const uint8_t *)cfg, cfg->wTotalLength, &ep, e)) return FAILED;
        if (![device configureWithValue:0 matchInterfaces:NO error:&why] ||
            ![device configureWithValue:ep.configuration matchInterfaces:NO error:&why]) {
            usb_error(e, "Cannot select the USB configuration", why);
            return FAILED;
        }
        iface = open_interface(service, e);
        if (!iface) return FAILED;
        if (![iface selectAlternateSetting:ep.alternate error:&why]) {
            usb_error(e, "Cannot select USB bulk-only transport", why);
            return FAILED;
        }
        const IOUSBInterfaceDescriptor *active = iface.interfaceDescriptor;
        if (!active || active->bInterfaceNumber != ep.interface ||
            active->bAlternateSetting != ep.alternate || active->bInterfaceProtocol != 0x50) {
            fail(e, "Unexpected active USB interface.");
            return FAILED;
        }
        input = [iface copyPipeWithAddress:ep.input error:&why];
        if (input) output = [iface copyPipeWithAddress:ep.output error:&why];
        if (!input || !output) {
            usb_error(e, "Cannot open USB bulk endpoints", why);
            return FAILED;
        }
        Pipes pipes = {input, output};
        Bus bus = {&pipes, bulk, clear_input, 0};
        Session session = {&bus, &rtl9201_vb, save_original, &interrupted, message};
        return set_led(&session, on, dry_run, e);
    } @finally {
        input = nil;
        output = nil;
        [iface destroy];
        [device destroy];
    }
}

static int run(bool on, bool dry_run) {
    Error error = {0};
    io_service_t service = find_case(&error);
    if (!service) { message(error.text); return 1; }
    if (!preflight(service, &error)) {
        IOObjectRelease(service);
        message(error.text);
        return 1;
    }
    if (geteuid() != 0 || getuid() != 0) {
        IOObjectRelease(service);
        message("Run with sudo to access the empty USB enclosure.");
        return 1;
    }
    signal(SIGINT, interrupt);
    signal(SIGTERM, interrupt);
    signal(SIGHUP, interrupt);
    signal(SIGPIPE, SIG_IGN);
    IOPMAssertionID awake = kIOPMNullAssertionID;
    if (IOPMAssertionCreateWithName(kIOPMAssertionTypePreventUserIdleSystemSleep,
                                    kIOPMAssertionLevelOn, CFSTR("RTL9201 LED settings"),
                                    &awake) != kIOReturnSuccess) {
        IOObjectRelease(service);
        message("Cannot prevent idle sleep during USB access.");
        return 1;
    }
    Outcome outcome = run_usb(service, on, dry_run, &error);
    IOPMAssertionRelease(awake);
    IOObjectRelease(service);
    switch (outcome) {
        case VERIFIED:
            printf("LED %s. Full flash verified. Unplug the case.\n", on ? "enabled" : "disabled");
            return 0;
        case ALREADY_SET:
            printf("LED already %s. No changes made.\n", on ? "enabled" : "disabled");
            return 0;
        case WOULD_CHANGE:
            printf("Compatible RTL9201. The LED can be %s. No changes made.\n", on ? "enabled" : "disabled");
            return 0;
        case UNCERTAIN:
            message(error.text);
            message("Flash state uncertain. Keep the disk out. Retain the recovery image.");
            return 2;
        case FAILED:
            message(error.text);
            return 1;
    }
}

static void usage(FILE *stream) {
    fputs("Usage: sudo ./rtl9201 led off|on [--dry-run]\n"
          "Connect one empty RTL9201 enclosure. Remove the disk first.\n"
          "Checks firmware 1.34.29 and saves a recovery image before writing.\n"
          "Use --dry-run to check compatibility without saving or writing.\n", stream);
}

int main(int argc, char **argv) {
    @autoreleasepool {
        if (argc == 2 && (!strcmp(argv[1], "-h") || !strcmp(argv[1], "--help"))) {
            usage(stdout);
            return 0;
        }
        if ((argc != 3 && argc != 4) || strcmp(argv[1], "led") ||
            (strcmp(argv[2], "off") && strcmp(argv[2], "on")) ||
            (argc == 4 && strcmp(argv[3], "--dry-run"))) {
            usage(stderr);
            return 64;
        }
        return run(!strcmp(argv[2], "on"), argc == 4);
    }
}
