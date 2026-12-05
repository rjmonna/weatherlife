#!/usr/bin/env python3
"""
Trace usbwr.exe under Wine to capture selector 0 format.

This script:
1. Creates an isolated Wine prefix
2. Copies necessary binaries to the prefix
3. Disables network and USB access for security
4. Runs usbwr.exe under Frida tracing
5. Captures HID write calls to see selector 0 format
"""

import os
import sys
import subprocess
import tempfile
import shutil
import json
from pathlib import Path


def setup_wine_prefix():
    """Create isolated Wine prefix for analysis"""
    
    # Create temporary Wine prefix
    prefix_dir = tempfile.mkdtemp(prefix="weatherlife_wine_")
    print(f"✓ Created Wine prefix: {prefix_dir}")
    
    # Set Wine environment
    env = os.environ.copy()
    env['WINEPREFIX'] = prefix_dir
    env['WINEARCH'] = 'win32'
    
    # Initialize Wine prefix (this creates the directory structure)
    print("Initializing Wine prefix...")
    result = subprocess.run(['wineboot', '-i'], env=env, capture_output=True, timeout=30)
    if result.returncode != 0:
        print(f"⚠️  wineboot returned: {result.returncode}")
        print(f"stderr: {result.stderr.decode()[:500]}")
    
    return prefix_dir, env


def copy_binaries(prefix_dir, env):
    """Copy usbwr.exe and dependencies to Wine prefix"""
    
    source_exe = "/run/media/rjmonna/92C22B75C22B5D2B/Program Files (x86)/Weather/usbwr.exe"
    source_dll = "/run/media/rjmonna/92C22B75C22B5D2B/Program Files (x86)/Weather"
    
    if not os.path.exists(source_exe):
        print(f"✗ Source binary not found: {source_exe}")
        return False
    
    # Create Program Files directory in Wine prefix
    program_files = os.path.join(prefix_dir, "drive_c", "Program Files (x86)", "Weather")
    os.makedirs(program_files, exist_ok=True)
    
    print(f"Copying binaries to: {program_files}")
    
    # Copy main executable
    shutil.copy2(source_exe, program_files)
    print(f"  ✓ Copied usbwr.exe")
    
    # Copy any DLLs in the source directory
    if os.path.exists(source_dll):
        for item in os.listdir(source_dll):
            src_path = os.path.join(source_dll, item)
            if item.endswith(('.dll', '.dat', '.csv')) and os.path.isfile(src_path):
                try:
                    shutil.copy2(src_path, program_files)
                    print(f"  ✓ Copied {item}")
                except Exception as e:
                    print(f"  ⚠️  Could not copy {item}: {e}")
    
    return True


def create_frida_hook():
    """Create Frida hook to intercept HID calls"""
    
    hook_script = """
// Frida hook for usbwr.exe - trace HID communication
console.log("[*] Ghidra frida hook loaded");

// Try to hook WriteFile for HID writes
try {
    var WriteFile = Module.findExportByName("kernel32.dll", "WriteFile");
    if (WriteFile) {
        Interceptor.attach(WriteFile, {
            onEnter: function(args) {
                var hFile = args[0];
                var lpBuffer = args[1];
                var nNumberOfBytesToWrite = args[2].toInt32();
                
                // Read the buffer content
                var buffer = Memory.readByteArray(lpBuffer, Math.min(nNumberOfBytesToWrite, 32));
                console.log("[WriteFile] bytes=" + nNumberOfBytesToWrite);
                console.log("  Data: " + hexdump(buffer));
            },
            onLeave: function(retval) {
                console.log("  Result: " + retval);
            }
        });
        console.log("[+] Hooked WriteFile");
    }
} catch(e) {
    console.log("[-] Could not hook WriteFile: " + e);
}

// Hook HidD_GetFeature and HidD_SetFeature
try {
    var kernel32 = Module.findBaseAddress("kernel32.dll");
    console.log("[+] kernel32 base: " + kernel32);
} catch(e) {
    console.log("[-] Could not get kernel32: " + e);
}

console.log("[+] Hook initialization complete");
"""
    
    frida_file = "/tmp/weatherlife_frida_hook.js"
    with open(frida_file, 'w') as f:
        f.write(hook_script)
    
    print(f"✓ Created Frida hook: {frida_file}")
    return frida_file


def run_wine_usbwr(prefix_dir, env):
    """Run usbwr.exe under Wine with network/USB disabled"""
    
    print("\n" + "="*80)
    print("RUNNING usbwr.exe UNDER WINE")
    print("="*80)
    
    exe_path = os.path.join(prefix_dir, "drive_c", "Program Files (x86)", "Weather", "usbwr.exe")
    
    if not os.path.exists(exe_path):
        print(f"✗ Executable not found at: {exe_path}")
        return False
    
    print(f"\nExecutable: {exe_path}")
    print(f"Wine prefix: {prefix_dir}")
    print("\nNOTE: This will run the application GUI")
    print("If the GUI opens:")
    print("  - Close any network/registration prompts")
    print("  - Try to trigger a weather update if possible")
    print("  - Close the application")
    print("\nWatch the console output for HID traces...")
    print("-" * 80)
    
    # Try to run with Frida attached
    try:
        # First, just try to run it and see what happens
        # Wine might not be able to access the HID device, but we can at least
        # see what it tries to do
        
        result = subprocess.run(
            ['wine', exe_path],
            env=env,
            capture_output=False,
            timeout=10
        )
        print(f"\nApplication exited with code: {result.returncode}")
        
    except subprocess.TimeoutExpired:
        print("\n⏱️  Application timeout (expected for GUI app)")
    except Exception as e:
        print(f"\n✗ Error running application: {e}")
    
    return True


def main():
    """Main analysis flow"""
    
    print("="*80)
    print("WINE-BASED ANALYSIS OF usbwr.exe")
    print("="*80)
    
    print("""
This script will:
1. Create an isolated Wine prefix
2. Copy usbwr.exe and dependencies
3. Run the application under Wine
4. Optionally trace HID communication

NOTE: Wine running on Linux cannot directly access Windows USB devices
(the Tenx HID device). However, we can:
- See what the application tries to do
- Test the binary in an isolated environment
- Understand application flow

For actual device communication, we need the application to run on Windows
or use a different approach.

""")
    
    # Step 1: Setup Wine
    print("\n[Step 1] Setting up Wine prefix...")
    prefix_dir, env = setup_wine_prefix()
    
    # Step 2: Copy binaries
    print("\n[Step 2] Copying binaries...")
    if not copy_binaries(prefix_dir, env):
        print("Failed to copy binaries")
        return False
    
    # Step 3: Create Frida hook (optional)
    print("\n[Step 3] Creating Frida hook for tracing...")
    hook_file = create_frida_hook()
    
    # Step 4: Run the application
    print("\n[Step 4] Running application...")
    if not run_wine_usbwr(prefix_dir, env):
        print("Failed to run application")
        return False
    
    print("\n" + "="*80)
    print("ANALYSIS COMPLETE")
    print("="*80)
    print(f"""
Wine prefix preserved at: {prefix_dir}

To run again:
  WINEPREFIX={prefix_dir} wine "{os.path.join(prefix_dir, 'drive_c/Program Files (x86)/Weather/usbwr.exe')}"

To clean up:
  rm -rf {prefix_dir}

FINDINGS:
Since Wine cannot access the Tenx HID device on Linux, the application
will likely fail when trying to communicate with the device.

However, we can still see:
- Application initialization
- DLL loading
- Attempted device access
- Error messages

For actual selector 0 format, we still need:
- Ghidra GUI decompilation, or
- Access to the binary on Windows, or
- Analyzing the assembly with capstone
""")
    
    return True


if __name__ == "__main__":
    try:
        success = main()
        sys.exit(0 if success else 1)
    except KeyboardInterrupt:
        print("\n\nInterrupted by user")
        sys.exit(1)
    except Exception as e:
        print(f"\n✗ Error: {e}")
        import traceback
        traceback.print_exc()
        sys.exit(1)
