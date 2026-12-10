/*
   This program is free software: you can redistribute it and/or modify
   it under the terms of the GNU General Public License as published by
   the Free Software Foundation, either version 3 of the License, or
   (at your option) any later version.

   This program is distributed in the hope that it will be useful,
   but WITHOUT ANY WARRANTY; without even the implied warranty of
   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
   GNU General Public License for more details.

   You should have received a copy of the GNU General Public License
   along with this program.  If not, see <http://www.gnu.org/licenses/>.
 */

/*
  driver for the GDY112X barometer. The register map and init/reset
  sequence are ported from Betaflight's barometer_gdy112x.c driver
  (drivers/barometer/barometer_gdy112x.c), which has been validated
  against real GDY112X hardware.
 */
#include "AP_Baro_GDY112X.h"

#if AP_BARO_GDY112X_ENABLED

#include <AP_Math/AP_Math.h>

extern const AP_HAL::HAL &hal;

#define GDY112X_PID                 0xA0

#define GDY112X_REG_CHIP_ID         0x00
#define GDY112X_REG_STATUS          0x03
#define GDY112X_REG_PRESS_XLSB      0x04
#define GDY112X_REG_TEMP_XLSB       0x07
#define GDY112X_REG_FIFO_CONFIG_0   0x17
#define GDY112X_REG_FIFO_CONFIG_1   0x18
#define GDY112X_REG_INT_CTRL        0x19
#define GDY112X_REG_PWR_CTRL        0x1B
#define GDY112X_REG_OSR             0x1C
#define GDY112X_REG_ODR             0x1D
#define GDY112X_REG_FILTER          0x1F
#define GDY112X_REG_RESET           0x7E

// STATUS register bits
#define GDY112X_DRDY_PRESS_MASK     0x20
#define GDY112X_DRDY_TEMP_MASK      0x40

// PWR_CTRL: press_en | temp_en in low bits, mode in bits 4-5
#define GDY112X_PWR_PRESS_TEMP_EN   0x03
#define GDY112X_NORMAL_MODE         (3U << 4)

// OSR register is temp_osr<<4 | press_osr
#define GDY112X_OSR_x2              1
#define GDY112X_OSR_x4              2

// ODR value for 25ms/40Hz sampling
#define GDY112X_ODR_25ms            0x0E

// IIR filter coefficient 3, applied to both pressure and temperature
#define GDY112X_FILTER_COE_3        2

#define GDY112X_DETECT_RETRIES      5

AP_Baro_GDY112X::AP_Baro_GDY112X(AP_Baro &baro, AP_HAL::OwnPtr<AP_HAL::Device> dev)
    : AP_Baro_Backend(baro)
    , _dev(std::move(dev))
{
}

AP_Baro_Backend *AP_Baro_GDY112X::probe(AP_Baro &baro, AP_HAL::OwnPtr<AP_HAL::Device> dev)
{
    AP_Baro_GDY112X *sensor = NEW_NOTHROW AP_Baro_GDY112X(baro, std::move(dev));
    if (!sensor || !sensor->init()) {
        delete sensor;
        return nullptr;
    }
    return sensor;
}

bool AP_Baro_GDY112X::init()
{
    if (!_dev) {
        return false;
    }

    WITH_SEMAPHORE(_dev->get_semaphore());

    _dev->set_speed(AP_HAL::Device::SPEED_HIGH);

    // setup to allow reads on SPI
    if (_dev->bus_type() == AP_HAL::Device::BUS_TYPE_SPI) {
        _dev->set_read_flag(0x80);
    }

    // chip ID check with retries, matching Betaflight's deviceDetect()
    uint8_t whoami = 0;
    bool found = false;
    for (uint8_t retry=0; retry<GDY112X_DETECT_RETRIES; retry++) {
        hal.scheduler->delay(100);
        if (_dev->read_registers(GDY112X_REG_CHIP_ID, &whoami, 1) && whoami == GDY112X_PID) {
            found = true;
            break;
        }
    }
    if (!found) {
        return false;
    }

    _dev->set_device_type(DEVTYPE_BARO_GDY112X);

    // trigger a chip reset and wait for it to complete
    _dev->write_register(GDY112X_REG_RESET, 0xB6);
    hal.scheduler->delay(100);

    _dev->setup_checked_registers(7);

    // disable FIFO and the data-ready interrupt, we poll instead
    _dev->write_register(GDY112X_REG_FIFO_CONFIG_0, 0x00, true);
    _dev->write_register(GDY112X_REG_FIFO_CONFIG_1, 0x00, true);
    _dev->write_register(GDY112X_REG_INT_CTRL, 0x00, true);

    // oversampling: pressure x4, temperature x2
    _dev->write_register(GDY112X_REG_OSR, (GDY112X_OSR_x2<<4) | GDY112X_OSR_x4, true);

    // output data rate 25ms (40Hz)
    _dev->write_register(GDY112X_REG_ODR, GDY112X_ODR_25ms, true);

    // IIR filter coefficient 3 for both pressure and temperature
    _dev->write_register(GDY112X_REG_FILTER, (GDY112X_FILTER_COE_3<<4) | GDY112X_FILTER_COE_3, true);

    // enable pressure+temperature measurement, then switch to normal mode
    _dev->write_register(GDY112X_REG_PWR_CTRL, GDY112X_PWR_PRESS_TEMP_EN, true);
    _dev->write_register(GDY112X_REG_PWR_CTRL, GDY112X_PWR_PRESS_TEMP_EN | GDY112X_NORMAL_MODE, true);

    // wait for the sensor to enter normal mode and produce its first sample
    hal.scheduler->delay(40);

    uint8_t status;
    if (!_dev->read_registers(GDY112X_REG_STATUS, &status, 1) ||
        (status & (GDY112X_DRDY_TEMP_MASK | GDY112X_DRDY_PRESS_MASK)) == 0) {
        return false;
    }

    instance = _frontend.register_sensor();

    set_bus_id(instance, _dev->get_bus_id());

    // request 50Hz update, matching the other Bosch-family drivers
    _dev->register_periodic_callback(200 * AP_USEC_PER_MSEC, FUNCTOR_BIND_MEMBER(&AP_Baro_GDY112X::timer, void));

    return true;
}
#include "GCS_MAVLink/GCS.h"
// accumulate a new sensor reading
void AP_Baro_GDY112X::timer(void)
{
    uint8_t buf[6];
    uint8_t buf2[6];

    // read twice and require a match; corruption on this style of
    // register interface has been seen on similar Bosch-family sensors
    if (!_dev->read_registers(GDY112X_REG_PRESS_XLSB, buf, sizeof(buf))) {
        return;
    }
    if (!_dev->read_registers(GDY112X_REG_PRESS_XLSB, buf2, sizeof(buf2))) {
        return;
    }
    if (memcmp(buf, buf2, ARRAY_SIZE(buf)) != 0) {
        // we didn't get the same data twice, reject
        return;
    }

    WITH_SEMAPHORE(_sem);

    // buf: PRESS_XLSB, PRESS_LSB, PRESS_MSB, TEMP_XLSB, TEMP_LSB, TEMP_MSB
    const int32_t press_raw = (int32_t)(((uint32_t)buf[2] << 24) | ((uint32_t)buf[1] << 16) | ((uint32_t)buf[0] << 8)) >> 8;
    const int32_t temp_raw  = (int32_t)(((uint32_t)buf[5] << 24) | ((uint32_t)buf[4] << 16) | ((uint32_t)buf[3] << 8)) >> 8;

    // fixed-scale, pre-compensated output (no NVM/OTP calibration
    // polynomial needed): same LSB/Pa and LSB/degC scaling as BMP581
    temperature = (float)temp_raw * (1.0f / 65536.0f);
    pressure_sum += (float)press_raw * (1.0f / 64.0f);
    pressure_count++;

    _dev->check_next_register();


    // static uint32_t ok_count, fail_count;
    // uint8_t buf[6];
    // if (_dev->read_registers(GDY112X_REG_PRESS_XLSB, buf, sizeof(buf))) {
    //     ok_count++;
    // } else {
    //     fail_count++;
    // }
    // GCS_SEND_TEXT(MAV_SEVERITY_INFO, "GDY ok=%lu fail=%lu",
    //               (unsigned long)ok_count, (unsigned long)fail_count);


    // uint8_t buf[6];
    // if (!_dev->read_registers(GDY112X_REG_PRESS_XLSB, buf, sizeof(buf))) {
    //     return;
    // }
}

// transfer data to the frontend
void AP_Baro_GDY112X::update(void)
{
    WITH_SEMAPHORE(_sem);

    if (pressure_count == 0) {
        return;
    }

    _copy_to_frontend(instance,
                      pressure_sum/pressure_count,
                      temperature);

    pressure_sum = 0;
    pressure_count = 0;
}

#endif  // AP_BARO_GDY112X_ENABLED
