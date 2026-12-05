# Weather-Life display update status

The LCD update is **not verified**. A successful HID write only confirms that
the host write succeeded; it does not prove that the dongle accepted a weather
frame or that the LCD displayed it.

The earlier claim that sending registration, a raw `0x03` byte and unsolicited
weather segments updates the display was incorrect. `CAL_USB_STATUS` is an
exported function in `onlywell.dll`, not a proven raw `0x03` command. The
`test-weather-with-status` experiment should not be used as an update
procedure.

The registration response with outer type 9 was also incorrectly interpreted
as a request for weather selector 19. According to the `usbwr.exe` disassembly,
weather selectors apply to outer request type 6; the original ignores type 9.
Selectors 4, 5 and 7 are not implemented by this sender, but that does not
establish that the protocol intentionally excludes them.

The test fixture contains synthetic placeholder data. Building its segments
does not validate their wire encoding, icon codes, device acceptance or LCD
rendering.

## Isolated Wine attempt

On 2026-12-05, a scratch copy of `weather.exe` and `usbwr.exe` loaded in Wine
with a private display, private `/dev` and network namespace. The original
installation remained read-only; registration and weather data were not
copied. The application displayed an error and `onlywell.dll` failed to load
because `MFC42.DLL` was missing. No live USB traffic was captured in this run.

See [protocol notes](docs/PROTOCOL.md) and
[reverse-engineering notes](docs/REVERSE_ENGINEERING.md) for the evidence and
remaining uncertainties.
