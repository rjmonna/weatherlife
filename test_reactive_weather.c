// Reactive weather sender: register, then respond to device requests
// This follows the actual protocol: device sends requests, we send responses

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
    WeatherSenderRequest request;
    uint8_t reg_frame[WEATHER_REGISTRATION_FRAME_SIZE];
    uint8_t readback[WEATHER_REGISTRATION_FRAME_SIZE];
    uint8_t weather_frame[WEATHER_FRAME_NATIVE_SEGMENT_CELLS];
    int readback_len;
    int request_count = 0;
    FILE* weather_file;
    char* file_content;
    long file_size;
    time_t start_time;

    if (argc < 2) {
        fprintf(stderr, "Usage: %s <weather-file> [timeout_seconds]\n", argv[0]);
        return 2;
    }

    int timeout_seconds = 30;
    if (argc >= 3) {
        timeout_seconds = atoi(argv[2]);
    }

    printf("=Weather-Life Reactive Weather Sender=\n");
    printf("(Listening for device requests and responding)\n\n");

    // Initialize backend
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

    printf("[+] Read %ld bytes\n", file_size);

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
    print_bytes("", reg_frame, WEATHER_REGISTRATION_FRAME_SIZE);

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

    // Send STATUS command to transition device state
    printf("\n[*] Sending STATUS command to transition device...\n");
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

    // Phase 2: Listen for requests and send weather
    printf("\n=== Phase 2: Responding to Device Requests ===\n");
    printf("[*] Listening for device requests (timeout: %d seconds)...\n\n", timeout_seconds);

    start_time = time(NULL);
    int selectors_sent = 0;

    while (time(NULL) - start_time < timeout_seconds) {
        // Try to read a request from device
        int bytes_read = 0;
        if (!backend->read_data(&device, readback, sizeof(readback), &bytes_read)) {
            sleep_ms(100);
            continue;
        }

        if (bytes_read == 0) {
            sleep_ms(100);
            continue;
        }

        request_count++;
        printf("--- Request %d ---\n", request_count);
        printf("[*] Device request: ");
        print_bytes("", readback, bytes_read);

        // Decode the request
        if (!weather_sender_decode_request(readback, bytes_read, &request)) {
            printf("[-] Failed to decode request (not a weather request?)\n");
            sleep_ms(100);
            continue;
        }

        printf("[*] Decoded: type=%u selector=%u\n", request.request_type, request.selector);

        // Build response for the requested selector
        WeatherSenderResult result = weather_sender_build_weather_segment(
            request.selector, &weather, readback, bytes_read, weather_frame);

        if (result == WEATHER_SENDER_OK) {
            printf("[+] Built weather segment for selector %u\n", request.selector);
            printf("    Frame: ");
            print_bytes("", weather_frame, WEATHER_FRAME_NATIVE_SEGMENT_CELLS);

            if (backend->write_data(&device, weather_frame, sizeof(weather_frame))) {
                printf("[+] Successfully sent selector %u\n", request.selector);
                selectors_sent++;
            } else {
                printf("[-] Failed to send selector %u\n", request.selector);
            }
        } else {
            printf("[-] Failed to build selector %u: error %d\n", request.selector, result);
        }

        sleep_ms(100);

        if (request_count >= 30) {
            printf("\n[+] Processed 30 requests, stopping\n");
            break;
        }
    }

    printf("\n[+] Listener stopped\n");
    printf("Summary: %d requests received, %d selectors sent\n", request_count, selectors_sent);

    // Close device
    printf("\n[*] Closing device...\n");
    usb_close(&device);

    printf("\n=Test Complete=\n");
    return 0;
}
