// Proactive weather sender: register, then send all 18 selectors in sequence
// (not waiting for device requests - just push all the data)

#define _DEFAULT_SOURCE
#ifndef _WIN32
    #include <unistd.h>
#endif

#include "usb_device.h"
#include "weather_response.h"
#include "weather_sender.h"
#include "device_registration.h"
#include "weather_frame.h"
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
    int readback_len;
    FILE* weather_file;
    char* file_content;
    long file_size;

    if (argc < 2) {
        fprintf(stderr, "Usage: %s <weather-file>\n", argv[0]);
        return 2;
    }

    printf("=Weather-Life Proactive Weather Sender=\n\n");

    // Initialize backend and open device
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

    // Initialize device
    printf("[*] Initializing device...\n");
    if (!usb_init_device(&device)) {
        fprintf(stderr, "[-] Failed to initialize device\n");
        usb_close(&device);
        return 1;
    }

    // Load and parse weather file
    printf("\n[*] Loading weather file: %s\n", argv[1]);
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
        fprintf(stderr, "[-] Failed to allocate memory for file\n");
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

    printf("[+] Read %ld bytes from weather file\n", file_size);

    printf("[*] Parsing weather data...\n");
    if (!weather_parse_legacy_records(file_content, file_size, &weather)) {
        fprintf(stderr, "[-] Failed to parse weather file\n");
        free(file_content);
        usb_close(&device);
        return 1;
    }

    free(file_content);

    printf("[+] Successfully parsed weather data\n");
    printf("    Current records: %zu\n", weather.current_record_count);
    printf("    Daily records: %zu\n\n", weather.day_count);

    // Phase 1: Registration Handshake
    printf("=== Phase 1: Registration Handshake ===\n");

    // Generate registration frame
    weather_registration_generate_id(&reg_id);
    weather_registration_build_frame(&reg_id, reg_frame);

    printf("[*] Registration frame: ");
    print_bytes("", reg_frame, 16);

    printf("[*] Sending registration frame...\n");
    if (!backend->write_data(&device, reg_frame, sizeof(reg_frame))) {
        fprintf(stderr, "[-] Failed to send registration frame\n");
        usb_close(&device);
        return 1;
    }

    sleep_ms(100);

    // Read device response
    printf("[*] Reading device response to registration...\n");
    if (!backend->read_data(&device, readback, sizeof(readback), &readback_len)) {
        fprintf(stderr, "[-] Failed to read device\n");
        usb_close(&device);
        return 1;
    }
    printf("[+] Device response: ");
    print_bytes("", readback, readback_len);

    // Send STATUS command to transition device
    printf("\n[*] Sending STATUS command...\n");
    uint8_t status_cmd[1] = {0x03};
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

    // Phase 2: Send all 18 selectors proactively
    printf("\n=== Phase 2: Sending All Selectors Proactively ===\n");
    printf("[*] Sending all 18 selectors in sequence (0, 6, 8-17)...\n\n");

    // Selectors to send: 0, 6, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17
    int selectors[] = {0, 6, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17};
    int num_selectors = sizeof(selectors) / sizeof(selectors[0]);

    for (int i = 0; i < num_selectors; i++) {
        unsigned sel = selectors[i];
        printf("[*] Sending selector %u (segment %d/12)...\n", sel, i + 1);

        WeatherSenderResult result = weather_sender_build_weather_segment(
            sel, &weather, readback, readback_len, weather_frame);

        if (result == WEATHER_SENDER_OK) {
            printf("    Built frame: ");
            print_bytes("", weather_frame, 16);

            if (backend->write_data(&device, weather_frame, sizeof(weather_frame))) {
                printf("[+] Sent selector %u successfully\n", sel);
            } else {
                printf("[-] Failed to send selector %u\n", sel);
            }
        } else {
            printf("[-] Failed to build selector %u: error %d\n", sel, result);
        }

        sleep_ms(200);
    }

    printf("\n[+] All selectors sent!\n");

    // Wait a bit for display to update
    printf("\n[*] Waiting 2 seconds for display to update...\n");
    sleep_ms(2000);

    // Phase 3: Monitor device state after weather transmission
    printf("\n=== Phase 3: Checking Device State ===\n");
    printf("[*] Reading device state 5 times to check for activity...\n\n");

    for (int i = 0; i < 5; i++) {
        if (!backend->read_data(&device, readback, sizeof(readback), &readback_len)) {
            printf("[-] Read %d failed\n", i + 1);
            break;
        }

        printf("    Read %d: ", i + 1);
        print_bytes("", readback, readback_len);
        sleep_ms(500);
    }

    // Close device
    printf("\n[*] Closing device...\n");
    usb_close(&device);

    printf("\n=Test Complete=\n");
    printf("Summary: Sent all 12 weather selectors to device\n");
    printf("If LCD is updated, the display should now show weather information\n");
    return 0;
}
