/*
 * Temporary CoreMIDI virtual source/destination for the MKS-70 test.
 * No physical MIDI device is selected or opened. Endpoints are owned by
 * this client and disappear when it exits. stdin: SEND <hex> or QUIT.
 */
#include <CoreFoundation/CoreFoundation.h>
#include <CoreMIDI/CoreMIDI.h>
#include <stdio.h>
#include <string.h>
#include <stdint.h>

static void receive(const MIDIPacketList *list, void *context, void *connection)
{
    (void)context;
    (void)connection;
    const MIDIPacket *packet = &list->packet[0];
    flockfile(stdout);
    for (UInt32 i = 0; i < list->numPackets; ++i) {
        fputs("RX ", stdout);
        for (UInt16 j = 0; j < packet->length; ++j)
            printf("%02X", packet->data[j]);
        putchar('\n');
        packet = MIDIPacketNext(packet);
    }
    fflush(stdout);
    funlockfile(stdout);
}

static int nibble(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

int main(int argc, char **argv)
{
    if (argc != 3) {
        fputs("Usage: coremidi_probe SOURCE_NAME DESTINATION_NAME\n", stderr);
        return 1;
    }
    setvbuf(stdout, NULL, _IOLBF, 0);
    MIDIClientRef client = 0;
    MIDIEndpointRef source = 0, dest = 0;
    OSStatus rc = MIDIClientCreate(CFSTR("MKS-70 isolated test"), NULL, NULL, &client);
    if (rc != noErr || !client) {
        printf("BLOCKED MIDIClientCreate OSStatus=%d (0x%08X)\n", (int)rc, (unsigned)rc);
        return 2;
    }
    CFStringRef source_name = CFStringCreateWithCString(NULL, argv[1], kCFStringEncodingUTF8);
    CFStringRef dest_name = CFStringCreateWithCString(NULL, argv[2], kCFStringEncodingUTF8);
    int result = 0;
    if (!source_name || !dest_name) {
        fputs("ERROR invalid endpoint names\n", stdout);
        result = 1;
        goto done;
    }
    rc = MIDISourceCreate(client, source_name, &source);
    if (rc != noErr || !source) {
        printf("BLOCKED MIDISourceCreate OSStatus=%d\n", (int)rc);
        result = 2;
        goto done;
    }
    rc = MIDIDestinationCreate(client, dest_name, receive, NULL, &dest);
    if (rc != noErr || !dest) {
        printf("BLOCKED MIDIDestinationCreate OSStatus=%d\n", (int)rc);
        result = 2;
        goto done;
    }
    printf("READY %s %s\n", argv[1], argv[2]);
    char line[1024];
    while (fgets(line, sizeof(line), stdin)) {
        line[strcspn(line, "\r\n")] = '\0';
        if (strcmp(line, "QUIT") == 0) break;
        if (strncmp(line, "SEND ", 5) != 0) {
            fputs("ERROR unknown command\n", stdout);
            result = 1;
            break;
        }
        const char *hex = line + 5;
        size_t len = strlen(hex);
        Byte bytes[256];
        if (!len || len % 2 || len / 2 > sizeof(bytes)) {
            fputs("ERROR invalid SEND length\n", stdout);
            result = 1;
            break;
        }
        for (size_t i = 0; i < len / 2; ++i) {
            int a = nibble(hex[2*i]), b = nibble(hex[2*i+1]);
            if (a < 0 || b < 0) {
                fputs("ERROR invalid SEND hex\n", stdout);
                result = 1;
                goto done;
            }
            bytes[i] = (Byte)((a << 4) | b);
        }
        // One complete MIDI message per command, timestamp zero = now.
        MIDIPacketList packets;
        MIDIPacket *packet = MIDIPacketListInit(&packets);
        if (!MIDIPacketListAdd(&packets, sizeof(packets), packet, 0, len / 2, bytes)) {
            fputs("ERROR packet assembly failed\n", stdout);
            result = 1;
            break;
        }
        rc = MIDIReceived(source, &packets);
        if (rc != noErr) {
            printf("ERROR MIDIReceived OSStatus=%d\n", (int)rc);
            result = 1;
            break;
        }
        printf("SENT %s\n", hex);
    }
done:
    if (dest) MIDIEndpointDispose(dest);
    if (source) MIDIEndpointDispose(source);
    if (source_name) CFRelease(source_name);
    if (dest_name) CFRelease(dest_name);
    if (client) MIDIClientDispose(client);
    return result;
}
