// Test program to send actual weather data to the device

#define _DEFAULT_SOURCE
#ifndef _WIN32
    #include <unistd.h>
#endif

#include "usb_device.h"
#include "weather_response.h"
#include "weather_sender.h"
#include "weather_session.h"
#include "device_registration.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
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

static bool send_weather_segment(USBBackend* backend, USBDevice* device,
                                 unsigned selector,
                                 const WeatherLegacyResponse* weather,
                                 const uint8_t* device_readback,
                                 size_t readback_len)
{
    uint8_t frame[16];
    WeatherSenderResult result;

    printf("\n[*] Building weather segment for selector %u...\n", selector);

    result = weather_sender_build_weather_segment(
        selector, weather, device_readback, readback_len, frame);

    if (result != WEATHER_SENDER_OK) {
        printf("[-] Failed to build weather segment: %d\n", result);
        return false;
    }

    print_bytes("[*] Segment data", frame, sizeof(frame));

    printf("[*] Sending weather segment...\n");
    if (!backend->write_data(device, frame, sizeof(frame))) {
        printf("[-] Failed to write weather segment\n");
        return false;
    }

    sleep_ms(2);  // 2ms delay
    return true;
}

int main(int argc, char* argv[])
{
    USBBackend* backend;
    USBDevice device = {0};
    WeatherLegacyResponse weather;
    uint8_t readback[16];
    int readback_len;
    FILE* weather_file;
    char* file_content;
    long file_size;
    int test_selectors[] = {0, 1, 2, 3, 6, 8, 9};
    int selector_count = sizeof(test_selectors) / sizeof(test_selectors[0]);

    if (argc < 2) {
        fprintf(stderr, "Usage: %s <weather-file>\n", argv[0]);
        return 2;
    }

    printf("=Weather-Life Weather Sender Test=\n\n");

    // Initialize backend
    backend = usb_get_backend();
    if (!backend) {
        fprintf(stderr, "[-] Failed to get USB backend\n");
        return 1;
    }

    // Open device
    printf("[*] Opening Tenx device...\n");
    if (!usb_find_weather_device(&device)) {
        fprintf(stderr, "[-] Failed to find/open weather device\n");
        return 1;
    }

    printf("[+] Successfully opened device at: %s\n", device.device_path);

    // Initialize device
    printf("[*] Initializing device...\n");
    if (!usb_init_device(&device)) {
        printf("[!] Device initialization may have failed, continuing anyway\n");
    }

    // Read current device state for readback
    printf("[*] Reading current device state for readback...\n");
    if (!backend->read_data(&device, readback, sizeof(readback), &readback_len)) {
        fprintf(stderr, "[-] Failed to read device\n");
        usb_close(&device);
        return 1;
    }
    print_bytes("[+] Device readback", readback, readback_len);

    // Read weather file
    printf("\n[*] Loading weather file: %s\n", argv[1]);
    weather_file = fopen(argv[1], "rb");
    if (!weather_file) {
        perror("fopen");
        usb_close(&device);
        return 1;
    }

    fseek(weather_file, 0, SEEK_END);
    file_size = ftell(weather_file);
    fseek(weather_file, 0, SEEK_SET);

    file_content = (char*)malloc(file_size + 1);
    if (!file_content) {
        fprintf(stderr, "[-] Memory allocation failed\n");
        fclose(weather_file);
        usb_close(&device);
        return 1;
    }

    size_t read_size = fread(file_content, 1, file_size, weather_file);
    file_content[read_size] = '\0';
    fclose(weather_file);

    printf("[+] Read %zu bytes from weather file\n", read_size);

    // Parse weather
    printf("[*] Parsing weather data...\n");
    if (!weather_parse_legacy_records(file_content, read_size, &weather)) {
        fprintf(stderr, "[-] Failed to parse weather data\n");
        free(file_content);
        usb_close(&device);
        return 1;
    }

    printf("[+] Successfully parsed weather data\n");
    printf("    Current records: %zu\n", weather.current_record_count);
    printf("    Daily records: %zu\n", weather.day_count);

    free(file_content);

    // Send weather segments
    printf("\n=== Sending Weather Segments ===\n");
    for (int i = 0; i < selector_count; i++) {
        unsigned selector = test_selectors[i];
        uint8_t before[16], after[16];
        int before_len, after_len;

        // Read before
        if (!backend->read_data(&device, before, sizeof(before), &before_len)) {
            printf("[-] Failed to read before state\n");
            continue;
        }

        // Send segment
        if (!send_weather_segment(backend, &device, selector, &weather, readback, readback_len)) {
            printf("[-] Failed to send selector %u\n", selector);
            continue;
        }

        sleep_ms(50);

        // Read after
        if (!backend->read_data(&device, after, sizeof(after), &after_len)) {
            printf("[-] Failed to read after state\n");
            continue;
        }

        print_bytes("[*] Device state before", before, before_len);
        print_bytes("[+] Device state after", after, after_len);

        if (memcmp(before, after, before_len) != 0) {
            printf("[+] Device responded to weather data!\n");
        } else {
            printf("[-] No device response detected\n");
        }
    }

    // Close device
    printf("\n[*] Closing device...\n");
    usb_close(&device);

    printf("\n=Test Complete=\n");
    return 0;
}
