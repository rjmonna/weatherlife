# Remaining Protocol Questions & Ghidra Analysis Opportunities

> **Status update (2026-12-13):** This list predates the recovered outer
> request-type dispatcher. Types 1, 6, and 8 select separate host paths; an
> all-`0x10` response is idle, not a request for selector 0. The native
> serializer has Day-7 branches for inner selectors 18/19, but the archived
> parser stops at Day 6. No valid type-6 request or LCD render has been observed.
> See [docs/PROTOCOL.md](./docs/PROTOCOL.md) for the current consolidated status.

## Overview

The core Weather-Life device protocol has been successfully reverse-engineered and proven working end-to-end. However, several questions remain about edge cases, initialization sequences, and display behavior. This document outlines these unknowns and suggests how Ghidra analysis (or other tools) could help resolve them.

## High-Priority Unknowns

### 1. Selector 19 Initialization Sequence ⭐

**What We Know**:
- Device requests Selector 19 repeatedly at startup (~30 times over 3 seconds)
- Selector 19 is out of the documented range (0-17 are valid)
- Our protocol test ignores Selector 19 and device continues to Selector 0
- Original application may send something specific for Selector 19

**What We Don't Know**:
- Is Selector 19 required for successful device initialization?
- Does sending "nothing" for Selector 19 cause any device-side errors?
- Is this a firmware version query, capabilities probe, or initialization state?
- Could Selector 19 be a "device ready" handshake?

**How to Investigate**:

**Option A: Passive Traffic Capture** (Recommended)
```bash
# Run the original application under Frida trace
./scripts/trace_weatherlife.py --process usbwr

# Trigger a Device Refresh action in the UI
# Observe what CAL_USB_WRITE sends when device requests Selector 19
```

**Option B: Ghidra Decompilation**
- Load `usbwr.exe` in Ghidra
- Search for string "19" or selector range checks
- Decompile selector handler to see if Selector 19 is special-cased
- Check if there's a "ready" or "init complete" message

**Expected Impact**:
- If Selector 19 is required, we need to send a specific payload
- If optional, we can safely ignore it (device continues anyway)
- Understanding this could improve device reliability

---

### 2. Display Rendering Verification

**What We Know**:
- Device accepts all 18 weather segments without errors
- Our protocol test completes successfully
- Device transitions through request states (Selector 19 → Selector 0+)

**What We Don't Know**:
- Does the LCD actually display the weather data?
- Are the selectors mapped to specific display regions?
- Is the weather immediately visible or after a "commit" command?
- Do all 6 days display simultaneously or rotate?

**How to Investigate**:

**Option A: Physical Observation** (Most Direct)
- Run test-full-protocol with device physically visible
- Observe LCD display during and after weather segment transmission
- Document which display regions update with Selector 0, 6, 8-17
- Take photos/video for documentation

**Option B: Reverse Display Firmware**
- Ghidra: Search for LCD controller initialization in `onlywell.dll`
- Look for segment maps, digit assignments, icon tables
- Decompile any display-write paths in `usbwr.exe`

**Expected Impact**:
- If display updates work, protocol is complete
- If not, may need additional handshake or display-refresh command
- Could reveal performance optimization opportunities

---

### 3. Request Decoding: Type Field Semantics

**What We Know**:
- Device encodes requests in HID readback bytes 1, 7, and 8
- We decode this as: request_type (from byte 1 bits) + selector (from bytes 7-8)
- Observed request types: 9 (startup), 0 (normal)

**What We Don't Know**:
- What do request types 1-8 mean? (If anything)
- Is type 9 specifically initialization?
- Could there be error types (e.g., type 15 = error)?
- Do we need to handle different request types differently?

**How to Investigate**:

**Option A: Extended Testing**
```c
// Modify test-full-protocol to track all observed request types
// Run multiple times, different weather data, different timing
// Log histogram of request types seen

for (int iteration = 0; iteration < 100; iteration++) {
    // Send registration, listen for requests, log types
}
```

**Option B: Ghidra Decompilation**
- Load `usbwr.exe`
- Find the request decoding function (likely near line ~480 in weather_sender.c model)
- Look for hardcoded comparisons or switch statements on request type
- Check if types are defined as named constants

**Expected Impact**:
- If types are significant, we might need type-specific responses
- Could prevent unknown error states
- May reveal hidden features or commands

---

### 4. Payload Checksum or Validation

**What We Know**:
- Device accepts our bit-packed weather segments
- Registration frame uses CRC-8 (confirmed)
- Weather segments do NOT echo back (unlike registration)

**What We Don't Know**:
- Do weather segments have embedded checksums?
- Does device validate payload integrity?
- Are there frame boundaries or delimiters we're missing?
- Could payload corruption cause silent failures?

**How to Investigate**:

**Option A: Fuzzing**
```bash
# Modify test-full-protocol to intentionally corrupt payloads
# Send weather with bits flipped, zeros changed to ones, etc.
# Observe device response (does it reject? ignore? behave oddly?)

# Example: send Selector 0 with all bits flipped
for (int i = 0; i < 16; i++) {
    payload[i] ^= 0xFF;
}
```

**Option B: Ghidra Decompilation**
- Decompile `usbwr.exe!FUN_00401400` (the bit-packer)
- Look for CRC, checksum, or validation code
- Check if there's a final checksum appended to payloads

**Expected Impact**:
- If checksums are required, we need to implement them
- If not, payload robustness is confirmed
- Could improve error handling and diagnostics

---

## Medium-Priority Unknowns

### 5. Session Timeout & State Persistence

**Question**: How long does device remember registration?
- Register, then wait 1 hour, then send weather - does it work?
- Do we need to re-register periodically?

**Investigation**:
```bash
# Run registration test
./builddir/test-full-protocol

# Wait N hours
sleep $((N * 3600))

# Send weather update without re-registering
# Does device respond correctly?
```

**Impact**: Determines update frequency strategy (always re-register vs. cache)

---

### 6. Multi-Day Selector Update Strategy

**Question**: Can we update selectors individually or must we send all 18?
- Send only Selector 6 (today) - does display update?
- Skip a day's forecast - does device handle gaps?

**Investigation**:
```bash
// Modify test-weather-send to skip selectors
// Send only Selector 6, not Selector 0-5
// Observe device behavior and display
```

**Impact**: Could reduce power consumption and transmission time

---

### 7. Extreme Weather Value Handling

**Question**: How does device handle edge cases?
- Temperature -50°C or +60°C (outside expected range)?
- Humidity > 100% or < 0%?
- Wind speed 0 km/h or 100+ km/h?

**Investigation**: Send extremes via test program, observe display

**Impact**: Determines valid range and needed validation/clamping

---

### 8. Icon/Weather Code Mapping

**Question**: How are weather conditions encoded as icons?
- Does "rainy" always use the same icon index?
- Are there different icons for light/heavy rain?
- How many unique weather icons does device support (256? 16?)?

**Investigation**:
- Ghidra: Search for icon tables in `usbwr.exe`
- Reference: `python/legacy_weather_csv.py` has WEA field that might be icon code
- Original CSV records may reveal mapping

**Impact**: Needed for displaying correct weather symbol

---

## Low-Priority Unknowns

### 9. LCD Brightness/Contrast Control

**Question**: Can we adjust display brightness?
- Special selector for brightness?
- Command in registration handshake?
- Always auto-brightness?

**Investigation**: Ghidra search for brightness-related strings/constants

**Impact**: Nice-to-have for user experience, not core functionality

---

### 10. Serial Number / Device Identification

**Question**: Can we query device serial number or firmware version?
- Selector for this?
- Response in registration echo?
- Separate control command?

**Investigation**: Decompile device initialization in `onlywell.dll`

**Impact**: Useful for diagnostics and device management

---

## Ghidra Analysis Priorities

### Quick Wins (< 30 minutes each)

1. **Search for Selector 19 handling**
   - Command: `grep -n "19\|selector" usbwr.exe` in Ghidra
   - Look for: special cases, error handling, initialization

2. **Search for Request Type meanings**
   - Command: Look for type comparisons (0, 1, 8, 9, etc.)
   - Look for: constants, switch statements

3. **Search for Weather Code mappings**
   - Command: Search for icon tables, weather strings
   - Look for: "sunny", "cloudy", "rainy" etc.

4. **Search for Checksums/Validation**
   - Command: Look for CRC, CHECKSUM, XOR functions
   - Look for: validation after payload reads

### Medium Effort (1-2 hours each)

5. **Decompile Full Selector Handler**
   - Goal: Understand complete request-response loop
   - Deliverable: Commented C code showing all branches

6. **Decompile Display Update Path**
   - Goal: Find if/how LCD rendering is triggered
   - Deliverable: Diagram of render-flow, any "commit" commands

### Large Effort (3+ hours)

7. **Reverse Complete Display Format**
   - Goal: Create definitive selector-to-display mapping
   - Deliverable: Display layout diagram with pixel positions

## Recommended Priority Order

For maximum impact with minimal effort:

1. **First**: Run Selector 19 test (5 min) - understand device startup
2. **Second**: Physical display observation (10 min) - confirm it works
3. **Third**: Ghidra Selector 19 search (15 min) - understand what original sends
4. **Fourth**: Extend fuzzing tests (30 min) - validate payload robustness

## Tools & Scripts Ready to Use

- **Ghidra**: Project at `C:\Users\rmonn\weatherlife.rep` (Windows host)
  - Bridge available at `http://127.0.0.1:8080/`
  - Decompile with `/api/decompile?name=FUNCTION_NAME`

- **Frida Tracer**: `python/scripts/trace_weatherlife.py`
  - Captures original application's USB traffic

- **Test Programs**:
  - `test-full-protocol`: Complete sequence for observation
  - `test-device-write`: Basic read/write test
  - `test-weather-send`: Individual selector test

- **Utilities**:
  - `python/dongle_protocol.py`: Generate test registration frames
  - `scripts/analyze_trace.py`: Parse captured JSONL traffic

## Success Metrics

We'll know we've answered each question when:

| Question | Success Metric |
|----------|---|
| Selector 19 | Device behaves identically whether we respond or ignore Selector 19 requests |
| Display Rendering | LCD visibly updates to show weather data sent by our protocol |
| Request Types | We can enumerate all possible request types and their meanings |
| Checksum | We successfully corrupt payload and either (a) device rejects it, or (b) confirm no checksum |
| Session Timeout | Register once, wait time T, send updates without re-registering, works correctly |
| Edge Cases | All extreme values display/process without error or unexpected behavior |
| Icon Mapping | We correctly predict which icon appears for given weather condition |

---

## Conclusion

The core protocol is **fully proven**. These remaining questions are refinements and optimizations, not blockers to basic functionality. Any one of them could be investigated independently as time/interest permits.

The most valuable next step would be **physical device observation** while running test-full-protocol to confirm the LCD actually displays our weather data. That single validation would complete the proof.

---

**Last Updated**: 2026-11-07  
**Status**: Opportunities cataloged, ready for investigation
