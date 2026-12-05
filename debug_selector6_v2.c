#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "src/weather_response.h"
#include "src/weather_sender.h"

static void print_bytes(const char* prefix, const uint8_t* data, size_t len) {
    printf("%s: ", prefix);
    for (size_t i = 0; i < len; i++) {
        printf("%02x ", data[i]);
    }
    printf("\n");
}

static char* read_file(const char* filename, size_t* out_size) {
    FILE* f = fopen(filename, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    fseek(f, 0, SEEK_SET);
    char* buf = malloc(size);
    if (!buf) {
        fclose(f);
        return NULL;
    }
    if (fread(buf, 1, size, f) != (size_t)size) {
        free(buf);
        fclose(f);
        return NULL;
    }
    fclose(f);
    *out_size = size;
    return buf;
}

int main(int argc, char* argv[]) {
    WeatherLegacyResponse weather = {0};
    uint8_t readback[16];
    uint8_t frame[16];
    WeatherSenderResult result;
    char* content;
    size_t size;
    
    if (argc != 2) {
        fprintf(stderr, "Usage: %s <weather-file>\n", argv[0]);
        return 1;
    }
    
    // Load and parse weather file
    content = read_file(argv[1], &size);
    if (!content) {
        fprintf(stderr, "Failed to open file\n");
        return 1;
    }
    
    if (!weather_parse_legacy_records(content, size, &weather)) {
        fprintf(stderr, "Failed to parse weather file\n");
        free(content);
        return 1;
    }
    free(content);
    
    printf("Loaded weather data: %u days\n", (unsigned)weather.day_count);
    if (weather.day_count == 0) {
        fprintf(stderr, "No days loaded\n");
        return 1;
    }
    
    // Check day 1 records
    printf("\nDay 1 has %u records:\n", (unsigned)weather.days[0].record_count);
    for (unsigned i = 0; i < weather.days[0].record_count; i++) {
        const WeatherLegacyRecord* rec = &weather.days[0].records[i];
        printf("  [%u] %s = %s (bits: %d)\n", i, rec->key, rec->value, rec->bit_length);
    }
    
    // Simulate a STATUS response
    memset(readback, 0x10, sizeof(readback));
    readback[0] = 0x09;
    
    // Try to build selector 6
    printf("\n=== Attempting to build Selector 6 (DAY1) ===\n");
    result = weather_sender_build_weather_segment(6, &weather, readback, sizeof(readback), frame);
    
    printf("Result code: %d\n", result);
    switch (result) {
        case WEATHER_SENDER_OK:
            printf("SUCCESS! Frame: ");
            print_bytes("", frame, 16);
            break;
        case WEATHER_SENDER_UNSUPPORTED_SELECTOR:
            printf("Selector not supported\n");
            break;
        case WEATHER_SENDER_MISSING_DAY:
            printf("Missing required day\n");
            break;
        case WEATHER_SENDER_MISSING_RECORD:
            printf("Missing required record\n");
            break;
        case WEATHER_SENDER_INVALID_VALUE:
            printf("Invalid field value - parsing failed\n");
            break;
        default:
            printf("Unknown error\n");
    }
    
    return result == WEATHER_SENDER_OK ? 0 : 1;
}
