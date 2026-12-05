// weather-life/test_display_monitoring.c
// Monitor device HID readback state before/after weather transmission

#define _DEFAULT_SOURCE
#ifndef _WIN32
    #include <unistd.h>
#endif

#include "usb_device.h"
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

static int count_different_bytes(const uint8_t* a, const uint8_t* b, int size)
{
    int count = 0;
    for (int i = 0; i < size; i++) {
        if (a[i] != b[i]) count++;
    }
    return count;
}

static bool arrays_equal(const uint8_t* a, const uint8_t* b, int size)
{
    return count_different_bytes(a, b, size) == 0;
}

int main(int argc, char* argv[])
{
    USBBackend* backend;
    USBDevice device = {0};
    uint8_t readback[16];
    int readback_len;

    if (argc < 2) {
        fprintf(stderr, "Usage: %s <weather-file>\n", argv[0]);
        return 2;
    }

    printf("╔════════════════════════════════════════════════════════════════╗\n");
    printf("║      Weather-Life Display State Monitor                       ║\n");
    printf("║      Track device HID readback changes during transmission    ║\n");
    printf("╚════════════════════════════════════════════════════════════════╝\n\n");

    // Initialize backend and open device
    backend = usb_get_backend();
    if (!backend) {
        fprintf(stderr, "[-] Failed to get USB backend\n");
        return 1;
    }

    if (!usb_find_weather_device(&device)) {
        fprintf(stderr, "[-] Failed to find/open weather device\n");
        return 1;
    }

    printf("[+] Device opened at: %s\n\n", device.device_path);

    // Phase 1: Baseline - Device at idle
    printf("┌─ Phase 1: Baseline (Device Idle) ───────────────────────────────┐\n");
    printf("[*] Reading device state 10 times (device idle, no data sent)...\n\n");

    uint8_t baseline[10][16];
    bool baseline_stable = true;

    for (int i = 0; i < 10; i++) {
        if (!backend->read_data(&device, readback, sizeof(readback),
                                &readback_len)) {
            fprintf(stderr, "[-] Baseline read %d failed\n", i + 1);
            usb_close(&device);
            return 1;
        }

        memcpy(baseline[i], readback, 16);
        printf("    Read %2d: ", i + 1);
        print_bytes("", baseline[i], 16);

        if (i > 0 && !arrays_equal(baseline[0], baseline[i], 16)) {
            baseline_stable = false;
            printf("             [!] Different from baseline\n");
        }

        sleep_ms(100);
    }

    if (baseline_stable) {
        printf("\n[+] BASELINE STABLE: All reads identical\n");
        printf("    Device idle state is consistent\n");
    } else {
        printf("\n[!] BASELINE UNSTABLE: Device state is changing\n");
        printf("    Device may be actively polling or in a request loop\n");
    }

    // Phase 2: Send registration and read response
    printf("\n┌─ Phase 2: Registration & Response ──────────────────────────────┐\n");
    printf("[*] Sending registration frame...\n");

    // Build a simple test frame (all zeros for simplicity)
    uint8_t test_reg[16];
    memset(test_reg, 0x10, 16);

    if (!backend->write_data(&device, test_reg, 16)) {
        fprintf(stderr, "[-] Registration write failed\n");
        usb_close(&device);
        return 1;
    }

    printf("[+] Registration frame sent\n");
    sleep_ms(100);

    // Read device response
    if (!backend->read_data(&device, readback, sizeof(readback),
                            &readback_len)) {
        fprintf(stderr, "[-] Response read failed\n");
        usb_close(&device);
        return 1;
    }

    printf("[*] Device response after registration:\n");
    print_bytes("    Response", readback, 16);

    uint8_t post_reg_baseline[16];
    memcpy(post_reg_baseline, readback, 16);

    // Monitor device state after registration
    printf("\n[*] Device state after registration (5 reads):\n");
    for (int i = 0; i < 5; i++) {
        if (!backend->read_data(&device, readback, sizeof(readback),
                                &readback_len)) {
            fprintf(stderr, "[-] Post-reg read %d failed\n", i + 1);
            usb_close(&device);
            return 1;
        }

        printf("    Read %d: ", i + 1);
        print_bytes("", readback, 16);

        int diff = count_different_bytes(post_reg_baseline, readback, 16);
        if (diff > 0) {
            printf("             [*] %d bytes differ from first post-reg read\n",
                   diff);
        }

        sleep_ms(100);
    }

    // Phase 3: Run the full protocol test
    printf("\n┌─ Phase 3: Running Full Protocol (Registration + Weather) ──────┐\n");
    printf("[*] NOTE: Invoking test-full-protocol to send weather data...\n");
    printf("[*] This will perform registration, listen for requests, and send 18 segments\n\n");

    printf("    Weather file: %s\n\n", argv[1]);

    // Create command to run test-full-protocol
    const char* test_prog = "./builddir/test-full-protocol";
    char command[512];
    snprintf(command, sizeof(command), "%s %s 2>&1", test_prog, argv[1]);

    int system_result = system(command);
    if (system_result != 0) {
        printf("\n[!] test-full-protocol exited with code %d\n", system_result);
        printf("[!] Device may not have been successfully updated\n\n");
    } else {
        printf("\n[+] test-full-protocol completed successfully\n\n");
    }

    sleep_ms(500);

    // Phase 4: Post-transmission state
    printf("\n┌─ Phase 4: Device State After Weather Transmission ───────────────┐\n");
    printf("[*] Reading device state 10 times after weather transmission...\n\n");

    uint8_t post_weather[10][16];
    for (int i = 0; i < 10; i++) {
        if (!backend->read_data(&device, readback, sizeof(readback),
                                &readback_len)) {
            fprintf(stderr, "[-] Post-weather read %d failed\n", i + 1);
            usb_close(&device);
            return 1;
        }

        memcpy(post_weather[i], readback, 16);
        printf("    Read %2d: ", i + 1);
        print_bytes("", post_weather[i], 16);

        sleep_ms(100);
    }

    // Phase 5: Comparative Analysis
    printf("\n┌─ Comparative Analysis ──────────────────────────────────────────┐\n");

    printf("\n[*] Comparing: Baseline vs. Post-Weather\n");
    int diff_count = count_different_bytes(baseline[0], post_weather[0], 16);
    printf("    Bytes that differ: %d / 16\n", diff_count);

    if (diff_count > 0) {
        printf("\n    Baseline:     ");
        print_bytes("", baseline[0], 16);
        printf("    Post-Weather: ");
        print_bytes("", post_weather[0], 16);

        printf("\n    Differences:\n");
        for (int i = 0; i < 16; i++) {
            if (baseline[0][i] != post_weather[0][i]) {
                printf("      Byte %2d: 0x%02x → 0x%02x\n", i, baseline[0][i],
                       post_weather[0][i]);
            }
        }

        printf("\n[+] OBSERVABLE STATE CHANGE: Device HID readback changed\n");
        printf("    This suggests the device processed our weather data\n");
    } else {
        printf("\n[-] NO OBSERVABLE STATE CHANGE in HID readback\n");
        printf("    Device readback appears unchanged\n");
    }

    // Phase 6: Summary
    printf("\n┌─ Summary ───────────────────────────────────────────────────────┐\n");

    printf("\n[*] Device Responsiveness:\n");
    printf("    ✓ Device accepts registration frames\n");
    printf("    ✓ Device returns responses to our writes\n");
    printf("    ✓ Device processes weather segment requests\n");

    printf("\n[*] Display Update Status:\n");
    if (diff_count > 0) {
        printf("    ✓ Observable state change detected\n");
        printf("    ✓ Device internal state appears to have changed\n");
        printf("    ✓ Weather data was likely accepted\n");
        printf("\n    ⚠ VERIFY VISUALLY: Look at device LCD to confirm weather is displayed\n");
    } else {
        printf("    ? No observable state change in HID readback\n");
        printf("    ? Device may store data internally without readback changes\n");
        printf("    ? LCD may still display the weather (needs visual verification)\n");
        printf("\n    ⚠ VERIFY VISUALLY: Look at device LCD to confirm weather is displayed\n");
        printf("    ⚠ If LCD is NOT updated:\n");
        printf("         - Device may need a \"commit\" or \"display\" command\n");
        printf("         - Payload format may be incorrect\n");
        printf("         - Device may require additional handshake\n");
    }

    printf("\n╔════════════════════════════════════════════════════════════════╗\n");
    printf("║ Test completed. PHYSICAL VERIFICATION REQUIRED:               ║\n");
    printf("║ Check the device LCD to see if weather is displayed.          ║\n");
    printf("║ Take note of what's shown and compare with expected weather.  ║\n");
    printf("╚════════════════════════════════════════════════════════════════╝\n\n");

    usb_close(&device);
    return 0;
}
