# Critical Findings - December 5, 2026

> **Superseded interpretation (2026-12-13):** The claim below that the device
> rejected selector 0 was based on misclassified readbacks and is not supported.
> All-`0x10` cells are idle outer type 0; no valid outer type-6 hardware request
> has been captured. Later static analysis and an isolated Wine simulation
> establish host-side selector output behavior, not device acceptance or LCD
> rendering. See [docs/PROTOCOL.md](./docs/PROTOCOL.md) and
> [docs/REVERSE_ENGINEERING.md](./docs/REVERSE_ENGINEERING.md) for current
> evidence.

## Summary
Investigation into LCD display rendering reveals **the device is not accepting our selector 0 responses**, blocking all weather display updates. Additionally, the **weather icon encoding** and **selector 0 format** remain unproven and require decompilation analysis.

---

## 1. Selector 0 Response Format Issue (BLOCKING)

### Problem
The device repeatedly re-requests selector 0 and never proceeds to show weather data on the LCD.

### Evidence
Test output from `test-full-protocol`:
```
[+] Device requested:
    Request type: 9
    Selector: 0  ← Device requests selector 0
    
[*] Weather segment: 00 07 00 00 00 00 00 00 00 00 10 19 15 12 14 1f
[*] Sending weather segment for selector 0...
[+] Successfully sent weather for selector 0

[+] Device requested:
    Request type: 0
    Selector: 0  ← Device IMMEDIATELY RE-REQUESTS THE SAME SELECTOR

[*] Weather segment: 00 07 00 00 00 00 00 00 00 00 10 19 15 12 14 1f
[*] Sending weather segment for selector 0...
[+] Successfully sent weather for selector 0

[+] Device requested:
    Request type: 0
    Selector: 0  ← Pattern repeats infinitely
```

**Pattern**: Device accepts the write (HID transport success), but doesn't accept the RESPONSE (keeps re-requesting).

### Root Cause
The selector 0 response format is **explicitly noted as unproven** in REVERSE_ENGINEERING.md:

> "Header selectors 0-4 (ten 8-bit values each, `usbwr.exe` `FUN_00401400`)
> cannot carry display text for this model; their meaning is unproven."

### Earlier Experiment Confirms Issue
From REVERSE_ENGINEERING.md:

> "Experiment: `weather_frame_build_native_header` answers selectors 0-4 with ten
> zero bytes. On hardware the dongle kept re-requesting selector 0 (HID writes
> accepted), so the neutral header does not advance the session."

**This exact behavior is what we're seeing** - device accepts the HID write but validates the response content and rejects it.

### Current Implementation
In [src/weather_sender.c](/home/rjmonna/src/weatherlife/src/weather_sender.c:506):
```c
static WeatherSenderResult build_header(
    unsigned selector, const WeatherLegacyResponse* weather,
    const uint8_t* readback_cells, size_t readback_cell_count,
    uint8_t frame[WEATHER_FRAME_NATIVE_SEGMENT_CELLS])
{
    // ... extract city name "Rotterdam" ...
    if (selector == 0) {
        values[0] = (uint8_t)length;      // 0x09 for Rotterdam
        memcpy(values + 1, table, 9);     // "ROTTERDAM" in uppercase
    }
    // ... pack as 10 bytes ...
}
```

### Why It's Failing
The device is expecting a **different format** that we haven't yet determined. Possible issues:

1. **City name extraction wrong**: Maybe it's not from CITY_AND_WMO, or extracted differently
2. **Byte order wrong**: Maybe big-endian vs. little-endian for numeric values
3. **Packing format wrong**: Maybe not MSB-first bit-packing, or different field widths
4. **Validation failure**: Maybe CRC or checksum in the selector 0 response
5. **Missing fields**: Maybe selector 0 includes more than just city name (location code, altitude, etc.)
6. **Different selector encoding**: Maybe selector 0 uses a different encoding from selectors 1-19

### Solution Required
**Decompile usbwr.exe `FUN_00401400`** to find:
- Exact byte-by-byte format of selector 0 response
- How city name is extracted, encoded, and validated
- Whether there's a checksum or validation step
- Bit-packing specifications (if used)

---

## 2. Weather Icon Encoding (UNPROVEN)

### Problem
Weather icons are stored as 2-character codes (e.g., `bd____`, `md____`) but the device encoding for the LCD display is unknown.

### Current Status
Icon codes are defined in [src/weather_icons.c](/home/rjmonna/src/weatherlife/src/weather_icons.c) as hardcoded tables from the original binaries:

```c
static const char* const k_icons_a[WEATHER_ICON_COUNT] = {
    "SO____", "MS____", "WB____", "BD____", "BW____", "NB____",
    "NS____", "BDR1__", "BWR1__", "WBR1__", ...  // 90 total
};

int weather_icon_index(const char* name) {
    // Returns index (0-89) for a given icon name
}
```

### What's Unknown
1. **Optical representation**: What does each icon look like on the LCD?
2. **Weather condition mapping**: Which icon code represents which weather (rain, snow, sun, etc.)?
3. **Icon encoding in device**: How are the 90 possible icons encoded in the device firmware?
4. **Display rendering**: Does the device have hardcoded icon bitmaps, or are they downloaded?

### Evidence of Icon Use
In [python/legacy_weather_csv.py](/home/rjmonna/src/weatherlife/python/legacy_weather_csv.py):
- Weather icons are stored in columns: `MORING_ICON`, `AFTERNOON_N` (should be `AFTERNOON_ICON`?), `NIGHT_ICON`
- Each icon is a 6-bit field (0-63 possible values)
- Icon names like `bd____`, `md____`, `bdr1__` are matched to indices 0-89

### Why It Matters
Until we verify icon rendering works on the hardware LCD, we can't confirm:
- Current conditions are displayed correctly
- Weather forecasts show appropriate weather icons
- Icon appearance matches user expectations

### Solution Required
**Visual inspection of hardware LCD**:
1. Run `test-full-protocol` with real weather data
2. Check if any icons appear on the display
3. Document which icons are shown and what they look like
4. Compare with expected weather conditions for the forecast

**OR decompile usbwr.exe**:
1. Find the icon bitmap tables in the executable
2. Find the icon-to-bitmap mapping function
3. Document the 90 icon definitions
4. Create a reference guide for user validation

---

## 3. LCD Display Rendering Path (UNPROVEN)

### Problem
No confirmation that weather data actually appears on the device LCD display.

### Current Status
All 18 weather segments are accepted by the device without error, but we have no visual confirmation that the data is rendered.

### Why HID Readback Doesn't Change
The device HID readback remains constant at `10 10 10 10 ... 10 10` throughout:
- **Before** registration
- **After** registration
- **After** sending all 18 weather segments

This is **expected and correct** because:

1. **HID Readback = Control Channel**: The HID readback bytes represent device requests (what it wants from the host), not data storage
2. **Display Memory = Separate**: Weather data is stored in device memory, not reflected in HID readback
3. **Display Rendering = Firmware**: The LCD display is updated by the device's firmware/display controller, not the host

### Expected Behavior When Working
- Device accepts registration handshake (✅ confirmed working)
- Device requests selectors 0-17 in sequence (⚠️ partially working - selector 0 blocks progress)
- Device stores weather data in internal memory (❓ unconfirmed)
- Device renders data on LCD (❓ unconfirmed - probably stuck at selector 0 issue)
- Device returns to idle state (❓ unconfirmed)

### What Should Happen
Once selector 0 is fixed and all 18 selectors are properly delivered:

1. Device should proceed through selectors 1-5 (header)
2. Device should accept selector 6 (current conditions)
3. Device should accept selectors 8-17 (5-day forecast)
4. Device should render weather on LCD
5. HID readback should remain at `10 10 10...` (unchanged, by design)
6. Device should enter idle/idle requesting state

### Visual Verification Required
1. Keep device LCD visible during test
2. Run corrected protocol test (after selector 0 fix)
3. Observe if any text/numbers/icons appear on LCD
4. Document:
   - Current temperature display
   - Forecast day labels (Mon/Tue/etc)
   - Weather icons
   - Temperature ranges
   - Any garbled/corrupted display
   - Display update timing

---

## Summary of Open Questions

| Question | Status | Required For |
|----------|--------|--------------|
| Selector 0 response format | ❌ Unproven | Display rendering to work |
| Weather icon appearance | ❌ Unproven | Validating weather display accuracy |
| LCD display update | ❌ Unproven | End-to-end functionality validation |
| Selector 1-4 format | ❌ Unproven | Proper header transmission |
| Display rendering path | ❓ Unclear | Understanding device initialization |
| Memory address mapping | ❓ Unclear | Potential debugging if display fails |

---

## Next Steps

### Immediate (Blocking Issue)
1. **Decompile usbwr.exe `FUN_00401400`** to find exact selector 0-4 format
   - Function is at approximately address 0x00401400
   - Look at GhidraMCP decompilation or manually trace assembly
   - Document exact byte layout and any validation logic
2. **Fix selector 0 implementation** in [src/weather_sender.c](/home/rjmonna/src/weatherlife/src/weather_sender.c)
3. **Re-test with hardware** to verify device no longer re-requests selector 0

### Secondary (For Confirmation)
4. **Visual inspection** of device LCD during corrected test run
5. **Document any display rendering** or error state
6. **Decompile icon rendering** code if display rendering works but icons look wrong

### Tertiary (Nice to Have)
7. **Reverse-engineer Selector 1-5** header format in detail
8. **Document weather icon codes** and their optical representation
9. **Create user guide** for Weather-Life operation and display interpretation

---

## Files to Update Once Information is Found

- [src/weather_sender.c](/home/rjmonna/src/weatherlife/src/weather_sender.c) - build_header() function
- [src/weather_frame.c](/home/rjmonna/src/weatherlife/src/weather_frame.c) - frame building logic
- [docs/PROTOCOL.md](/home/rjmonna/src/weatherlife/docs/PROTOCOL.md) - selector 0-5 specification
- [docs/REVERSE_ENGINEERING.md](/home/rjmonna/src/weatherlife/docs/REVERSE_ENGINEERING.md) - detailed findings

---

## Useful Analysis Resources

**Available**: 
- Ghidra project with usbwr.exe/weather.exe loaded (manual analysis)
- Original binaries at `/run/media/rjmonna/92C22B75C22B5D2B/Program Files (x86)/Weather/`
- Test programs for hardware validation
- Full Python/C implementation available for iterative testing

**Missing**:
- Full decompilation of selector 0-5 builder functions
- Display rendering code path
- Icon bitmap and mapping tables
- Hardware LCD visual confirmation

---

## Status: AWAITING GHIDRA ANALYSIS

The final piece of the puzzle requires examining the original Windows binaries in Ghidra.
Current work is blocked on the selector 0 response format validation.
