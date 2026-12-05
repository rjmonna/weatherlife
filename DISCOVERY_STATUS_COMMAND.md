# Critical Discovery: CAL_USB_STATUS Command Required for Device State Transition

## Problem
The device was stuck in an infinite loop requesting selector 19 (mapped to selector 0) repeatedly. This prevented weather data from being displayed on the LCD.

## Root Cause
The device requires a STATE TRANSITION COMMAND after the registration handshake. The original application uses the CAL_USB_STATUS command (0x03 byte) to transition the device from "registration mode" to "weather mode".

## Solution
Send the CAL_USB_STATUS command (single byte 0x03) after the registration handshake and before sending weather data.

## Corrected Protocol Sequence

### REGI Button (Registration)
1. Generate registration handshake (17-byte frame with device ID, nibble-packed)
2. Send registration frame via HID write
3. Device echoes registration back

### REFRESH Button (Send Weather)
1. Send CAL_USB_STATUS command (single byte: 0x03)
2. Device responds with status information (16-byte response starting with 0x09)
3. Send weather data selectors using the status response as readback cells:
   - Selector 0: Header segment
   - Selector 6: Today's weather (DAY1)
   - Selectors 8-17: Forecast for days 2-6 (2 selectors per day)

## Device Behavior

### BEFORE STATUS Command
- Device responds to initial registration with echo
- No selector requests
- Stuck state if waiting for requests

### AFTER STATUS Command  
- Device responds with status frame (16 bytes, format: 09 XX XX XX XX XX XX XX 00 00...)
- Ready to accept weather data
- After weather data received, device enters idle state (all 0x10 bytes)

## Code Changes
- Updated test_proactive_weather.c to send STATUS
- Updated test_reactive_weather.c to send STATUS
- Created test_full_sequence.c demonstrating complete REGI→STATUS→REFRESH sequence
- Created test_weather_with_status.c isolating STATUS command behavior
- Created test_device_init.c testing CMD_DEVICE_INIT command

## Test Results
- STATUS command successfully transitions device state machine ✓
- Device accepts weather data after STATUS ✓
- Selectors 0-3 (headers) build and send successfully ✓
- Selectors 6+ need data format fixes (separate issue)

## Next Steps
1. Fix weather data format issues for selectors 6+
2. Verify LCD displays weather after all selectors are sent
3. Consider if additional commands needed after weather data (e.g., display refresh)
