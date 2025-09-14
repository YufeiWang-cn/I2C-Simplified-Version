/*
 * operation.h
 *
 *  Created on: 2024年5月31日
 *      Author: Administrator
 */

#ifndef OPERATION_H_
#define OPERATION_H_

#include <stdio.h>
#include <xparameters.h>
#include <i2c_wyf.h>
#include <xil_io.h>
#include <sleep.h>

#define BASEADDR  XPAR_I2C_WYF_0_S00_AXI_BASEADDR
#define SLV_REG0  I2C_WYF_S00_AXI_SLV_REG0_OFFSET   // en
#define SLV_REG1  I2C_WYF_S00_AXI_SLV_REG1_OFFSET   // wr_rd
#define SLV_REG2  I2C_WYF_S00_AXI_SLV_REG2_OFFSET   // slave_addr
#define SLV_REG3  I2C_WYF_S00_AXI_SLV_REG3_OFFSET   // reg_addr
#define SLV_REG4  I2C_WYF_S00_AXI_SLV_REG4_OFFSET   // data_wr
#define SLV_REG10 I2C_WYF_S00_AXI_SLV_REG10_OFFSET  // data_rd


// 写
void writeI2C(long long slaveAddr, long long regAddr, long long data_wr)
{
	I2C_WYF_mWriteReg(BASEADDR, SLV_REG0, 0x00000000);  // 使能无效

	I2C_WYF_mWriteReg(BASEADDR, SLV_REG1, 0x00000000);  // 写
	I2C_WYF_mWriteReg(BASEADDR, SLV_REG2, slaveAddr);   // 从机地址
	I2C_WYF_mWriteReg(BASEADDR, SLV_REG3, regAddr);     // 寄存器地址
	I2C_WYF_mWriteReg(BASEADDR, SLV_REG4, data_wr);     // 写入数据
	usleep(5000);  // 5ms

	I2C_WYF_mWriteReg(BASEADDR, SLV_REG0, 0x00000001);  // 使能有效
	usleep(5000);
}

// 读
u32 readI2C(long long slaveAddr, long long regAddr)
{
	I2C_WYF_mWriteReg(BASEADDR, SLV_REG0, 0x00000000);  // 使能无效

	I2C_WYF_mWriteReg(BASEADDR, SLV_REG1, 0x00000001);  // 读
	I2C_WYF_mWriteReg(BASEADDR, SLV_REG2, slaveAddr);   // 从机地址
	I2C_WYF_mWriteReg(BASEADDR, SLV_REG3, regAddr);     // 寄存器地址
	usleep(5000);

	I2C_WYF_mWriteReg(BASEADDR, SLV_REG0, 0x00000001);  // 使能有效
	usleep(5000);
	return I2C_WYF_mReadReg(BASEADDR, SLV_REG10);
}

#endif /* OPERATION_H_ */
