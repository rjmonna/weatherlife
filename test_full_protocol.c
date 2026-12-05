// Full protocol test: register, listen for requests, and send weather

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

    if (argc < 2) {
        fprintf(stderr, "Usage: %s <weather-file>\n", argv[0]);
        return 2;
    }

    printf("=Weather-Life Full Protocol Test=\n\n");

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

    // Load weather data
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

    // Phase 1: Send registration handshake
    printf("\n=== Phase 1: Registration Handshake ===\n");
    weather_registration_generate_id(&reg_id);
    weather_registration_build_frame(&reg_id, reg_frame);
    print_bytes("[*] Registration frame", reg_frame, sizeof(reg_frame));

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
    print_bytes("[+] Device response", readback, readback_len);

    // Phase 2: Listen for requests and respond
    printf("\n=== Phase 2: Listening for Requests ===\n");
    printf("[*] Device will now request weather selectors...\n");
    printf("[*] Waiting for requests (up to 10 seconds)...\n");

    time_t start_time = time(NULL);
    int requests_sent = 0;

    while (time(NULL) - start_time < 10) {
        // Read device state
        if (!backend->read_data(&device, readback, sizeof(readback), &readback_len)) {
            printf("[-] Failed to read device\n");
            break;
        }

        // Try to decode a request
        if (weather_sender_decode_request(readback, readback_len, &request)) {
            printf("\n[+] Device requested:\n");
            printf("    readback_len=%d\n", readback_len);
            print_bytes("    Raw readback", (uint8_t*)readback, readback_len);
            printf("    bytes[7]=0x%02x, bytes[8]=0x%02x\n", readback[7], readback[8]);
            printf("    Request type: %u\n", request.request_type);
            printf("    Selector: %u (0x%02x)\n", request.selector, request.selector);
            printf("    Device ID: %s\n", request.device_id);
            printf("    City slot: %u\n", request.city_slot);

            // Build and send weather segment
            unsigned display_selector = request.selector;
            if (display_selector > 17) {
                display_selector = 0;  // Mapped for display purposes
                printf("[*] Note: Mapping selector %u to 0 for response\n", 
                       request.selector);
            }
            
            WeatherSenderResult result = weather_sender_build_weather_segment(
                request.selector, &weather, readback, readback_len, weather_frame);

            if (result == WEATHER_SENDER_OK) {
                print_bytes("[*] Weather segment", weather_frame, sizeof(weather_frame));
                printf("[*] Sending weather segment for selector %u...\n", display_selector);

                if (backend->write_data(&device, weather_frame, sizeof(weather_frame))) {
                    printf("[+] Successfully sent weather for selector %u\n", display_selector);
                    print_bytes("    Sent frame", weather_frame, sizeof(weather_frame));
                    
                    sleep_ms(50);
                    
                    // Read device response to our weather data
                    uint8_t response[WEATHER_FRAME_NATIVE_SEGMENT_CELLS];
                    int response_len = 0;
                    if (backend->read_data(&device, response, sizeof(response), &response_len)) {
                        print_bytes("    Device response", response, response_len);
                    } else {
                        printf("    (No device response)\n");
                    }
                    
                    requests_sent++;
                    request_count++;

                    if (request_count >= 18) {
                        printf("\n[+] All 18 selectors processed successfully!\n");
                        break;
                    }
                } else {
                    printf("[-] Failed to send weather segment\n");
                }
            } else {
                printf("[-] Failed to build weather segment: %d\n", result);
                printf("    (Mapped selector would be: %u)\n", display_selector);
            }

            sleep_ms(100);
        } else {
            sleep_ms(100);
        }
    }

    if (request_count == 0) {
        printf("\n[-] No requests detected from device\n");
    } else {
        printf("\n[+] Successfully processed %d device requests\n", request_count);
    }

    // Close device
    printf("\n[*] Closing device...\n");
    usb_close(&device);

    printf("\n=Test Complete=\n");
    printf("Summary: Sent %d weather segments in response to device requests\n", requests_sent);
    return requests_sent > 0 ? 0 : 1;
}
