// Test: Send CMD_DEVICE_INIT before registration

#define _DEFAULT_SOURCE
#ifndef _WIN32
    #include <unistd.h>
#endif

#include "usb_device.h"
#include "weather_response.h"
#include "weather_sender.h"
#include "device_registration.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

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

int main(void)
{
    USBBackend* backend;
    USBDevice device = {0};
    WeatherRegistrationId reg_id;
    uint8_t reg_frame[WEATHER_REGISTRATION_FRAME_SIZE];
    uint8_t readback[WEATHER_REGISTRATION_FRAME_SIZE];
    uint8_t cmd_byte[1];
    int readback_len;

    printf("=Weather-Life Test: Device Init Before Registration=\n\n");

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

    // Try sending CMD_DEVICE_INIT first
    printf("\n=== Step 1: Send CMD_DEVICE_INIT (0x04) ===\n");
    cmd_byte[0] = 0x04;
    printf("[*] Sending CMD_DEVICE_INIT: ");
    print_bytes("", cmd_byte, 1);
    
    if (!backend->write_data(&device, cmd_byte, sizeof(cmd_byte))) {
        fprintf(stderr, "[-] Failed to send CMD_DEVICE_INIT\n");
        usb_close(&device);
        return 1;
    }

    sleep_ms(100);

    printf("[*] Reading device response to INIT...\n");
    if (!backend->read_data(&device, readback, sizeof(readback), &readback_len)) {
        printf("[-] No response\n");
    } else {
        printf("[+] Device response: ");
        print_bytes("", readback, readback_len);
    }

    // Send registration
    printf("\n=== Step 2: Send Registration ===\n");
    weather_registration_generate_id(&reg_id);
    weather_registration_build_frame(&reg_id, reg_frame);

    printf("[*] Registration frame: ");
    print_bytes("", reg_frame, WEATHER_REGISTRATION_FRAME_SIZE);

    printf("[*] Sending registration frame...\n");
    if (!backend->write_data(&device, reg_frame, sizeof(reg_frame))) {
        fprintf(stderr, "[-] Failed to send registration frame\n");
        usb_close(&device);
        return 1;
    }

    sleep_ms(100);

    printf("[*] Reading device response...\n");
    if (!backend->read_data(&device, readback, sizeof(readback), &readback_len)) {
        fprintf(stderr, "[-] Failed to read device\n");
        usb_close(&device);
        return 1;
    }
    printf("[+] Device response: ");
    print_bytes("", readback, readback_len);

    // Try STATUS command
    printf("\n=== Step 3: Send STATUS Command ===\n");
    cmd_byte[0] = 0x03;
    printf("[*] Sending STATUS: ");
    print_bytes("", cmd_byte, 1);
    
    if (!backend->write_data(&device, cmd_byte, sizeof(cmd_byte))) {
        fprintf(stderr, "[-] Failed to send STATUS\n");
        usb_close(&device);
        return 1;
    }

    sleep_ms(100);

    printf("[*] Reading device response...\n");
    if (!backend->read_data(&device, readback, sizeof(readback), &readback_len)) {
        fprintf(stderr, "[-] Failed to read device\n");
        usb_close(&device);
        return 1;
    }
    printf("[+] Device response: ");
    print_bytes("", readback, readback_len);

    // Monitor device for a while
    printf("\n=== Step 4: Monitor Device ===\n");
    printf("[*] Reading 10 times to see device state...\n\n");

    for (int i = 0; i < 10; i++) {
        if (!backend->read_data(&device, readback, sizeof(readback), &readback_len)) {
            printf("    Read %d: (failed)\n", i + 1);
        } else {
            printf("    Read %d: ", i + 1);
            print_bytes("", readback, readback_len);
        }
        sleep_ms(300);
    }

    printf("\n[*] Closing device...\n");
    usb_close(&device);

    printf("\n=Test Complete=\n");
    return 0;
}
