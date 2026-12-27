/*******************************************************************************
 Copyright © 2016, STMicroelectronics International N.V.
 All rights reserved.

 Redistribution and use in source and binary forms, with or without
 modification, are permitted provided that the following conditions are met:
 * Redistributions of source code must retain the above copyright
 notice, this list of conditions and the following disclaimer.
 * Redistributions in binary form must reproduce the above copyright
 notice, this list of conditions and the following disclaimer in the
 documentation and/or other materials provided with the distribution.
 * Neither the name of STMicroelectronics nor the
 names of its contributors may be used to endorse or promote products
 derived from this software without specific prior written permission.

 THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS" AND
 ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
 WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE, AND
 NON-INFRINGEMENT OF INTELLECTUAL PROPERTY RIGHTS ARE DISCLAIMED.
 IN NO EVENT SHALL STMICROELECTRONICS INTERNATIONAL N.V. BE LIABLE FOR ANY
 DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES
 (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES;
 LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND
 ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
 (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS
 SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
 ******************************************************************************/

#include "vl53l0x_api.h"
#include "vl53l0x_api_core.h"
#include "vl53l0x_api_calibration.h"


#ifndef __KERNEL__
#include <stdlib.h>
#endif
#define LOG_FUNCTION_START(fmt, ...) \
	_LOG_FUNCTION_START(TRACE_MODULE_API, fmt, ##__VA_ARGS__)
#define LOG_FUNCTION_END(status, ...) \
	_LOG_FUNCTION_END(TRACE_MODULE_API, status, ##__VA_ARGS__)
#define LOG_FUNCTION_END_FMT(status, fmt, ...) \
	_LOG_FUNCTION_END_FMT(TRACE_MODULE_API, status, fmt, ##__VA_ARGS__)

VL53L0X_Error VL53L0X_reverse_bytes(uint8_t *data, uint32_t size)
{
	VL53L0X_Error Status = VL53L0X_ERROR_NONE;
	uint8_t tempData;
	uint32_t mirrorIndex;
	uint32_t middle = size/2;
	uint32_t index;

	for (index = 0; index < middle; index++) {
		mirrorIndex		 = size - index - 1;
		tempData		 = data[index];
		data[index]		 = data[mirrorIndex];
		data[mirrorIndex] = tempData;
	}
	return Status;
}

VL53L0X_Error VL53L0X_measurement_poll_for_completion(VL53L0X_DEV Dev)
{
	VL53L0X_Error Status = VL53L0X_ERROR_NONE;
	uint8_t NewDataReady = 0;
	uint32_t LoopNb;

	LOG_FUNCTION_START("");

	LoopNb = 0;

	do {
		Status = VL53L0X_GetMeasurementDataReady(Dev, &NewDataReady);
		if (Status != 0)
			break; /* the error is set */

		if (NewDataReady == 1)
			break; /* done note that status == 0 */

		LoopNb++;
		if (LoopNb >= VL53L0X_DEFAULT_MAX_LOOP) {
			Status = VL53L0X_ERROR_TIME_OUT;
			break;
		}

		VL53L0X_PollingDelay(Dev);
	} while (1);

	LOG_FUNCTION_END(Status);

	return Status;
}


uint8_t VL53L0X_decode_vcsel_period(uint8_t vcsel_period_reg)
{
	/*!
	 * Converts the encoded VCSEL period register value into the real
	 * period in PLL clocks
	 */

	/* Zero is reserved for an invalid encoding. Prevent narrowing a
	 * period of 256 or more clocks to zero or another valid period. */
	if (vcsel_period_reg >= 127U)
		return 0;
	return (uint8_t)((vcsel_period_reg + 1U) << 1);
}

uint8_t VL53L0X_encode_vcsel_period(uint8_t vcsel_period_pclks)
{
	/*!
	 * Converts the encoded VCSEL period register value into the real period
	 * in PLL clocks
	 */

	uint8_t vcsel_period_reg = 0;

	vcsel_period_reg = (vcsel_period_pclks >> 1) - 1;

	return vcsel_period_reg;
}


static uint32_t isqrt64(uint64_t num)
{
	/*
	 * Implements an integer square root
	 *
	 * From: http://en.wikipedia.org/wiki/Methods_of_computing_square_roots
	 */

	uint64_t res = 0;
	uint64_t bit = num > UINT32_MAX ? (uint64_t)1 << 62 : 1U << 30;

	/* Start with the highest power of four <= the argument. */
	while (bit > num)
		bit >>= 2;


	while (bit != 0) {
		if (num >= res + bit) {
			num -= res + bit;
			res = (res >> 1) + bit;
		} else
			res >>= 1;

		bit >>= 2;
	}

	return (uint32_t)res;
}

uint32_t VL53L0X_isqrt(uint32_t num)
{
	return isqrt64(num);
}

uint32_t VL53L0X_quadrature_sum(uint32_t a, uint32_t b)
{
	/*
	 * Implements a quadrature sum
	 *
	 * rea = sqrt(a^2 + b^2)
	 *
	 * Trap overflow case max input value is 65535 (16-bit value)
	 * as internal calc are 32-bit wide
	 *
	 * If overflow then seta output to maximum
	 */
	uint32_t  res = 0;

	if (a > 65535 || b > 65535)
		res = 65535;
	else
		res = VL53L0X_isqrt(a * a + b * b);

	return res;
}


VL53L0X_Error VL53L0X_device_read_strobe(VL53L0X_DEV Dev)
{
	VL53L0X_Error Status = VL53L0X_ERROR_NONE;
	uint8_t strobe;
	uint32_t LoopNb;
	LOG_FUNCTION_START("");

	Status |= VL53L0X_WrByte(Dev, 0x83, 0x00);

	/* polling
	 * use timeout to avoid deadlock*/
	if (Status == VL53L0X_ERROR_NONE) {
		LoopNb = 0;
		do {
			Status = VL53L0X_RdByte(Dev, 0x83, &strobe);
			if ((strobe != 0x00) || Status != VL53L0X_ERROR_NONE)
					break;

			LoopNb = LoopNb + 1;
		} while (LoopNb < VL53L0X_DEFAULT_MAX_LOOP);

		if (LoopNb >= VL53L0X_DEFAULT_MAX_LOOP)
			Status = VL53L0X_ERROR_TIME_OUT;

	}

	Status |= VL53L0X_WrByte(Dev, 0x83, 0x01);

	LOG_FUNCTION_END(Status);
	return Status;

}

VL53L0X_Error VL53L0X_get_info_from_device(VL53L0X_DEV Dev, uint8_t option)
{

	VL53L0X_Error Status = VL53L0X_ERROR_NONE;
	uint8_t byte;
	uint32_t TmpDWord;
	uint8_t ModuleId;
	uint8_t Revision;
	uint8_t ReferenceSpadCount = 0;
	uint8_t ReferenceSpadType = 0;
	uint32_t PartUIDUpper = 0;
	uint32_t PartUIDLower = 0;
	uint32_t OffsetFixed1104_mm = 0;
	int16_t OffsetMicroMeters = 0;
	uint32_t DistMeasTgtFixed1104_mm = 400 << 4;
	uint32_t DistMeasFixed1104_400_mm = 0;
	uint32_t SignalRateMeasFixed1104_400_mm = 0;
	char ProductId[19];
	char *ProductId_tmp;
	uint8_t ReadDataFromDeviceDone;
	FixPoint1616_t SignalRateMeasFixed400mmFix = 0;
	uint8_t NvmRefGoodSpadMap[VL53L0X_REF_SPAD_BUFFER_SIZE];
	int i;


	LOG_FUNCTION_START("");

	ReadDataFromDeviceDone = VL53L0X_GETDEVICESPECIFICPARAMETER(Dev,
			ReadDataFromDeviceDone);

	/* Each NVM group is cached independently. A hit must neither touch
	 * the page selector nor hide an earlier transport failure. */
	if (Dev->io_error)
		return VL53L0X_ERROR_CONTROL_INTERFACE;
	if ((ReadDataFromDeviceDone & option) == option)
		return VL53L0X_ERROR_NONE;
	if (ReadDataFromDeviceDone != 7) {

		Status |= VL53L0X_WrByte(Dev, 0x80, 0x01);
		Status |= VL53L0X_WrByte(Dev, 0xFF, 0x01);
		Status |= VL53L0X_WrByte(Dev, 0x00, 0x00);

		Status |= VL53L0X_WrByte(Dev, 0xFF, 0x06);
		Status |= VL53L0X_RdByte(Dev, 0x83, &byte);
		Status |= VL53L0X_WrByte(Dev, 0x83, byte|4);
		Status |= VL53L0X_WrByte(Dev, 0xFF, 0x07);
		Status |= VL53L0X_WrByte(Dev, 0x81, 0x01);

		Status |= VL53L0X_PollingDelay(Dev);

		Status |= VL53L0X_WrByte(Dev, 0x80, 0x01);

		if (((option & 1) == 1) &&
			((ReadDataFromDeviceDone & 1) == 0)) {
			Status |= VL53L0X_WrByte(Dev, 0x94, 0x6b);
			Status |= VL53L0X_device_read_strobe(Dev);
			Status |= VL53L0X_RdDWord(Dev, 0x90, &TmpDWord);

			ReferenceSpadCount = (uint8_t)((TmpDWord >> 8) & 0x07f);
			ReferenceSpadType  = (uint8_t)((TmpDWord >> 15) & 0x01);

			Status |= VL53L0X_WrByte(Dev, 0x94, 0x24);
			Status |= VL53L0X_device_read_strobe(Dev);
			Status |= VL53L0X_RdDWord(Dev, 0x90, &TmpDWord);


			NvmRefGoodSpadMap[0] = (uint8_t)((TmpDWord >> 24)
				& 0xff);
			NvmRefGoodSpadMap[1] = (uint8_t)((TmpDWord >> 16)
				& 0xff);
			NvmRefGoodSpadMap[2] = (uint8_t)((TmpDWord >> 8)
				& 0xff);
			NvmRefGoodSpadMap[3] = (uint8_t)(TmpDWord & 0xff);

			Status |= VL53L0X_WrByte(Dev, 0x94, 0x25);
			Status |= VL53L0X_device_read_strobe(Dev);
			Status |= VL53L0X_RdDWord(Dev, 0x90, &TmpDWord);

			NvmRefGoodSpadMap[4] = (uint8_t)((TmpDWord >> 24)
				& 0xff);
			NvmRefGoodSpadMap[5] = (uint8_t)((TmpDWord >> 16)
				& 0xff);
		}

		if (((option & 2) == 2) &&
			((ReadDataFromDeviceDone & 2) == 0)) {

			Status |= VL53L0X_WrByte(Dev, 0x94, 0x02);
			Status |= VL53L0X_device_read_strobe(Dev);
			Status |= VL53L0X_RdByte(Dev, 0x90, &ModuleId);

			Status |= VL53L0X_WrByte(Dev, 0x94, 0x7B);
			Status |= VL53L0X_device_read_strobe(Dev);
			Status |= VL53L0X_RdByte(Dev, 0x90, &Revision);

			Status |= VL53L0X_WrByte(Dev, 0x94, 0x77);
			Status |= VL53L0X_device_read_strobe(Dev);
			Status |= VL53L0X_RdDWord(Dev, 0x90, &TmpDWord);

			ProductId[0] = (char)((TmpDWord >> 25) & 0x07f);
			ProductId[1] = (char)((TmpDWord >> 18) & 0x07f);
			ProductId[2] = (char)((TmpDWord >> 11) & 0x07f);
			ProductId[3] = (char)((TmpDWord >> 4) & 0x07f);

			byte = (uint8_t)((TmpDWord & 0x00f) << 3);

			Status |= VL53L0X_WrByte(Dev, 0x94, 0x78);
			Status |= VL53L0X_device_read_strobe(Dev);
			Status |= VL53L0X_RdDWord(Dev, 0x90, &TmpDWord);

			ProductId[4] = (char)(byte +
					((TmpDWord >> 29) & 0x07f));
			ProductId[5] = (char)((TmpDWord >> 22) & 0x07f);
			ProductId[6] = (char)((TmpDWord >> 15) & 0x07f);
			ProductId[7] = (char)((TmpDWord >> 8) & 0x07f);
			ProductId[8] = (char)((TmpDWord >> 1) & 0x07f);

			byte = (uint8_t)((TmpDWord & 0x001) << 6);

			Status |= VL53L0X_WrByte(Dev, 0x94, 0x79);

			Status |= VL53L0X_device_read_strobe(Dev);

			Status |= VL53L0X_RdDWord(Dev, 0x90, &TmpDWord);

			ProductId[9] = (char)(byte +
					((TmpDWord >> 26) & 0x07f));
			ProductId[10] = (char)((TmpDWord >> 19) & 0x07f);
			ProductId[11] = (char)((TmpDWord >> 12) & 0x07f);
			ProductId[12] = (char)((TmpDWord >> 5) & 0x07f);

			byte = (uint8_t)((TmpDWord & 0x01f) << 2);

			Status |= VL53L0X_WrByte(Dev, 0x94, 0x7A);

			Status |= VL53L0X_device_read_strobe(Dev);

			Status |= VL53L0X_RdDWord(Dev, 0x90, &TmpDWord);

			ProductId[13] = (char)(byte +
					((TmpDWord >> 30) & 0x07f));
			ProductId[14] = (char)((TmpDWord >> 23) & 0x07f);
			ProductId[15] = (char)((TmpDWord >> 16) & 0x07f);
			ProductId[16] = (char)((TmpDWord >> 9) & 0x07f);
			ProductId[17] = (char)((TmpDWord >> 2) & 0x07f);
			ProductId[18] = '\0';

		}

		if (((option & 4) == 4) &&
			((ReadDataFromDeviceDone & 4) == 0)) {

			Status |= VL53L0X_WrByte(Dev, 0x94, 0x7B);
			Status |= VL53L0X_device_read_strobe(Dev);
			Status |= VL53L0X_RdDWord(Dev, 0x90, &PartUIDUpper);

			Status |= VL53L0X_WrByte(Dev, 0x94, 0x7C);
			Status |= VL53L0X_device_read_strobe(Dev);
			Status |= VL53L0X_RdDWord(Dev, 0x90, &PartUIDLower);

			Status |= VL53L0X_WrByte(Dev, 0x94, 0x73);
			Status |= VL53L0X_device_read_strobe(Dev);
			Status |= VL53L0X_RdDWord(Dev, 0x90, &TmpDWord);

			SignalRateMeasFixed1104_400_mm = (TmpDWord &
				0x0000000ff) << 8;

			Status |= VL53L0X_WrByte(Dev, 0x94, 0x74);
			Status |= VL53L0X_device_read_strobe(Dev);
			Status |= VL53L0X_RdDWord(Dev, 0x90, &TmpDWord);

			SignalRateMeasFixed1104_400_mm |= ((TmpDWord &
				0xff000000) >> 24);

			Status |= VL53L0X_WrByte(Dev, 0x94, 0x75);
			Status |= VL53L0X_device_read_strobe(Dev);
			Status |= VL53L0X_RdDWord(Dev, 0x90, &TmpDWord);

			DistMeasFixed1104_400_mm = (TmpDWord & 0x0000000ff)
							<< 8;

			Status |= VL53L0X_WrByte(Dev, 0x94, 0x76);
			Status |= VL53L0X_device_read_strobe(Dev);
			Status |= VL53L0X_RdDWord(Dev, 0x90, &TmpDWord);

			DistMeasFixed1104_400_mm |= ((TmpDWord & 0xff000000)
							>> 24);
		}

		Status |= VL53L0X_WrByte(Dev, 0x81, 0x00);
		Status |= VL53L0X_WrByte(Dev, 0xFF, 0x06);
		Status |= VL53L0X_RdByte(Dev, 0x83, &byte);
		Status |= VL53L0X_WrByte(Dev, 0x83, byte&0xfb);
		Status |= VL53L0X_WrByte(Dev, 0xFF, 0x01);
		Status |= VL53L0X_WrByte(Dev, 0x00, 0x01);

		Status |= VL53L0X_WrByte(Dev, 0xFF, 0x00);
		Status |= VL53L0X_WrByte(Dev, 0x80, 0x00);
	}

	if ((Status == VL53L0X_ERROR_NONE) &&
		(ReadDataFromDeviceDone != 7)) {
		/* Assign to variable if status is ok */
		if (((option & 1) == 1) &&
			((ReadDataFromDeviceDone & 1) == 0)) {
			VL53L0X_SETDEVICESPECIFICPARAMETER(Dev,
				ReferenceSpadCount, ReferenceSpadCount);

			VL53L0X_SETDEVICESPECIFICPARAMETER(Dev,
				ReferenceSpadType, ReferenceSpadType);

			for (i = 0; i < VL53L0X_REF_SPAD_BUFFER_SIZE; i++) {
				Dev->Data.SpadData.RefGoodSpadMap[i] =
					NvmRefGoodSpadMap[i];
			}
		}

		if (((option & 2) == 2) &&
			((ReadDataFromDeviceDone & 2) == 0)) {
			VL53L0X_SETDEVICESPECIFICPARAMETER(Dev,
					ModuleId, ModuleId);

			VL53L0X_SETDEVICESPECIFICPARAMETER(Dev,
					Revision, Revision);

			ProductId_tmp = VL53L0X_GETDEVICESPECIFICPARAMETER(Dev,
					ProductId);
			VL53L0X_COPYSTRING(ProductId_tmp, ProductId);

		}

		if (((option & 4) == 4) &&
			((ReadDataFromDeviceDone & 4) == 0)) {
			VL53L0X_SETDEVICESPECIFICPARAMETER(Dev,
						PartUIDUpper, PartUIDUpper);

			VL53L0X_SETDEVICESPECIFICPARAMETER(Dev,
						PartUIDLower, PartUIDLower);

			SignalRateMeasFixed400mmFix =
				VL53L0X_FIXPOINT97TOFIXPOINT1616(
					SignalRateMeasFixed1104_400_mm);

			VL53L0X_SETDEVICESPECIFICPARAMETER(Dev,
				SignalRateMeasFixed400mm,
				SignalRateMeasFixed400mmFix);

			OffsetMicroMeters = 0;
			if (DistMeasFixed1104_400_mm != 0) {
					OffsetFixed1104_mm =
						DistMeasFixed1104_400_mm -
						DistMeasTgtFixed1104_mm;
					OffsetMicroMeters = (OffsetFixed1104_mm
						* 1000) >> 4;
					OffsetMicroMeters *= -1;
			}

			PALDevDataSet(Dev,
				Part2PartOffsetAdjustmentNVMMicroMeter,
				OffsetMicroMeters);
		}
		byte = (uint8_t)(ReadDataFromDeviceDone|option);
		VL53L0X_SETDEVICESPECIFICPARAMETER(Dev, ReadDataFromDeviceDone,
				byte);
	}

	LOG_FUNCTION_END(Status);
	return Status;
}


uint32_t VL53L0X_calc_macro_period_ps(VL53L0X_DEV Dev, uint8_t vcsel_period_pclks)
{
	uint64_t PLL_period_ps;
	uint32_t macro_period_vclks;
	uint32_t macro_period_ps;

	LOG_FUNCTION_START("");

	/* The above calculation will produce rounding errors,
	   therefore set fixed value
	*/
	PLL_period_ps = 1655;

	macro_period_vclks = 2304;
	macro_period_ps = (uint32_t)(macro_period_vclks
			* vcsel_period_pclks * PLL_period_ps);

	LOG_FUNCTION_END("");
	return macro_period_ps;
}

uint16_t VL53L0X_encode_timeout(uint32_t timeout_macro_clks)
{
	/*!
	 * Encode timeout in macro periods in (LSByte * 2^MSByte) + 1 format
	 */

	uint16_t encoded_timeout = 0;
	uint32_t ls_byte = 0;
	uint16_t ms_byte = 0;

	if (timeout_macro_clks > 0) {
		ls_byte = timeout_macro_clks - 1;

		while ((ls_byte & 0xFFFFFF00) > 0) {
			ls_byte = ls_byte >> 1;
			ms_byte++;
		}

		encoded_timeout = (ms_byte << 8)
				+ (uint16_t) (ls_byte & 0x000000FF);
	}

	return encoded_timeout;

}

uint32_t VL53L0X_decode_timeout(uint16_t encoded_timeout)
{
	/*!
	 * Decode 16-bit timeout register value - format (LSByte * 2^MSByte) + 1
	 */

	uint32_t exponent = encoded_timeout >> 8;
	uint32_t mantissa = encoded_timeout & 0xFFU;

	/* All valid timeouts are at least one clock. Reject an invalid
	 * shift or an unrepresentable result before evaluating the shift. */
	if (exponent >= 32U || mantissa > ((UINT32_MAX - 1U) >> exponent))
		return 0;
	return (mantissa << exponent) + 1U;
}

static VL53L0X_Error read_timeout_mclks(VL53L0X_DEV Dev, uint8_t reg,
		uint16_t *clocks)
{
	uint16_t encoded;
	uint32_t decoded;
	VL53L0X_Error status = VL53L0X_RdWord(Dev, reg, &encoded);

	if (status != VL53L0X_ERROR_NONE)
		return status;
	decoded = VL53L0X_decode_timeout(encoded);
	/* Sequence timeouts are stored as 16-bit MCLK counts. */
	if ((encoded >> 8) >= 16U || !decoded || decoded > UINT16_MAX)
		return VL53L0X_ERROR_INVALID_PARAMS;
	*clocks = (uint16_t)decoded;
	return VL53L0X_ERROR_NONE;
}


/* To convert ms into register value */
uint32_t VL53L0X_calc_timeout_mclks(VL53L0X_DEV Dev,
		uint32_t timeout_period_us,
		uint8_t vcsel_period_pclks)
{
	uint32_t macro_period_ps;
	uint32_t macro_period_ns;
	uint32_t timeout_period_mclks = 0;

	macro_period_ps = VL53L0X_calc_macro_period_ps(Dev, vcsel_period_pclks);
	macro_period_ns = (macro_period_ps + 500) / 1000;
	if (!macro_period_ns)
		return 0;

	timeout_period_mclks =
		(uint32_t) ((((uint64_t)timeout_period_us * 1000)
		+ (macro_period_ns / 2)) / macro_period_ns);

	return timeout_period_mclks;
}

/* To convert register value into us */
uint32_t VL53L0X_calc_timeout_us(VL53L0X_DEV Dev,
		uint16_t timeout_period_mclks,
		uint8_t vcsel_period_pclks)
{
	uint32_t macro_period_ps;
	uint32_t macro_period_ns;
	uint32_t actual_timeout_period_us = 0;

	macro_period_ps = VL53L0X_calc_macro_period_ps(Dev, vcsel_period_pclks);
	macro_period_ns = (macro_period_ps + 500) / 1000;

	actual_timeout_period_us =
		(((uint64_t)timeout_period_mclks * macro_period_ns) + 500) / 1000;

	return actual_timeout_period_us;
}


/* The final register contains pre-range and final-range counts in their
 * respective VCSEL periods. Keep the two units separate until encoding. */
static VL53L0X_Error read_range_timing(VL53L0X_DEV Dev, uint8_t pre_on,
		uint8_t final_on, struct VL53L0X_range_timing *t)
{
	VL53L0X_Error status = VL53L0X_ERROR_NONE;

	t->pre_clocks = t->pre_period = t->final_period = 0;
	if (pre_on) {
		status = VL53L0X_GetVcselPulsePeriod(Dev,
			VL53L0X_VCSEL_PERIOD_PRE_RANGE, &t->pre_period);
		if (status == VL53L0X_ERROR_NONE)
			status = read_timeout_mclks(Dev,
				VL53L0X_REG_PRE_RANGE_CONFIG_TIMEOUT_MACROP_HI,
				&t->pre_clocks);
	}
	if (status == VL53L0X_ERROR_NONE && final_on)
		status = VL53L0X_GetVcselPulsePeriod(Dev,
			VL53L0X_VCSEL_PERIOD_FINAL_RANGE, &t->final_period);
	return status;
}

static uint32_t pre_timeout_us(VL53L0X_DEV Dev, const struct VL53L0X_range_timing *t)
{
	return t->pre_period ? VL53L0X_calc_timeout_us(Dev, t->pre_clocks,
		t->pre_period) : 0;
}

static uint32_t final_timeout_us(VL53L0X_DEV Dev, const struct VL53L0X_range_timing *t,
		uint16_t total)
{
	return VL53L0X_calc_timeout_us(Dev, total - t->pre_clocks, t->final_period);
}

/* Sigma rounds the combined integration time to whole milliseconds.
 * Check the decoded clocks before accepting a request or a live timing. */
static uint32_t integration_ms(uint32_t pre_us, uint32_t final_us)
{
	return ((uint64_t)pre_us + final_us + 500U) / 1000U;
}

static int valid_final_timing(VL53L0X_DEV Dev, const struct VL53L0X_range_timing *t,
		uint16_t total)
{
	return total > t->pre_clocks &&
		integration_ms(pre_timeout_us(Dev, t), final_timeout_us(Dev, t, total)) != 0;
}

static VL53L0X_Error encode_final_timeout(VL53L0X_DEV Dev, uint32_t us,
		const struct VL53L0X_range_timing *t, uint16_t *encoded)
{
	uint32_t clocks = VL53L0X_calc_timeout_mclks(Dev, us, t->final_period);

	if (!clocks || clocks > (uint32_t)UINT16_MAX - t->pre_clocks)
		return VL53L0X_ERROR_INVALID_PARAMS;
	*encoded = VL53L0X_encode_timeout(clocks + t->pre_clocks);
	if (!valid_final_timing(Dev, t, (uint16_t)VL53L0X_decode_timeout(*encoded)))
		return VL53L0X_ERROR_INVALID_PARAMS;
	return VL53L0X_ERROR_NONE;
}

static VL53L0X_Error read_final_clocks(VL53L0X_DEV Dev,
		const struct VL53L0X_range_timing *t, uint16_t *total)
{
	VL53L0X_Error status = read_timeout_mclks(Dev,
		VL53L0X_REG_FINAL_RANGE_CONFIG_TIMEOUT_MACROP_HI, total);

	if (status == VL53L0X_ERROR_NONE && !valid_final_timing(Dev, t, *total))
		return VL53L0X_ERROR_INVALID_PARAMS;
	return status;
}

/* Sigma uses the effective integration times. The requested budget is
 * cached separately for snapshots and reconfiguration. */
static void cache_range_timing(VL53L0X_DEV Dev, const struct VL53L0X_range_timing *t,
		uint16_t total)
{
	VL53L0X_SETDEVICESPECIFICPARAMETER(Dev, PreRangeVcselPulsePeriod,
		t->pre_period);
	VL53L0X_SETDEVICESPECIFICPARAMETER(Dev, PreRangeTimeoutMicroSecs,
		pre_timeout_us(Dev, t));
	/* An inactive final step has no effective integration time. Its
	 * dormant total register can still contain an old pre-range count. */
	VL53L0X_SETDEVICESPECIFICPARAMETER(Dev, FinalRangeVcselPulsePeriod,
		t->final_period);
	VL53L0X_SETDEVICESPECIFICPARAMETER(Dev, FinalRangeTimeoutMicroSecs,
		t->final_period ? final_timeout_us(Dev, t, total) : 0);
}

/* A failed readback must not leave the previous sequence usable. Retain
 * its requested budget so an explicit enable can rebuild the final step. */
void VL53L0X_invalidate_final_timing(VL53L0X_DEV Dev)
{
	VL53L0X_SETDEVICESPECIFICPARAMETER(Dev, FinalRangeVcselPulsePeriod, 0);
	VL53L0X_SETDEVICESPECIFICPARAMETER(Dev, FinalRangeTimeoutMicroSecs, 0);
}

/* Publish timing only after all register writes have succeeded. */
void VL53L0X_commit_timing_budget(VL53L0X_DEV Dev, uint32_t budget_us,
		const struct VL53L0X_range_timing *t)
{
	cache_range_timing(Dev, t, t->final_period ?
		(uint16_t)VL53L0X_decode_timeout(t->encoded) : 0);
	VL53L0X_SETPARAMETERFIELD(Dev, MeasurementTimingBudgetMicroSeconds,
		budget_us);
}

/* TCC, DSS and MSRC share the PRE clock, even without a PRE shot. */
static int shared_clock_on(const VL53L0X_SchedulerSequenceSteps_t *steps)
{
	return steps->TccOn || steps->MsrcOn || steps->DssOn;
}

static VL53L0X_Error read_shared_timeout(VL53L0X_DEV Dev, uint8_t *period,
		uint32_t *us)
{
	uint8_t encoded;
	VL53L0X_Error status = VL53L0X_GetVcselPulsePeriod(Dev,
		VL53L0X_VCSEL_PERIOD_PRE_RANGE, period);

	if (status == VL53L0X_ERROR_NONE)
		status = VL53L0X_RdByte(Dev, VL53L0X_REG_MSRC_CONFIG_TIMEOUT_MACROP,
			&encoded);
	if (status == VL53L0X_ERROR_NONE)
		*us = VL53L0X_calc_timeout_us(Dev, (uint16_t)encoded + 1U, *period);
	return status;
}

VL53L0X_Error get_sequence_step_timeout(VL53L0X_DEV Dev,
		VL53L0X_SequenceStepId SequenceStepId, uint32_t *pTimeOutMicroSecs)
{
	VL53L0X_Error status;
	struct VL53L0X_range_timing t;
	uint16_t total;
	uint8_t period;
	VL53L0X_SchedulerSequenceSteps_t steps;

	switch (SequenceStepId) {
	case VL53L0X_SEQUENCESTEP_TCC:
	case VL53L0X_SEQUENCESTEP_DSS:
	case VL53L0X_SEQUENCESTEP_MSRC:
		return read_shared_timeout(Dev, &period, pTimeOutMicroSecs);
	case VL53L0X_SEQUENCESTEP_PRE_RANGE:
		status = read_range_timing(Dev, 1, 0, &t);
		if (status == VL53L0X_ERROR_NONE)
			*pTimeOutMicroSecs = pre_timeout_us(Dev, &t);
		break;
	case VL53L0X_SEQUENCESTEP_FINAL_RANGE:
		status = VL53L0X_GetSequenceStepEnables(Dev, &steps);
		if (status == VL53L0X_ERROR_NONE && !steps.FinalRangeOn)
			return VL53L0X_ERROR_INVALID_PARAMS;
		if (status == VL53L0X_ERROR_NONE)
			status = read_range_timing(Dev, steps.PreRangeOn, 1, &t);
		if (status == VL53L0X_ERROR_NONE)
			status = read_final_clocks(Dev, &t, &total);
		if (status == VL53L0X_ERROR_NONE) {
			*pTimeOutMicroSecs = final_timeout_us(Dev, &t, total);
			if (*pTimeOutMicroSecs != VL53L0X_GETDEVICESPECIFICPARAMETER(Dev,
					FinalRangeTimeoutMicroSecs))
				VL53L0X_invalidate_final_timing(Dev);
		} else if (status == VL53L0X_ERROR_INVALID_PARAMS) {
			VL53L0X_invalidate_final_timing(Dev);
		}
		break;
	default:
		return VL53L0X_ERROR_INVALID_PARAMS;
	}
	return status;
}

/* Budget overhead is computed from effective (decoded) step times, both
 * when reading the device and when validating a proposed configuration. */
static uint32_t step_overhead(VL53L0X_DEV Dev,
		const VL53L0X_SchedulerSequenceSteps_t *steps,
		const struct VL53L0X_range_timing *t, uint32_t shared_us)
{
	uint32_t used = 1910U + 960U; /* start and end */

	if (steps->TccOn)
		used += shared_us + 590U;
	if (steps->DssOn)
		used += 2U * (shared_us + 690U);
	else if (steps->MsrcOn)
		used += shared_us + 660U;
	if (steps->PreRangeOn)
		used += pre_timeout_us(Dev, t) + 660U;
	if (steps->FinalRangeOn)
		used += 550U;
	return used;
}

static VL53L0X_Error allocate_budget(VL53L0X_DEV Dev, uint32_t budget,
		uint32_t used, struct VL53L0X_range_timing *t)
{
	if (budget < VL53L0X_MIN_TIMING_BUDGET_US || budget <= used)
		return VL53L0X_ERROR_INVALID_PARAMS;
	if (!t->final_period)
		return VL53L0X_ERROR_NONE;
	return encode_final_timeout(Dev, budget - used, t, &t->encoded);
}

/* Period changes and explicit timeouts both affect the same registers.
 * Keep proposed values local until every active step fits the budget. */
struct timing_change {
	VL53L0X_SchedulerSequenceSteps_t steps;
	struct VL53L0X_range_timing range;
	uint32_t budget;
	uint16_t old_pre_clocks;
	uint16_t pre_encoded;
	uint8_t shared_encoded;
	uint8_t write_pre;
	uint8_t write_shared;
};

static VL53L0X_Error load_change(VL53L0X_DEV Dev, struct timing_change *c)
{
	VL53L0X_Error status = VL53L0X_GetSequenceStepEnables(Dev, &c->steps);

	if (status == VL53L0X_ERROR_NONE)
		status = read_range_timing(Dev, 1, c->steps.FinalRangeOn, &c->range);
	if (status == VL53L0X_ERROR_NONE)
		status = VL53L0X_RdByte(Dev, VL53L0X_REG_MSRC_CONFIG_TIMEOUT_MACROP,
			&c->shared_encoded);
	if (status != VL53L0X_ERROR_NONE)
		return status;
	VL53L0X_GETPARAMETERFIELD(Dev, MeasurementTimingBudgetMicroSeconds,
		c->budget);
	c->old_pre_clocks = c->range.pre_clocks;
	return VL53L0X_ERROR_NONE;
}

static uint32_t shared_timeout_us(VL53L0X_DEV Dev, const struct timing_change *c)
{
	return VL53L0X_calc_timeout_us(Dev, (uint16_t)c->shared_encoded + 1U,
		c->range.pre_period);
}

static VL53L0X_Error plan_pre_timeout(VL53L0X_DEV Dev,
		struct timing_change *c, uint32_t us)
{
	uint32_t clocks = VL53L0X_calc_timeout_mclks(Dev, us, c->range.pre_period);

	if (!clocks || clocks > UINT16_MAX)
		return VL53L0X_ERROR_INVALID_PARAMS;
	c->write_pre = 1;
	c->pre_encoded = VL53L0X_encode_timeout(clocks);
	c->range.pre_clocks = (uint16_t)VL53L0X_decode_timeout(c->pre_encoded);
	return VL53L0X_ERROR_NONE;
}

static VL53L0X_Error plan_shared_timeout(VL53L0X_DEV Dev,
		struct timing_change *c, uint32_t us)
{
	uint32_t clocks = VL53L0X_calc_timeout_mclks(Dev, us, c->range.pre_period);

	if (!clocks || clocks > 256U)
		return VL53L0X_ERROR_INVALID_PARAMS;
	c->write_shared = 1;
	c->shared_encoded = (uint8_t)(clocks - 1U);
	return VL53L0X_ERROR_NONE;
}

static VL53L0X_Error finish_change(VL53L0X_DEV Dev, struct timing_change *c,
		uint32_t final_us)
{
	uint32_t used = step_overhead(Dev, &c->steps, &c->range,
		shared_timeout_us(Dev, c));

	/* The shared timeout still uses the pre-range clock when pre-ranging
	 * is disabled, but the final register must not include pre clocks. */
	if (!c->steps.PreRangeOn) {
		c->range.pre_clocks = 0;
		if (!shared_clock_on(&c->steps))
			c->range.pre_period = 0;
	}
	if (final_us) {
		if (!c->steps.FinalRangeOn || final_us > UINT32_MAX - used)
			return VL53L0X_ERROR_INVALID_PARAMS;
		c->budget = used + final_us;
	}
	return allocate_budget(Dev, c->budget, used, &c->range);
}

static VL53L0X_Error write_change(VL53L0X_DEV Dev, const struct timing_change *c)
{
	VL53L0X_Error status = VL53L0X_ERROR_NONE;
	const struct VL53L0X_range_timing *t = &c->range;
	uint8_t grow = c->write_pre && t->pre_clocks > c->old_pre_clocks;

	if (c->write_shared)
		status = VL53L0X_WrByte(Dev, VL53L0X_REG_MSRC_CONFIG_TIMEOUT_MACROP,
			c->shared_encoded);
	/* Keep the total greater than the enabled pre count even if the
	 * second write fails. The platform latches the first bus error. */
	if (status == VL53L0X_ERROR_NONE && grow && t->final_period)
		status = VL53L0X_WrWord(Dev,
			VL53L0X_REG_FINAL_RANGE_CONFIG_TIMEOUT_MACROP_HI, t->encoded);
	if (status == VL53L0X_ERROR_NONE && c->write_pre)
		status = VL53L0X_WrWord(Dev,
			VL53L0X_REG_PRE_RANGE_CONFIG_TIMEOUT_MACROP_HI, c->pre_encoded);
	if (status == VL53L0X_ERROR_NONE && !grow && t->final_period)
		status = VL53L0X_WrWord(Dev,
			VL53L0X_REG_FINAL_RANGE_CONFIG_TIMEOUT_MACROP_HI, t->encoded);
	if (status != VL53L0X_ERROR_NONE)
		return status;
	if (c->write_pre || c->write_shared)
		VL53L0X_SETDEVICESPECIFICPARAMETER(Dev, LastEncodedTimeout,
			c->write_pre ? c->pre_encoded : c->shared_encoded);
	VL53L0X_commit_timing_budget(Dev, c->budget, t);
	return VL53L0X_ERROR_NONE;
}

VL53L0X_Error set_sequence_step_timeout(VL53L0X_DEV Dev,
		VL53L0X_SequenceStepId step, uint32_t us)
{
	struct timing_change c = {0};
	VL53L0X_Error status;
	uint32_t final_us = 0;

	if (!us || step >= VL53L0X_SEQUENCESTEP_NUMBER_OF_CHECKS)
		return VL53L0X_ERROR_INVALID_PARAMS;
	status = load_change(Dev, &c);
	if (status != VL53L0X_ERROR_NONE)
		return status;
	switch (step) {
	case VL53L0X_SEQUENCESTEP_TCC:
	case VL53L0X_SEQUENCESTEP_DSS:
	case VL53L0X_SEQUENCESTEP_MSRC:
		status = plan_shared_timeout(Dev, &c, us);
		break;
	case VL53L0X_SEQUENCESTEP_PRE_RANGE:
		status = plan_pre_timeout(Dev, &c, us);
		break;
	case VL53L0X_SEQUENCESTEP_FINAL_RANGE:
		/* The final step consumes the remainder of the budget. A direct
		 * request changes the budget instead of being overwritten by it. */
		final_us = us;
		break;
	default:
		return VL53L0X_ERROR_INVALID_PARAMS;
	}
	if (status == VL53L0X_ERROR_NONE)
		status = finish_change(Dev, &c, final_us);
	if (status == VL53L0X_ERROR_NONE)
		status = write_change(Dev, &c);
	return status;
}

/* Only these periods have corresponding phase settings. Apply the same
 * limits to programming, power-on readback and externally restored timing. */
static int valid_vcsel_period(VL53L0X_VcselPeriod type, uint8_t period)
{
	if (period % 2)
		return 0;
	if (type == VL53L0X_VCSEL_PERIOD_PRE_RANGE)
		return period >= 12 && period <= 18;
	return type == VL53L0X_VCSEL_PERIOD_FINAL_RANGE && period >= 8 && period <= 14;
}

/* The four supported periods are two PCLK apart. Preserve the ST phase
 * settings for each frequency, including the page-one calibration limit. */
static VL53L0X_Error write_vcsel(VL53L0X_DEV Dev, uint8_t pre, uint8_t period)
{
	static const uint8_t pre_high[] = {0x18, 0x30, 0x40, 0x50};
	static const uint8_t final_high[] = {0x10, 0x28, 0x38, 0x48};
	static const uint8_t phase_timeout[] = {0x0c, 0x09, 0x08, 0x07};
	uint8_t i = (period - (pre ? 12 : 8)) / 2;
	VL53L0X_Error status = VL53L0X_WrByte(Dev,
		pre ? VL53L0X_REG_PRE_RANGE_CONFIG_VALID_PHASE_HIGH :
			VL53L0X_REG_FINAL_RANGE_CONFIG_VALID_PHASE_HIGH,
		pre ? pre_high[i] : final_high[i]);

	if (status == VL53L0X_ERROR_NONE)
		status = VL53L0X_WrByte(Dev,
			pre ? VL53L0X_REG_PRE_RANGE_CONFIG_VALID_PHASE_LOW :
				VL53L0X_REG_FINAL_RANGE_CONFIG_VALID_PHASE_LOW, 0x08);
	if (!pre) {
		if (status == VL53L0X_ERROR_NONE)
			status = VL53L0X_WrByte(Dev, VL53L0X_REG_GLOBAL_CONFIG_VCSEL_WIDTH,
				i ? 0x03 : 0x02);
		if (status == VL53L0X_ERROR_NONE)
			status = VL53L0X_WrByte(Dev, VL53L0X_REG_ALGO_PHASECAL_CONFIG_TIMEOUT,
				phase_timeout[i]);
		if (status == VL53L0X_ERROR_NONE)
			status = VL53L0X_WrByte(Dev, 0xff, 0x01);
		if (status == VL53L0X_ERROR_NONE)
			status = VL53L0X_WrByte(Dev, VL53L0X_REG_ALGO_PHASECAL_LIM,
				i ? 0x20 : 0x30);
		if (status == VL53L0X_ERROR_NONE)
			status = VL53L0X_WrByte(Dev, 0xff, 0x00);
	}
	if (status == VL53L0X_ERROR_NONE)
		status = VL53L0X_WrByte(Dev,
			pre ? VL53L0X_REG_PRE_RANGE_CONFIG_VCSEL_PERIOD :
				VL53L0X_REG_FINAL_RANGE_CONFIG_VCSEL_PERIOD,
			VL53L0X_encode_vcsel_period(period));
	return status;
}

VL53L0X_Error VL53L0X_set_vcsel_pulse_period(VL53L0X_DEV Dev,
		VL53L0X_VcselPeriod type, uint8_t period)
{
	struct timing_change c = {0};
	uint8_t phase = 0, vhv = 0;
	VL53L0X_State state = PALDevDataGet(Dev, PalState);
	uint8_t pre = type == VL53L0X_VCSEL_PERIOD_PRE_RANGE;
	VL53L0X_Error status;

	if (Dev->io_error)
		return VL53L0X_ERROR_CONTROL_INTERFACE;
	if (state != VL53L0X_STATE_IDLE && state != VL53L0X_STATE_ERROR)
		return VL53L0X_ERROR_INVALID_COMMAND;
	if (!valid_vcsel_period(type, period))
		return VL53L0X_ERROR_INVALID_PARAMS;
	status = load_change(Dev, &c);
	if (status != VL53L0X_ERROR_NONE)
		return status;
	if (pre) {
		uint32_t pre_us = pre_timeout_us(Dev, &c.range);
		uint32_t shared_us = shared_timeout_us(Dev, &c);

		c.range.pre_period = period;
		status = plan_pre_timeout(Dev, &c, pre_us);
		if (status == VL53L0X_ERROR_NONE)
			status = plan_shared_timeout(Dev, &c, shared_us);
	} else if (c.steps.FinalRangeOn) {
		c.range.final_period = period;
	}
	/* Re-encode the budget directly at the target period. Converting
	 * the old final duration first can lose the last clock. */
	if (status == VL53L0X_ERROR_NONE)
		status = finish_change(Dev, &c, 0);
	if (status == VL53L0X_ERROR_NONE)
		status = write_vcsel(Dev, pre, period);
	if (status == VL53L0X_ERROR_NONE)
		status = write_change(Dev, &c);
	if (status != VL53L0X_ERROR_NONE)
		return status;
	/* The previous failure may have interrupted VHV, even when this
	 * call only changes a pulse period. Recover both stages together. */
	if (state == VL53L0X_STATE_ERROR)
		return VL53L0X_perform_ref_calibration(Dev, &vhv, &phase, 0);
	return VL53L0X_perform_phase_calibration(Dev, &phase, 0, 1);
}

VL53L0X_Error VL53L0X_get_vcsel_pulse_period(VL53L0X_DEV Dev,
		VL53L0X_VcselPeriod type, uint8_t *period)
{
	VL53L0X_Error status;
	uint8_t reg, cached, value;

	switch (type) {
	case VL53L0X_VCSEL_PERIOD_PRE_RANGE:
		reg = VL53L0X_REG_PRE_RANGE_CONFIG_VCSEL_PERIOD;
		cached = VL53L0X_GETDEVICESPECIFICPARAMETER(Dev, PreRangeVcselPulsePeriod);
		break;
	case VL53L0X_VCSEL_PERIOD_FINAL_RANGE:
		reg = VL53L0X_REG_FINAL_RANGE_CONFIG_VCSEL_PERIOD;
		cached = VL53L0X_GETDEVICESPECIFICPARAMETER(Dev, FinalRangeVcselPulsePeriod);
		break;
	default:
		return VL53L0X_ERROR_INVALID_PARAMS;
	}

	status = VL53L0X_RdByte(Dev, reg, &value);
	if (status != VL53L0X_ERROR_NONE)
		return status;
	value = VL53L0X_decode_vcsel_period(value);
	if (!valid_vcsel_period(type, value)) {
		VL53L0X_invalidate_final_timing(Dev);
		return VL53L0X_ERROR_INVALID_PARAMS;
	}
	/* A different active clock also changes the duration of a valid
	 * timeout. Recheck the whole budget before the next start. */
	if (cached && cached != value)
		VL53L0X_invalidate_final_timing(Dev);
	*period = value;
	return VL53L0X_ERROR_NONE;
}

/* A proposed sequence may differ from the live register. Check its
 * cost without writing it, then use the same timing plan when applying. */
static VL53L0X_Error read_budget_overhead(VL53L0X_DEV Dev,
		const VL53L0X_SchedulerSequenceSteps_t *steps,
		struct VL53L0X_range_timing *t, uint32_t *used)
{
	VL53L0X_SchedulerSequenceSteps_t current;
	VL53L0X_Error status;
	uint32_t shared_us = 0;
	uint8_t shared_period = 0;

	if (!steps) {
		status = VL53L0X_GetSequenceStepEnables(Dev, &current);
		if (status != VL53L0X_ERROR_NONE)
			return status;
		steps = &current;
	}
	if (shared_clock_on(steps)) {
		status = read_shared_timeout(Dev, &shared_period, &shared_us);
		if (status != VL53L0X_ERROR_NONE)
			return status;
	}
	status = read_range_timing(Dev, steps->PreRangeOn, steps->FinalRangeOn, t);
	if (status != VL53L0X_ERROR_NONE)
		return status;
	if (!steps->PreRangeOn)
		t->pre_period = shared_period;
	*used = step_overhead(Dev, steps, t, shared_us);
	return VL53L0X_ERROR_NONE;
}

VL53L0X_Error VL53L0X_prepare_timing_budget(VL53L0X_DEV Dev, uint32_t budget_us,
		const VL53L0X_SchedulerSequenceSteps_t *steps,
		struct VL53L0X_range_timing *t)
{
	VL53L0X_Error status;
	uint32_t used;

	if (budget_us < VL53L0X_MIN_TIMING_BUDGET_US)
		return VL53L0X_ERROR_INVALID_PARAMS;
	status = read_budget_overhead(Dev, steps, t, &used);
	if (status != VL53L0X_ERROR_NONE)
		return status;
	return allocate_budget(Dev, budget_us, used, t);
}

VL53L0X_Error VL53L0X_set_measurement_timing_budget_micro_seconds(VL53L0X_DEV Dev,
		uint32_t MeasurementTimingBudgetMicroSeconds)
{
	struct VL53L0X_range_timing timing;
	VL53L0X_Error status = VL53L0X_prepare_timing_budget(Dev,
		MeasurementTimingBudgetMicroSeconds, NULL, &timing);

	if (status != VL53L0X_ERROR_NONE)
		return status;
	if (timing.final_period)
		status = VL53L0X_WrWord(Dev,
			VL53L0X_REG_FINAL_RANGE_CONFIG_TIMEOUT_MACROP_HI, timing.encoded);
	if (status == VL53L0X_ERROR_NONE)
		VL53L0X_commit_timing_budget(Dev, MeasurementTimingBudgetMicroSeconds,
			&timing);
	return status;
}

static int matches_budget(VL53L0X_DEV Dev, const struct VL53L0X_range_timing *t,
		uint32_t budget, uint32_t used, uint16_t total)
{
	uint16_t encoded;

	return budget >= VL53L0X_MIN_TIMING_BUDGET_US && budget > used &&
		encode_final_timeout(Dev, budget - used, t, &encoded) == VL53L0X_ERROR_NONE &&
		VL53L0X_decode_timeout(encoded) == total;
}

VL53L0X_Error VL53L0X_get_measurement_timing_budget_micro_seconds(VL53L0X_DEV Dev,
		uint32_t *pMeasurementTimingBudgetMicroSeconds)
{
	struct VL53L0X_range_timing t;
	VL53L0X_Error status;
	uint32_t requested, used, actual;
	uint16_t total = 0;

	status = read_budget_overhead(Dev, NULL, &t, &used);
	if (status == VL53L0X_ERROR_NONE && t.final_period)
		status = read_final_clocks(Dev, &t, &total);
	if (status != VL53L0X_ERROR_NONE) {
		if (status == VL53L0X_ERROR_INVALID_PARAMS)
			VL53L0X_invalidate_final_timing(Dev);
		return status;
	}
	VL53L0X_GETPARAMETERFIELD(Dev, MeasurementTimingBudgetMicroSeconds,
		requested);
	actual = used;
	if (t.final_period) {
		actual += final_timeout_us(Dev, &t, total);
		if (!matches_budget(Dev, &t, requested, used, total)) {
			/* A minimum request can round just below the input limit.
			 * Keep it only when its encoding matches the hardware. */
			requested = actual < VL53L0X_MIN_TIMING_BUDGET_US ?
				VL53L0X_MIN_TIMING_BUDGET_US : actual;
			if (!matches_budget(Dev, &t, requested, used, total)) {
				VL53L0X_invalidate_final_timing(Dev);
				return VL53L0X_ERROR_INVALID_PARAMS;
			}
		}
	} else {
		/* No final timeout register is active. Report the consumed
		 * time separately and keep a legal budget for restoration. */
		if (requested < VL53L0X_MIN_TIMING_BUDGET_US || requested <= used)
			requested = used < VL53L0X_MIN_TIMING_BUDGET_US ?
				VL53L0X_MIN_TIMING_BUDGET_US : used + 1U;
	}
	cache_range_timing(Dev, &t, total);
	VL53L0X_SETPARAMETERFIELD(Dev, MeasurementTimingBudgetMicroSeconds,
		requested);
	*pMeasurementTimingBudgetMicroSeconds = actual;
	return VL53L0X_ERROR_NONE;
}


VL53L0X_Error VL53L0X_load_tuning_settings(VL53L0X_DEV Dev,
		uint8_t *pTuningSettingBuffer)
{
	VL53L0X_Error Status = VL53L0X_ERROR_NONE;
	int i;
	int Index;
	uint8_t msb;
	uint8_t lsb;
	uint8_t SelectParam;
	uint8_t NumberOfWrites;
	uint8_t Address;
	uint8_t localBuffer[4]; /* max */
	uint16_t Temp16;

	LOG_FUNCTION_START("");

	Index = 0;

	while ((*(pTuningSettingBuffer + Index) != 0) &&
			(Status == VL53L0X_ERROR_NONE)) {
		NumberOfWrites = *(pTuningSettingBuffer + Index);
		Index++;
		if (NumberOfWrites == 0xFF) {
			/* internal parameters */
			SelectParam = *(pTuningSettingBuffer + Index);
			Index++;
			switch (SelectParam) {
			case 0: /* uint16_t SigmaEstRefArray -> 2 bytes */
				msb = *(pTuningSettingBuffer + Index);
				Index++;
				lsb = *(pTuningSettingBuffer + Index);
				Index++;
				Temp16 = VL53L0X_MAKEUINT16(lsb, msb);
				PALDevDataSet(Dev, SigmaEstRefArray, Temp16);
				break;
			case 1: /* uint16_t SigmaEstEffPulseWidth -> 2 bytes */
				msb = *(pTuningSettingBuffer + Index);
				Index++;
				lsb = *(pTuningSettingBuffer + Index);
				Index++;
				Temp16 = VL53L0X_MAKEUINT16(lsb, msb);
				PALDevDataSet(Dev, SigmaEstEffPulseWidth,
					Temp16);
				break;
			case 2: /* uint16_t SigmaEstEffAmbWidth -> 2 bytes */
				msb = *(pTuningSettingBuffer + Index);
				Index++;
				lsb = *(pTuningSettingBuffer + Index);
				Index++;
				Temp16 = VL53L0X_MAKEUINT16(lsb, msb);
				PALDevDataSet(Dev, SigmaEstEffAmbWidth, Temp16);
				break;
			case 3: /* uint16_t targetRefRate -> 2 bytes */
				msb = *(pTuningSettingBuffer + Index);
				Index++;
				lsb = *(pTuningSettingBuffer + Index);
				Index++;
				Temp16 = VL53L0X_MAKEUINT16(lsb, msb);
				PALDevDataSet(Dev, targetRefRate, Temp16);
				break;
			default: /* invalid parameter */
				Status = VL53L0X_ERROR_INVALID_PARAMS;
			}

		} else if (NumberOfWrites <= 4) {
			Address = *(pTuningSettingBuffer + Index);
			Index++;

			for (i = 0; i < NumberOfWrites; i++) {
				localBuffer[i] = *(pTuningSettingBuffer +
							Index);
				Index++;
			}

			Status = VL53L0X_WriteMulti(Dev, Address, localBuffer,
					NumberOfWrites);

		} else {
			Status = VL53L0X_ERROR_INVALID_PARAMS;
		}
	}

	LOG_FUNCTION_END(Status);
	return Status;
}

VL53L0X_Error VL53L0X_get_total_xtalk_rate(VL53L0X_DEV Dev,
	VL53L0X_RangingMeasurementData_t *pRangingMeasurementData,
	FixPoint1616_t *ptotal_xtalk_rate_mcps)
{
	VL53L0X_Error Status = VL53L0X_ERROR_NONE;

	uint8_t xtalkCompEnable;
	uint64_t totalXtalkMegaCps;
	FixPoint1616_t xtalkPerSpadMegaCps;

	*ptotal_xtalk_rate_mcps = 0;

	Status = VL53L0X_GetXTalkCompensationEnable(Dev, &xtalkCompEnable);
	if (Status == VL53L0X_ERROR_NONE) {

		if (xtalkCompEnable) {

			VL53L0X_GETPARAMETERFIELD(
				Dev,
				XTalkCompensationRateMegaCps,
				xtalkPerSpadMegaCps);
			/* At gain 1000 the device drops three fractional bits
			 * per SPAD. Retain the full rate for software correction. */
			if (PALDevDataGet(Dev, LinearityCorrectiveGain) == 1000)
				xtalkPerSpadMegaCps &= ~7U;

			/* FixPoint1616 * FixPoint 8:8 = FixPoint0824 */
			totalXtalkMegaCps =
				(uint64_t)pRangingMeasurementData->EffectiveSpadRtnCount *
				xtalkPerSpadMegaCps;

			/* FixPoint0824 >> 8 = FixPoint1616 */
			*ptotal_xtalk_rate_mcps =
				(totalXtalkMegaCps + 0x80) >> 8;
		}
	}

	return Status;
}

VL53L0X_Error VL53L0X_get_total_signal_rate(VL53L0X_DEV Dev,
	VL53L0X_RangingMeasurementData_t *pRangingMeasurementData,
	FixPoint1616_t *ptotal_signal_rate_mcps)
{
	VL53L0X_Error Status = VL53L0X_ERROR_NONE;
	FixPoint1616_t totalXtalkMegaCps;

	LOG_FUNCTION_START("");

	*ptotal_signal_rate_mcps =
		pRangingMeasurementData->SignalRateRtnMegaCps;

	Status = VL53L0X_get_total_xtalk_rate(
		Dev, pRangingMeasurementData, &totalXtalkMegaCps);

	if (Status == VL53L0X_ERROR_NONE)
		*ptotal_signal_rate_mcps += totalXtalkMegaCps;

	return Status;
}

VL53L0X_Error VL53L0X_calc_dmax(
	VL53L0X_DEV Dev,
	FixPoint1616_t totalSignalRate_mcps,
	FixPoint1616_t totalCorrSignalRate_mcps,
	FixPoint1616_t pwMult,
	uint32_t sigmaEstimateP1,
	FixPoint1616_t sigmaEstimateP2,
	uint32_t peakVcselDuration_us,
	uint32_t *pdmax_mm)
{
	const uint32_t cSigmaLimit		= 18;
	const FixPoint1616_t cSignalLimit	= 0x4000; /* 0.25 */
	const FixPoint1616_t cSigmaEstRef	= 0x00000042; /* 0.001 */
	const uint32_t cAmbEffWidthSigmaEst_ns = 6;
	const uint32_t cAmbEffWidthDMax_ns	   = 7;
	uint32_t dmaxCalRange_mm;
	FixPoint1616_t dmaxCalSignalRateRtn_mcps;
	uint64_t minSignalNeeded;
	uint64_t minSignalNeeded_p1;
	uint64_t minSignalNeeded_p2;
	uint64_t minSignalNeeded_p3;
	FixPoint1616_t minSignalNeeded_p4;
	FixPoint1616_t sigmaLimitTmp;
	FixPoint1616_t sigmaEstSqTmp;
	FixPoint1616_t signalLimitTmp;
	uint64_t SignalAt0mm;
	FixPoint1616_t dmaxDark;
	uint64_t dmaxAmbient;
	uint64_t dmaxDarkTmp;
	uint64_t ambientWidth;
	uint64_t signalRateTemp_mcps;

	VL53L0X_Error Status = VL53L0X_ERROR_NONE;

	LOG_FUNCTION_START("");

	dmaxCalRange_mm =
		PALDevDataGet(Dev, DmaxCalRangeMilliMeter);

	dmaxCalSignalRateRtn_mcps =
		PALDevDataGet(Dev, DmaxCalSignalRateRtnMegaCps);

	/* The calibrated rate is multiplied by the range twice. */
	SignalAt0mm = (uint64_t)dmaxCalRange_mm * dmaxCalSignalRateRtn_mcps;

	/* FixPoint1616 >> 8 = FixPoint2408 */
	SignalAt0mm = (SignalAt0mm + 0x80) >> 8;
	SignalAt0mm *= dmaxCalRange_mm;

	minSignalNeeded_p1 = 0;
	if (totalCorrSignalRate_mcps > 0) {

		/* Shift by 10 bits to increase resolution prior to the
		 * division */
		signalRateTemp_mcps = (uint64_t)totalSignalRate_mcps << 10;
		minSignalNeeded_p1 = (signalRateTemp_mcps + totalCorrSignalRate_mcps/2)
			/ totalCorrSignalRate_mcps;

		/* Apply a factored version of the speed of light.
		 Correction to be applied at the end */
		minSignalNeeded_p1 *= 3;

		/* FixPoint2210 * FixPoint2210 = FixPoint1220 */
		if (minSignalNeeded_p1 > UINT32_MAX) {
			*pdmax_mm = 0;
			return VL53L0X_ERROR_NONE;
		}
		minSignalNeeded_p1 *= minSignalNeeded_p1;

		/* FixPoint1220 >> 16 = FixPoint2804 */
		minSignalNeeded_p1 = (minSignalNeeded_p1 + 0x8000) >> 16;
	}

	minSignalNeeded_p2 = (uint64_t)pwMult * sigmaEstimateP1;

	/* FixPoint1616 >> 16 =	 uint32 */
	minSignalNeeded_p2 = (minSignalNeeded_p2 + 0x8000) >> 16;

	/* uint32 * uint32	=  uint32 */
	minSignalNeeded_p2 *= minSignalNeeded_p2;

	/* Convert the ambient pulse width from 6 ns to 7 ns before
	 * squaring. Even the rounded width can exceed 65535. */
	ambientWidth = ((uint64_t)sigmaEstimateP2 + cAmbEffWidthSigmaEst_ns/2)
		/ cAmbEffWidthSigmaEst_ns;
	ambientWidth = (ambientWidth * cAmbEffWidthDMax_ns + 0x8000) >> 16;
	minSignalNeeded_p3 = ambientWidth * ambientWidth;

	/* FixPoint1814 / uint32 = FixPoint1814 */
	sigmaLimitTmp = ((cSigmaLimit << 14) + 500) / 1000;

	/* FixPoint1814 * FixPoint1814 = FixPoint3628 := FixPoint0428 */
	sigmaLimitTmp *= sigmaLimitTmp;

	/* FixPoint1616 * FixPoint1616 = FixPoint3232 */
	sigmaEstSqTmp = cSigmaEstRef * cSigmaEstRef;

	/* FixPoint3232 >> 4 = FixPoint0428 */
	sigmaEstSqTmp = (sigmaEstSqTmp + 0x08) >> 4;

	/* FixPoint0428 - FixPoint0428	= FixPoint0428 */
	sigmaLimitTmp -=  sigmaEstSqTmp;

	/* uint32_t * FixPoint0428 = FixPoint0428 */
	minSignalNeeded_p4 = 4 * 12 * sigmaLimitTmp;

	/* FixPoint0428 >> 14 = FixPoint1814 */
	minSignalNeeded_p4 = (minSignalNeeded_p4 + 0x2000) >> 14;

	/* uint32 + uint32 = uint32 */
	minSignalNeeded = (minSignalNeeded_p2 + minSignalNeeded_p3);

	/* uint32 / uint32 = uint32 */
	if (!peakVcselDuration_us)
		return VL53L0X_ERROR_INVALID_PARAMS;
	minSignalNeeded += (peakVcselDuration_us/2);
	minSignalNeeded /= peakVcselDuration_us;

	/* Keep this scale factor and the subsequent signal ratio wide. */
	minSignalNeeded <<= 14;

	/* FixPoint1814 / FixPoint1814 = uint32 */
	minSignalNeeded += (minSignalNeeded_p4/2);
	minSignalNeeded /= minSignalNeeded_p4;

	/* FixPoint3200 * FixPoint2804 := FixPoint2804*/
	if (minSignalNeeded_p1 &&
		minSignalNeeded > (UINT64_MAX - 500) / minSignalNeeded_p1) {
		/* A vanishing corrected signal gives no usable distance. */
		*pdmax_mm = 0;
		return VL53L0X_ERROR_NONE;
	}
	minSignalNeeded *= minSignalNeeded_p1;

	/* Apply correction by dividing by 1000000.
	 * This assumes 10E16 on the numerator of the equation
	 * and 10E-22 on the denominator.
	 * We do this because 32bit fix point calculation can't
	 * handle the larger and smaller elements of this equation,
	 * i.e. speed of light and pulse widths.
	 */
	minSignalNeeded = (minSignalNeeded + 500) / 1000;
	minSignalNeeded <<= 4;

	minSignalNeeded = (minSignalNeeded + 500) / 1000;

	/* FixPoint1616 >> 8 = FixPoint2408 */
	signalLimitTmp = (cSignalLimit + 0x80) >> 8;

	/* FixPoint2408/FixPoint2408 = uint32 */
	if (signalLimitTmp != 0)
		dmaxDarkTmp = (SignalAt0mm + (signalLimitTmp / 2))
			/ signalLimitTmp;
	else
		dmaxDarkTmp = 0;

	dmaxDark = isqrt64(dmaxDarkTmp);

	/* FixPoint2408/FixPoint2408 = uint32 */
	if (minSignalNeeded != 0)
		dmaxAmbient = (SignalAt0mm + minSignalNeeded/2)
			/ minSignalNeeded;
	else
		dmaxAmbient = 0;

	dmaxAmbient = isqrt64(dmaxAmbient);

	*pdmax_mm = dmaxDark;
	if (dmaxDark > dmaxAmbient)
		*pdmax_mm = dmaxAmbient;

	LOG_FUNCTION_END(Status);

	return Status;
}


VL53L0X_Error VL53L0X_calc_sigma_estimate(VL53L0X_DEV Dev,
	VL53L0X_RangingMeasurementData_t *pRangingMeasurementData,
	FixPoint1616_t *pSigmaEstimate,
	uint32_t *pDmax_mm)
{
	/* Expressed in 100ths of a ns, i.e. centi-ns */
	const uint32_t cPulseEffectiveWidth_centi_ns   = 800;
	/* Expressed in 100ths of a ns, i.e. centi-ns */
	const uint32_t cAmbientEffectiveWidth_centi_ns = 600;
	const FixPoint1616_t cDfltFinalRangeIntegrationTimeMilliSecs	= 0x00190000; /* 25ms */
	const uint32_t cVcselPulseWidth_ps	= 4700; /* pico secs */
	const FixPoint1616_t cSigmaEstMax	= 0x028F87AE;
	const FixPoint1616_t cSigmaEstRtnMax	= 0xF000;
	const FixPoint1616_t cAmbToSignalRatioMax = 0xF0000000/
		cAmbientEffectiveWidth_centi_ns;
	/* Time Of Flight per mm (6.6 pico secs) */
	const FixPoint1616_t cTOF_per_mm_ps		= 0x0006999A;
	const uint32_t c16BitRoundingParam		= 0x00008000;
	const FixPoint1616_t cMaxXTalk_kcps		= 0x00320000;
	const uint32_t cPllPeriod_ps			= 1655;

	uint64_t vcselTotalEventsRtn;
	uint32_t finalRangeTimeoutMicroSecs;
	uint32_t preRangeTimeoutMicroSecs;
	uint32_t finalRangeIntegrationTimeMilliSecs;
	FixPoint1616_t sigmaEstimateP1;
	FixPoint1616_t sigmaEstimateP2;
	FixPoint1616_t sigmaEstimateP3;
	uint64_t deltaT_ps;
	uint64_t pwMult;
	uint64_t sigmaEstRtn;
	FixPoint1616_t sigmaEstimate;
	FixPoint1616_t xTalkCorrection;
	FixPoint1616_t ambientRate_kcps;
	FixPoint1616_t peakSignalRate_kcps;
	FixPoint1616_t xTalkCompRate_mcps;
	uint32_t xTalkCompRate_kcps;
	VL53L0X_Error Status = VL53L0X_ERROR_NONE;
	FixPoint1616_t diff1_mcps;
	FixPoint1616_t diff2_mcps;
	uint64_t ambientRatio;
	int64_t signalDifference;
	uint64_t sqr1;
	uint64_t sqr2;
	uint64_t sqrtResult_centi_ns;
	FixPoint1616_t sqrtResult;
	FixPoint1616_t totalSignalRate_mcps;
	FixPoint1616_t correctedSignalRate_mcps;
	FixPoint1616_t sigmaEstRef;
	uint32_t vcselWidth;
	uint32_t finalRangeMacroPCLKS;
	uint32_t preRangeMacroPCLKS;
	uint32_t peakVcselDuration_us;
	uint8_t finalRangeVcselPCLKS;
	uint8_t preRangeVcselPCLKS;
	/*! \addtogroup calc_sigma_estimate
	 * @{
	 *
	 * Estimates the range sigma
	 */

	LOG_FUNCTION_START("");

	/*
	 * We work in kcps rather than mcps as this helps keep within the
	 * confines of the 32 Fix1616 type.
	 */

	/* Q9.7 rates can exceed 65.536 MCPS. Keep conversions wide until
	 * after division, including the ratio's saturation below. */
	ambientRate_kcps =
		((uint64_t)pRangingMeasurementData->AmbientRateRtnMegaCps * 1000) >> 16;

	correctedSignalRate_mcps =
		pRangingMeasurementData->SignalRateRtnMegaCps;


	Status = VL53L0X_get_total_signal_rate(
		Dev, pRangingMeasurementData, &totalSignalRate_mcps);
	if (Status != VL53L0X_ERROR_NONE)
		return Status;
	Status = VL53L0X_get_total_xtalk_rate(
		Dev, pRangingMeasurementData, &xTalkCompRate_mcps);
	if (Status != VL53L0X_ERROR_NONE)
		return Status;


	/* Signal rate measurement provided by device is the
	 * peak signal rate, not average.
	 */
	peakSignalRate_kcps = ((uint64_t)totalSignalRate_mcps * 1000 + 0x8000) >> 16;
	xTalkCompRate_kcps = xTalkCompRate_mcps > cMaxXTalk_kcps / 1000 ?
		cMaxXTalk_kcps : xTalkCompRate_mcps * 1000;

	if (Status == VL53L0X_ERROR_NONE) {

		/* Calculate final range macro periods */
		finalRangeTimeoutMicroSecs = VL53L0X_GETDEVICESPECIFICPARAMETER(
			Dev, FinalRangeTimeoutMicroSecs);

		finalRangeVcselPCLKS = VL53L0X_GETDEVICESPECIFICPARAMETER(
			Dev, FinalRangeVcselPulsePeriod);

		finalRangeMacroPCLKS = VL53L0X_calc_timeout_mclks(
			Dev, finalRangeTimeoutMicroSecs, finalRangeVcselPCLKS);

		/* Calculate pre-range macro periods */
		preRangeTimeoutMicroSecs = VL53L0X_GETDEVICESPECIFICPARAMETER(
			Dev, PreRangeTimeoutMicroSecs);

		/* A cached shared clock alone contributes no PRE integration. */
		preRangeVcselPCLKS = (PALDevDataGet(Dev, SequenceConfig) & 0x40) ?
			VL53L0X_GETDEVICESPECIFICPARAMETER(Dev, PreRangeVcselPulsePeriod) : 0;

		preRangeMacroPCLKS = VL53L0X_calc_timeout_mclks(
			Dev, preRangeTimeoutMicroSecs, preRangeVcselPCLKS);
		/* An inactive pre-range step contributes no integration time. */
		if ((!preRangeMacroPCLKS && (preRangeTimeoutMicroSecs || preRangeVcselPCLKS)) ||
		    !finalRangeMacroPCLKS ||
		    preRangeMacroPCLKS > UINT16_MAX || finalRangeMacroPCLKS > UINT16_MAX)
			return VL53L0X_ERROR_INVALID_PARAMS;

		vcselWidth = 3;
		if (finalRangeVcselPCLKS == 8)
			vcselWidth = 2;


		peakVcselDuration_us = vcselWidth * 2048 *
			(preRangeMacroPCLKS + finalRangeMacroPCLKS);
		peakVcselDuration_us = (peakVcselDuration_us + 500)/1000;
		peakVcselDuration_us *= cPllPeriod_ps;
		peakVcselDuration_us = (peakVcselDuration_us + 500)/1000;

		/* Even a 200 ms budget can exceed 32 bits before rounding.
		 * Keep the Q24.8 product and the subsequent factor of 12 wide. */
		uint64_t signal_q8 = ((uint64_t)totalSignalRate_mcps + 128U) >> 8;
		vcselTotalEventsRtn = (signal_q8 * peakVcselDuration_us + 128U) >> 8;
	}

	if (Status != VL53L0X_ERROR_NONE) {
		LOG_FUNCTION_END(Status);
		return Status;
	}

	if (peakSignalRate_kcps == 0) {
		*pSigmaEstimate = cSigmaEstMax;
		*pDmax_mm = 0;
	} else {
		if (vcselTotalEventsRtn < 1)
			vcselTotalEventsRtn = 1;

		sigmaEstimateP1 = cPulseEffectiveWidth_centi_ns;

		/* ((FixPoint1616 << 16)* uint32)/uint32 = FixPoint1616 */
		ambientRatio = ((uint64_t)ambientRate_kcps << 16) / peakSignalRate_kcps;
		sigmaEstimateP2 = ambientRatio > cAmbToSignalRatioMax ?
			cAmbToSignalRatioMax : (FixPoint1616_t)ambientRatio;
		sigmaEstimateP2 *= cAmbientEffectiveWidth_centi_ns;

		sigmaEstimateP3 = 2 * isqrt64(vcselTotalEventsRtn * 12U);

		/* Preserve the entire 16-bit range before scaling to Q16.16. */
		deltaT_ps = (uint64_t)pRangingMeasurementData->RangeMilliMeter *
					cTOF_per_mm_ps;

		/*
		 * vcselRate - xtalkCompRate
		 * (uint32 << 16) - FixPoint1616 = FixPoint1616.
		 * Divide result by 1000 to convert to mcps.
		 * 500 is added to ensure rounding when integer division
		 * truncates.
		 */
		signalDifference = ((int64_t)peakSignalRate_kcps << 16) -
			2 * xTalkCompRate_kcps;
		if (signalDifference < 0)
			signalDifference = -signalDifference;
		diff1_mcps = (signalDifference + 500) / 1000;

		/* vcselRate + xtalkCompRate */
		diff2_mcps = (((uint64_t)peakSignalRate_kcps << 16) + 500) / 1000;

		/* The correction is a fraction. The peak is rounded to whole
		 * kcps, so a tiny signal can give a ratio just above unity. */
		xTalkCorrection = diff1_mcps >= diff2_mcps ? (1U << 16) :
			(uint32_t)(((uint64_t)diff1_mcps << 8) / diff2_mcps) << 8;

		if (pRangingMeasurementData->RangeStatus != 0) {
			pwMult = 1U << 16;
		} else {
			/* The flight time can exceed the pulse width. Keep both
			 * the corrected product and its square wide. Preserve the
			 * Q17.15 rounding used for short distances. */
			pwMult = deltaT_ps / cVcselPulseWidth_ps;
			pwMult *= (1U << 16) - xTalkCorrection;
			pwMult = (pwMult + c16BitRoundingParam) >> 16;
			pwMult = (pwMult + (1U << 16)) >> 1;
			pwMult = (pwMult * pwMult) >> 14;
		}

		/* Even a 16-bit range gives pwMult < 94^2 in Q16.16.
		 * Squaring the rounded width and converting its root back
		 * to Q16.16 both need more than 32 bits. */
		sqr1 = (pwMult * sigmaEstimateP1 + 0x8000) >> 16;
		sqr2 = (sigmaEstimateP2 + 0x8000) >> 16;
		sqrtResult_centi_ns = (uint64_t)isqrt64(sqr1 * sqr1 + sqr2 * sqr2) << 16;

		/*
		 * Note that the Speed Of Light is expressed in um per 1E-10
		 * seconds (2997) Therefore to get mm/ns we have to divide by
		 * 10000
		 */
		/* Weak signals can exceed 32 bits when scaling by the speed
		 * of light. Clip only after the rounded conversion. */
		sigmaEstRtn = (((sqrtResult_centi_ns+50)/100) /
				sigmaEstimateP3);
		sigmaEstRtn		 *= VL53L0X_SPEED_OF_LIGHT_IN_AIR;

		/* Add 5000 before dividing by 10000 to ensure rounding. */
		sigmaEstRtn		 += 5000;
		sigmaEstRtn		 /= 10000;

		if (sigmaEstRtn > cSigmaEstRtnMax) {
			/* Clip to prevent overflow. Will ensure safe
			 * max result. */
			sigmaEstRtn = cSigmaEstRtnMax;
		}
		finalRangeIntegrationTimeMilliSecs =
			integration_ms(preRangeTimeoutMicroSecs, finalRangeTimeoutMicroSecs);
		if (!finalRangeIntegrationTimeMilliSecs)
			return VL53L0X_ERROR_INVALID_PARAMS;

		/* sigmaEstRef = 1mm * 25ms/final range integration time (inc pre-range)
		 * sqrt(FixPoint1616/int) = FixPoint2408)
		 */
		sigmaEstRef =
			VL53L0X_isqrt((cDfltFinalRangeIntegrationTimeMilliSecs +
				finalRangeIntegrationTimeMilliSecs/2)/
				finalRangeIntegrationTimeMilliSecs);

		/* FixPoint2408 << 8 = FixPoint1616 */
		sigmaEstRef <<= 8;
		sigmaEstRef = (sigmaEstRef + 500)/1000;

		/* FixPoint1616 * FixPoint1616 = FixPoint3232 */
		sqr1 = sigmaEstRtn * sigmaEstRtn;
		/* FixPoint1616 * FixPoint1616 = FixPoint3232 */
		sqr2 = sigmaEstRef * sigmaEstRef;

		/* sqrt(FixPoint3232) = FixPoint1616 */
		sqrtResult = isqrt64(sqr1 + sqr2);
		/*
		 * Note that the Shift by 4 bits increases resolution prior to
		 * the sqrt, therefore the result must be shifted by 2 bits to
		 * the right to revert back to the FixPoint1616 format.
		 */

		sigmaEstimate	 = 1000 * sqrtResult;

		if ((peakSignalRate_kcps < 1) || (vcselTotalEventsRtn < 1) ||
				(sigmaEstimate > cSigmaEstMax)) {
				sigmaEstimate = cSigmaEstMax;
		}

		*pSigmaEstimate = (uint32_t)(sigmaEstimate);
		Status = VL53L0X_calc_dmax(
			Dev,
			totalSignalRate_mcps,
			correctedSignalRate_mcps,
			(FixPoint1616_t)pwMult,
			sigmaEstimateP1,
			sigmaEstimateP2,
			peakVcselDuration_us,
			pDmax_mm);
	}

	LOG_FUNCTION_END(Status);
	return Status;
}

/* Signal is Q16.16 MCPS, effective SPAD count is Q8.8. Saturate
 * before narrowing in case a sub-unit SPAD count amplifies the rate. */
FixPoint1616_t VL53L0X_signal_rate_per_spad(FixPoint1616_t signal,
	uint16_t spads_q8)
{
	uint64_t rate;
	if (!spads_q8)
		return 0;
	rate = ((uint64_t)signal << 8) / spads_q8;
	return rate > UINT32_MAX ? UINT32_MAX : (FixPoint1616_t)rate;
}

VL53L0X_Error VL53L0X_get_pal_range_status(VL53L0X_DEV Dev,
		uint8_t DeviceRangeStatus,
		FixPoint1616_t SignalRate,
		uint16_t EffectiveSpadRtnCount,
		VL53L0X_RangingMeasurementData_t *pRangingMeasurementData,
		uint8_t *pPalRangeStatus)
{
	VL53L0X_Error Status = VL53L0X_ERROR_NONE;
	uint8_t NoneFlag;
	uint8_t SigmaLimitflag = 0;
	uint8_t SignalRefClipflag = 0;
	uint8_t RangeIgnoreThresholdflag = 0;
	uint8_t SigmaLimitCheckEnable = 0;
	uint8_t SignalRateFinalRangeLimitCheckEnable = 0;
	uint8_t SignalRefClipLimitCheckEnable = 0;
	uint8_t RangeIgnoreThresholdLimitCheckEnable = 0;
	FixPoint1616_t SigmaEstimate = 0;
	FixPoint1616_t SigmaLimitValue;
	FixPoint1616_t SignalRefClipValue;
	FixPoint1616_t RangeIgnoreThresholdValue;
	FixPoint1616_t SignalRatePerSpad;
	uint8_t DeviceRangeStatusInternal = 0;
	uint16_t tmpWord = 0;
	uint8_t Temp8;
	uint32_t Dmax_mm = 0;
	FixPoint1616_t LastSignalRefMcps;

	LOG_FUNCTION_START("");


	/*
	 * VL53L0X has a good ranging when the value of the
	 * DeviceRangeStatus = 11. This function will replace the value 0 with
	 * the value 11 in the DeviceRangeStatus.
	 * In addition, the SigmaEstimator is not included in the VL53L0X
	 * DeviceRangeStatus, this will be added in the PalRangeStatus.
	 */

	DeviceRangeStatusInternal = ((DeviceRangeStatus & 0x78) >> 3);
	/* The estimator runs before the final PAL status is available. Use
	 * this shot's hardware result, never the caller's previous output. */
	pRangingMeasurementData->RangeStatus = DeviceRangeStatusInternal == 11 ? 0 : 255;

	if (DeviceRangeStatusInternal == 0 ||
		DeviceRangeStatusInternal == 5 ||
		DeviceRangeStatusInternal == 7 ||
		DeviceRangeStatusInternal == 12 ||
		DeviceRangeStatusInternal == 13 ||
		DeviceRangeStatusInternal == 14 ||
		DeviceRangeStatusInternal == 15
			) {
		NoneFlag = 1;
	} else {
		NoneFlag = 0;
	}

	/*
	 * Check if Sigma limit is enabled, if yes then do comparison with limit
	 * value and put the result back into pPalRangeStatus.
	 */
	if (Status == VL53L0X_ERROR_NONE)
		Status =  VL53L0X_GetLimitCheckEnable(Dev,
			VL53L0X_CHECKENABLE_SIGMA_FINAL_RANGE,
			&SigmaLimitCheckEnable);

	if ((SigmaLimitCheckEnable != 0) && (Status == VL53L0X_ERROR_NONE)) {
		/*
		* compute the Sigma and check with limit
		*/
		Status = VL53L0X_calc_sigma_estimate(
			Dev,
			pRangingMeasurementData,
			&SigmaEstimate,
			&Dmax_mm);
		if (Status == VL53L0X_ERROR_NONE)
			pRangingMeasurementData->RangeDMaxMilliMeter =
				Dmax_mm > UINT16_MAX ? UINT16_MAX : (uint16_t)Dmax_mm;

		if (Status == VL53L0X_ERROR_NONE) {
			Status = VL53L0X_GetLimitCheckValue(Dev,
				VL53L0X_CHECKENABLE_SIGMA_FINAL_RANGE,
				&SigmaLimitValue);
			if (Status != VL53L0X_ERROR_NONE)
				return Status;

			if ((SigmaLimitValue > 0) &&
				(SigmaEstimate > SigmaLimitValue))
					/* Limit Fail */
					SigmaLimitflag = 1;
		}
	}

	/*
	 * Check if Signal ref clip limit is enabled, if yes then do comparison
	 * with limit value and put the result back into pPalRangeStatus.
	 */
	if (Status == VL53L0X_ERROR_NONE)
		Status =  VL53L0X_GetLimitCheckEnable(Dev,
				VL53L0X_CHECKENABLE_SIGNAL_REF_CLIP,
				&SignalRefClipLimitCheckEnable);

	if ((SignalRefClipLimitCheckEnable != 0) &&
			(Status == VL53L0X_ERROR_NONE)) {

		Status = VL53L0X_GetLimitCheckValue(Dev,
				VL53L0X_CHECKENABLE_SIGNAL_REF_CLIP,
				&SignalRefClipValue);

		/* Read LastSignalRefMcps from device */
		if (Status == VL53L0X_ERROR_NONE)
			Status = VL53L0X_WrByte(Dev, 0xFF, 0x01);

		if (Status == VL53L0X_ERROR_NONE)
			Status = VL53L0X_RdWord(Dev,
				VL53L0X_REG_RESULT_PEAK_SIGNAL_RATE_REF,
				&tmpWord);

		if (Status == VL53L0X_ERROR_NONE)
			Status = VL53L0X_WrByte(Dev, 0xFF, 0x00);

		if (Status != VL53L0X_ERROR_NONE)
			return Status;
		LastSignalRefMcps = VL53L0X_FIXPOINT97TOFIXPOINT1616(tmpWord);
		PALDevDataSet(Dev, LastSignalRefMcps, LastSignalRefMcps);

		if ((SignalRefClipValue > 0) &&
				(LastSignalRefMcps > SignalRefClipValue)) {
			/* Limit Fail */
			SignalRefClipflag = 1;
		}
	}

	/*
	 * Compare the signal per effective SPAD to the ignore threshold.
	 */
	if (Status == VL53L0X_ERROR_NONE)
		Status =  VL53L0X_GetLimitCheckEnable(Dev,
				VL53L0X_CHECKENABLE_RANGE_IGNORE_THRESHOLD,
				&RangeIgnoreThresholdLimitCheckEnable);

	if ((RangeIgnoreThresholdLimitCheckEnable != 0) &&
			(Status == VL53L0X_ERROR_NONE)) {

		SignalRatePerSpad = VL53L0X_signal_rate_per_spad(
			SignalRate, EffectiveSpadRtnCount);

		Status = VL53L0X_GetLimitCheckValue(Dev,
				VL53L0X_CHECKENABLE_RANGE_IGNORE_THRESHOLD,
				&RangeIgnoreThresholdValue);
		if (Status != VL53L0X_ERROR_NONE)
			return Status;

		if ((RangeIgnoreThresholdValue > 0) &&
			(SignalRatePerSpad < RangeIgnoreThresholdValue)) {
			/* Limit Fail add 2^6 to range status */
			RangeIgnoreThresholdflag = 1;
		}
	}

	if (Status == VL53L0X_ERROR_NONE) {
		if (NoneFlag == 1) {
			*pPalRangeStatus = 255;	 /* NONE */
		} else if (DeviceRangeStatusInternal == 1 ||
					DeviceRangeStatusInternal == 2 ||
					DeviceRangeStatusInternal == 3) {
			*pPalRangeStatus = 5; /* HW fail */
		} else if (DeviceRangeStatusInternal == 6 ||
					DeviceRangeStatusInternal == 9) {
			*pPalRangeStatus = 4;  /* Phase fail */
		} else if (DeviceRangeStatusInternal == 8 ||
					DeviceRangeStatusInternal == 10 ||
					SignalRefClipflag == 1) {
			*pPalRangeStatus = 3;  /* Min range */
		} else if (DeviceRangeStatusInternal == 4 ||
					RangeIgnoreThresholdflag == 1) {
			*pPalRangeStatus = 2;  /* Signal Fail */
		} else if (SigmaLimitflag == 1) {
			*pPalRangeStatus = 1;  /* Sigma	 Fail */
		} else {
			*pPalRangeStatus = 0; /* Range Valid */
		}
	}

	/* Do not consume an unset PAL status or overwrite a timing error
	 * with a successful limit-check query. */
	if (Status != VL53L0X_ERROR_NONE)
		return Status;
	/* DMAX only relevant during range error */
	if (*pPalRangeStatus == 0 || !SigmaLimitCheckEnable)
		pRangingMeasurementData->RangeDMaxMilliMeter = 0;

	/* fill the Limit Check Status */

	Status =  VL53L0X_GetLimitCheckEnable(Dev,
			VL53L0X_CHECKENABLE_SIGNAL_RATE_FINAL_RANGE,
			&SignalRateFinalRangeLimitCheckEnable);

	if (Status == VL53L0X_ERROR_NONE) {
		/* Publish only a completed shot. A shot without estimation
		 * must invalidate any previous value across a re-enable. */
		PALDevDataSet(Dev, SigmaEstimate, SigmaEstimate);
		if ((SigmaLimitCheckEnable == 0) || (SigmaLimitflag == 1))
			Temp8 = 1;
		else
			Temp8 = 0;
		VL53L0X_SETARRAYPARAMETERFIELD(Dev, LimitChecksStatus,
				VL53L0X_CHECKENABLE_SIGMA_FINAL_RANGE, Temp8);

		if ((DeviceRangeStatusInternal == 4) ||
				(SignalRateFinalRangeLimitCheckEnable == 0))
			Temp8 = 1;
		else
			Temp8 = 0;
		VL53L0X_SETARRAYPARAMETERFIELD(Dev, LimitChecksStatus,
				VL53L0X_CHECKENABLE_SIGNAL_RATE_FINAL_RANGE,
				Temp8);

		if ((SignalRefClipLimitCheckEnable == 0) ||
					(SignalRefClipflag == 1))
			Temp8 = 1;
		else
			Temp8 = 0;

		VL53L0X_SETARRAYPARAMETERFIELD(Dev, LimitChecksStatus,
				VL53L0X_CHECKENABLE_SIGNAL_REF_CLIP, Temp8);

		if ((RangeIgnoreThresholdLimitCheckEnable == 0) ||
				(RangeIgnoreThresholdflag == 1))
			Temp8 = 1;
		else
			Temp8 = 0;

		VL53L0X_SETARRAYPARAMETERFIELD(Dev, LimitChecksStatus,
				VL53L0X_CHECKENABLE_RANGE_IGNORE_THRESHOLD,
				Temp8);
		/* The part reports a common no-target result, not a separate
		 * failure code for each switch in MSRC_CONFIG_CONTROL. */
		Temp8 = DeviceRangeStatusInternal == VL53L0X_DEVICEERROR_MSRCNOTARGET;
		VL53L0X_SETARRAYPARAMETERFIELD(Dev, LimitChecksStatus,
			VL53L0X_CHECKENABLE_SIGNAL_RATE_MSRC, Temp8);
		VL53L0X_SETARRAYPARAMETERFIELD(Dev, LimitChecksStatus,
			VL53L0X_CHECKENABLE_SIGNAL_RATE_PRE_RANGE, Temp8);
	}

	LOG_FUNCTION_END(Status);
	return Status;

}
