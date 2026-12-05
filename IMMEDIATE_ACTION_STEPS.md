# Direct Ghidra Analysis - What To Do RIGHT NOW

Your Ghidra is open with usbwr.exe. Follow these exact steps to find selector 0:

## STEP 1: Search for CITY_AND_WMO String

1. **Go to Search → For Strings** (or **Ctrl+Shift+S** on many systems)
2. Type: `CITY_AND_WMO`
3. Click OK or press Enter
4. Ghidra will show you the string in the .rdata section

**What you'll see**: A highlighted string in an address like `00047838`

## STEP 2: Find Cross-References

1. Right-click on the `CITY_AND_WMO` string result
2. Click **"Show References"** or **"Xrefs"**
3. This shows all CODE LOCATIONS that reference this string

**What you'll see**: A list of function addresses that use CITY_AND_WMO

## STEP 3: Decompile the Function

1. Click on one of the cross-references that READS from CITY_AND_WMO
2. The CodeBrowser should jump to that location in the code
3. Click on the function name or address at the top of that function
4. Press **F5** or right-click → **Decompile**
5. Ghidra will show you the pseudo-code

**What you'll see**: C-like code showing how the function processes CITY_AND_WMO

##STEP 4: Look for Selector Handling

In the decompiled code, search for a switch statement or if-else chain like:

```c
switch (selector) {
    case 0:
        // This is what we need!
    case 1:
        ...
    case 2:
        ...
}
```

Or possibly:

```c
if (selector == 0) {
    // This is what we need!
}
else if (selector == 1) {
    ...
}
```

## STEP 5: Document the Format

Once you find the selector 0 handling code, **copy-paste it here**:

```
Found at address: 0x________
Code:
[PASTE THE DECOMPILED CODE HERE]
```

Include:
- How many bytes are in the response? (probably 10 or 16)
- How is the city name extracted?
- In what order are the bytes?
- Any bit-packing or shifts?
- Is there a CRC or validation?

---

## Alternative Method: Search by Address

If you know the function address is around `0x00401400`, you can directly navigate:

1. **Go to Window → Go To Address** (or **Ctrl+G**)
2. Type: `00401400`
3. The CodeBrowser will jump there
4. Look around that area for the selector switch statement
5. Press **F5** to decompile

---

## What I'm Looking For

The decompiled code should show something LIKE this (this is my GUESS, not the actual code):

```c
// Example of what selector 0 MIGHT look like:
if (selector == 0) {
    output[0] = city_name_length;        // Length of city name
    memcpy(&output[1], city_name, 9);   // City name in uppercase
    // ... maybe bit-packing ...
    // ... maybe CRC ...
    return 10;  // 10 bytes total
}
else if (selector == 1) {
    // different logic
}
```

But it could be totally different! That's why I need to see the REAL code.

---

## If You Can't Find It

If the string search doesn't work, try these alternative searches:

### Option A: Search for "weather" or "weather.dat"
1. **Search → For Strings**
2. Search for: `weather`
3. Find the references, decompile those functions

### Option B: Use Ghidra's Function Search
1. **Search → Search Instructions**
2. Look for assembly patterns
3. Find where selectors 0-19 are switched on

### Option C: Manual Navigation
1. Find the main function that sends weather data
2. Trace backwards from the HID write call
3. Find where the frame is built

---

## Once You Find It

**Copy-paste the decompiled code here OR describe what you see:**

For example:
> "I found the selector 0 handler at address 0x004023ab. It does this:
> 1. Extracts city name from some buffer at [ebp-0x420]
> 2. Uppercases the first 9 characters  
> 3. Puts length as first byte (0x09 for Rotterdam)
> 4. Copies uppercased city name as next 9 bytes
> 5. Rest of frame is padded with 0x10
> 6. Total 16 bytes"

---

## Why This Matters

Once I see what selector 0 SHOULD contain, I can:
1. ✅ Fix our weather_sender.c implementation
2. ✅ Test it with hardware again
3. ✅ Verify the device accepts selector 0
4. ✅ Allow device to progress through all 18 selectors
5. ✅ Finally see weather on the LCD display!

---

**You have Ghidra open RIGHT NOW. Take 2 minutes to do STEP 1-5 above, then reply with what you found!**
