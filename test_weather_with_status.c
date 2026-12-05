// Test: Send registration, then STATUS command, then weather data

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

int main(int argc, char* argv[])
{
    USBBackend* backend;
    USBDevice device = {0};
    WeatherLegacyResponse weather;
    WeatherRegistrationId reg_id;
    uint8_t reg_frame[WEATHER_REGISTRATION_FRAME_SIZE];
    uint8_t readback[WEATHER_REGISTRATION_FRAME_SIZE];
    uint8_t weather_frame[WEATHER_FRAME_NATIVE_SEGMENT_CELLS];
    uint8_t status_cmd[1];
    int readback_len;
    FILE* weather_file;
    char* file_content;
    long file_size;

    if (argc < 2) {
        fprintf(stderr, "Usage: %s <weather-file>\n", argv[0]);
        return 2;
    }

    printf("=Weather-Life Test: Status Command After Registration=\n\n");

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

    // Load weather file
    printf("[*] Loading weather file: %s\n", argv[1]);
    weather_file = fopen(argv[1], "rb");
    if (!weather_file) {
        fprintf(stderr, "[-] Failed to open weather file\n");
        usb_close(&device);
        return 1;
    }

    fseek(weather_file, 0, SEEK_END);
    file_size = ftell(weather_file);
    fseek(weather_file, 0, SEEK_SET);

    file_content = (char*)malloc(file_size + 1);
    if (!file_content) {
        fprintf(stderr, "[-] Failed to allocate memory\n");
        fclose(weather_file);
        usb_close(&device);
        return 1;
    }

    if (fread(file_content, 1, file_size, weather_file) != (size_t)file_size) {
        fprintf(stderr, "[-] Failed to read weather file\n");
        free(file_content);
        fclose(weather_file);
        usb_close(&device);
        return 1;
    }

    fclose(weather_file);
    file_content[file_size] = '\0';

    printf("[+] Read %ld bytes\n\n", file_size);

    printf("[*] Parsing weather data...\n");
    if (!weather_parse_legacy_records(file_content, file_size, &weather)) {
        fprintf(stderr, "[-] Failed to parse weather file\n");
        free(file_content);
        usb_close(&device);
        return 1;
    }

    free(file_content);
    printf("[+] Successfully parsed weather data\n\n");

    // Step 1: Send registration
    printf("=== Step 1: Send Registration ===\n");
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

    printf("[*] Reading device response to registration...\n");
    if (!backend->read_data(&device, readback, sizeof(readback), &readback_len)) {
        fprintf(stderr, "[-] Failed to read device\n");
        usb_close(&device);
        return 1;
    }
    printf("[+] Device response: ");
    print_bytes("", readback, readback_len);

    // Step 2: Send STATUS command
    printf("\n=== Step 2: Send STATUS Command ===\n");
    status_cmd[0] = 0x03;  // CAL_USB_STATUS
    printf("[*] STATUS command: ");
    print_bytes("", status_cmd, sizeof(status_cmd));
    
    printf("[*] Sending STATUS command...\n");
    if (!backend->write_data(&device, status_cmd, sizeof(status_cmd))) {
        fprintf(stderr, "[-] Failed to send STATUS command\n");
        usb_close(&device);
        return 1;
    }

    sleep_ms(100);

    printf("[*] Reading device response to STATUS...\n");
    if (!backend->read_data(&device, readback, sizeof(readback), &readback_len)) {
        fprintf(stderr, "[-] Failed to read device\n");
        usb_close(&device);
        return 1;
    }
    printf("[+] Device response: ");
    print_bytes("", readback, readback_len);

    // Step 3: Send weather selectors
    printf("\n=== Step 3: Send All Weather Selectors ===\n");
    for (int sel = 0; sel < 18; sel++) {
        WeatherSenderResult result = weather_sender_build_weather_segment(sel, &weather, readback, readback_len, weather_frame);

        if (result == WEATHER_SENDER_OK) {
            printf("[*] Selector %u: ", sel);
            print_bytes("", weather_frame, 16);

            if (backend->write_data(&device, weather_frame, sizeof(weather_frame))) {
                printf("    [+] Sent successfully\n");
            } else {
                printf("    [-] Failed to send\n");
            }
        } else {
            printf("[*] Selector %u: Failed to build (error %d)\n", sel, result);
        }

        sleep_ms(200);
    }

    printf("\n[+] All selectors sent!\n");

    // Step 4: Monitor device
    printf("\n=== Step 4: Monitor Device State ===\n");
    printf("[*] Reading device state 10 times...\n\n");

    for (int i = 0; i < 10; i++) {
        if (!backend->read_data(&device, readback, sizeof(readback), &readback_len)) {
            printf("    Read %d: (failed)\n", i + 1);
        } else {
            printf("    Read %d: ", i + 1);
            print_bytes("", readback, readback_len);
        }
        sleep_ms(500);
    }

    printf("\n[*] Closing device...\n");
    usb_close(&device);

    printf("\n=Test Complete=\n");
    return 0;
}
