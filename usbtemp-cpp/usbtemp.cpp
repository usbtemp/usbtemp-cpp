#include "usbtemp.h"
#include <stdint.h>

#define OK 0
#define FAIL -1

static unsigned char lsb_crc8(const unsigned char *data_in, unsigned int len, const unsigned char generator)
{
	unsigned int i;
	unsigned char bit_counter;
	unsigned char crc = 0;

	for (i = 0; i < len; i++) {
		crc ^= data_in[i];
		bit_counter = 8;
		do {
			if (crc & 0x01)
				crc = (((crc >> 1) & 0x7f) ^ generator);
			else
				crc = (crc >> 1) & 0x7f;
			bit_counter--;
		} while (bit_counter > 0);
	}
	return crc;
}

static int owReset(HANDLE fd)
{
	int rv;
	DWORD wbytes, rbytes;
	unsigned char wbuff, rbuff;
	DCB dcb;

	PurgeComm(fd, PURGE_RXCLEAR | PURGE_TXCLEAR);

	if (!GetCommState(fd, &dcb)) {
		return FAIL;
	}
	dcb.BaudRate = CBR_9600;
	dcb.ByteSize = 8;
	if (!SetCommState(fd, &dcb)) {
		return FAIL;
	}

	// Always restore data speed below.
	wbuff = 0xf0;
	if (!WriteFile(fd, &wbuff, 1, &wbytes, NULL) || wbytes != 1) {
		rv = FAIL;
	}
	else if (!ReadFile(fd, &rbuff, 1, &rbytes, NULL) || rbytes != 1) {
		rv = FAIL;
	}
	else {
		switch (rbuff) {
		case 0x00:
		case 0xf0:
			rv = FAIL;
			break;
		default:
			rv = OK;
		}
	}

	dcb.BaudRate = CBR_115200;
	dcb.ByteSize = 6;
	if (!SetCommState(fd, &dcb)) {
		return FAIL;
	}

	return rv;
}

// Returns OK/FAIL; read-back byte in *rbuff.
static int owWriteByte(HANDLE fd, unsigned char wbuff, unsigned char *rbuff)
{
	unsigned char buf[8];
	DWORD wbytes, rbytes, remaining, i;
	unsigned char rb;

	PurgeComm(fd, PURGE_RXCLEAR | PURGE_TXCLEAR);

	for (i = 0; i < 8; i++) {
		buf[i] = (wbuff & (1 << (i & 0x7))) ? 0xff : 0x00;
	}
	if (!WriteFile(fd, &buf, 8, &wbytes, NULL) || wbytes != 8) {
		return FAIL;
	}

	rb = 0;
	remaining = 8;
	while (remaining > 0) {
		// Timeout: 0 bytes, give up.
		if (!ReadFile(fd, &buf, remaining, &rbytes, NULL) || rbytes == 0) {
			return FAIL;
		}
		for (i = 0; i < rbytes; i++) {
			rb >>= 1;
			rb |= (buf[i] & 0x01) ? 0x80 : 0x00;
			remaining--;
		}
	}
	*rbuff = rb;
	return OK;
}

static int owRead(HANDLE fd, unsigned char *rbuff)
{
	return owWriteByte(fd, 0xff, rbuff);
}

static int owWrite(HANDLE fd, unsigned char wbuff)
{
	unsigned char rbuff;

	if (owWriteByte(fd, wbuff, &rbuff) == FAIL || rbuff != wbuff) {
		return FAIL;
	}
	return OK;
}

int usbtemp::open(LPCWSTR serial_port)
{
	DCB dcb = { 0 };
	COMMTIMEOUTS timeouts = { 0 };

	close();

	fd = CreateFile(serial_port, GENERIC_READ | GENERIC_WRITE, 0, 0, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, 0);
	if (fd == INVALID_HANDLE_VALUE) {
		return FAIL;
	}

	SecureZeroMemory(&dcb, sizeof(DCB));
	dcb.DCBlength = sizeof(DCB);

	if (!GetCommState(fd, &dcb)) {
		close();
		return FAIL;
	}

	dcb.BaudRate = CBR_115200;
	dcb.ByteSize = 6;
	dcb.StopBits = ONESTOPBIT;
	dcb.Parity = NOPARITY;

	if (!SetCommState(fd, &dcb)) {
		close();
		return FAIL;
	}

	timeouts.ReadIntervalTimeout = 50;
	timeouts.ReadTotalTimeoutConstant = 50;
	timeouts.ReadTotalTimeoutMultiplier = 10;
	timeouts.WriteTotalTimeoutConstant = 50;
	timeouts.WriteTotalTimeoutMultiplier = 10;

	if (!SetCommTimeouts(fd, &timeouts)) {
		close();
		return FAIL;
	}

	return OK;
}

void usbtemp::close()
{
	// Safe if not open or already closed.
	if (fd != INVALID_HANDLE_VALUE) {
		CloseHandle(fd);
		fd = INVALID_HANDLE_VALUE;
	}
}

int usbtemp::rom(unsigned char *rom)
{
	unsigned char i, crc;

	if (owReset(fd) == FAIL) {
		return FAIL;
	}
	if (owWrite(fd, 0x33) == FAIL) {
		return FAIL;
	}

	for (i = 0; i < DS18X20_ROM_SIZE; i++) {
		if (owRead(fd, &rom[i]) == FAIL) {
			return FAIL;
		}
	}

	crc = lsb_crc8(rom, DS18X20_ROM_SIZE - 1, DS18X20_GENERATOR);
	if (rom[DS18X20_ROM_SIZE - 1] != crc) {
		return FAIL;
	}

	return 0;
}

int usbtemp::temperature(float *temperature)
{
	if (measure() == FAIL) {
		return FAIL;
	}

	Sleep(800);

	return acquire(temperature);
}

// Start a conversion (up to 750 ms at 12 bits).
int usbtemp::measure()
{
	if (owReset(fd) == FAIL) {
		return FAIL;
	}
	if (owWrite(fd, 0xcc) == FAIL) {
		return FAIL;
	}
	if (owWrite(fd, 0x44) == FAIL) {
		return FAIL;
	}

	return OK;
}

// Read and validate the DS18B20 scratchpad.
int usbtemp::readScratchpad(unsigned char *sp_sensor)
{
	unsigned char i, crc;

	if (owReset(fd) == FAIL) {
		return FAIL;
	}
	if (owWrite(fd, 0xcc) == FAIL) {
		return FAIL;
	}
	if (owWrite(fd, 0xbe) == FAIL) {
		return FAIL;
	}

	for (i = 0; i < DS18X20_SP_SIZE; i++) {
		if (owRead(fd, &sp_sensor[i]) == FAIL) {
			return FAIL;
		}
	}

	// CRC first; config is only valid if intact.
	crc = lsb_crc8(&sp_sensor[0], DS18X20_SP_SIZE - 1, DS18X20_GENERATOR);
	if (sp_sensor[DS18X20_SP_SIZE - 1] != crc) {
		return FAIL;
	}

	if ((sp_sensor[DS18X20_SP_CONFIG] & DS18X20_CONFIG_MASK) != DS18X20_CONFIG_FIXED) {
		return FAIL;
	}

	return OK;
}

// Last conversion result, degrees Celsius.
int usbtemp::acquire(float *temperature)
{
	int16_t T;
	unsigned char sp_sensor[DS18X20_SP_SIZE];

	if (readScratchpad(sp_sensor) == FAIL) {
		return FAIL;
	}

	// Signed 16-bit, 1/16 degree steps.
	T = (int16_t)((sp_sensor[1] << 8) | sp_sensor[0]);
	*temperature = (float)T / 16;

	return OK;
}

// Current resolution, 9..12 bits.
int usbtemp::getPrecision(int *precision)
{
	unsigned char sp_sensor[DS18X20_SP_SIZE];

	if (readScratchpad(sp_sensor) == FAIL) {
		return FAIL;
	}

	// Resolution is in config bits 6:5.
	*precision = ((sp_sensor[DS18X20_SP_CONFIG] >> 5) & 0x03) + DS18X20_MIN_PRECISION;

	return OK;
}

// Set resolution and save to EEPROM.
int usbtemp::setPrecision(int precision)
{
	unsigned char i, status, cfg_new, sp_sensor[DS18X20_SP_SIZE];

	if (precision < DS18X20_MIN_PRECISION || precision > DS18X20_MAX_PRECISION) {
		return FAIL;
	}

	cfg_new = (unsigned char)(DS18X20_CONFIG_FIXED | ((precision - DS18X20_MIN_PRECISION) << 5));

	// Recall E2: compare against EEPROM, not a possibly unsaved scratchpad.
	if (owReset(fd) == FAIL) {
		return FAIL;
	}
	if (owWrite(fd, 0xcc) == FAIL) {
		return FAIL;
	}
	if (owWrite(fd, 0xb8) == FAIL) {
		return FAIL;
	}
	// Reads 0 until the recall is done.
	for (i = 0; ; i++) {
		if (i == 10) {
			return FAIL;
		}
		if (owRead(fd, &status) == FAIL) {
			return FAIL;
		}
		if (status != 0x00) {
			break;
		}
	}

	if (readScratchpad(sp_sensor) == FAIL) {
		return FAIL;
	}
	// Already set: skip the EEPROM write.
	if (sp_sensor[DS18X20_SP_CONFIG] == cfg_new) {
		return OK;
	}

	// Write Scratchpad: TH, TL unchanged, new config.
	if (owReset(fd) == FAIL) {
		return FAIL;
	}
	if (owWrite(fd, 0xcc) == FAIL) {
		return FAIL;
	}
	if (owWrite(fd, 0x4e) == FAIL) {
		return FAIL;
	}
	if (owWrite(fd, sp_sensor[DS18X20_SP_TH]) == FAIL) {
		return FAIL;
	}
	if (owWrite(fd, sp_sensor[DS18X20_SP_TL]) == FAIL) {
		return FAIL;
	}
	if (owWrite(fd, cfg_new) == FAIL) {
		return FAIL;
	}

	// Copy Scratchpad to EEPROM.
	if (owReset(fd) == FAIL) {
		return FAIL;
	}
	if (owWrite(fd, 0xcc) == FAIL) {
		return FAIL;
	}
	if (owWrite(fd, 0x48) == FAIL) {
		return FAIL;
	}

	// The EEPROM write takes up to 10 ms.
	Sleep(10);

	return OK;
}