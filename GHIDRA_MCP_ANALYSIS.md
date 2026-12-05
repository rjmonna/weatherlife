# Ghidra MCP Bridge - Installation & Direct Binary Analysis

## Status

✅ **Ghidra MCP Bridge**: Already installed via pipx
✅ **Ghidra GUI**: Running with usbwr.exe loaded  
✅ **MCP Bridge**: Running on port 8081 with streamable-http transport
❌ **HTTP Query Access**: Blocked by transport protocol complexity

## Direct Binary Analysis - Findings

### CITY_AND_WMO String Location
- **File Offset**: 0x00047838
- **Content**: ASCII string "CITY_AND_WMO" followed by zeros
- **Hex**: `43 49 54 59 5f 41 4e 44 5f 57 4d 4f 00 00 00 00`

### Code Reference Found
- **Address**: 0x412b4f
- **Instruction**: `push $0x447838` (pushing the CITY_AND_WMO address)
- **Calling Function**: Unknown - in main disassembly around 0x4128a0 area

### Assembly Context at 0x412b4f
```assembly
412b4f:	68 38 78 44 00       	push   $0x447838          # Push CITY_AND_WMO string
412b54:	8d 95 f8 fe ff ff    	lea    -0x108(%ebp),%edx  # Load effective address
412b5a:	52                   	push   %edx
412b5b:	e8 e1 e4 fe ff       	call   0x401041           # Call function
412b60:	83 c4 08             	add    $0x8,%esp          # Clean stack
412b63:	85 c0                	test   %eax,%eax          # Test return value
412b65:	75 07                	jne    0x412b6e           # Jump if not equal
```

This suggests:
1. CITY_AND_WMO string is passed as argument
2. Some buffer operation (lea loads from ebp-0x108)
3. Function call at 0x401041
4. Return value is tested

### Next Steps for Ghidra GUI Analysis

Since the MCP HTTP bridge has protocol complexity, use **Ghidra GUI directly**:

1. **Search for String**
   - Menu: Search → For Strings
   - Type: CITY_AND_WMO
   - Ghidra will show: Located at address 0x447838

2. **Find References**
   - Right-click on the string result
   - Select: Show References
   - Find: `0x412b4f` push instruction

3. **Decompile Containing Function**
   - Click on the 0x412b4f reference
   - CodeBrowser window will navigate there
   - Find function start (look for `push %ebp` before it)
   - Right-click on function name
   - Select: Decompile
   - Or press **F5**

4. **Look for Selector Logic**
   - In the decompiled code, search for switch statements or if-else chains
   - Find: `case 0:`, `if selector == 0:`, or similar
   - Document the exact format requirements

### Why This Matters

The decompiled C code will show:
- How city name is extracted from CITY_AND_WMO
- What bytes are assembled into the selector 0 response
- Any validation, packing, or encoding logic
- Comparison with our implementation in weather_sender.c

### Commands for Manual Analysis

Using objdump directly:
```bash
# Find CITY_AND_WMO references
objdump -d usbwr.exe | grep -n "447838"

# Get assembly around reference
objdump -d usbwr.exe | sed -n '/<exact-address>/,/<next-function>/p'

# Search for patterns
objdump -d usbwr.exe | grep -A 20 "push.*0x447838"
```

### File References

- Binary: `/run/media/rjmonna/92C22B75C22B5D2B/Program Files (x86)/Weather/usbwr.exe`
- MCP Bridge: Running at `http://127.0.0.1:8081/` (streamable-http protocol)
- Ghidra: Running at `java` process listening on X11
- Project: `/tmp/ghidra_weatherlife_project/weatherlife`

### Bridge Configuration

```
ghidra-mcp \
  --transport streamable-http \
  --mcp-port 8081 \
  --mcp-host 127.0.0.1 \
  --ghidra-install-dir /home/rjmonna/Apps/ghidra_11.1.2_PUBLIC \
  --project /tmp/ghidra_weatherlife_project \
  --project-name weatherlife \
  --binary "/run/media/rjmonna/92C22B75C22B5D2B/Program Files (x86)/Weather/usbwr.exe" \
  --no-analyze
```

The bridge is in **headless mode** (--no-analyze flag), which means:
- Ghidra GUI is NOT running
- Binary is loaded in-process by the MCP bridge
- Decompilation available via MCP protocol

This explains why HTTP queries fail - they expect a GUI Ghidra server.

---

## Action Required

**Option 1: Use Ghidra GUI** (if you have it open)
- Follow the "Next Steps for Ghidra GUI Analysis" section above
- This will give you the decompiled C code directly

**Option 2: Use Python Script** (if GUI isn't available)
- Create a Python script using capstone disassembly library
- Manually decompile the assembly around 0x412b4f
- Document the selector 0 format logic

**Option 3: Restart Bridge in GUI Mode**
- Kill current bridge process
- Restart Ghidra with HTTP server on 8080
- Restart bridge connected to GUI mode
- Then use HTTP queries

---

**STATUS**: Analysis in progress. CITY_AND_WMO reference found. Need to decompile containing function to find selector 0 format.
