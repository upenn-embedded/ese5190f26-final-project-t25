#ifndef GAITSENSE_LSM6DSO_H
#define GAITSENSE_LSM6DSO_H

#include <stdint.h>
#include "twi0.h"

/* 寄存器地址。 */
#define LSM6DSO_WHO_AM_I                0x0F
#define LSM6DSO_CTRL1_XL                0x10
#define LSM6DSO_CTRL2_G                 0x11
#define LSM6DSO_CTRL3_C                 0x12
#define LSM6DSO_CTRL9_XL                0x18
#define LSM6DSO_STATUS_REG              0x1E
#define LSM6DSO_OUTX_L_G                0x22 /* 连读12字节：GXYZ、AXYZ，低字节在前。 */

/* 寄存器位与字段。 */
#define LSM6DSO_WHO_AM_I_VALUE          0x6C
#define LSM6DSO_CTRL1_XL_ODR_104HZ      0x40
#define LSM6DSO_CTRL1_XL_FS_4G          0x08
#define LSM6DSO_CTRL2_G_ODR_104HZ       0x40
#define LSM6DSO_CTRL2_G_FS_500DPS       0x04
#define LSM6DSO_CTRL3_C_BDU             0x40
#define LSM6DSO_CTRL3_C_IF_INC          0x04
#define LSM6DSO_CTRL3_C_SW_RESET        0x01
#define LSM6DSO_CTRL9_XL_I3C_DISABLE    0x02

/* 配置值：软件复位后写入并回读；另在 CTRL9_XL 置 I3C_disable，其余保持复位默认值。 */
#define LSM6DSO_CTRL3_C_VALUE           (LSM6DSO_CTRL3_C_BDU | LSM6DSO_CTRL3_C_IF_INC)          /* 0x44 */
#define LSM6DSO_CTRL1_XL_VALUE          (LSM6DSO_CTRL1_XL_ODR_104HZ | LSM6DSO_CTRL1_XL_FS_4G)   /* 0x48 */
#define LSM6DSO_CTRL2_G_VALUE           (LSM6DSO_CTRL2_G_ODR_104HZ | LSM6DSO_CTRL2_G_FS_500DPS) /* 0x44 */

imu_error_t imu_configure(void);
imu_error_t imu_read_status(uint8_t *status);
imu_error_t imu_read_raw_axes(uint8_t raw[12]);

#endif
