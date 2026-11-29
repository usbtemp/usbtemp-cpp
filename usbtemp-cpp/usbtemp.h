#pragma once

#include <windows.h>

#define DS18X20_GENERATOR 0x8c
#define DS18X20_ROM_SIZE 8
#define DS18X20_SP_SIZE 9

// Scratchpad byte positions.
#define DS18X20_SP_TH 2
#define DS18X20_SP_TL 3
#define DS18X20_SP_CONFIG 4

// Config register: bits 6:5 = resolution, rest fixed.
#define DS18X20_CONFIG_MASK 0x9f
#define DS18X20_CONFIG_FIXED 0x1f

#define DS18X20_MIN_PRECISION 9
#define DS18X20_MAX_PRECISION 12

class usbtemp {
private:
	HANDLE fd;
	int readScratchpad(unsigned char *);
public:
	usbtemp() : fd(INVALID_HANDLE_VALUE) {}
	~usbtemp() { close(); }
	// No copies: the destructor closes the handle.
	usbtemp(const usbtemp &) = delete;
	usbtemp &operator=(const usbtemp &) = delete;

	int open(LPCWSTR);
	void close(void);
	int rom(unsigned char *);
	int temperature(float *);
	int measure(void);
	int acquire(float *);
	int setPrecision(int);
	int getPrecision(int *);
};