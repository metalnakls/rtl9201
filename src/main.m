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

// Plan against the actual registry subtree. APFS containers have their own
// whole media object and BSD number even when backed by one physical disk.
#import <sys/mount.h>
#import "wizard.h"

typedef struct {
    Media media;
    uint64_t identity;
    char disk[32];
} Target;

static bool inspect(io_service_t device, Target *target, bool *mounted, Error *e) {
    mach_timespec_t timeout = {4,0};
    if (IOServiceWaitQuiet(device,&timeout) != KERN_SUCCESS ||
        !matches(device, @"bcdDevice", RELEASE) || !empty_model(property(device, @"USB Product Name")))
        return fail(e,"Unrecognized or unstable RTL9201.");
    io_iterator_t iter = IO_OBJECT_NULL;
    if (IORegistryEntryCreateIterator(device,kIOServicePlane,kIORegistryIterateRecursively,&iter))
        return fail(e,"Cannot inspect attached volumes.");
    unsigned interfaces=0, physical=0;
    bool empty=false, valid=true;
    NSMutableSet<NSString *> *names=[NSMutableSet set];
    io_service_t child;
    while ((child=IOIteratorNext(iter))) {
        if (IOObjectConformsTo(child,"IOUSBHostInterface")) {
            ++interfaces;
            valid &= matches(child,@"bInterfaceClass",8) && matches(child,@"bInterfaceSubClass",6) &&
                     matches(child,@"bInterfaceNumber",0) &&
                     (matches(child,@"bInterfaceProtocol",80)||matches(child,@"bInterfaceProtocol",98));
        }
        if (empty_model(property(child,@"Product Identification"))) empty=true;
        NSString *name=property(child,@"BSD Name");
        if ([name isKindOfClass:NSString.class]) [names addObject:name];
        if (IOObjectConformsTo(child,"IOMedia") && matches(child,@"Whole",1)) {
            io_service_t parent=0;
            if (IORegistryEntryGetParentEntry(child,kIOServicePlane,&parent)) valid=false;
            else {
                if (IOObjectConformsTo(parent,"IOBlockStorageDriver")) {
                    ++physical;
                    valid &= [name isKindOfClass:NSString.class] &&
                             [name rangeOfString:@"^disk[0-9]+$" options:NSRegularExpressionSearch].location==0 &&
                             [name getCString:target->disk maxLength:sizeof(target->disk) encoding:NSASCIIStringEncoding];
                    valid &= IORegistryEntryGetRegistryEntryID(child,&target->identity)==KERN_SUCCESS;
                    target->media.bytes=[property(child,@"Size") unsignedLongLongValue];
                    target->media.block=[property(child,@"Preferred Block Size") unsignedIntValue];
                    valid &= target->media.bytes && target->media.block;
                } else if (!IOObjectConformsTo(child,"AppleAPFSMedia")) valid=false;
                IOObjectRelease(parent);
            }
        }
        IOObjectRelease(child);
    }
    valid &= IOIteratorIsValid(iter);
    IOObjectRelease(iter);
    if (!valid || interfaces!=1 || physical>1 || (!physical && (!empty || names.count)))
        return fail(e,"Cannot identify a single disk or empty enclosure.");
    *mounted=false;
    if (!physical) return true;
    struct statfs *entries=NULL;
    int count=getmntinfo(&entries,MNT_NOWAIT);
    if (count<=0) return fail(e,"Cannot check mounted volumes.");
    for (int i=0;i<count;i++) {
        const char *from=entries[i].f_mntfromname;
        const char *source=strstr(from,"/dev/disk");
        if (!source) continue;
        NSString *n=[NSString stringWithUTF8String:source+5];
        if (!n) return fail(e,"Unknown mount source.");
        for (NSString *member in names) {
            if (![n isEqualToString:member] && ![n hasPrefix:[member stringByAppendingString:@"s"]]) continue;
            if (entries[i].f_flags & MNT_ROOTFS || !strcmp(entries[i].f_mntonname,"/"))
                return fail(e,"The startup disk cannot be used.");
            *mounted=true;
        }
    }
    return true;
}

// Only fixed macOS system utilities. No shell, user-supplied paths or force flag.
static NSData *system_tool(NSString *path, NSArray *args) {
    NSTask *task=[NSTask new];
    task.executableURL=[NSURL fileURLWithPath:path];
    task.arguments=args;
    task.environment=@{@"PATH":@"/usr/bin:/usr/sbin:/bin:/sbin",@"LC_ALL":@"C"};
    task.currentDirectoryURL=[NSURL fileURLWithPath:@"/"];
    NSPipe *pipe=[NSPipe pipe];
    task.standardOutput=pipe;
    task.standardError=[NSFileHandle fileHandleWithNullDevice];
    task.standardInput=[NSFileHandle fileHandleWithNullDevice];
    if (![task launchAndReturnError:NULL]) return nil;
    NSData *data=[pipe.fileHandleForReading readDataToEndOfFile];
    [task waitUntilExit];
    return task.terminationStatus==0 ? data : nil;
}

static bool backup_idle(Error *e) {
    NSData *data=system_tool(@"/usr/bin/tmutil",@[@"status",@"-X"]);
    id info=data ? [NSPropertyListSerialization propertyListWithData:data options:0 format:NULL error:NULL] : nil;
    if (![info isKindOfClass:NSDictionary.class] || ![info[@"Running"] isKindOfClass:NSNumber.class])
        return fail(e,"Cannot verify Time Machine status. No USB capture.");
    if ([info[@"Running"] boolValue])
        return fail(e,"Time Machine is running. Wait for the backup to finish and try again.");
    return true;
}

static bool same_target(io_service_t device, Target t, bool *mounted, Error *e) {
    Target now={0};
    if (!inspect(device,&now,mounted,e)) return false;
    return (now.identity==t.identity && !strcmp(now.disk,t.disk) &&
            now.media.bytes==t.media.bytes && now.media.block==t.media.block)
        || fail(e,"The attached disk changed. Try again.");
}

static bool prepare(io_service_t service, Target t, Error *e) {
    if (!t.identity) return true;
    bool mounted=false;
    if (!backup_idle(e) || !same_target(service,t,&mounted,e) || interrupted) return false;
    if (mounted) {
        char status[120];
        snprintf(status,sizeof(status),"I'm unmounting %s",t.disk);
        say(status);
        NSString *bsd=[NSString stringWithUTF8String:t.disk];
        if (!system_tool(@"/usr/sbin/diskutil",@[@"unmountDisk",bsd]))
            return fail(e,"The disk is busy. Finish transfers and close open files. Then try again.");
    }
    if (!backup_idle(e) || !same_target(service,t,&mounted,e)) return false;
    return !mounted || fail(e,"A volume is still mounted. Close open files and try again.");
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
    else if (!count) fail(e, "No RTL9201 (0bda:9201) found. Connect a supported case.");
    else fail(e, "Multiple RTL9201 cases found. Connect just one case.");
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

static bool present(uint64_t registry) {
    io_service_t existing=IOServiceGetMatchingService(kIOMainPortDefault,IORegistryEntryIDMatching(registry));
    if (existing) IOObjectRelease(existing);
    return existing!=0;
}

static int confirm(uint64_t old, NSString *serial, NSNumber *port) {
    reconnect();
    while (!interrupted) {
        @autoreleasepool {
            Error ignored={0};
            io_service_t device=find_case(&ignored);
            if (device) {
                uint64_t fresh=0;
                bool same=IORegistryEntryGetRegistryEntryID(device,&fresh)==KERN_SUCCESS &&
                    fresh!=old && matches(device,@"bcdDevice",RELEASE) &&
                    (serial.length ? [serial isEqual:property(device,@"USB Serial Number")] :
                                     [port isEqual:property(device,@"locationID")]);
                IOObjectRelease(device);
                if (same) return ask(&interrupted);
            }
        }
        usleep(150000);
    }
    return -1;
}

static Outcome run_usb(io_service_t service, Target target, uint64_t registry,
                       bool on, bool dry_run, Error *e) {
    NSError *why = nil;
    if (!prepare(service,target,e) || interrupted) return FAILED;
    IOUSBHostDevice *device = [[IOUSBHostDevice alloc] initWithIOService:service
        options:IOUSBHostObjectInitOptionsDeviceCapture queue:nil error:&why interestHandler:nil];
    if (!device) {
        usb_error(e, "Cannot obtain exclusive access to the case", why);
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
        Session session = {&bus, &rtl9201_vb, save_original, &interrupted, say, target.media};
        Outcome result=set_led(&session, on, dry_run, e);
        if (!dry_run && (result==VERIFIED || result==ALREADY_SET)) {
            // Keep the storage driver detached until the old registry entry is gone.
            unplug(result==VERIFIED);
            while (!interrupted && present(registry)) usleep(100000);
        }
        return result;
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
    Target target={0};
    uint64_t registry=0;
    bool mounted=false;
    if (!inspect(service,&target,&mounted,&error) ||
        IORegistryEntryGetRegistryEntryID(service,&registry)!=KERN_SUCCESS) {
        IOObjectRelease(service);
        message(error.text);
        return 1;
    }
    if (!dry_run && (!isatty(STDIN_FILENO) || !isatty(STDOUT_FILENO))) {
        IOObjectRelease(service);
        message("Run this command in an interactive terminal for the reconnect check.");
        return 1;
    }
    if (geteuid() != 0 || getuid() != 0) {
        IOObjectRelease(service);
        message("Run with sudo to access the USB enclosure.");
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
    NSString *serial=property(service,@"USB Serial Number");
    NSNumber *port=property(service,@"locationID");
    screen_start(on);
    Outcome outcome = run_usb(service,target,registry,on,dry_run,&error);
    IOPMAssertionRelease(awake);
    IOObjectRelease(service);
    int answer=-1;
    if (!dry_run && !interrupted && (outcome==VERIFIED || outcome==ALREADY_SET))
        answer=confirm(registry,serial,port);
    screen_stop();
    if (interrupted) {
        message("Stopped. Check the disk mount before unplugging.");
        if (outcome==VERIFIED) message("Full flash verified.");
        if (outcome!=UNCERTAIN) return 130;
    }
    if (outcome==VERIFIED)
        message("Recovery image saved in /var/root/Library/Application Support/rtl9201/");
    if (answer==0) {
        message("LED behavior did not match. No further writes attempted.");
        return 3;
    }
    if (!dry_run && answer<0 && (outcome==VERIFIED || outcome==ALREADY_SET)) {
        message("LED setting verified. Visual confirmation unavailable.");
        return 4;
    }
    switch (outcome) {
        case VERIFIED:
            printf("LED %s. Full flash verified.\n", on ? "enabled" : "disabled");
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
          "Connect one RTL9201. Its disk will be unmounted without force.\n"
          "Checks firmware 1.34.29 and saves a recovery image before writing.\n"
          "The dry run also unmounts the disk but does not write flash.\n", stream);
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
