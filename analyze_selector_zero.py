#!/usr/bin/env python3
"""
Analyze usbwr.exe to find selector 0 response format.

This script:
1. Loads the binary using LIEF
2. Finds the function containing CITY_AND_WMO reference (0x412b4f)
3. Disassembles the containing function with capstone
4. Documents the selector 0 format logic
"""

import sys
import struct

try:
    import lief
    import capstone
except ImportError:
    print("Error: capstone or lief not installed")
    print("Install with: pip install --break-system-packages capstone lief")
    sys.exit(1)


def analyze_binary():
    """Analyze usbwr.exe for selector 0 format"""
    
    binary_path = "/run/media/rjmonna/92C22B75C22B5D2B/Program Files (x86)/Weather/usbwr.exe"
    
    print("=" * 80)
    print("SELECTOR 0 FORMAT ANALYSIS - usbwr.exe")
    print("=" * 80)
    
    # Load binary
    try:
        binary = lief.PE.parse(binary_path)
        print(f"\n✓ Loaded binary: {binary_path}")
        print(f"  Format: {binary.header.machine} (0x{binary.header.machine:04x})")
        print(f"  Sections: {len(binary.sections)}")
    except Exception as e:
        print(f"✗ Failed to load binary: {e}")
        return
    
    # Find CITY_AND_WMO string
    print(f"\n✓ Searching for 'CITY_AND_WMO' string...")
    city_string = None
    for section in binary.sections:
        if section.name == ".rdata":
            data = bytes(section.content)
            pos = data.find(b"CITY_AND_WMO")
            if pos >= 0:
                city_string = section.virtual_address + pos
                print(f"  Found at VA: 0x{city_string:08x}")
                print(f"  File offset: 0x{section.file_offset + pos:08x}")
                break
    
    if not city_string:
        print("  ✗ CITY_AND_WMO not found in .rdata section")
        return
    
    # Initialize capstone disassembler for x86
    md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32)
    md.detail = True
    
    # Find code that references this address
    print(f"\n✓ Searching for code references to CITY_AND_WMO (0x{city_string:08x})...")
    text_section = None
    for section in binary.sections:
        if section.name == ".text":
            text_section = section
            break
    
    if not text_section:
        print("  ✗ .text section not found")
        return
    
    # Look for push instruction with city_string address
    text_data = bytes(text_section.content)
    text_va = text_section.virtual_address
    
    # Search for push imm32 instruction that pushes city_string
    # Instruction: 68 xx xx xx xx (push imm32)
    target_bytes = bytes([0x68]) + struct.pack('<I', city_string)
    pos = text_data.find(target_bytes)
    
    if pos >= 0:
        ref_va = text_va + pos
        print(f"  Found at VA: 0x{ref_va:08x}")
        print(f"  File offset: 0x{text_section.file_offset + pos:08x}")
        
        # Disassemble around this reference
        print(f"\n✓ Disassembling function containing reference...")
        
        # Find function start (look backward for push %ebp)
        func_start = pos - 100
        if func_start < 0:
            func_start = 0
        
        print(f"\n--- Assembly around reference at 0x{ref_va:08x} ---\n")
        
        # Disassemble from function start
        for i, (addr, size, mnemonic, op_str) in enumerate(
            md.disasm(text_data[func_start:pos+50], text_va + func_start)
        ):
            # Mark the CITY_AND_WMO reference line
            marker = " ← CITY_AND_WMO REFERENCE" if addr == ref_va else ""
            print(f"0x{addr:08x}: {mnemonic:8} {op_str:30} {marker}")
        
        print("\n--- Analysis ---")
        print("""
The reference shows:
1. CITY_AND_WMO string is passed to a function
2. Stack buffer is set up (lea -0x108(%ebp),%edx)
3. Function is called at address 0x401041
4. Return value is tested (test %eax,%eax)
5. Jump if error (jne 0x412b6e)

This suggests:
- Selector 0 response is built in a stack buffer
- City name extraction from CITY_AND_WMO
- Some processing or validation
- Return value indicates success/failure

Next step: Use Ghidra GUI to decompile the calling function
to understand exact selector 0 format requirements.
        """)
    else:
        print("  ✗ Could not find exact reference")
        print(f"  Searching for push instructions near city string address...")
        
        # Search for nearby patterns
        for offset in range(-50, 50, 2):
            search_bytes = bytes([0x68]) + struct.pack('<I', city_string + offset)
            pos = text_data.find(search_bytes)
            if pos >= 0:
                ref_va = text_va + pos
                print(f"    Found at 0x{ref_va:08x} (offset +{offset})")


if __name__ == "__main__":
    analyze_binary()
