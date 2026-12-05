// Test program to systematically write and test weather data to the device

#define _DEFAULT_SOURCE
#ifndef _WIN32
    #include <unistd.h>
#endif

#include "usb_device.h"
#include "weather_frame.h"
#include "weather_response.h"
#include "weather_sender.h"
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

static void print_response(const char* label, const uint8_t* data, int length)
{
    printf("%s:", label);
    for (int i = 0; i < length; i++) {
        printf(" %02x", data[i]);
    }
    printf("\n");
}

static bool write_and_verify(USBBackend* backend, USBDevice* device,
                             const uint8_t* frame, int frame_len,
                             const char* label)
{
    uint8_t before[16], after[16];
    int bytes_read_before, bytes_read_after;
    bool success;
    
    printf("\n--- Testing: %s ---\n", label);
    
    // Read before state
    if (!backend->read_data(device, before, sizeof(before), &bytes_read_before)) {
        printf("[-] Failed to read device before write\n");
        return false;
    }
    printf("[*] Read %d bytes\n", bytes_read_before);
    print_response("[*] Device state before", before, bytes_read_before);
    
    // Write the frame in 16-byte chunks
    for (int offset = 0; offset < frame_len; offset += 16) {
        int chunk_len = frame_len - offset;
        if (chunk_len > 16) chunk_len = 16;
        
        printf("[*] Writing bytes %d-%d\n", offset, offset + chunk_len - 1);
        if (!backend->write_data(device, frame + offset, chunk_len)) {
            printf("[-] Failed to write data\n");
            return false;
        }
        
        sleep_ms(2);  // 2ms delay between chunks
    }
    
    sleep_ms(50);  // Wait 50ms for device to process
    
    // Read after state
    if (!backend->read_data(device, after, sizeof(after), &bytes_read_after)) {
        printf("[-] Failed to read device after write\n");
        return false;
    }
    printf("[*] Read %d bytes\n", bytes_read_after);
    print_response("[+] Device state after", after, bytes_read_after);
    
    success = bytes_read_before == bytes_read_after && 
              memcmp(before, after, bytes_read_before) != 0;
    if (success) {
        printf("[+] Device state changed!\n");
    } else {
        printf("[-] Device state did not change\n");
    }
    
    return success;
}

int main(void)
{
    USBBackend* backend;
    WeatherDeviceID* devices = NULL;
    int device_count = 0;
    USBDevice device = {0};
    uint8_t proven_frame[16];
    uint8_t registration_frame[16];
    uint8_t test_frame[16];
    WeatherRegistrationId reg_id;
    WeatherFrameTime time;
    int test_count = 0, test_passed = 0;

    printf("=Weather-Life Device Write Tester=\n\n");

    // Initialize backend
    backend = usb_get_backend();
    if (!backend) {
        fprintf(stderr, "[-] Failed to get USB backend\n");
        return 1;
    }

    // Enumerate devices
    printf("[*] Enumerating USB devices...\n");
    if (!backend->enumerate_devices(&devices, &device_count)) {
        fprintf(stderr, "[-] Failed to enumerate USB devices\n");
        return 1;
    }

    if (device_count == 0) {
        fprintf(stderr, "[-] No devices found\n");
        return 1;
    }

    printf("[+] Found %d device(s)\n", device_count);
    for (int i = 0; i < device_count; i++) {
        printf("    Device %d: VID:0x%04x PID:0x%04x - %s\n",
               i, devices[i].vid, devices[i].pid, devices[i].name);
    }

    // Open device using the standard find function
    printf("[*] Opening Tenx device...\n");
    if (!usb_find_weather_device(&device)) {
        fprintf(stderr, "[-] Failed to find/open weather device\n");
        backend->free_device_list(devices);
        return 1;
    }

    printf("[+] Successfully opened device at: %s\n", device.device_path);

    // Initialize device
    printf("[*] Initializing device...\n");
    if (!usb_init_device(&device)) {
        printf("[!] Device initialization may have failed, continuing anyway\n");
    }

    printf("\n=== Test 1: Send Proven Weather Frame ===\n");
    test_count++;
    time.month = 3;
    time.day = 8;
    time.hour = 14;
    time.minute = 30;
    if (weather_frame_build_proven_upd(&time, proven_frame)) {
        if (write_and_verify(backend, &device, proven_frame, sizeof(proven_frame),
                            "Proven weather frame")) {
            test_passed++;
        }
    }

    sleep_ms(100);  // Wait between tests

    printf("\n=== Test 2: Send Registration Frame ===\n");
    test_count++;
    weather_registration_generate_id(&reg_id);
    weather_registration_build_frame(&reg_id, registration_frame);
    if (write_and_verify(backend, &device, registration_frame, sizeof(registration_frame),
                        "Registration frame")) {
        test_passed++;
    }

    sleep_ms(100);

    printf("\n=== Test 3: Send Incrementing Test Pattern ===\n");
    test_count++;
    for (int i = 0; i < 16; i++) {
        test_frame[i] = (uint8_t)i;
    }
    if (write_and_verify(backend, &device, test_frame, sizeof(test_frame),
                        "Incrementing pattern")) {
        test_passed++;
    }

    sleep_ms(100);

    printf("\n=== Test 4: Send All 0x10 (Idle Pattern) ===\n");
    test_count++;
    memset(test_frame, 0x10, sizeof(test_frame));
    if (write_and_verify(backend, &device, test_frame, sizeof(test_frame),
                        "Idle pattern")) {
        test_passed++;
    }

    sleep_ms(100);

    printf("\n=== Test 5: Send All 0xFF ===\n");
    test_count++;
    memset(test_frame, 0xff, sizeof(test_frame));
    if (write_and_verify(backend, &device, test_frame, sizeof(test_frame),
                        "All 0xFF")) {
        test_passed++;
    }

    // Close device
    printf("\n[*] Closing device...\n");
    usb_close(&device);
    backend->free_device_list(devices);

    printf("\n=Result Summary=\n");
    printf("Tests passed: %d/%d\n", test_passed, test_count);

    if (test_passed > 0) {
        printf("\n[+] SUCCESS! Device responds to writes!\n");
        return 0;
    } else {
        printf("\n[-] Device did not respond to any writes\n");
        return 1;
    }
}

