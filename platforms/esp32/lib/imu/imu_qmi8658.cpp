#if defined(IMU_QMI8658)

// QST's QMI8658 (on the ESP32-S3-Touch-AMOLED-1.8), as its datasheet and Lewis He's SensorLib
// (in Waveshare's examples) drive it: accelerometer and gyroscope together, at one rate, into
// its FIFO in stream mode, which imu_read empties. Reading the FIFO takes two CTRL9 commands,
// each a write and a wait for STATUSINT's bit 7, then an acknowledgement and a wait for it to
// clear: a few register reads a frame, with no delay between them.

#include <Arduino.h>
#include <Wire.h>
#include "imu.h"

// 0x6B with SA0 low, 0x6A with it high: imu_init tries both.
#define IMU_ADDRESS         0x6B
#define IMU_ADDRESS_OTHER   0x6A
#define IMU_I2C_HZ          400000

#define IMU_REG_WHO_AM_I    0x00
#define IMU_WHO_AM_I        0x05
#define IMU_REG_CTRL1       0x02    // bit 6: register addresses increment as they're read
#define IMU_REG_CTRL2       0x03    // accelerometer: range in bits 6:4, rate in 3:0
#define IMU_REG_CTRL3       0x04    // gyroscope: the same
#define IMU_REG_CTRL5       0x06    // low-pass filters: bit 0 enables the accelerometer's, 2:1 its mode; 4 and 6:5 the gyroscope's
#define IMU_REG_CTRL7       0x08    // bit 0 enables the accelerometer, 1 the gyroscope
#define IMU_REG_CTRL9       0x0A    // commands
#define IMU_REG_FIFO_CTRL   0x14    // bit 7 read mode, bits 3:2 size, 1:0 mode
#define IMU_REG_FIFO_COUNT  0x15    // 2 bytes: how many 16-bit words it holds (10 bits)
#define IMU_REG_FIFO_STATUS 0x16    // bit 4: not empty
#define IMU_REG_FIFO_DATA   0x17
#define IMU_REG_STATUS_INT  0x2D    // bit 7: a CTRL9 command is done
#define IMU_REG_RESET       0x60
#define IMU_REG_RESET_DONE  0x4D
#define IMU_RESET           0xB0
#define IMU_RESET_DONE      0x80

#define IMU_CMD_ACK         0x00
#define IMU_CMD_RESET_FIFO  0x04
#define IMU_CMD_READ_FIFO   0x05

// ±8 g (4096 a g, IMU_PER_G) and ±2048 degrees a second (16 a degree, IMU_PER_DPS).
#define IMU_ACCEL_RANGE     2
#define IMU_GYRO_RANGE      7
// The FIFO: 16 samples (which take about 4 ms to read at 400 kHz), in stream mode, which drops
// the oldest when it is full: a frame longer than 16 samples loses some.
#define IMU_FIFO_CTRL       ((0 << 2) | 2)
#define IMU_FIFO_SAMPLES    16
// A sample: the accelerometer's x, y and z, then the gyroscope's, 16 bits each, low byte first.
#define IMU_SAMPLE_BYTES    12
// How many samples a read takes: the Wire library's buffer holds 128 bytes.
#define IMU_READ_SAMPLES    10
// The most register reads a CTRL9 command waits for: about 40 ms.
#define IMU_COMMAND_POLLS   200

static uint8_t imu_address = IMU_ADDRESS;
// How long the samples after the sensors start are dropped, as they settle (the gyroscope
// takes up to 60 ms to turn on), and when they started.
#define IMU_SETTLE_MS       100
static uint32_t imu_started_ms = 0;

static bool imu_write(uint8_t reg, uint8_t value)
{
    Wire.beginTransmission(imu_address);
    Wire.write(reg);
    Wire.write(value);
    return Wire.endTransmission() == 0;
}

static bool imu_read_bytes(uint8_t reg, uint8_t* data, uint32_t length)
{
    Wire.beginTransmission(imu_address);
    Wire.write(reg);
    if (Wire.endTransmission(false) != 0) { return false; }
    if (Wire.requestFrom(imu_address, (uint8_t)length) != length) { return false; }
    for (uint32_t i = 0; i < length; ++i)
    {
        data[i] = (uint8_t)Wire.read();
    }
    return true;
}

// Waits for STATUSINT's bit 7 to be done (or not): false if it never is.
static bool imu_wait_command(bool done)
{
    for (uint32_t i = 0; i < IMU_COMMAND_POLLS; ++i)
    {
        uint8_t status;
        if (!imu_read_bytes(IMU_REG_STATUS_INT, &status, 1)) { return false; }
        if (((status & 0x80) != 0) == done) { return true; }
    }
    return false;
}

static bool imu_command(uint8_t command)
{
    return imu_write(IMU_REG_CTRL9, command) && imu_wait_command(true) && imu_write(IMU_REG_CTRL9, IMU_CMD_ACK) && imu_wait_command(false);
}

// Resets the sensor at imu_address and checks it is a QMI8658: false if it doesn't answer.
// It is reset first, as an ESP32 reset leaves it as it was, which can be in the FIFO's read
// mode (a reset between imu_read's command and its leaving it), where registers don't read.
static bool imu_reset(void)
{
    if (!imu_write(IMU_REG_RESET, IMU_RESET)) { return false; }
    // Up to 15 ms.
    for (uint32_t i = 0; i < 10; ++i)
    {
        delay(5);
        uint8_t done;
        if (imu_read_bytes(IMU_REG_RESET_DONE, &done, 1) && done == IMU_RESET_DONE)
        {
            uint8_t who;
            return imu_read_bytes(IMU_REG_WHO_AM_I, &who, 1) && who == IMU_WHO_AM_I;
        }
    }
    return false;
}

bool imu_init(int32_t sda, int32_t scl, uint32_t rate_hz, uint32_t* actual_hz)
{
    Wire.begin((int)sda, (int)scl, IMU_I2C_HZ);
    imu_address = IMU_ADDRESS;
    if (!imu_reset())
    {
        imu_address = IMU_ADDRESS_OTHER;
        if (!imu_reset()) { return false; }
    }

    // With both sensors on, they sample at the gyroscope's rate: 7174.4 / 2^code a second,
    // from 896.8 (code 3) to 28.0 (code 8). The nearest to rate_hz, halving while it's closer.
    uint32_t code = 3;
    uint32_t hz = 897;
    while (code < 8 && rate_hz * 4 < hz * 3)
    {
        ++code;
        hz = (7174u >> code) + 1;
    }
    *actual_hz = hz;

    uint8_t ctrl1;
    const bool started = imu_read_bytes(IMU_REG_CTRL1, &ctrl1, 1)
        && imu_write(IMU_REG_CTRL1, (uint8_t)(ctrl1 | 0x40))
        && imu_write(IMU_REG_CTRL2, (uint8_t)((IMU_ACCEL_RANGE << 4) | code))
        && imu_write(IMU_REG_CTRL3, (uint8_t)((IMU_GYRO_RANGE << 4) | code))
        // Both low-pass filters at 13.37% of the rate (mode 3), against aliasing.
        && imu_write(IMU_REG_CTRL5, 0x77)
        && imu_command(IMU_CMD_RESET_FIFO)
        && imu_write(IMU_REG_FIFO_CTRL, IMU_FIFO_CTRL)
        && imu_write(IMU_REG_CTRL7, 0x03);
    imu_started_ms = millis();
    return started;
}

int32_t imu_read(int32_t acceleration[3], int32_t rotation_rate[3])
{
    uint8_t status;
    if (!imu_read_bytes(IMU_REG_FIFO_STATUS, &status, 1)) { return -1; }
    if ((status & 0x10) == 0) { return 0; }
    uint8_t count[2];
    if (!imu_read_bytes(IMU_REG_FIFO_COUNT, count, 2)) { return -1; }
    uint32_t samples = (((uint32_t)(count[1] & 0x03) << 8) | count[0]) * 2 / IMU_SAMPLE_BYTES;
    if (samples > IMU_FIFO_SAMPLES) { samples = IMU_FIFO_SAMPLES; }
    if (samples == 0) { return 0; }
    if (!imu_command(IMU_CMD_READ_FIFO)) { return -1; }

    int32_t sum_acceleration[3] = { 0, 0, 0 };
    int32_t sum_rotation_rate[3] = { 0, 0, 0 };
    bool read = true;
    for (uint32_t first = 0; first < samples && read; first += IMU_READ_SAMPLES)
    {
        const uint32_t n = samples - first < IMU_READ_SAMPLES ? samples - first : IMU_READ_SAMPLES;
        uint8_t data[IMU_READ_SAMPLES * IMU_SAMPLE_BYTES];
        read = imu_read_bytes(IMU_REG_FIFO_DATA, data, n * IMU_SAMPLE_BYTES);
        for (uint32_t i = 0; i < n && read; ++i)
        {
            const uint8_t* sample = &data[i * IMU_SAMPLE_BYTES];
            for (uint32_t axis = 0; axis < 3; ++axis)
            {
                sum_acceleration[axis] += (int16_t)((uint16_t)sample[axis * 2] | ((uint16_t)sample[axis * 2 + 1] << 8));
                sum_rotation_rate[axis] += (int16_t)((uint16_t)sample[6 + axis * 2] | ((uint16_t)sample[6 + axis * 2 + 1] << 8));
            }
        }
    }
    // Out of read mode, so that new samples go into the FIFO again.
    if (!imu_write(IMU_REG_FIFO_CTRL, IMU_FIFO_CTRL) || !read) { return -1; }
    if (millis() - imu_started_ms < IMU_SETTLE_MS) { return 0; }
    for (uint32_t axis = 0; axis < 3; ++axis)
    {
        acceleration[axis] += sum_acceleration[axis];
        rotation_rate[axis] += sum_rotation_rate[axis];
    }
    return (int32_t)samples;
}

#endif
