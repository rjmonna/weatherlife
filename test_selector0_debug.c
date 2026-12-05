#include <stdio.h>
#include <string.h>
#include <ctype.h>
#include "weather_response.h"
#include "weather_sender.h"

int main(int argc, char* argv[])
{
    FILE* f;
    char buf[8192];
    WeatherLegacyResponse weather;
    WeatherSenderRequest request;
    uint8_t readback[16];
    uint8_t frame[16];
    
    if (argc < 2) {
        fprintf(stderr, "Usage: %s <weather.dat>\n", argv[0]);
        return 1;
    }
    
    f = fopen(argv[1], "rb");
    if (!f) {
        perror("fopen");
        return 1;
    }
    
    size_t size = fread(buf, 1, sizeof(buf)-1, f);
    buf[size] = '\0';
    fclose(f);
    
    if (!weather_response_parse_legacy(buf, &weather)) {
        fprintf(stderr, "Failed to parse weather\n");
        return 1;
    }
    
    printf("Current records: %zu\n", weather.current_record_count);
    printf("\nCurrent records:\n");
    for (size_t i = 0; i < weather.current_record_count; i++) {
        printf("  %s = %s\n", weather.current[i].key, weather.current[i].value);
    }
    
    // Find CITY_AND_WMO
    for (size_t i = 0; i < weather.current_record_count; i++) {
        if (strcmp(weather.current[i].key, "CITY_AND_WMO") == 0) {
            const char* val = weather.current[i].value;
            printf("\nCITY_AND_WMO value: '%s'\n", val);
            
            // Extract city like build_header does
            const char* semi1 = strchr(val, ';');
            if (!semi1) {
                printf("Error: no first semicolon\n");
                return 1;
            }
            const char* city_start = semi1 + 1;
            const char* semi2 = strchr(city_start, ';');
            if (!semi2) {
                printf("Error: no second semicolon\n");
                return 1;
            }
            size_t city_len = semi2 - city_start;
            printf("City: '%.*s' (length %zu)\n", (int)city_len, city_start, city_len);
            
            uint8_t table[40] = {0};
            for (size_t j = 0; j < city_len && j < 39; j++) {
                char c = city_start[j];
                table[j] = (uint8_t)((c >= 'a' && c <= 'z') ? c - 0x20 : c);
            }
            
            uint8_t values[10] = {0};
            values[0] = (uint8_t)city_len;
            memcpy(values + 1, table, 9);
            
            printf("\nSelector 0 header bytes:\n");
            for (int i = 0; i < 10; i++) {
                printf("  values[%d] = 0x%02x ('%c')\n", i, values[i], 
                       (values[i] >= 32 && values[i] < 127) ? values[i] : '?');
            }
            
            // Try building the actual frame
            memset(readback, 0x10, sizeof(readback));
            WeatherSenderResult res = weather_sender_build_segment(0, &weather, readback, sizeof(readback), frame);
            printf("\nBuild result: %d\n", res);
            if (res == WEATHER_SENDER_OK) {
                printf("Frame bytes:\n");
                for (int i = 0; i < 16; i++) {
                    printf("  frame[%d] = 0x%02x\n", i, frame[i]);
                }
            }
            break;
        }
    }
    
    return 0;
}
