usbtemp-cpp
===

C++ class for reading the usbtemp.com DS18B20 USB thermometer on Windows.

Source code for the `usbtemp` class is in `usbtemp-cpp/usbtemp.cpp` and
`usbtemp-cpp/usbtemp.h`; `usbtemp-cpp/main.cpp` is a small demo.

## Building

Open `usbtemp-cpp.sln` in Visual Studio 2019 or later and build. The project
uses the installed toolset and Windows SDK, so no retargeting is needed.
The project uses the Unicode character set.

Any Windows C++11 compiler also works, e.g. MinGW-w64:

    g++ -std=c++11 -DUNICODE -D_UNICODE usbtemp-cpp/main.cpp usbtemp-cpp/usbtemp.cpp -o usbtemp.exe

The demo opens `COM6`; change `serial_port` in `main.cpp` to your port.
It sets the sensor to the `precision` given in `main.cpp` (12 bits by default),
then measures and waits only as long as that precision needs.

## API

    int open(LPCWSTR port);       // e.g. L"COM6"
    void close(void);
    int rom(unsigned char *rom);  // DS18X20_ROM_SIZE (8) bytes
    int temperature(float *temp); // degrees Celsius
    int measure(void);            // start a conversion
    int acquire(float *temp);     // read the last result, degrees Celsius
    int setPrecision(int bits);   // 9..12, saved in the sensor's EEPROM
    int getPrecision(int *bits);  // 9..12

Each `int` function returns 0 on success or -1 on failure (no device,
short circuit, timeout, CRC error or not a DS18B20).

`close()` is safe to call more than once, and the destructor closes the port.
`temperature()` takes about 0.8 s, as it waits for the conversion to finish.
`measure()` starts a conversion and returns immediately; wait at least 750 ms
before `acquire()`. `temperature()` does both and waits for you.

`setPrecision()` saves the resolution in the sensor's EEPROM, which can only be
written a limited number of times, so do not call it in a loop. It skips the
write when the resolution is already set. Conversion time per resolution:

| Bits | Step      | Conversion time |
|------|-----------|-----------------|
| 9    | 0.5 C     | 94 ms           |
| 10   | 0.25 C    | 188 ms          |
| 11   | 0.125 C   | 375 ms          |
| 12   | 0.0625 C  | 750 ms          |

Only one sensor per adapter is supported: `rom()` uses Read ROM and
`temperature()` uses Skip ROM.
