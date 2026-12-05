#ifndef _WIN32
#define _POSIX_C_SOURCE 199309L
#endif

// weather-life/src/main_discover.c
// Main executable to discover and test weather device

#include "usb_device.h"
#include "device_registration.h"
#include "weather_frame.h"
#include "weather_sender.h"
#include "weather_session.h"
#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifdef _WIN32
    #include <windows.h>
    #define SLEEP(ms) Sleep(ms)
#else
    #include <time.h>
    static void sleep_ms(unsigned int milliseconds)
    {
        struct timespec delay = {
            (time_t)(milliseconds / 1000),
            (long)(milliseconds % 1000) * 1000000L
        };
        while (nanosleep(&delay, &delay) == -1 && errno == EINTR) {
        }
    }
    #define SLEEP(ms) sleep_ms(ms)
#endif

static bool print_read_response(const char* label, const uint8_t* response,
                                int response_length)
{
    uint8_t request_type;
    if (response_length < 0 ||
        !weather_session_read_type(response, (size_t)response_length,
                                   &request_type)) {
        fprintf(stderr, "[-] %s: invalid response cells; readback redacted\n", label);
        return false;
    }
    printf("%s: %d valid cells, outer type %u; readback redacted\n",
           label, response_length, request_type);
    return true;
}

static bool parse_payload_hex(const char* text, uint8_t payload[WEATHER_FRAME_SIZE])
{
    if (!text || strlen(text) != WEATHER_FRAME_SIZE * 2) return false;

    for (int i = 0; i < WEATHER_FRAME_SIZE; i++) {
        if (!isxdigit((unsigned char)text[i * 2]) ||
            !isxdigit((unsigned char)text[i * 2 + 1])) return false;
        char byte_text[3] = {text[i * 2], text[i * 2 + 1], '\0'};
        char* end = NULL;
        unsigned long value = strtoul(byte_text, &end, 16);
        if (!end || *end != '\0') return false;
        payload[i] = (uint8_t)value;
    }
    return true;
}

static bool write_native_segment(USBBackend* backend, USBDevice* device,
                                 const uint8_t* frame, size_t cell_count)
{
    const size_t chunk_size = 16;

    if (!backend || !device || !frame || cell_count == 0 ||
        cell_count % chunk_size != 0) {
        return false;
    }

    for (size_t offset = 0; offset < cell_count; offset += chunk_size) {
        bool written = false;
        for (int attempt = 0; attempt < 5 && !written; attempt++) {
            written = backend->write_data(device, frame + offset, (int)chunk_size);
            if (!written) SLEEP(20);
        }
        if (!written) {
            fprintf(stderr, "[-] Native payload chunk at cell %zu failed; segment may be partial\n",
                    offset);
            return false;
        }
        if (offset + chunk_size < cell_count) {
            SLEEP(2);
        }
    }
    return true;
}

static char g_upd_line[160];

static void remember_upd_line(const char* text, size_t length)
{
    const char* end = text + length;
    for (const char* line = text; line < end; ) {
        const char* eol = line;
        while (eol < end && *eol != '\n' && *eol != '\r') eol++;
        if (eol - line > 3 && strncmp(line, "UPD", 3) == 0) {
            size_t n = (size_t)(eol - line);
            if (n >= sizeof(g_upd_line)) n = sizeof(g_upd_line) - 1;
            memcpy(g_upd_line, line, n);
            g_upd_line[n] = '\0';
            return;
        }
        line = eol;
        while (line < end && (*line == '\n' || *line == '\r')) line++;
    }
}

static bool read_weather_file(const char* path, WeatherLegacyResponse* weather)
{
    FILE* file = NULL;
    long file_size;
    char* contents = NULL;
    bool parsed = false;

    file = fopen(path, "rb");
    if (!file) {
        fprintf(stderr, "[-] Could not open weather response file: %s\n", path);
        return false;
    }
    if (fseek(file, 0, SEEK_END) != 0 ||
        (file_size = ftell(file)) <= 0 || file_size > 1024 * 1024 ||
        fseek(file, 0, SEEK_SET) != 0) {
        fprintf(stderr, "[-] Weather response file is empty, too large, or unreadable\n");
        fclose(file);
        return false;
    }
    contents = (char*)malloc((size_t)file_size);
    if (!contents) {
        fprintf(stderr, "[-] Could not allocate weather response buffer\n");
        fclose(file);
        return false;
    }
    if (fread(contents, 1, (size_t)file_size, file) != (size_t)file_size) {
        fprintf(stderr, "[-] Could not read complete weather response file\n");
    } else if (!weather_parse_legacy_records(contents, (size_t)file_size, weather)) {
        fprintf(stderr, "[-] Weather file does not match the parsed legacy named-record format\n");
    } else {
        remember_upd_line(contents, (size_t)file_size);
        parsed = true;
    }
    free(contents);
    fclose(file);
    return parsed;
}

static bool parse_positive_seconds(const char* text, int* seconds)
{
    char* end;
    long value;

    if (!text || !seconds) return false;
    errno = 0;
    value = strtol(text, &end, 10);
    if (end == text || *end != '\0' || errno == ERANGE ||
        value <= 0 || value > 86400) {
        return false;
    }
    *seconds = (int)value;
    return true;
}

// The outer type-1 registration/city exchange and type-8 control path use
// separate formats.
// Mirrors usbwr.exe startup: repeat the registration frame every 100 ms until
// the readback echoes the id, then send the 64-bit init frame whose 8-bit field
// is the last two hex digits of the reg.dat code ("c48eb" -> 0xeb). The
// original's session flag starts at 1 but can change with device.dat; this
// bounded registration path uses the startup value.
static bool run_registration_and_init(USBBackend* backend, USBDevice* device,
                                      const char* reg_code)
{
    uint8_t field_hex[2];
    WeatherRegistrationId id;
    uint8_t reg[WEATHER_FRAME_SIZE];
    bool matched = false;

    if (!reg_code || strlen(reg_code) != 5) return false;
    for (int i = 0; i < 2; i++) {
        char c = reg_code[3 + i];
        if (c >= '0' && c <= '9') field_hex[i] = (uint8_t)(c - '0');
        else if (c >= 'a' && c <= 'f') field_hex[i] = (uint8_t)(c - 'a' + 10);
        else if (c >= 'A' && c <= 'F') field_hex[i] = (uint8_t)(c - 'A' + 10);
        else return false;
    }
    srand((unsigned)time(NULL));
    weather_registration_generate_id(&id);
    weather_registration_build_frame(&id, reg);
    for (int attempt = 0; attempt < 30 && !matched; attempt++) {
        uint8_t resp[WEATHER_FRAME_SIZE];
        uint8_t decoded[WEATHER_REGISTRATION_FRAME_SIZE];
        int length = 0;
        if (!backend->write_data(device, reg, sizeof(reg))) return false;
        SLEEP(100);
        if (backend->read_data(device, resp, sizeof(resp), &length) &&
            length >= WEATHER_REGISTRATION_FRAME_SIZE) {
            weather_registration_decode_response(resp, decoded);
            matched = weather_registration_response_matches(decoded, &id);
        }
    }
    printf("Registration acknowledgment: %s\n", matched ? "matched" : "not matched");
    if (!matched) return false;

    uint8_t init[WEATHER_FRAME_SIZE];
    if (!weather_session_build_init_frame((uint8_t)((field_hex[0] << 4) | field_hex[1]),
                                          true, init) ||
        !write_native_segment(backend, device, init, sizeof(init))) {
        return false;
    }
    printf("Init frame sent\n");
    return true;
}

// usbwr.exe stamps the dongle with the weather file's UPD month/day/hour/minute.
static bool send_upd_timestamp(USBBackend* backend, USBDevice* device,
                               bool use_current_time)
{
    unsigned parts[4] = {0, 0, 0, 0};
    size_t found = 0;
    uint8_t idle[WEATHER_FRAME_SIZE];
    uint8_t stamp[WEATHER_SESSION_CONTROL_CELLS];

    if (use_current_time) {
        time_t now = time(NULL);
        struct tm local = *localtime(&now);
        parts[0] = (unsigned)local.tm_mon + 1;
        parts[1] = (unsigned)local.tm_mday;
        parts[2] = (unsigned)local.tm_hour;
        parts[3] = (unsigned)local.tm_min;
        found = 5;
    }
    for (const char* p = g_upd_line; !use_current_time && *p && found < 5; p++) {
        if (*p != '<') continue;
        if (found++ == 0) continue;
        parts[found - 2] = (unsigned)strtoul(p + 1, NULL, 10);
    }
    if (found != 5) return false;
    memset(idle, 0x10, sizeof(idle));
    if (!weather_session_build_timestamp_frame(idle, sizeof(idle), 4,
            (uint8_t)parts[0], (uint8_t)parts[1], (uint8_t)parts[2],
            (uint8_t)parts[3], true, stamp)) {
        return false;
    }
    printf("Timestamp frame (UPD %02u/%02u %02u:%02u)\n", parts[0], parts[1],
           parts[2], parts[3]);
    return write_native_segment(backend, device, stamp, sizeof(stamp));
}

static bool send_current_timestamp_once(USBBackend* backend, USBDevice* device)
{
    uint8_t response[WEATHER_FRAME_SIZE];
    uint8_t frame[WEATHER_SESSION_CONTROL_CELLS];
    int response_length = 0;
    time_t now;
    struct tm* local_time;

    if (!backend->read_data(device, response, sizeof(response),
                            &response_length)) {
        fprintf(stderr, "[-] Baseline read failed; no timestamp sent\n");
        return false;
    }
    if (response_length != WEATHER_FRAME_SIZE) {
        fprintf(stderr, "[-] Expected a 16-byte idle readback; no timestamp sent\n");
        return false;
    }
    for (size_t i = 0; i < sizeof(response); i++) {
        if (response[i] != 0x10) {
            fprintf(stderr, "[-] Device is not idle; no timestamp sent\n");
            return false;
        }
    }

    now = time(NULL);
    local_time = localtime(&now);
    if (!local_time ||
        !weather_session_build_timestamp_frame(
            response, sizeof(response), 4,
            (uint8_t)(local_time->tm_mon + 1), (uint8_t)local_time->tm_mday,
            (uint8_t)local_time->tm_hour, (uint8_t)local_time->tm_min, true,
            frame)) {
        fprintf(stderr, "[-] Could not build the confirmed timestamp frame\n");
        return false;
    }
    printf("Sending one confirmed native timestamp frame\n");
    if (!write_native_segment(backend, device, frame, sizeof(frame))) {
        return false;
    }
    SLEEP(100);
    response_length = 0;
    if (!backend->read_data(device, response, sizeof(response),
                            &response_length)) {
        fprintf(stderr, "[-] Follow-up read failed after timestamp write\n");
        return false;
    }
    return print_read_response("Readback after timestamp", response, response_length);
}

static bool run_listen_and_answer(USBBackend* backend, USBDevice* device,
                                  int seconds, const char* reg_code)
{
    if (reg_code && !run_registration_and_init(backend, device, reg_code)) {
        fprintf(stderr, "[-] Registration/init failed\n");
        return false;
    }
    int last_length = 0;
    uint8_t last[WEATHER_FRAME_SIZE] = {0};
    bool have_last = false;
    WeatherSessionState session;
    const int stamp_period_ticks = 58000 / WEATHER_SESSION_POLL_INTERVAL_MS;

    weather_session_state_init(&session);
    for (int tick = 0; tick < seconds * 1000 / WEATHER_SESSION_POLL_INTERVAL_MS; tick++) {
        uint8_t response[WEATHER_FRAME_SIZE];
        int length = 0;
        if (reg_code && tick % stamp_period_ticks == 0 &&
            !send_upd_timestamp(backend, device, false)) {
            fprintf(stderr, "[-] Could not send the UPD timestamp frame\n");
            return false;
        }
        bool read_ok = backend->read_data(device, response, sizeof(response),
                                          &length);
        WeatherSessionAction action = weather_session_on_read(&session, read_ok);
        if (!read_ok) {
            if (action == WEATHER_SESSION_RECOVER_DEVICE) {
                fprintf(stderr,
                        "[-] Read failed four times; stopping instead of reconnecting "
                        "without the unresolved startup initialization field\n");
                return false;
            }
            SLEEP(WEATHER_SESSION_POLL_INTERVAL_MS);
            continue;
        }
        if (action != WEATHER_SESSION_PROCESS_RESPONSE ||
            length < WEATHER_FRAME_NATIVE_SELECTOR6_PREFIX_CELLS ||
            length > (int)sizeof(response)) {
            fprintf(stderr, "[-] Read returned an invalid response length (%d); no write sent\n",
                    length);
            return false;
        }
        bool clean = true;
        for (int i = 0; i < length; i++) {
            if ((response[i] & 0xf0) != 0x10) clean = false;
        }
        if (!clean) {
            SLEEP(WEATHER_SESSION_POLL_INTERVAL_MS);
            continue;
        }
        bool changed = !have_last || length != last_length ||
                       memcmp(last, response, (size_t)length) != 0;
        WeatherSenderRequest request;
        if (!weather_sender_decode_request(response, (size_t)length, &request)) {
            if (changed) {
                fprintf(stderr, "[-] Readback has invalid request cells; no response sent\n");
            }
            SLEEP(WEATHER_SESSION_POLL_INTERVAL_MS);
            continue;
        }
        if (changed) {
            printf("Device request type %u", request.request_type);
            if (request.request_type == 6) {
                printf(", weather selector %u", request.selector);
            }
            printf("; readback redacted\n");
            memcpy(last, response, (size_t)length);
            last_length = length;
            have_last = true;
        }
        bool idle = true;
        for (int i = 0; i < length; i++) {
            if (response[i] != 0x10) idle = false;
        }
        // Type 1 is the unresolved city exchange; type 8 is a control frame.
        // Only type 6 dispatches the decoded inner weather selector.
        if (idle || request.request_type != 6) {
            SLEEP(WEATHER_SESSION_POLL_INTERVAL_MS);
            continue;
        }
        if (changed) {
            fprintf(stderr,
                    "[-] Device ID and city-slot mapping to loaded weather is "
                    "not established; no weather response sent\n");
        }
        SLEEP(WEATHER_SESSION_POLL_INTERVAL_MS);
    }
    return true;
}

static void print_usage(FILE* stream, const char* program)
{
    fprintf(stream,
            "Usage: %s [option]\n"
            "  --help\n"
            "  --read-once\n"
            "  --send-current-timestamp-once\n"
            "  --probe-registration-once\n"
            "  --replay-observed-frame\n"
            "  --send-observed-weather-payload-once <32-hex-digits>\n"
            "  --serve-weather <legacy-weather-file> <seconds> [reg-code] (weather replies disabled)\n"
            "  --send-weather-unsolicited <legacy-weather-file> <5-digit-city-code> [reg-code] (disabled)\n"
            "  --print-registration-frame\n"
            "  --print-weather-frame\n"
            "With no option, run the device diagnostic.\n",
            program);
}

int main(int argc, char* argv[])
{
    bool send_unsolicited = argc > 1 &&
        strcmp(argv[1], "--send-weather-unsolicited") == 0;
    if (send_unsolicited && (argc != 4 && argc != 5)) {
        fprintf(stderr, "Usage: %s --send-weather-unsolicited <legacy-weather-file> <5-digit-city-code> [reg-code]\n",
                argv[0]);
        return 2;
    }
    if (send_unsolicited) {
        fprintf(stderr, "[-] Unsolicited weather sends are disabled: a city code "
                        "is not a device registration ID\n");
        return 1;
    }
    bool listen_mode = argc > 1 && strcmp(argv[1], "--serve-weather") == 0;
    int listen_seconds = 0;
    WeatherLegacyResponse weather;
    bool replay_observed_frame = argc > 1 &&
                                 strcmp(argv[1], "--replay-observed-frame") == 0;
    bool read_once = argc > 1 && strcmp(argv[1], "--read-once") == 0;
    bool send_timestamp_once = argc > 1 &&
        strcmp(argv[1], "--send-current-timestamp-once") == 0;
    bool probe_registration_once = argc > 1 &&
                                   strcmp(argv[1], "--probe-registration-once") == 0;
    bool send_observed_weather_payload_once = argc > 1 &&
        strcmp(argv[1], "--send-observed-weather-payload-once") == 0;
    bool print_registration_frame = argc > 1 &&
                                    strcmp(argv[1], "--print-registration-frame") == 0;
    bool print_weather_frame = argc > 1 &&
                              strcmp(argv[1], "--print-weather-frame") == 0;
    uint8_t observed_payload[WEATHER_FRAME_SIZE];

    if (argc > 1 && strcmp(argv[1], "--help") == 0 && argc == 2) {
        print_usage(stdout, argv[0]);
        return 0;
    }
    if (argc > 1 &&
        ((!send_unsolicited && !listen_mode && !replay_observed_frame &&
          !read_once && !send_timestamp_once && !probe_registration_once &&
          !send_observed_weather_payload_once && !print_registration_frame &&
          !print_weather_frame) ||
         ((replay_observed_frame || read_once || probe_registration_once ||
           send_timestamp_once ||
           print_registration_frame || print_weather_frame) && argc != 2) ||
         (send_observed_weather_payload_once && argc != 3))) {
        print_usage(stderr, argv[0]);
        return 2;
    }
    if (send_observed_weather_payload_once &&
        !parse_payload_hex(argv[2], observed_payload)) {
        fprintf(stderr, "Expected exactly 32 hex digits for the captured 16-byte payload\n");
        return 2;
    }

    if (listen_mode) {
        if ((argc != 4 && argc != 5) || !parse_positive_seconds(argv[3], &listen_seconds)) {
            fprintf(stderr,
                    "Usage: %s --serve-weather <legacy-weather-file> <seconds> [reg-code]\n",
                    argv[0]);
            return 2;
        }
        if (!read_weather_file(argv[2], &weather)) return 1;
    }

    if (print_weather_frame) {
        WeatherFrameTime sample_time = {9, 17, 14, 30};
        uint8_t frame[WEATHER_FRAME_SIZE];
        if (!weather_frame_build_proven_upd(&sample_time, frame)) {
            printf("[-] Could not build weather frame\n");
            return 1;
        }
        printf("frame:");
        for (int i = 0; i < WEATHER_FRAME_SIZE; i++) printf(" %02x", frame[i]);
        printf("\n");
        return 0;
    }

    if (print_registration_frame) {
        WeatherRegistrationId id;
        uint8_t frame[WEATHER_REGISTRATION_FRAME_SIZE];
        weather_registration_generate_id(&id);
        weather_registration_build_frame(&id, frame);
        printf("id nibbles:");
        for (int i = 0; i < WEATHER_REGISTRATION_ID_NIBBLES; i++) printf(" %x", id.nibbles[i]);
        printf("\nframe:");
        for (int i = 0; i < WEATHER_REGISTRATION_FRAME_SIZE; i++) printf(" %02x", frame[i]);
        printf("\n");
        return 0;
    }

    printf("="
);
    printf("Weather-Life USB Device Discoverer\n");
    printf("="
);
    printf("\n");
    
    // Get USB backend for current platform
    USBBackend* backend = usb_get_backend();
    if (!backend) {
        fprintf(stderr, "Error: No USB backend available for this platform\n");
        return 1;
    }
    
    printf("[*] Platform detected: ");
    #ifdef WEATHER_LIFE_WINDOWS
        printf("Windows (WinUSB)\n");
    #elif WEATHER_LIFE_LINUX
        printf("Linux (libusb)\n");
    #elif WEATHER_LIFE_MACOS
        printf("macOS (IOKit)\n");
    #else
        printf("Unknown\n");
    #endif
    
    printf("[*] Enumerating known weather devices...\n\n");
    
    // Enumerate devices
    WeatherDeviceID* devices = NULL;
    int device_count = 0;
    
    if (!backend->enumerate_devices(&devices, &device_count)) {
        fprintf(stderr, "Error: Failed to enumerate devices\n");
        return 1;
    }
    
    printf("Known device IDs:\n");
    for (int i = 0; i < device_count && devices[i].vid != 0; i++) {
        printf("  %d. VID:0x%04x PID:0x%04x - %s\n",
               i + 1, devices[i].vid, devices[i].pid, devices[i].name);
        printf("     Description: %s\n", devices[i].description);
    }
    printf("\n");
    
    // Try to find and open device
    printf("[*] Attempting to locate weather device...\n");
    
    USBDevice device;
    memset(&device, 0, sizeof(USBDevice));
    
    if (!usb_find_weather_device(&device)) {
        fprintf(stderr, "\n[!] Error: Weather device not found!\n");
        fprintf(stderr, "Troubleshooting:\n");
        fprintf(stderr, "  1. Plug in the weather dongle\n");
        fprintf(stderr, "  2. Wait 2-3 seconds for device to enumerate\n");
        fprintf(stderr, "  3. Run again\n");
        
        printf("\nWindows: Check Device Manager for unknown devices\n");
        printf("Linux: Run 'lsusb' to see connected USB devices\n");
        printf("macOS: Run 'system_profiler SPUSBDataType'\n");
        
        backend->free_device_list(devices);
        return 1;
    }
    
    printf("\n[+] SUCCESS! Found device:\n");
    printf("    VID: 0x%04x\n", device.vid);
    printf("    PID: 0x%04x\n", device.pid);
    printf("    Path: %s\n", device.device_path);
    printf("    Timeout: %d ms\n", device.timeout_ms);

    if (send_timestamp_once) {
        bool ok = send_current_timestamp_once(backend, &device);
        usb_close(&device);
        backend->free_device_list(devices);
        return ok ? 0 : 1;
    }

    if (listen_seconds > 0) {
        bool ok = run_listen_and_answer(backend, &device, listen_seconds,
                                        argc == 5 ? argv[4] : NULL);
        usb_close(&device);
        backend->free_device_list(devices);
        return ok ? 0 : 1;
    }

    if (probe_registration_once || send_observed_weather_payload_once) {
        uint8_t response[64];
        int response_length = 0;
        if (!backend->read_data(&device, response, sizeof(response),
                                &response_length)) {
            fprintf(stderr, "[-] Baseline read failed; no payload sent\n");
            usb_close(&device);
            backend->free_device_list(devices);
            return 1;
        }
        if (probe_registration_once) {
            printf("Response before registration: %d bytes (redacted)\n",
                   response_length);
        } else if (!print_read_response("Response before write", response,
                                        response_length)) {
            fprintf(stderr, "[-] No payload sent\n");
            usb_close(&device);
            backend->free_device_list(devices);
            return 1;
        }

        uint8_t payload[WEATHER_FRAME_SIZE];
        WeatherRegistrationId registration_id;
        if (probe_registration_once) {
            srand((unsigned)time(NULL));
            weather_registration_generate_id(&registration_id);
            weather_registration_build_frame(&registration_id, payload);
        } else {
            memcpy(payload, observed_payload, sizeof(payload));
        }

        if (!backend->write_data(&device, payload, sizeof(payload))) {
            fprintf(stderr, "[-] One-shot payload write failed\n");
            usb_close(&device);
            backend->free_device_list(devices);
            return 1;
        }
        printf("Sent one %s payload.\n",
               probe_registration_once ? "registration" : "captured weather");
        SLEEP(100);

        response_length = 0;
        if (!backend->read_data(&device, response, sizeof(response),
                                &response_length)) {
            fprintf(stderr, "[-] Follow-up read failed\n");
            usb_close(&device);
            backend->free_device_list(devices);
            return 1;
        }
        if (probe_registration_once) {
            if (response_length >= WEATHER_REGISTRATION_FRAME_SIZE) {
                uint8_t decoded[WEATHER_REGISTRATION_FRAME_SIZE];
                weather_registration_decode_response(response, decoded);
                printf("Registration acknowledgment: %s\n",
                       weather_registration_response_matches(decoded,
                                                             &registration_id)
                           ? "matched" : "not matched");
            } else {
                printf("Registration acknowledgment: response too short\n");
            }
        } else if (!print_read_response("Response after write", response,
                                        response_length)) {
            usb_close(&device);
            backend->free_device_list(devices);
            return 1;
        }

        usb_close(&device);
        backend->free_device_list(devices);
        return 0;
    }

    if (read_once) {
        uint8_t response[256];
        int response_length = 0;
        bool read_ok = backend->read_data(&device, response,
                                          sizeof(response), &response_length);
        if (read_ok) {
            read_ok = print_read_response("Read response", response, response_length);
        } else {
            fprintf(stderr, "[-] Confirmed read poll failed\n");
        }
        usb_close(&device);
        backend->free_device_list(devices);
        return read_ok ? 0 : 1;
    }
    
    // Try to initialize device
    printf("\n[*] Initializing device...\n");
    
    if (!usb_init_device(&device)) {
        fprintf(stderr, "[!] Warning: Device initialization may have failed\n");
        fprintf(stderr, "    But device is still open - trying to continue\n");
    }

    if (replay_observed_frame) {
        if (usb_replay_captured_registration_frame(&device)) {
            printf("[+] Replayed the captured registration-handshake frame\n");
        } else {
            printf("[-] Registration replay is disabled until transport framing is proven\n");
        }
        usb_close(&device);
        backend->free_device_list(devices);
        return 0;
    }
    
    // Test sending command
    printf("\n[*] Testing USB communication...\n");
    
    uint8_t test_data[] = {0x01, 0x02, 0x03};
    if (backend->send_command(&device, CAL_USB_READ, test_data, sizeof(test_data))) {
        printf("[+] Successfully sent test command\n");
    } else {
        printf("[-] Test command failed (device may not support this)\n");
    }
    
    // Try to get status
    uint8_t status = 0;
    SLEEP(500);  // Wait for response
    
    if (backend->get_status(&device, &status)) {
        printf("[+] Device status: 0x%02x\n", status);
    } else {
        printf("[-] Could not get device status\n");
    }
    
    // Send sample weather data
    printf("\n[*] Testing weather data transmission...\n");
    
    WeatherData sample_weather = {
        .temperature = 22.5f,
        .humidity = 65,
        .wind_speed = 3.2f,
        .wind_direction = 180,
        .weather_code = 0x02,  // Cloudy
        .pressure = 1013
    };
    
    if (usb_send_weather_data(&device, &sample_weather)) {
        printf("[+] Successfully sent weather data:\n");
        printf("    Temperature: %.1f C\n", sample_weather.temperature);
        printf("    Humidity: %d%%\n", sample_weather.humidity);
        printf("    Wind: %.1f m/s at %d degrees\n",
               sample_weather.wind_speed, sample_weather.wind_direction);
    } else {
        printf("[-] Failed to send weather data\n");
    }
    
    // Close device
    printf("\n[*] Closing device...\n");
    usb_close(&device);
    
    backend->free_device_list(devices);
    
    printf("\n" "="
);
    printf("Device test completed successfully!\n");
    printf("="
);
    printf("\n");
    
    return 0;
}
