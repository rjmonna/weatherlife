#include "weather_response.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(int argc, char* argv[]) {
    FILE* f = fopen(argv[1], "rb");
    char* content;
    long size;
    WeatherLegacyResponse weather;
    
    fseek(f, 0, SEEK_END);
    size = ftell(f);
    fseek(f, 0, SEEK_SET);
    
    content = malloc(size + 1);
    fread(content, 1, size, f);
    content[size] = '\0';
    fclose(f);
    
    printf("Parsing...\n");
    
    if (!weather_parse_legacy_records(content, size, &weather)) {
        printf("Parse FAILED\n");
        free(content);
        return 1;
    }
    
    printf("Parse SUCCESS\n");
    printf("Current records: %zu\n", weather.current_record_count);
    printf("Daily records: %zu\n", weather.day_count);
    
    for (size_t i = 0; i < weather.current_record_count; i++) {
        printf("  Record %zu: key=%s, value=%s\n", i, weather.current[i].key, weather.current[i].value);
    }
    
    free(content);
    return 0;
}
