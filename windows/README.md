# Windows GPIO backend

The Windows build uses the vendor `libIoPort` API supplied inside
`Z39-GPIO.zip`.

- Project identifier: `TLZ390 = 46`
- DO mapping: DLL indices `0,2,4,...,14` are GPIO70-77
- DI mapping: DLL indices `1,3,5,...,15` are GPIO80-87
- x64 runtime: `libIoPortx64.dll` and `Wbhwdoct64.dll`
- x86 runtime: `libIoPortx86.dll` and `Wbhwdoct.dll`
- Watchdog support: `WBHWDOCT64.sys` for x64 or `WBHWDOCT.sys` for x86

The matching DLLs, watchdog DLL, and `.sys` driver are copied beside the
executable by `gpio.pro`. The linker embeds a manifest that requests
administrator privileges so the vendor driver can be loaded.

The app and DLL architectures must match:

- Build a 64-bit Qt application for `libIoPortx64.dll`.
- Build a 32-bit Qt application for `libIoPortx86.dll`.

Install the Microsoft Visual C++ 2015-2022 Redistributable matching the
application architecture before running it.
