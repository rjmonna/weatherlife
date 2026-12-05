// Test HID write to understand why it's failing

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
    uint8_t test_frame[32];
    uint8_t readback[16];
    int readback_len;

    printf("=HID Write Debug Test=\n\n");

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

    printf("[*] Device initialized\n");

    // Create a simple test frame
    memset(test_frame, 0xAA, sizeof(test_frame));
    test_frame[0] = 0x00;  // First byte is typically 0 for HID reports

    printf("\n[*] Attempting HID write...\n");
    printf("    Frame size: %lu bytes\n", sizeof(test_frame));
    printf("    Frame data: ");
    print_bytes("", test_frame, sizeof(test_frame));

    if (backend->write_data(&device, test_frame, sizeof(test_frame))) {
        printf("[+] Write succeeded!\n");
        
        sleep_ms(100);
        
        printf("[*] Reading device response...\n");
        if (backend->read_data(&device, readback, sizeof(readback), &readback_len)) {
            printf("[+] Read succeeded (%d bytes): ", readback_len);
            print_bytes("", readback, readback_len);
        } else {
            printf("[-] Read failed\n");
        }
    } else {
        printf("[-] Write failed!\n");
        printf("[*] Device state after failed write:\n");
        
        // Try to read to see if device is still responding
        sleep_ms(100);
        if (backend->read_data(&device, readback, sizeof(readback), &readback_len)) {
            printf("    Device still responding (%d bytes): ", readback_len);
            print_bytes("", readback, readback_len);
        } else {
            printf("    Device not responding to read either\n");
        }
    }

    printf("\n[*] Closing device...\n");
    usb_close(&device);

    printf("=Test Complete=\n");
    return 0;
}
