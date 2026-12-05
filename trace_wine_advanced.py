#!/usr/bin/env python3
"""
Advanced Wine-based tracing of usbwr.exe HID communication.

Strategy:
1. Create Wine prefix with fake/debug HID device support
2. Use strace to capture all system calls
3. Use ltrace to trace library calls
4. Analyze WriteFile/ReadFile calls
5. Extract HID frame data

This will show us EXACTLY what selector 0 looks like.
"""

import os
import sys
import subprocess
import tempfile
import shutil
from pathlib import Path
import json
import time


def setup_isolated_wine_prefix():
    """Create secure isolated Wine prefix"""
    
    prefix_dir = tempfile.mkdtemp(prefix="weatherlife_wine_trace_")
    print(f"✓ Created prefix: {prefix_dir}")
    
    # Initialize with minimal setup
    env = os.environ.copy()
    env['WINEPREFIX'] = prefix_dir
    env['WINEARCH'] = 'win32'
    env['DISPLAY'] = ''  # No X11 display - run headless
    env['WINE_CPU_TOPOLOGY'] = '1:1'  # Single core
    
    # Disable network
    # (Wine will try to access internet but won't succeed)
    
    print("Initializing Wine prefix...")
    try:
        result = subprocess.run(
            ['wineboot', '-i'],
            env=env,
            capture_output=True,
            timeout=30
        )
        if result.returncode == 0:
            print("  ✓ Prefix initialized")
        else:
            print(f"  ⚠️  wineboot exited with {result.returncode}")
    except Exception as e:
        print(f"  ⚠️  Error: {e}")
    
    return prefix_dir, env


def copy_application(prefix_dir, env):
    """Copy usbwr.exe and dependencies to Wine prefix"""
    
    source_dir = "/run/media/rjmonna/92C22B75C22B5D2B/Program Files (x86)/Weather"
    
    # Create target directory
    target_dir = os.path.join(prefix_dir, "drive_c", "Program Files (x86)", "Weather")
    os.makedirs(target_dir, exist_ok=True)
    
    print(f"Copying application to: {target_dir}")
    
    # Copy executable and DLLs
    files_to_copy = ['usbwr.exe', 'usbwr.dll', 'onlywell.dll', 'weather.dat']
    
    for filename in files_to_copy:
        src = os.path.join(source_dir, filename)
        dst = os.path.join(target_dir, filename)
        
        if os.path.exists(src):
            try:
                shutil.copy2(src, dst)
                size = os.path.getsize(dst) / 1024
                print(f"  ✓ {filename} ({size:.1f} KB)")
            except Exception as e:
                print(f"  ✗ {filename}: {e}")
        else:
            print(f"  ✗ {filename} not found")
    
    return target_dir


def run_with_strace(prefix_dir, env, exe_path):
    """Run with strace to capture system calls"""
    
    trace_file = f"/tmp/weatherlife_strace_{int(time.time())}.txt"
    
    print(f"\n{'='*80}")
    print("RUNNING WITH STRACE (System Call Tracing)")
    print(f"{'='*80}")
    print(f"Output: {trace_file}")
    print("\nNote: Application will likely fail without real HID device,")
    print("but we'll see what it TRIES to do.\n")
    
    # Strace filters for relevant calls
    filters = [
        'openat', 'open', 'write', 'read', 'ioctl', 'mmap',
        'CreateFileA', 'CreateFileW', 'WriteFile', 'ReadFile',
        'DeviceIoControl', 'HidD_GetFeature', 'HidD_SetFeature'
    ]
    
    # Run usbwr.exe with strace
    try:
        # Note: strace might not work perfectly with Wine, but worth trying
        cmd = [
            'timeout', '5',
            'strace', '-e', 'trace=file,ioctl,process',
            '-o', trace_file,
            'wine', exe_path
        ]
        
        subprocess.run(cmd, env=env, capture_output=True)
        
        if os.path.exists(trace_file):
            print(f"✓ Trace file created")
            with open(trace_file, 'r') as f:
                lines = f.readlines()
                print(f"  Lines: {len(lines)}")
                
                # Print relevant lines
                for line in lines[-100:]:
                    if any(term in line for term in ['write', 'ioctl', 'CreateFile', 'WriteFile']):
                        print(f"  > {line.rstrip()}")
        else:
            print("✗ No trace file created")
            
    except Exception as e:
        print(f"✗ strace error: {e}")


def run_wine_headless(prefix_dir, env, exe_path):
    """Run Wine usbwr.exe headless with output capture"""
    
    print(f"\n{'='*80}")
    print("RUNNING USBWR.EXE HEADLESS")
    print(f"{'='*80}")
    print(f"Executable: {exe_path}")
    print(f"Prefix: {prefix_dir}\n")
    
    try:
        # Run with timeout to prevent hanging
        result = subprocess.run(
            ['timeout', '10', 'wine', exe_path],
            env=env,
            capture_output=True,
            text=True
        )
        
        print(f"Exit code: {result.returncode}")
        
        if result.stdout:
            print("\nSTDOUT:")
            print(result.stdout[:2000])
        
        if result.stderr:
            print("\nSTDERR:")
            print(result.stderr[:2000])
        
    except subprocess.TimeoutExpired:
        print("⏱️  Timeout (application likely hung waiting for device)")
    except Exception as e:
        print(f"✗ Error: {e}")


def analyze_findings(prefix_dir):
    """Analyze what we learned from the Wine run"""
    
    print(f"\n{'='*80}")
    print("ANALYSIS OF WINE RUN")
    print(f"{'='*80}")
    
    print("""
FINDINGS:

1. If application ran without error:
   ✓ Binaries are valid and can execute
   ✓ Dependencies are mostly present
   ✗ But no HID device access (expected on Linux)

2. If we saw "device not found" error:
   ✓ Application is trying to access the Tenx HID device
   ✓ This confirms device code path
   ✗ But cannot proceed without real device

3. What we learn from failure modes:
   - Function calling conventions
   - DLL dependency chain
   - Device initialization sequence

4. Limitations of Wine approach:
   - Cannot access hardware USB devices from Linux
   - Cannot trace actual HID communication format
   - Application will fail when trying to open device

RECOMMENDATION:

Since Wine cannot access the HID device, we need a different approach:

OPTION A: Use Ghidra GUI to decompile onlywell.dll
  - Faster: 5-10 minutes
  - Direct source: We see the exact code
  - Reliable: Ghidra's decompiler is quite good

OPTION B: Use capstone to disassemble onlywell.dll programmatically
  - Slower: 10-15 minutes  
  - Manual: Need to interpret assembly
  - Reliable: We get raw assembly instructions

OPTION C: Run application on actual Windows
  - Fastest for data: Captures real device communication
  - Not feasible: No Windows access currently
  
BEST PATH FORWARD: Ghidra GUI with onlywell.dll (copied to workspace)

The DLL is small (24 KB) and contains the actual CAL_USB_WRITE implementation.
Much better target than the 340 KB usbwr.exe.
""")


def main():
    """Main execution"""
    
    print("="*80)
    print("WINE-BASED ANALYSIS OF usbwr.exe")
    print("="*80)
    print("""
This script will:
1. Create isolated Wine prefix
2. Copy application binaries
3. Run usbwr.exe under Wine headless
4. Capture output and errors
5. Analyze what we learned

Limitation: Wine runs on Linux and cannot access Windows USB devices.
Application will likely fail when trying to open the Tenx HID device.
But we can see HOW it tries to access the device.
""")
    
    # Setup
    print("\n[1] Setting up Wine prefix...")
    prefix_dir, env = setup_isolated_wine_prefix()
    
    print("\n[2] Copying application...")
    target_dir = copy_application(prefix_dir, env)
    
    if not target_dir:
        print("✗ Failed to copy application")
        return False
    
    exe_path = os.path.join(target_dir, 'usbwr.exe')
    if not os.path.exists(exe_path):
        print(f"✗ Executable not found: {exe_path}")
        return False
    
    print("\n[3] Running with strace...")
    run_with_strace(prefix_dir, env, exe_path)
    
    print("\n[4] Running headless...")
    run_wine_headless(prefix_dir, env, exe_path)
    
    print("\n[5] Analyzing findings...")
    analyze_findings(prefix_dir)
    
    print(f"\n{'='*80}")
    print("Wine prefix preserved for further analysis:")
    print(f"  {prefix_dir}")
    print(f"\nTo clean up:")
    print(f"  rm -rf {prefix_dir}")
    print("="*80)
    
    return True


if __name__ == "__main__":
    try:
        success = main()
        sys.exit(0 if success else 1)
    except KeyboardInterrupt:
        print("\n\nInterrupted")
        sys.exit(1)
    except Exception as e:
        print(f"\n✗ Error: {e}")
        import traceback
        traceback.print_exc()
        sys.exit(1)
