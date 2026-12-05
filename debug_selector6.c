// Debug selector 6 frame building

#define _DEFAULT_SOURCE
#ifndef _WIN32
    #include <unistd.h>
#endif

#include "usb_device.h"
#include "weather_response.h"
#include "weather_sender.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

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
    if (argc < 2) {
        fprintf(stderr, "Usage: %s <weather-file>\n", argv[0]);
        return 2;
    }

    WeatherLegacyResponse weather;
    uint8_t weather_frame[WEATHER_FRAME_NATIVE_SEGMENT_CELLS];
    uint8_t readback[16] = {0x09, 0x07, 0x04, 0x05, 0x06, 0x07, 0x00, 0x0c, 
                            0x00, 0x00, 0x10, 0x10, 0x10, 0x10, 0x10, 0x10};
    
    FILE* weather_file = fopen(argv[1], "rb");
    if (!weather_file) {
        fprintf(stderr, "[-] Failed to open weather file\n");
        return 1;
    }

    fseek(weather_file, 0, SEEK_END);
    long file_size = ftell(weather_file);
    fseek(weather_file, 0, SEEK_SET);

    char* file_content = (char*)malloc(file_size + 1);
    if (fread(file_content, 1, file_size, weather_file) != (size_t)file_size) {
        fprintf(stderr, "[-] Failed to read weather file\n");
        free(file_content);
        fclose(weather_file);
        return 1;
    }

    fclose(weather_file);
    file_content[file_size] = '\0';

    printf("[*] Parsing weather data...\n");
    if (!weather_parse_legacy_records(file_content, file_size, &weather)) {
        fprintf(stderr, "[-] Failed to parse weather file\n");
        free(file_content);
        return 1;
    }

    free(file_content);

    printf("[+] Parsed weather data:\n");
    printf("    Current records: %zu\n", weather.current_record_count);
    printf("    Daily records: %zu\n", weather.day_count);
    
    // Check DAY1
    for (size_t i = 0; i < weather.day_count; i++) {
        if (weather.days[i].day_number == 1) {
            printf("\n[+] Found DAY1 with %zu records:\n", weather.days[i].record_count);
            for (size_t j = 0; j < weather.days[i].record_count; j++) {
                printf("      %s = %s\n", weather.days[i].records[j].key, 
                       weather.days[i].records[j].value);
            }
        }
    }

    printf("\n[*] Attempting to build selector 6 (DAY1)...\n");
    printf("[*] Using readback: ");
    print_bytes("", readback, 16);

    WeatherSenderResult result = weather_sender_build_weather_segment(
        6, &weather, readback, 16, weather_frame);

    printf("\n[*] Result: error code %d\n", result);
    if (result == WEATHER_SENDER_OK) {
        printf("[+] Successfully built selector 6:\n");
        printf("[+] Frame: ");
        print_bytes("", weather_frame, 32);
    } else {
        printf("[-] Failed to build selector 6\n");
        const char* error_names[] = {
            "OK",
            "UNSUPPORTED_SELECTOR",
            "MISSING_DAY",
            "MISSING_RECORD",
            "INVALID_VALUE"
        };
        if (result < 5) {
            printf("    Error: %s\n", error_names[result]);
        }
    }

    return 0;
}
