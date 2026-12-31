#include "sr_esp32_board_internal.h"
#if SR_ESP32_BOARD_BUILT

// QST's QMI8658 (on the ESP32-S3-Touch-AMOLED-1.8), as its datasheet and Lewis He's SensorLib
// (in Waveshare's examples) drive it: accelerometer and gyroscope together, at one rate, into
// its FIFO in stream mode, which each read empties. Reading the FIFO takes two CTRL9 commands,
// each a write and a wait for STATUSINT's bit 7, then an acknowledgement and a wait for it to
// clear: a few register reads a frame, with no delay between them.

#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include "sr_esp32_board_i2c.h"

// 0x6B with SA0 low, 0x6A with it high: both are tried.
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

// ±8 g (4096 a g, MOTION_PER_G) and ±2048 degrees a second (16 a degree, MOTION_PER_DPS).
#define IMU_ACCEL_RANGE     2
#define IMU_GYRO_RANGE      7
// The FIFO: 16 samples (which take about 4 ms to read at 400 kHz), in stream mode, which drops
// the oldest when it is full: a frame longer than 16 samples loses some.
#define IMU_FIFO_CTRL       ((0 << 2) | 2)
#define IMU_FIFO_SAMPLES    16
// A sample: the accelerometer's x, y and z, then the gyroscope's, 16 bits each, low byte first.
#define IMU_SAMPLE_BYTES    12
// The most register reads a CTRL9 command waits for: about 40 ms.
#define IMU_COMMAND_POLLS   200

static i2c_master_dev_handle_t imu_device;
// How long the samples after the sensors start are dropped, as they settle (the gyroscope
// takes up to 60 ms to turn on), when they started and when the FIFO was last emptied.
#define IMU_SETTLE_MS       100
static int64_t imu_started_us;
static int64_t imu_emptied_us;

static bool qmi8658_write(uint8_t reg, uint8_t value)
{
    return sr_esp32_board_i2c_write(imu_device, reg, value);
}

static bool qmi8658_read_bytes(uint8_t reg, uint8_t* data, uint32_t length)
{
    return sr_esp32_board_i2c_read(imu_device, reg, data, length);
}

// Waits for STATUSINT's bit 7 to be done (or not): false if it never is.
static bool qmi8658_wait_command(bool done)
{
    for (uint32_t i = 0; i < IMU_COMMAND_POLLS; ++i)
    {
        uint8_t status;
        if (!qmi8658_read_bytes(IMU_REG_STATUS_INT, &status, 1)) { return false; }
        if (((status & 0x80) != 0) == done) { return true; }
    }
    return false;
}

static bool qmi8658_command(uint8_t command)
{
    return qmi8658_write(IMU_REG_CTRL9, command) && qmi8658_wait_command(true) && qmi8658_write(IMU_REG_CTRL9, IMU_CMD_ACK) && qmi8658_wait_command(false);
}

// Resets the sensor at imu_device and checks it is a QMI8658: false if it doesn't answer.
// It is reset first, as an ESP32 reset leaves it as it was, which can be in the FIFO's read
// mode (a reset between a read's command and its leaving it), where registers don't read.
static bool qmi8658_reset(void)
{
    if (!qmi8658_write(IMU_REG_RESET, IMU_RESET)) { return false; }
    // Up to 15 ms.
    for (uint32_t i = 0; i < 10; ++i)
    {
        vTaskDelay(pdMS_TO_TICKS(5));
        uint8_t done;
        if (qmi8658_read_bytes(IMU_REG_RESET_DONE, &done, 1) && done == IMU_RESET_DONE)
        {
            uint8_t who;
            return qmi8658_read_bytes(IMU_REG_WHO_AM_I, &who, 1) && who == IMU_WHO_AM_I;
        }
    }
    return false;
}

static bool qmi8658_start(const board_wiring_t* wiring, uint32_t rate, uint32_t* actual_rate)
{
    // At whichever address answers: SA0 is wired one way or the other.
    if (!sr_esp32_board_i2c_add(wiring->i2c_sda, wiring->i2c_scl, IMU_ADDRESS, IMU_I2C_HZ, &imu_device)
        && !sr_esp32_board_i2c_add(wiring->i2c_sda, wiring->i2c_scl, IMU_ADDRESS_OTHER, IMU_I2C_HZ, &imu_device))
    {
        return false;
    }
    if (!qmi8658_reset()) { return false; }

    // With both sensors on, they sample at the gyroscope's rate: 7174.4 / 2^code a second,
    // from 896.8 (code 3) to 28.0 (code 8). The nearest to rate, halving while it's closer.
    uint32_t code = 3;
    uint32_t hz = 897;
    while (code < 8 && rate * 4 < hz * 3)
    {
        ++code;
        hz = (7174u >> code) + 1;
    }
    *actual_rate = hz;

    uint8_t ctrl1;
    const bool started = qmi8658_read_bytes(IMU_REG_CTRL1, &ctrl1, 1)
        && qmi8658_write(IMU_REG_CTRL1, (uint8_t)(ctrl1 | 0x40))
        && qmi8658_write(IMU_REG_CTRL2, (uint8_t)((IMU_ACCEL_RANGE << 4) | code))
        && qmi8658_write(IMU_REG_CTRL3, (uint8_t)((IMU_GYRO_RANGE << 4) | code))
        // Both low-pass filters at 13.37% of the rate (mode 3), against aliasing.
        && qmi8658_write(IMU_REG_CTRL5, 0x77)
        && qmi8658_command(IMU_CMD_RESET_FIFO)
        && qmi8658_write(IMU_REG_FIFO_CTRL, IMU_FIFO_CTRL)
        && qmi8658_write(IMU_REG_CTRL7, 0x03);
    imu_started_us = esp_timer_get_time();
    imu_emptied_us = imu_started_us;
    return started;
}

static int32_t qmi8658_read(int32_t acceleration[3], int32_t rotation_rate[3])
{
    uint8_t status;
    if (!qmi8658_read_bytes(IMU_REG_FIFO_STATUS, &status, 1)) { return -1; }
    if ((status & 0x10) == 0) { return 0; }
    uint8_t count[2];
    if (!qmi8658_read_bytes(IMU_REG_FIFO_COUNT, count, 2)) { return -1; }
    uint32_t samples = (((uint32_t)(count[1] & 0x03) << 8) | count[0]) * 2 / IMU_SAMPLE_BYTES;
    if (samples > IMU_FIFO_SAMPLES) { samples = IMU_FIFO_SAMPLES; }
    if (samples == 0) { return 0; }
    if (!qmi8658_command(IMU_CMD_READ_FIFO)) { return -1; }

    int32_t sum_acceleration[3] = { 0, 0, 0 };
    int32_t sum_rotation_rate[3] = { 0, 0, 0 };
    uint8_t data[IMU_FIFO_SAMPLES * IMU_SAMPLE_BYTES];
    const bool read = qmi8658_read_bytes(IMU_REG_FIFO_DATA, data, samples * IMU_SAMPLE_BYTES);
    for (uint32_t i = 0; i < samples && read; ++i)
    {
        const uint8_t* sample = &data[i * IMU_SAMPLE_BYTES];
        for (uint32_t axis = 0; axis < 3; ++axis)
        {
            sum_acceleration[axis] += (int16_t)((uint16_t)sample[axis * 2] | ((uint16_t)sample[axis * 2 + 1] << 8));
            sum_rotation_rate[axis] += (int16_t)((uint16_t)sample[6 + axis * 2] | ((uint16_t)sample[6 + axis * 2 + 1] << 8));
        }
    }
    // Out of read mode, so that new samples go into the FIFO again.
    if (!qmi8658_write(IMU_REG_FIFO_CTRL, IMU_FIFO_CTRL) || !read) { return -1; }
    // The samples are from since the FIFO was last emptied, however late this read is.
    const int64_t since_us = imu_emptied_us;
    imu_emptied_us = esp_timer_get_time();
    if (since_us - imu_started_us < IMU_SETTLE_MS * 1000) { return 0; }
    for (uint32_t axis = 0; axis < 3; ++axis)
    {
        acceleration[axis] += sum_acceleration[axis];
        rotation_rate[axis] += sum_rotation_rate[axis];
    }
    return (int32_t)samples;
}

const motion_driver_t sr_esp32_motion_qmi8658 =
{
    .start = &qmi8658_start,
    .read = &qmi8658_read,
};

#endif
