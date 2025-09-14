/*
 *  main.c
 *
 *  Created on: 2024年5月20日
 *      Author: Administrator
 */

#include "operation.h"

#define VL53L0X                                 0x29  // VL53L0X从机地址
#define VL53L0X_MODEL_ID                        0xc0  // 设备ID
#define VL53L0X_REVISION_ID                     0xc2  // 版本ID
#define VL53L0X_PRE_RANGE_CONFIG_VCSEL_PERIOD   0x50  // ?
#define VL53L0X_FINAL_RANGE_CONFIG_VCSEL_PERIOD 0x70  // ?
#define VL53L0X_SYSRANGE_START                  0x00  // 设备启动
#define VL53L0X_RESULT_INTERRUPT_STATUS         0x13  //
#define VL53L0X_RESULT_RANGE_STATUS             0x14  // 状态status 最低位1为ready 0为not ready  (... & 0x78) >> 3

// ?
#define ambientCount_high                       0x1A
#define ambientCount_low                        0x1B
#define signalCount_high                        0x1C
#define signalCount_low                         0x1D
#define distance_high                           0x1E
#define distance_low                            0x1F

u32 splitLH(u32 low, u32 high) {
    return high * 8 + low;
}


int main()
{
	int cnt = 0;
	u32 val = 0;
	u32 high, low;

	while(1) {
		writeI2C(VL53L0X, VL53L0X_SYSRANGE_START, 0x01);  // 启动
		val = readI2C(VL53L0X, VL53L0X_SYSRANGE_START);
		printf("%u\n", val);

		while(cnt < 100) {  // 1 second waiting time max
			val = readI2C(VL53L0X, VL53L0X_RESULT_RANGE_STATUS);
			printf("%u\n", val);
			if(val & 0x01) break;
			cnt++;
		}
		cnt = 0;
		if (val & 0x01) printf("ready\n");
		else printf("not ready\n");
		high = readI2C(VL53L0X, distance_high);
		low  = readI2C(VL53L0X, distance_low);
		val  = splitLH(low, high);
		printf("%u\n", val);  // mm
		sleep(1);
	}
	return 0;
}



