# WINE + GHIDRA ANALYSIS STRATEGY

## Key Finding: Use onlywell.dll, NOT usbwr.exe!

According to the reverse engineering docs, the actual device communication
(selector 0 format, weather payload encoding) is in **onlywell.dll**, not usbwr.exe.

The file structure is:
```
usbwr.exe     - EXE that owns the device I/O loop
  ↓ calls
usbwr.dll     - Has device_registration.c logic (confirmed)
  ↓ imports from
onlywell.dll  - Has CAL_USB_WRITE, CAL_USB_READ, etc. (device communication)
```

**KEY INSIGHT**: onlywell.dll contains the functions that:
1. Send selector 0-19 data to device
2. Handle device responses
3. Implement the weather payload format

## Why Wine-Based Analysis Won't Help Much

✗ Wine runs on Linux, cannot access Windows USB devices
✗ Even if we run usbwr.exe under Wine, it cannot talk to Tenx HID device
✗ We'd see errors, not actual device communication

✓ BUT: We CAN load the DLLs into Ghidra for decompilation!

## BETTER APPROACH: Decompile onlywell.dll in Ghidra

Since we already have Ghidra with usbwr.exe loaded, we can:

1. Add onlywell.dll as a second program in the same Ghidra project
2. Analyze the imported functions from usbwr.dll/usbwr.exe
3. See how onlywell.dll implements CAL_USB_WRITE
4. Find selector 0 format in the actual send code

### Steps:

**In Ghidra GUI:**

1. File → Open (in same project)
2. Select: `/run/media/rjmonna/.../Weather/onlywell.dll`
3. Create new program
4. Wait for analysis
5. Search for: "selector" or "CAL_USB_WRITE"
6. Or look for byte sequence patterns

**Alternative:**
1. Create NEW Ghidra project for onlywell.dll
2. Import the DLL
3. Search for functions that handle selectors 0-19
4. Find the selector 0 specific code

## ACTION ITEMS

### Quick Path (5-10 minutes):
1. Use Ghidra GUI to open onlywell.dll
2. Search for functions or patterns related to weather/selector
3. Find selector 0 format code
4. Copy-paste decompiled code back

### Via MCP Bridge (Alternative):
1. Kill current ghidra-mcp process
2. Restart it with onlywell.dll instead of usbwr.exe
3. Query via Python script

### Why This Will Work:
- onlywell.dll is SMALLER (24 KB vs 340 KB for usbwr.exe)
- Fewer functions = easier to find selector logic
- Likely has the actual device communication code we need
- May have symbol information or clearer structure

## Files Available:

```
onlywell.dll      - 24,576 bytes (device communication)
usbwr.dll         - 229,464 bytes (registration logic - already analyzed)
usbwr.exe         - 340,029 bytes (main loop - too large)
weather.exe       - 536,064 bytes (GUI - too large)
```

## Expected Result:

When we find and decompile onlywell.dll selector 0 handling, we should see:

```c
// Pseudo-code
void send_selector(int selector, char* data) {
    if (selector == 0) {
        // Extract city from CITY_AND_WMO
        // Format: [length byte] [9-char city name] [???]
        // Send via HID
    }
    else if (selector >= 1 && selector <= 5) {
        // Different format for headers
    }
    else if (selector >= 6 && selector <= 17) {
        // Weather data - bit-packed (we already know this format)
    }
    // etc
}
```

The selector 0 block is what we need!

---

## RECOMMENDATION

**Try the Ghidra GUI approach with onlywell.dll:**

This is simpler than Wine tracing and more direct than analyzing usbwr.exe,
because onlywell.dll has the actual CAL_USB_WRITE implementation.

If that doesn't work quickly, then fall back to Wine analysis for other insights.
