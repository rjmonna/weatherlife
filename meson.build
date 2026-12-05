project('weather-life', 'c',
  version: '0.1.0',
  default_options: ['c_std=c99', 'warning_level=2'],
  license: 'MIT'
)

# Compiler setup
cc = meson.get_compiler('c')

# Platform detection
host_os = host_machine.system()
if host_os == 'windows'
  platform = 'windows'
  usb_dep = []
  win_deps = cc.find_library('setupapi')
  hid_dep = cc.find_library('hid')
  platform_files = ['src/usb_windows.c']
  platform_libs = [win_deps, hid_dep]
elif host_os == 'linux'
  platform = 'linux'
  hidapi_dep = dependency('hidapi-hidraw', required: false)
  if not hidapi_dep.found()
    hidapi_dep = dependency('hidapi-libusb', required: true)
  endif
  platform_files = ['src/hid_transport.c', 'src/usb_linux.c']
  platform_libs = [hidapi_dep, cc.find_library('m')]
elif host_os == 'darwin'
  platform = 'macos'
  hidapi_dep = cc.find_library('hidapi', required: true)
  platform_files = ['src/hid_transport.c', 'src/usb_macos.c']
  platform_libs = [hidapi_dep]
else
  error('Unsupported platform: ' + host_os)
endif

message('Building for platform: ' + platform)

# Include directories
incdir = include_directories('src')

# Main USB library
usb_lib_sources = [
  'src/usb_common.c',
  'src/weather_response.c',
  'src/device_registration.c',
  'src/bit_packer.c',
  'src/weather_frame.c',
  'src/weather_session.c',
  'src/weather_icons.c',
  'src/weather_sender.c',
] + platform_files

usb_lib = static_library(
  'weather-life-usb',
  usb_lib_sources,
  include_directories: incdir,
  dependencies: platform_libs,
  install: true
)

# Device discovery executable
weather_discover = executable(
  'weather-life-discover',
  'src/main_discover.c',
  include_directories: incdir,
  link_with: usb_lib,
  dependencies: platform_libs,
  install: true
)

# Device write tester
test_device_write = executable(
  'test-device-write',
  'test_device_write.c',
  include_directories: incdir,
  link_with: usb_lib,
  dependencies: platform_libs,
  install: false
)

# Weather sender tester
test_weather_send = executable(
  'test-weather-send',
  'test_weather_send.c',
  include_directories: incdir,
  link_with: usb_lib,
  dependencies: platform_libs,
  install: false
)

# Full protocol tester
test_full_protocol = executable(
  'test-full-protocol',
  'test_full_protocol.c',
  include_directories: incdir,
  link_with: usb_lib,
  dependencies: platform_libs,
  install: false
)

# Display monitoring tester
test_display_monitoring = executable(
  'test-display-monitoring',
  'test_display_monitoring.c',
  include_directories: incdir,
  link_with: usb_lib,
  dependencies: platform_libs,
  install: false
)

# Proactive weather sender tester
test_proactive_weather = executable(
  'test-proactive-weather',
  'test_proactive_weather.c',
  include_directories: incdir,
  link_with: usb_lib,
  dependencies: platform_libs,
  install: false
)

# Reactive weather sender tester
test_reactive_weather = executable(
  'test-reactive-weather',
  'test_reactive_weather.c',
  include_directories: incdir,
  link_with: usb_lib,
  dependencies: platform_libs,
  install: false
)

# HID write debug test
test_hid_write_debug = executable(
  'test-hid-write-debug',
  'test_hid_write_debug.c',
  include_directories: incdir,
  link_with: usb_lib,
  dependencies: platform_libs,
  install: false
)

# Split write test
test_split_write = executable(
  'test-split-write',
  'test_split_write.c',
  include_directories: incdir,
  link_with: usb_lib,
  dependencies: platform_libs,
  install: false
)

# Weather test with status command
test_weather_with_status = executable(
  'test-weather-with-status',
  'test_weather_with_status.c',
  include_directories: incdir,
  link_with: usb_lib,
  dependencies: platform_libs,
  install: false
)

# Device init test
test_device_init = executable(
  'test-device-init',
  'test_device_init.c',
  include_directories: incdir,
  link_with: usb_lib,
  dependencies: platform_libs,
  install: false
)

# Full sequence test
test_full_sequence = executable(
  'test-full-sequence',
  'test_full_sequence.c',
  include_directories: incdir,
  link_with: usb_lib,
  dependencies: platform_libs,
  install: false
)

# Debug selector 6
debug_selector6 = executable(
  'debug-selector6',
  'debug_selector6.c',
  include_directories: incdir,
  link_with: usb_lib,
  dependencies: platform_libs,
  install: false
)

# Installation
install_headers('src/usb_device.h', 'src/weather_response.h', 'src/device_registration.h', 'src/bit_packer.h', 'src/weather_frame.h', 'src/weather_session.h', 'src/weather_sender.h', subdir: 'weather-life')

# Tests (if any)
subdir('tests')

# Summary
message('---')
message('Weather-Life Configuration')
message('---')
message('Platform: @0@'.format(platform))
message('Compiler: @0@'.format(cc.get_id()))
message('C Standard: c99')
message('Build type: @0@'.format(get_option('buildtype')))
message('')
message('Executables:')
message('  - weather-life-discover')
message('')
message('To build:')
message('  meson compile -C builddir')
message('')
message('To install:')
message('  meson install -C builddir')

executable('debug-selector6-v2', 'debug_selector6_v2.c',
           include_directories: 'src',
           link_with: [usb_lib],
           dependencies: platform_libs,
           install: false)
