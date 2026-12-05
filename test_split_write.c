// Test sending 32-byte weather frame as two 16-byte writes

#define _DEFAULT_SOURCE
#ifndef _WIN32
    #include <unistd.h>
#endif

#include "usb_device.h"
#include <stdio.h>
#include <string.h>

#ifdef _WIN32
    #include <windows.h>
    #define sleep_ms(ms) Sleep(ms)
#else
    #define sleep_ms(ms) usleep((ms) * 1000)
#endif

static void print_bytes(const char* label, const uint8_t* data, int length)
{
    printf("%s:", label);
    for (int i = 0; i < length; i++) {
        printf(" %02x", data[i]);
    }
    printf("\n");
}

int main(int argc, char* argv[])
{
    USBBackend* backend;
    USBDevice device = {0};
    uint8_t weather_frame[32];
    uint8_t chunk[16];
    uint8_t readback[16];
    int readback_len;

    printf("=32-byte Frame Split Write Test=\n\n");

    backend = usb_get_backend();
    if (!backend) {
        fprintf(stderr, "[-] Failed to get USB backend\n");
        return 1;
    }

    printf("[*] Opening Tenx device...\n");
    if (!usb_find_weather_device(&device)) {
        fprintf(stderr, "[-] Failed to find/open weather device\n");
        return 1;
    }

    printf("[+] Successfully opened device at: %s\n", device.device_path);

    printf("[*] Initializing device...\n");
    if (!usb_init_device(&device)) {
        fprintf(stderr, "[-] Failed to initialize device\n");
        usb_close(&device);
        return 1;
    }

    // Create a 32-byte test frame (like weather segment)
    memset(weather_frame, 0xBB, sizeof(weather_frame));
    weather_frame[0] = 0x00;  // First byte often 0 for responses

    printf("\n[*] Attempting to send 32-byte frame as two 16-byte chunks...\n");
    printf("    Full frame: ");
    print_bytes("", weather_frame, sizeof(weather_frame));

    // Send first 16 bytes
    printf("\n[*] Sending chunk 1 (bytes 0-15)...\n");
    memcpy(chunk, weather_frame, 16);
    printf("    Chunk 1: ");
    print_bytes("", chunk, 16);

    if (backend->write_data(&device, chunk, 16)) {
        printf("[+] Chunk 1 sent successfully!\n");
        sleep_ms(50);
    } else {
        printf("[-] Chunk 1 write failed\n");
        usb_close(&device);
        return 1;
    }

    // Send second 16 bytes
    printf("\n[*] Sending chunk 2 (bytes 16-31)...\n");
    memcpy(chunk, weather_frame + 16, 16);
    printf("    Chunk 2: ");
    print_bytes("", chunk, 16);

    if (backend->write_data(&device, chunk, 16)) {
        printf("[+] Chunk 2 sent successfully!\n");
        sleep_ms(50);
    } else {
        printf("[-] Chunk 2 write failed\n");
        usb_close(&device);
        return 1;
    }

    // Try to read device response
    printf("\n[*] Reading device response...\n");
    if (backend->read_data(&device, readback, sizeof(readback), &readback_len)) {
        printf("[+] Device response: ");
        print_bytes("", readback, readback_len);
    } else {
        printf("[-] No device response\n");
    }

    printf("\n[*] Closing device...\n");
    usb_close(&device);

    printf("=Test Complete=\n");
    return 0;
}
