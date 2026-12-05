# Where to Look in Ghidra for Selector 0 Format

## Quick Navigation in Ghidra UI

### Method 1: Search for the Known Function (Most Direct)
1. **Window → Search → Search Bytes** (or Ctrl+Shift+F)
2. Search for hex pattern: `00401400` (the function address mentioned in docs)
3. Navigate to the results
4. Select the function and press **F5** or right-click → **Decompile** to see the C-like code

### Method 2: Search for CITY_AND_WMO String
1. **Window → Search → For Strings** (or Ctrl+Shift+S)
2. Search for: `CITY_AND_WMO`
3. Right-click on the result → **Show References**
4. Find where CITY_AND_WMO is being processed
5. Decompile that function (press **F5**)

### Method 3: Look for the Selector Switch Statement
1. **Window → Search → For Strings**
2. Search for any weather-related function name
3. Or use **Search → Search Instructions** to find switch statements
4. Look for code that handles selectors 0, 1, 2, 3... up to 19

---

## What to Look For in the Decompiled Code

Once you have the function open, look for:

### Pattern 1: City Name Extraction
```c
// Look for code that:
// 1. Finds CITY_AND_WMO
// 2. Looks for semicolons (;) to split fields
// 3. Extracts the city name between two semicolons
```

### Pattern 2: Selector 0 Specific Code
```c
// In the switch statement or if-else chain, find:
if (selector == 0) {
    // This is what selector 0 builds!
    // Document every line here
}
// OR
case 0:
    // This is what selector 0 builds!
    break;
```

### Pattern 3: Byte Packing
```c
// Look for:
// - Array indexing like: buffer[0] = ..., buffer[1] = ...
// - Bit shifting operations (>> or <<)
// - Mask operations (& or |)
// - Loops that copy data
```

---

## Specific Search Terms to Try

In **Search → For Strings**, try searching for:
- `selector`
- `header`
- `city`
- `0x10` (the padding byte we see)
- `0x07` (the control bits in our responses)
- `weather`

In **Search → For Bytes**, try:
- Patterns from successful selectors (6, 8-17) that DO work
- Reverse-engineer from known good data

---

## If You Find It

Once you decompile the function, **document EXACTLY**:

1. **For selector 0:**
   ```
   Byte 0: ???
   Byte 1: ???
   Byte 2: ???
   ...
   Byte 15: ???
   ```

2. **City name handling:**
   - Is it extracted from CITY_AND_WMO? YES/NO
   - How many characters? 
   - Is it uppercased? YES/NO
   - What if city name is too long/short?

3. **Any bit-packing:**
   - Are values packed with bit_packer?
   - Or raw byte copy?
   - Field widths?

4. **Validation:**
   - CRC checksum?
   - Length check?
   - Any conditional validation?

5. **Different for other selectors?**
   - Does selector 1 follow same pattern?
   - Or totally different?

---

## Alternative: Tell Me What You See

If you find the decompiled function, just copy-paste the relevant code section here, and I'll analyze it!

For example:
```
"I found the function at address 0x00401234. Here's the selector 0 handling code:
[paste code here]"
```

Then I can immediately identify:
- Exact byte format
- Any bugs or differences from our implementation
- What to fix in weather_sender.c
```
