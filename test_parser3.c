#include "weather_response.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <errno.h>

static char* skip_space(char* str) {
    while (*str && isspace((unsigned char)*str)) str++;
    return str;
}

static bool append_record_test(const char* line, WeatherLegacyRecord* record)
{
    const char* cursor = line;
    const char* value_open;
    const char* value_close;
    char* key_end;
    char* bit_end;
    long bit_length = 0;
    size_t key_length;
    size_t value_length;

    printf("[append_record] line='%s'\n", line);

    cursor = skip_space((char*)cursor);
    key_end = (char*)cursor;
    while (*key_end && !isspace((unsigned char)*key_end)) key_end++;
    key_length = (size_t)(key_end - cursor);
    if (key_length == 0 || key_length >= sizeof(record->key)) return false;
    memcpy(record->key, cursor, key_length);
    record->key[key_length] = '\0';
    printf("  key='%s'\n", record->key);

    cursor = skip_space(key_end);
    printf("  after key: cursor='%s'\n", cursor);
    if (*cursor == '<' && strcmp(record->key, "CITY_AND_WMO") != 0) {
        const char* bit_open = cursor;
        const char* bit_close = strchr(bit_open + 1, '>');
        if (!bit_close) {
            printf("  no bit_close\n");
            return false;
        }
        const char* after_bits = skip_space((char*)(bit_close + 1));
        printf("  after_bits='%s', *after_bits='%c'\n", after_bits, *after_bits);
        if (*after_bits == '<') {
            printf("  parsing as bit length\n");
            errno = 0;
            bit_length = strtol(bit_open + 1, &bit_end, 10);
            if (errno || bit_end != bit_close || bit_length < 0 || bit_length > 255) {
                printf("  bit parse failed\n");
                return false;
            }
            cursor = after_bits;
        } else {
            printf("  not parsing as bit length\n");
        }
    }

    printf("  before value parse: cursor='%s'\n", cursor);
    if (strcmp(record->key, "CITY_AND_WMO") == 0) {
        printf("  handling CITY_AND_WMO\n");
        const char* value_start = cursor;
        const char* end_scan = cursor;
        const char* last_semicolon = NULL;
        while (*end_scan) {
            if (*end_scan == ';') last_semicolon = end_scan;
            end_scan++;
        }
        if (!last_semicolon) {
            printf("  no semicolon\n");
            return false;
        }
        value_length = (size_t)(last_semicolon - value_start);
        if (value_length + 2 >= sizeof(record->value)) {
            printf("  value too long\n");
            return false;
        }
        record->value[0] = '<';
        memcpy(record->value + 1, value_start, value_length);
        record->value[value_length + 1] = '>';
        record->value[value_length + 2] = '\0';
    } else {
        printf("  handling normal record\n");
        value_open = strchr(cursor, '<');
        if (!value_open) {
            printf("  no value_open\n");
            return false;
        }
        value_close = strchr(value_open + 1, '>');
        if (!value_close) {
            printf("  no value_close\n");
            return false;
        }
        value_length = (size_t)(value_close - value_open + 1);
        if (value_length >= sizeof(record->value)) {
            printf("  value too long\n");
            return false;
        }
        memcpy(record->value, value_open, value_length);
        record->value[value_length] = '\0';
    }
    printf("  result: key='%s', value='%s'\n", record->key, record->value);
    record->bit_length = (int)bit_length;
    return true;
}

int main(int argc, char* argv[]) {
    WeatherLegacyRecord rec;
    
    if (append_record_test("CITY_AND_WMO NL;Rotterdam;NL006;", &rec)) {
        printf("OK\n\n");
    } else {
        printf("FAILED\n\n");
    }
    
    if (append_record_test("TEMP <6.9>;", &rec)) {
        printf("OK\n\n");
    } else {
        printf("FAILED\n\n");
    }
    
    return 0;
}
