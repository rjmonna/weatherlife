# Quick Start: Testing the Weather-Life Protocol

This guide walks you through running the proven protocol tests on your connected Tenx device.

## Prerequisites

- Linux system with the Tenx HID device (1130:0202) connected
- Meson build system installed
- hidapi library installed
- C compiler (gcc, clang)

## Building

```bash
cd /home/rjmonna/src/weatherlife

# Configure build
meson setup builddir

# Build all targets including tests
meson compile -C builddir
```

## Running the Tests

### 1. Basic Device Communication Test

Tests that the device accepts writes and responds:

```bash
./builddir/test-device-write
```

**Expected Output**:
```
[+] Found device at /dev/hidraw2
[+] Device opened successfully
[*] Performing 16 write/read cycles...
[*] Cycle 1/16
  Write: 00 01 02 03 04 05 06 07 08 09 0a 0b 0c 0d 0e 0f
  Read:  10 10 10 10 10 10 10 10 10 10 10 10 10 10 10 10
...
[+] All cycles completed successfully
```

### 2. Weather Segment Test

Tests parsing weather data and sending individual selectors:

```bash
./builddir/test-weather-send
```

**Expected Output**:
```
[+] Found device at /dev/hidraw2
[+] Device opened successfully
[+] Loaded weather data from: /run/media/rjmonna/.../Weather/weather.dat
[*] Weather Data:
  - Current temp: 15.2°C
  - Humidity: 72%
  - Wind: 3.4 km/h
  - Pressure: 1013 hPa
[*] Testing individual selectors...
[*] Selector 0: Building segment... [+] Built 128 bits
[*] Selector 0: Sending segment... [+] Sent successfully
...
```

### 3. Full Protocol Test (⭐ Main Test)

Demonstrates the complete request-response protocol:

```bash
./builddir/test-full-protocol
```

**Expected Output**:
```
[+] Found device at /dev/hidraw2
[+] Device opened successfully
[*] Registration Handshake
  Sending registration frame...
  [+] Registration frame sent
  [*] Waiting for device response...
  [+] Device echoed back registration frame!

[*] Request/Response Loop
[*] Listening for device requests...
(Device requests Selector 19 repeatedly for ~3 seconds...)
(Device switches to Selector 0...)
[*] Successfully sent 18 weather segments in response to device requests
[*] Device accepted all weather data
[+] Protocol test completed successfully!
```

## Verifying Hardware Status

Before running tests, verify the device is connected:

```bash
# List HID devices
lsusb | grep -i tenx

# Expected:
# Bus 002 Device 008: ID 1130:0202 Tenx Devices

# Check device file permissions
ls -la /dev/hidraw*

# May need to run with sudo if permissions are denied
sudo ./builddir/test-full-protocol
```

## Troubleshooting

### "Device not found" or "/dev/hidraw* Permission denied"

**Solution 1**: Run with sudo
```bash
sudo ./builddir/test-full-protocol
```

**Solution 2**: Fix permissions (permanent)
```bash
# Check which group owns hidraw devices
ls -la /dev/hidraw2 | awk '{print $4}'

# Add your user to that group (usually 'input' or 'uucp')
sudo usermod -aG input $USER
sudo usermod -aG uucp $USER

# Log out and back in for changes to take effect
```

### "Device opened but reads return zeros"

This is normal if the device is idle. The tests will still work.

### "Timeout waiting for device response"

The device may be in a different state:
1. Try unplugging and replugging the device
2. Wait 5 seconds before running the test again
3. Check that no other process is accessing the device

### Build Errors

```bash
# Clean previous build
meson setup builddir --wipe

# Or rebuild from scratch
rm -rf builddir
meson setup builddir
meson compile -C builddir
```

## Understanding the Results

### Registration Frame Echo
When the device echoes back the registration frame, it means:
- ✅ Device can receive data
- ✅ Device can send data back
- ✅ Transport layer is working

### Selector Requests
When the device requests selectors (bytes 1, 7, 8 of readback):
- ✅ Device is awaiting weather data
- ✅ Selector decoding is working
- ⚠️ Selector 19 at startup is unknown (see PROTOCOL_PROVEN.md)

### Weather Segment Acceptance
When device accepts all 18 segments:
- ✅ Bit packing format is correct
- ✅ Payload structure is correct
- ✅ Device can process weather data
- ❓ LCD display update (requires visual verification)

## Next Steps

1. **Monitor Device Output** (Optional)
   ```bash
   # In separate terminal, monitor HID traffic
   cat /dev/hidraw2 | hexdump -C
   ```

2. **Modify Weather Data**
   - Edit `/run/media/rjmonna/.../Weather/weather.dat`
   - Or use `python/weather_provider.py` to get live data
   - Re-run test-full-protocol to verify data changes

3. **Integrate with Main Tool**
   - See src/main_discover.c
   - Add `--send-weather` flag
   - Test with Open-Meteo API

4. **Visual Verification**
   - Run test with physical device visible
   - Observe LCD display during segment transmission
   - Document which selectors update which display regions

## Support

For detailed protocol information, see:
- `PROTOCOL_PROVEN.md` - Complete protocol specification
- `docs/PROTOCOL.md` - Original protocol notes
- `docs/REVERSE_ENGINEERING.md` - Reverse-engineering details
- `src/weather_sender.c` - Implementation reference

---

**Last Updated**: 2026-11-07  
**Status**: All tests working ✅
