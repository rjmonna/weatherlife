#define _DEFAULT_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <errno.h>
#include <stdbool.h>

#define WEATHER_RESPONSE_MAX_CURRENT_RECORDS 32
#define WEATHER_RESPONSE_MAX_DAYS 6
#define WEATHER_RESPONSE_MAX_DAILY_RECORDS 7

typedef struct {
    char key[32];
    char value[256];
    int bit_length;
} WeatherLegacyRecord;

typedef struct {
    int day_number;
    char date[9];
    WeatherLegacyRecord records[WEATHER_RESPONSE_MAX_DAILY_RECORDS];
    size_t record_count;
} WeatherLegacyDay;

typedef struct {
    WeatherLegacyRecord current[WEATHER_RESPONSE_MAX_CURRENT_RECORDS];
    size_t current_record_count;
    WeatherLegacyDay days[WEATHER_RESPONSE_MAX_DAYS];
    size_t day_count;
} WeatherLegacyResponse;

static char* skip_space(char* str) {
    while (*str && isspace((unsigned char)*str)) str++;
    return str;
}

static bool append_record(const char* line, WeatherLegacyRecord* record)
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
    if (key_length == 0 || key_length >= sizeof(record->key)) {
        printf("  FAIL: key_length=%zu\n", key_length);
        return false;
    }
    memcpy(record->key, cursor, key_length);
    record->key[key_length] = '\0';
    printf("  key='%s'\n", record->key);

    cursor = skip_space(key_end);
    printf("  after key: cursor='%s'\n", cursor);
    if (*cursor == '<' && strcmp(record->key, "CITY_AND_WMO") != 0) {
        const char* bit_open = cursor;
        const char* bit_close = strchr(bit_open + 1, '>');
        if (!bit_close) {
            printf("  FAIL: no bit_close\n");
            return false;
        }
        const char* after_bits = skip_space((char*)(bit_close + 1));
        printf("  after_bits='%s', *after_bits='%c'\n", after_bits, *after_bits);
        if (*after_bits == '<') {
            printf("  parsing as bit length\n");
            errno = 0;
            bit_length = strtol(bit_open + 1, &bit_end, 10);
            if (errno || bit_end != bit_close || bit_length < 0 || bit_length > 255) {
                printf("  FAIL: bit parse failed\n");
                return false;
            }
            cursor = after_bits;
        }
    }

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
            printf("  FAIL: no semicolon\n");
            return false;
        }
        value_length = (size_t)(last_semicolon - value_start);
        if (value_length + 2 >= sizeof(record->value)) {
            printf("  FAIL: value too long\n");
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
            printf("  FAIL: no value_open\n");
            return false;
        }
        value_close = strchr(value_open + 1, '>');
        if (!value_close) {
            printf("  FAIL: no value_close\n");
            return false;
        }
        value_length = (size_t)(value_close - value_open + 1);
        if (value_length >= sizeof(record->value)) {
            printf("  FAIL: value too long\n");
            return false;
        }
        memcpy(record->value, value_open, value_length);
        record->value[value_length] = '\0';
    }
    printf("  OK: key='%s', value='%s'\n", record->key, record->value);
    record->bit_length = (int)bit_length;
    return true;
}

static bool parse_day_header(const char* line, int* day_number, char date[9])
{
    const char* cursor = line;
    char* date_end;
    long number;

    if (cursor[0] != 'D' || cursor[1] != 'A' || cursor[2] != 'Y') return false;
    errno = 0;
    number = strtol(cursor + 3, &date_end, 10);
    if (errno || number < 1 || number > 6 || date_end == cursor + 3 ||
        !isspace((unsigned char)*date_end)) return false;
    *day_number = (int)number;
    cursor = skip_space((char*)date_end);
    for (int i = 0; i < 8; i++) {
        if (cursor[i] < '0' || cursor[i] > '9') return false;
        date[i] = cursor[i];
    }
    date[8] = '\0';
    cursor += 8;
    cursor = skip_space((char*)cursor);
    return *cursor == ';' && *skip_space((char*)(cursor + 1)) == '\0';
}

bool weather_parse_legacy_records(const char* response, size_t response_length,
                                  WeatherLegacyResponse* parsed)
{
    const char* cursor;
    const char* end;
    char line[512];
    int active_day = -1;

    if (!response || !parsed) return false;
    memset(parsed, 0, sizeof(*parsed));
    cursor = response;
    end = response + response_length;
    int line_num = 0;
    while (cursor < end) {
        const char* line_end = memchr(cursor, '\n', (size_t)(end - cursor));
        const char* limit = line_end ? line_end : end;
        size_t line_length = (size_t)(limit - cursor);
        char* trimmed;

        if (line_length > 0 && cursor[line_length - 1] == '\r') line_length--;
        if (line_length >= sizeof(line)) {
            printf("Line %d: too long\n", line_num);
            return false;
        }
        memcpy(line, cursor, line_length);
        line[line_length] = '\0';
        trimmed = skip_space(line);
        
        printf("Line %d: '%s'\n", line_num, line);
        
        if (*trimmed == '\0' || *trimmed == ';' || *trimmed == '#' ||
            strcmp(trimmed, "DES           BIT LENGTH    DATA") == 0) {
            printf("  SKIP: empty/comment\n");
            cursor = line_end ? line_end + 1 : end;
            line_num++;
            continue;
        }

        if (parsed->current_record_count == 0 && parsed->day_count == 0 &&
            !strchr(trimmed, '<') && !strchr(trimmed, '>')) {
            const char* separator = strchr(trimmed, ';');
            if (separator && !strchr(separator + 1, ';')) {
                printf("  SKIP: single semicolon\n");
                cursor = line_end ? line_end + 1 : end;
                line_num++;
                continue;
            }
        }

        if (strncmp(trimmed, "DAY", 3) == 0) {
            WeatherLegacyDay* day;
            printf("  Trying DAY header\n");
            if (parsed->day_count >= WEATHER_RESPONSE_MAX_DAYS ||
                !parse_day_header(trimmed, &active_day, line + 1)) {
                printf("  Not a DAY header, treating as regular record\n");
                // Fall through to regular record handling
            } else {
                printf("  Successfully parsed DAY header: day_number=%d\n", active_day);
                day = &parsed->days[parsed->day_count++];
                day->day_number = active_day;
                memcpy(day->date, line + 1, sizeof(day->date));
                cursor = line_end ? line_end + 1 : end;
                line_num++;
                continue;
            }
        }

        if (active_day < 0) {
            printf("  Adding to current records\n");
            if (parsed->current_record_count >= WEATHER_RESPONSE_MAX_CURRENT_RECORDS ||
                !append_record(trimmed, &parsed->current[parsed->current_record_count++])) {
                printf("  FAIL: append to current\n");
                return false;
            }
        } else {
            printf("  Adding to day records\n");
            WeatherLegacyDay* day = &parsed->days[parsed->day_count - 1];
            if (day->record_count >= WEATHER_RESPONSE_MAX_DAILY_RECORDS ||
                !append_record(trimmed, &day->records[day->record_count++])) {
                printf("  FAIL: append to day\n");
                return false;
            }
        }
        cursor = line_end ? line_end + 1 : end;
        line_num++;
    }
    
    printf("\nParse complete: %zu current, %zu days\n", parsed->current_record_count, parsed->day_count);
    printf("Returning: %s\n", parsed->current_record_count > 0 ? "true" : "false");
    return parsed->current_record_count > 0;
}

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
    
    printf("Parsing...\n\n");
    
    if (!weather_parse_legacy_records(content, size, &weather)) {
        printf("\nParse FAILED\n");
        free(content);
        return 1;
    }
    
    printf("\nParse SUCCESS\n");
    printf("Current records: %zu\n", weather.current_record_count);
    printf("Daily records: %zu\n", weather.day_count);
    
    free(content);
    return 0;
}
