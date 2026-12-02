#ifndef GAITSENSE_LSM6DSO_H
#define GAITSENSE_LSM6DSO_H

#include <stdint.h>
#include <stdbool.h>
#include "twi.h"

#define LSM6DSO_FIFO_CTRL3              0x09
#define LSM6DSO_FIFO_CTRL4              0x0A
#define LSM6DSO_WHO_AM_I                0x0F
#define LSM6DSO_CTRL1_XL                0x10
#define LSM6DSO_CTRL2_G                 0x11
#define LSM6DSO_CTRL3_C                 0x12
#define LSM6DSO_CTRL9_XL                0x18
#define LSM6DSO_FIFO_STATUS1            0x3A 
#define LSM6DSO_FIFO_DATA_OUT_TAG       0x78 

#define LSM6DSO_WHO_AM_I_VALUE          0x6C
#define LSM6DSO_CTRL1_XL_ODR_104HZ      0x40
#define LSM6DSO_CTRL1_XL_FS_8G          0x0C
#define LSM6DSO_CTRL2_G_ODR_104HZ       0x40
#define LSM6DSO_CTRL2_G_FS_1000DPS      0x08
#define LSM6DSO_CTRL3_C_BDU             0x40
#define LSM6DSO_CTRL3_C_IF_INC          0x04
#define LSM6DSO_CTRL3_C_SW_RESET        0x01
#define LSM6DSO_CTRL9_XL_I3C_DISABLE    0x02
#define LSM6DSO_FIFO_CTRL3_BDR_GY_104HZ 0x40 /* BDR_GY[7:4] = 0100 */
#define LSM6DSO_FIFO_CTRL3_BDR_XL_104HZ 0x04 /* BDR_XL[3:0] = 0100 */
#define LSM6DSO_FIFO_MODE_BYPASS        0x00 /* FIFO_MODE[2:0]*/
#define LSM6DSO_FIFO_MODE_STREAM        0x06 /* FIFO_MODE[2:0]*/
#define LSM6DSO_FIFO_STATUS2_DIFF_HI    0x03 /* DIFF_FIFO[9:8] */
#define LSM6DSO_FIFO_STATUS2_OVR_LATCH  0x08 /* FIFO_OVR_LATCHED */
#define LSM6DSO_FIFO_STATUS2_OVR_IA     0x40 /* FIFO_OVR_IA */
#define LSM6DSO_FIFO_TAG_GYRO           0x01 /* TAG_SENSOR*/
#define LSM6DSO_FIFO_TAG_ACCEL          0x02 /* TAG_SENSOR*/
#define LSM6DSO_FIFO_WORD_BYTES         7U
#define LSM6DSO_FIFO_BURST_WORDS        4U /* Limit each I2C transaction at 100 kHz. */

#define LSM6DSO_CTRL3_C_VALUE           (LSM6DSO_CTRL3_C_BDU | LSM6DSO_CTRL3_C_IF_INC)          /* 0x44 */
#define LSM6DSO_CTRL1_XL_VALUE          (LSM6DSO_CTRL1_XL_ODR_104HZ | LSM6DSO_CTRL1_XL_FS_8G)   /* 0x4C */
#define LSM6DSO_CTRL2_G_VALUE           (LSM6DSO_CTRL2_G_ODR_104HZ | LSM6DSO_CTRL2_G_FS_1000DPS) /* 0x48 */
#define LSM6DSO_FIFO_CTRL3_VALUE        (LSM6DSO_FIFO_CTRL3_BDR_GY_104HZ | LSM6DSO_FIFO_CTRL3_BDR_XL_104HZ) /* 0x44 */

imu_error_t imu_configure(uint8_t *address);
imu_error_t imu_fifo_reset(uint8_t address);
imu_error_t imu_read_fifo_status(uint8_t address, uint16_t *words, bool *overrun);
imu_error_t imu_read_fifo_words(uint8_t address, uint8_t *data, uint8_t words);

#endif
