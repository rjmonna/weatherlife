# Display Rendering Investigation Plan

## Critical Finding
The device is **not accepting our selector 0 responses** and keeps re-requesting them. This blocks the display from showing weather data.

**Root Cause**: The selector 0 response format is currently **unproven** and our implementation doesn't match what the device expects.

##  What We Need to Find

### 1. Selector 0 Response Format
In Ghidra, search for the function that builds selector 0 responses in `usbwr.exe`.

**Key search points**:
- Search for strings: "0x00", "selector 0", or look for switch/case statements handling selectors
- Look for the string table in `weather_sender.c` that maps selectors 0-19
- In `usbwr.exe`, find `FUN_00401400` (the bit-packer mentioned in REVERSE_ENGINEERING.md)

**What we're looking for**:
- How many bytes are in the selector 0 response?
- What is the byte-by-byte format? (length prefix? fixed format?)
- Is it just the city name, or does it include other data?
- How are the bytes bit-packed or arranged?

### 2. Selector 1-4 Response Format
Once we understand selector 0, we need selectors 1-4 (they also use the city header table).

**Question**: Do selectors 1-4 also keep the same prefix structure, or are they different?

### 3. Display Rendering Code Path
Search for where the weather data is actually used to update the display.

**Key search points**:
- Look for `WriteFile` calls that write to the display/LCD controller
- Search for display controller initialization
- Look for timing or delay patterns between sending data and rendering

**What we're looking for**:
- Is there a separate "commit" or "refresh" command after sending all 18 selectors?
- Does the device render immediately, or is there a specific sequence?
- Are there any register/memory writes to the display controller?

## Strategy

Since GhidraMCP isn't fully configured, here's what to do manually:

### Step 1: Analyze usbwr.exe in Ghidra
1. Open Ghidra's CodeBrowser window with usbwr.exe loaded
2. Use Search → Find Bytes or Search → For Strings to find key indicators
3. Look for the confirmed function at `0x00401400` (the bit-packer)
4. Trace backwards to see what calls it and how selector 0 is handled

### Step 2: Decompile the Selector Builder
1. Navigate to the selector-building function
2. Right-click and select "Decompile"
3. Look for:
   - Switch statements on selector number (0-19)
   - Different code paths for each selector
   - Specifically the `case 0:` or similar

### Step 3: Document the Format
Once found, document:
- Byte offsets
- Field widths
- How city name is extracted
- Any special handling (CRC, checksums, padding, etc.)

## Current Understanding

**What works**:
- ✅ Registration handshake (proven, implemented, working)
- ✅ Request/response protocol (device requests selectors)
- ✅ Weather segment encoding for most selectors
- ✅ Bit-packing logic (confirmed correct)

**What's broken**:
- ❌ Selector 0 format (device keeps re-requesting it)
- ❓ Display rendering (never reaches the point to test)
- ❓ Selectors 1-5 format (untested due to selector 0 blocking)

## Expected Findings

Based on the REVERSE_ENGINEERING.md notes:

> "Header selectors 0-4 (ten 8-bit values each, `usbwr.exe` `FUN_00401400`)
> cannot carry display text for this model; their meaning is unproven."

So selector 0 response should be **exactly 10 bytes** (or 80 bits = one full segment).

The first byte is likely the city name length, and the next 9 bytes are the city name in uppercase ASCII.

But there might be:
- Control bits in certain positions
- Different encoding/packing scheme
- Validation checksums
- Endianness differences
- Padding or alignment requirements

## Next Action

**YOUR TASK**: Check Ghidra for the selector 0 builder function in usbwr.exe, decompile it, and document:

1. Full byte-by-byte format
2. How the city name is extracted and formatted
3. Any validation or checksum logic
4. Comparison with our current implementation in weather_sender.c

Once you document these findings, we can fix our implementation and test with hardware again!
