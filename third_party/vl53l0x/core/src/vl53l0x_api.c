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
#include "vl53l0x_tuning.h"
#include "vl53l0x_interrupt_threshold_settings.h"
#include "vl53l0x_api_core.h"
#include "vl53l0x_api_calibration.h"
#include "vl53l0x_api_strings.h"

#ifndef __KERNEL__
#include <stdlib.h>
#endif
#define LOG_FUNCTION_START(fmt, ...) \
	_LOG_FUNCTION_START(TRACE_MODULE_API, fmt, ##__VA_ARGS__)
#define LOG_FUNCTION_END(status, ...) \
	_LOG_FUNCTION_END(TRACE_MODULE_API, status, ##__VA_ARGS__)
#define LOG_FUNCTION_END_FMT(status, fmt, ...) \
	_LOG_FUNCTION_END_FMT(TRACE_MODULE_API, status, fmt, ##__VA_ARGS__)

#ifdef VL53L0X_LOG_ENABLE
#define trace_print(level, ...) trace_print_module_function(TRACE_MODULE_API, \
	level, TRACE_FUNCTION_NONE, ##__VA_ARGS__)
#endif

/* Group PAL General Functions */

VL53L0X_Error VL53L0X_GetVersion(VL53L0X_Version_t *pVersion)
{
	VL53L0X_Error Status = VL53L0X_ERROR_NONE;
	LOG_FUNCTION_START("");

	pVersion->major = VL53L0X_IMPLEMENTATION_VER_MAJOR;
	pVersion->minor = VL53L0X_IMPLEMENTATION_VER_MINOR;
	pVersion->build = VL53L0X_IMPLEMENTATION_VER_SUB;

	pVersion->revision = VL53L0X_IMPLEMENTATION_VER_REVISION;

	LOG_FUNCTION_END(Status);
	return Status;
}

VL53L0X_Error VL53L0X_GetPalSpecVersion(VL53L0X_Version_t *pPalSpecVersion)
{
	VL53L0X_Error Status = VL53L0X_ERROR_NONE;

	LOG_FUNCTION_START("");

	pPalSpecVersion->major = VL53L0X_SPECIFICATION_VER_MAJOR;
	pPalSpecVersion->minor = VL53L0X_SPECIFICATION_VER_MINOR;
	pPalSpecVersion->build = VL53L0X_SPECIFICATION_VER_SUB;

	pPalSpecVersion->revision = VL53L0X_SPECIFICATION_VER_REVISION;

	LOG_FUNCTION_END(Status);
	return Status;
}

VL53L0X_Error VL53L0X_GetProductRevision(VL53L0X_DEV Dev,
	uint8_t *pProductRevisionMajor, uint8_t *pProductRevisionMinor)
{
	VL53L0X_Error Status = VL53L0X_ERROR_NONE;
	uint8_t revision_id;

	LOG_FUNCTION_START("");

	Status = VL53L0X_RdByte(Dev, VL53L0X_REG_IDENTIFICATION_REVISION_ID,
		&revision_id);
	*pProductRevisionMajor = 1;
	*pProductRevisionMinor = (revision_id & 0xF0) >> 4;

	LOG_FUNCTION_END(Status);
	return Status;

}

VL53L0X_Error VL53L0X_GetDeviceInfo(VL53L0X_DEV Dev,
	VL53L0X_DeviceInfo_t *pVL53L0X_DeviceInfo)
{
	VL53L0X_Error Status = VL53L0X_ERROR_NONE;
	LOG_FUNCTION_START("");

	Status = VL53L0X_get_device_info(Dev, pVL53L0X_DeviceInfo);

	LOG_FUNCTION_END(Status);
	return Status;
}

VL53L0X_Error VL53L0X_GetDeviceErrorStatus(VL53L0X_DEV Dev,
	VL53L0X_DeviceError *pDeviceErrorStatus)
{
	VL53L0X_Error Status = VL53L0X_ERROR_NONE;
	uint8_t RangeStatus;

	LOG_FUNCTION_START("");

	Status = VL53L0X_RdByte(Dev, VL53L0X_REG_RESULT_RANGE_STATUS,
		&RangeStatus);

	*pDeviceErrorStatus = (VL53L0X_DeviceError)((RangeStatus & 0x78) >> 3);

	LOG_FUNCTION_END(Status);
	return Status;
}


VL53L0X_Error VL53L0X_GetDeviceErrorString(VL53L0X_DeviceError ErrorCode,
	char *pDeviceErrorString)
{
	VL53L0X_Error Status = VL53L0X_ERROR_NONE;

	LOG_FUNCTION_START("");

	Status = VL53L0X_get_device_error_string(ErrorCode, pDeviceErrorString);

	LOG_FUNCTION_END(Status);
	return Status;
}

VL53L0X_Error VL53L0X_GetRangeStatusString(uint8_t RangeStatus,
	char *pRangeStatusString)
{
	VL53L0X_Error Status = VL53L0X_ERROR_NONE;
	LOG_FUNCTION_START("");

	Status = VL53L0X_get_range_status_string(RangeStatus,
		pRangeStatusString);

	LOG_FUNCTION_END(Status);
	return Status;
}

VL53L0X_Error VL53L0X_GetPalErrorString(VL53L0X_Error PalErrorCode,
	char *pPalErrorString)
{
	VL53L0X_Error Status = VL53L0X_ERROR_NONE;
	LOG_FUNCTION_START("");

	Status = VL53L0X_get_pal_error_string(PalErrorCode, pPalErrorString);

	LOG_FUNCTION_END(Status);
	return Status;
}

VL53L0X_Error VL53L0X_GetPalStateString(VL53L0X_State PalStateCode,
	char *pPalStateString)
{
	VL53L0X_Error Status = VL53L0X_ERROR_NONE;
	LOG_FUNCTION_START("");

	Status = VL53L0X_get_pal_state_string(PalStateCode, pPalStateString);

	LOG_FUNCTION_END(Status);
	return Status;
}

VL53L0X_Error VL53L0X_GetPalState(VL53L0X_DEV Dev, VL53L0X_State *pPalState)
{
	VL53L0X_Error Status = VL53L0X_ERROR_NONE;
	LOG_FUNCTION_START("");

	*pPalState = PALDevDataGet(Dev, PalState);

	LOG_FUNCTION_END(Status);
	return Status;
}

/* In single-shot mode the result registers belong to the caller until
 * it consumes that shot or explicitly stops it. */
static int single_pending(VL53L0X_DEV Dev)
{
	return PALDevDataGet(Dev, PalState) == VL53L0X_STATE_RUNNING &&
		PALDevDataGet(Dev, CurrentParameters).DeviceMode ==
			VL53L0X_DEVICEMODE_SINGLE_RANGING;
}

/* Only reset or full calibration can leave a calibration error. Never
 * re-initialize a sensor underneath an active continuous acquisition. */
static VL53L0X_Error configuration_status(VL53L0X_DEV Dev)
{
	VL53L0X_State state = PALDevDataGet(Dev, PalState);

	if (Dev->io_error)
		return VL53L0X_ERROR_CONTROL_INTERFACE;
	if (state == VL53L0X_STATE_UNKNOWN || state == VL53L0X_STATE_ERROR ||
			state == VL53L0X_STATE_RUNNING)
		return VL53L0X_ERROR_INVALID_COMMAND;
	return VL53L0X_ERROR_NONE;
}

VL53L0X_Error VL53L0X_SetPowerMode(VL53L0X_DEV Dev, VL53L0X_PowerModes PowerMode)
{
	VL53L0X_Error Status = VL53L0X_ERROR_NONE;
	LOG_FUNCTION_START("");

	Status = configuration_status(Dev);
	if (Status != VL53L0X_ERROR_NONE)
		return Status;

	/* Only level1 of Power mode exists */
	if ((PowerMode != VL53L0X_POWERMODE_STANDBY_LEVEL1)
		&& (PowerMode != VL53L0X_POWERMODE_IDLE_LEVEL1)) {
		Status = VL53L0X_ERROR_MODE_NOT_SUPPORTED;
	} else if (PowerMode == VL53L0X_POWERMODE_STANDBY_LEVEL1) {
		/* set the standby level1 of power mode */
		Status = VL53L0X_WrByte(Dev, 0x80, 0x00);
		if (Status == VL53L0X_ERROR_NONE) {
			/* Set PAL State to standby */
			PALDevDataSet(Dev, PalState, VL53L0X_STATE_STANDBY);
			PALDevDataSet(Dev, PowerMode,
				VL53L0X_POWERMODE_STANDBY_LEVEL1);
		}

	} else {
		/* VL53L0X_POWERMODE_IDLE_LEVEL1 */
		Status = VL53L0X_WrByte(Dev, 0x80, 0x00);
		if (Status == VL53L0X_ERROR_NONE)
			Status = VL53L0X_StaticInit(Dev);

		if (Status == VL53L0X_ERROR_NONE)
			PALDevDataSet(Dev, PowerMode,
				VL53L0X_POWERMODE_IDLE_LEVEL1);

	}

	LOG_FUNCTION_END(Status);
	return Status;
}

VL53L0X_Error VL53L0X_GetPowerMode(VL53L0X_DEV Dev, VL53L0X_PowerModes *pPowerMode)
{
	VL53L0X_Error Status = VL53L0X_ERROR_NONE;
	uint8_t Byte;
	LOG_FUNCTION_START("");

	/* Only level1 of Power mode exists */
	Status = VL53L0X_RdByte(Dev, 0x80, &Byte);

	if (Status == VL53L0X_ERROR_NONE) {
		if (Byte == 1) {
			PALDevDataSet(Dev, PowerMode,
				VL53L0X_POWERMODE_IDLE_LEVEL1);
		} else {
			PALDevDataSet(Dev, PowerMode,
				VL53L0X_POWERMODE_STANDBY_LEVEL1);
		}
	}

	LOG_FUNCTION_END(Status);
	return Status;
}

VL53L0X_Error VL53L0X_SetOffsetCalibrationDataMicroMeter(VL53L0X_DEV Dev,
	int32_t OffsetCalibrationDataMicroMeter)
{
	if (single_pending(Dev))
		return VL53L0X_ERROR_INVALID_COMMAND;

	VL53L0X_Error Status = VL53L0X_ERROR_NONE;
	LOG_FUNCTION_START("");

	Status = VL53L0X_set_offset_calibration_data_micro_meter(Dev,
		OffsetCalibrationDataMicroMeter);

	LOG_FUNCTION_END(Status);
	return Status;
}

VL53L0X_Error VL53L0X_GetOffsetCalibrationDataMicroMeter(VL53L0X_DEV Dev,
	int32_t *pOffsetCalibrationDataMicroMeter)
{
	VL53L0X_Error Status = VL53L0X_ERROR_NONE;
	LOG_FUNCTION_START("");

	Status = VL53L0X_get_offset_calibration_data_micro_meter(Dev,
		pOffsetCalibrationDataMicroMeter);

	LOG_FUNCTION_END(Status);
	return Status;
}

/* Disabled settings can stage a rate. Only active hardware compensation
 * requires a nonzero value representable by the Q3.13 register. */
static int valid_xtalk(uint16_t gain, uint8_t enabled, FixPoint1616_t rate)
{
	return !enabled || gain != 1000 || (rate >= 8U && rate < (8U << 16));
}

/* Commit the pair in one write and keep the Q16.16 rate for software. */
static VL53L0X_Error set_xtalk(VL53L0X_DEV Dev, uint16_t gain,
		uint8_t enabled, FixPoint1616_t rate)
{
	VL53L0X_Error status;
	uint16_t value = 0;

	if (!valid_xtalk(gain, enabled, rate))
		return VL53L0X_ERROR_INVALID_PARAMS;
	if (enabled && gain == 1000)
		value = VL53L0X_FIXPOINT1616TOFIXPOINT313(rate);
	status = VL53L0X_WrWord(Dev,
		VL53L0X_REG_CROSSTALK_COMPENSATION_PEAK_RATE_MCPS, value);
	if (status == VL53L0X_ERROR_NONE) {
		VL53L0X_SETPARAMETERFIELD(Dev, XTalkCompensationRateMegaCps, rate);
		VL53L0X_SETPARAMETERFIELD(Dev, XTalkCompensationEnable, !!enabled);
	}
	return status;
}

VL53L0X_Error VL53L0X_SetLinearityCorrectiveGain(VL53L0X_DEV Dev,
	int16_t LinearityCorrectiveGain)
{
	if (single_pending(Dev))
		return VL53L0X_ERROR_INVALID_COMMAND;

	VL53L0X_Error Status = VL53L0X_ERROR_NONE;
	LOG_FUNCTION_START("");

	if ((LinearityCorrectiveGain < 0) || (LinearityCorrectiveGain > 1000))
		Status = VL53L0X_ERROR_INVALID_PARAMS;
	else if (LinearityCorrectiveGain != PALDevDataGet(Dev, LinearityCorrectiveGain)) {
		/* Software correction needs the uncorrected signal. Restore the
		 * enabled rate when handing compensation back to the device. */
		Status = set_xtalk(Dev, LinearityCorrectiveGain,
			PALDevDataGet(Dev, CurrentParameters).XTalkCompensationEnable,
			PALDevDataGet(Dev, CurrentParameters).XTalkCompensationRateMegaCps);
	}

	if (Status == VL53L0X_ERROR_NONE)
		PALDevDataSet(Dev, LinearityCorrectiveGain,
			LinearityCorrectiveGain);

	LOG_FUNCTION_END(Status);
	return Status;
}

VL53L0X_Error VL53L0X_GetLinearityCorrectiveGain(VL53L0X_DEV Dev,
	uint16_t *pLinearityCorrectiveGain)
{
	VL53L0X_Error Status = VL53L0X_ERROR_NONE;
	LOG_FUNCTION_START("");

	*pLinearityCorrectiveGain = PALDevDataGet(Dev, LinearityCorrectiveGain);

	LOG_FUNCTION_END(Status);
	return Status;
}

VL53L0X_Error VL53L0X_SetGroupParamHold(VL53L0X_DEV Dev, uint8_t GroupParamHold)
{
	VL53L0X_Error Status = VL53L0X_ERROR_NOT_IMPLEMENTED;
	LOG_FUNCTION_START("");

	/* not implemented on VL53L0X */

	LOG_FUNCTION_END(Status);
	return Status;
}

VL53L0X_Error VL53L0X_GetUpperLimitMilliMeter(VL53L0X_DEV Dev,
	uint16_t *pUpperLimitMilliMeter)
{
	VL53L0X_Error Status = VL53L0X_ERROR_NOT_IMPLEMENTED;
	LOG_FUNCTION_START("");

	/* not implemented on VL53L0X */

	LOG_FUNCTION_END(Status);
	return Status;
}

VL53L0X_Error VL53L0X_GetTotalSignalRate(VL53L0X_DEV Dev,
	FixPoint1616_t *pTotalSignalRate)
{
	VL53L0X_Error Status = VL53L0X_ERROR_NONE;
	VL53L0X_RangingMeasurementData_t LastRangeDataBuffer;

	LOG_FUNCTION_START("");

	LastRangeDataBuffer = PALDevDataGet(Dev, LastRangeMeasure);

	Status = VL53L0X_get_total_signal_rate(
		Dev, &LastRangeDataBuffer, pTotalSignalRate);

	LOG_FUNCTION_END(Status);
	return Status;
}

/* End Group PAL General Functions */

/* Group PAL Init Functions */
VL53L0X_Error VL53L0X_SetDeviceAddress(VL53L0X_DEV Dev, uint8_t DeviceAddress)
{
	if (single_pending(Dev))
		return VL53L0X_ERROR_INVALID_COMMAND;

	VL53L0X_Error Status = VL53L0X_ERROR_NONE;
	LOG_FUNCTION_START("");

	Status = VL53L0X_WrByte(Dev, VL53L0X_REG_I2C_SLAVE_DEVICE_ADDRESS,
		DeviceAddress / 2);

	LOG_FUNCTION_END(Status);
	return Status;
}

VL53L0X_Error VL53L0X_DataInit(VL53L0X_DEV Dev)
{
	VL53L0X_Error Status = VL53L0X_ERROR_NONE;
	VL53L0X_DeviceParameters_t CurrentParameters = {0};
	int i;
	uint8_t StopVariable;

	LOG_FUNCTION_START("");

	Status = configuration_status(Dev);
	if (Status != VL53L0X_ERROR_NONE)
		return Status;

	PALDevDataSet(Dev, RangeResultState, VL53L0X_RESULT_DISCARDED);

	/* by default the I2C is running at 1V8 if you want to change it you
	 * need to include this define at compilation level. */
#ifdef USE_I2C_2V8
	Status = VL53L0X_UpdateByte(Dev,
		VL53L0X_REG_VHV_CONFIG_PAD_SCL_SDA__EXTSUP_HV,
		0xFE,
		0x01);
#endif

	/* Set I2C standard mode */
	if (Status == VL53L0X_ERROR_NONE)
		Status = VL53L0X_WrByte(Dev, 0x88, 0x00);

	VL53L0X_SETDEVICESPECIFICPARAMETER(Dev, ReadDataFromDeviceDone, 0);

#ifdef USE_IQC_STATION
	if (Status == VL53L0X_ERROR_NONE)
		Status = VL53L0X_apply_offset_adjustment(Dev);
#endif

	/* Default value is 1000 for Linearity Corrective Gain */
	PALDevDataSet(Dev, LinearityCorrectiveGain, 1000);

	/* Dmax default Parameter */
	PALDevDataSet(Dev, DmaxCalRangeMilliMeter, 400);
	PALDevDataSet(Dev, DmaxCalSignalRateRtnMegaCps,
		(FixPoint1616_t)((0x00016B85))); /* 1.42 No Cover Glass*/

	/* Set Default static parameters
	 *set first temporary values 9.44MHz * 65536 = 618660 */
	VL53L0X_SETDEVICESPECIFICPARAMETER(Dev, OscFrequencyMHz, 618660);

	/* No known requests before the first hardware readback. */
	VL53L0X_SETPARAMETERFIELD(Dev, XTalkCompensationRateMegaCps, 0);
	VL53L0X_SETPARAMETERFIELD(Dev, MeasurementTimingBudgetMicroSeconds, 0);

	/* Get default parameters before writing the initialization sequence. */
	if (Status != VL53L0X_ERROR_NONE)
		return Status;
	Status = VL53L0X_GetDeviceParameters(Dev, &CurrentParameters);
	if (Status != VL53L0X_ERROR_NONE)
		return Status;
	CurrentParameters.DeviceMode = VL53L0X_DEVICEMODE_SINGLE_RANGING;
	CurrentParameters.HistogramMode = VL53L0X_HISTOGRAMMODE_DISABLED;
	/* A zero Q9.7 register disables this check. Seed the 0.25 MCPS
	 * default before the first enable, even on a freshly reset part. */
	CurrentParameters.LimitChecksValue[VL53L0X_CHECKENABLE_SIGNAL_RATE_FINAL_RANGE] =
		1U << 14;
	PALDevDataSet(Dev, CurrentParameters, CurrentParameters);

	/* Sigma estimator variable */
	PALDevDataSet(Dev, SigmaEstRefArray, 100);
	PALDevDataSet(Dev, SigmaEstEffPulseWidth, 900);
	PALDevDataSet(Dev, SigmaEstEffAmbWidth, 500);
	PALDevDataSet(Dev, targetRefRate, 0x0A00); /* 20 MCPS in 9:7 format */

	/* Use internal default settings */
	PALDevDataSet(Dev, UseInternalTuningSettings, 1);

	Status |= VL53L0X_WrByte(Dev, 0x80, 0x01);
	Status |= VL53L0X_WrByte(Dev, 0xFF, 0x01);
	Status |= VL53L0X_WrByte(Dev, 0x00, 0x00);
	Status |= VL53L0X_RdByte(Dev, 0x91, &StopVariable);
	PALDevDataSet(Dev, StopVariable, StopVariable);
	Status |= VL53L0X_WrByte(Dev, 0x00, 0x01);
	Status |= VL53L0X_WrByte(Dev, 0xFF, 0x00);
	Status |= VL53L0X_WrByte(Dev, 0x80, 0x00);

	/* Enable all check */
	for (i = 0; i < VL53L0X_CHECKENABLE_NUMBER_OF_CHECKS; i++) {
		if (Status == VL53L0X_ERROR_NONE)
			Status |= VL53L0X_SetLimitCheckEnable(Dev, i, 1);
		else
			break;

	}

	/* Disable the following checks */
	if (Status == VL53L0X_ERROR_NONE)
		Status = VL53L0X_SetLimitCheckEnable(Dev,
			VL53L0X_CHECKENABLE_SIGNAL_REF_CLIP, 0);

	if (Status == VL53L0X_ERROR_NONE)
		Status = VL53L0X_SetLimitCheckEnable(Dev,
			VL53L0X_CHECKENABLE_RANGE_IGNORE_THRESHOLD, 0);

	if (Status == VL53L0X_ERROR_NONE)
		Status = VL53L0X_SetLimitCheckEnable(Dev,
			VL53L0X_CHECKENABLE_SIGNAL_RATE_MSRC, 0);

	if (Status == VL53L0X_ERROR_NONE)
		Status = VL53L0X_SetLimitCheckEnable(Dev,
			VL53L0X_CHECKENABLE_SIGNAL_RATE_PRE_RANGE, 0);

	/* Limit default values */
	if (Status == VL53L0X_ERROR_NONE) {
		Status = VL53L0X_SetLimitCheckValue(Dev,
			VL53L0X_CHECKENABLE_SIGMA_FINAL_RANGE,
				(FixPoint1616_t)(18 * 65536));
	}
	if (Status == VL53L0X_ERROR_NONE) {
		Status = VL53L0X_SetLimitCheckValue(Dev,
			VL53L0X_CHECKENABLE_SIGNAL_REF_CLIP,
				(FixPoint1616_t)(35 * 65536));
	}

	if (Status == VL53L0X_ERROR_NONE) {
		Status = VL53L0X_SetLimitCheckValue(Dev,
			VL53L0X_CHECKENABLE_RANGE_IGNORE_THRESHOLD,
				(FixPoint1616_t)(0 * 65536));
	}

	if (Status == VL53L0X_ERROR_NONE) {

		PALDevDataSet(Dev, SequenceConfig, 0xFF);
		Status = VL53L0X_WrByte(Dev, VL53L0X_REG_SYSTEM_SEQUENCE_CONFIG,
			0xFF);

		/* Set PAL state to tell that we are waiting for call to
		 * VL53L0X_StaticInit */
		PALDevDataSet(Dev, PalState, VL53L0X_STATE_WAIT_STATICINIT);
	}

	if (Status == VL53L0X_ERROR_NONE)
		VL53L0X_SETDEVICESPECIFICPARAMETER(Dev, RefSpadsInitialised, 0);


	LOG_FUNCTION_END(Status);
	return Status;
}

VL53L0X_Error VL53L0X_SetTuningSettingBuffer(VL53L0X_DEV Dev,
	uint8_t *pTuningSettingBuffer, uint8_t UseInternalTuningSettings)
{
	if (single_pending(Dev))
		return VL53L0X_ERROR_INVALID_COMMAND;

	VL53L0X_Error Status = VL53L0X_ERROR_NONE;

	LOG_FUNCTION_START("");

	if (UseInternalTuningSettings == 1) {
		/* Force use internal settings */
		PALDevDataSet(Dev, UseInternalTuningSettings, 1);
	} else {

		/* check that the first byte is not 0 */
		if (*pTuningSettingBuffer != 0) {
			PALDevDataSet(Dev, pTuningSettingsPointer,
				pTuningSettingBuffer);
			PALDevDataSet(Dev, UseInternalTuningSettings, 0);

		} else {
			Status = VL53L0X_ERROR_INVALID_PARAMS;
		}
	}

	LOG_FUNCTION_END(Status);
	return Status;
}

VL53L0X_Error VL53L0X_GetTuningSettingBuffer(VL53L0X_DEV Dev,
	uint8_t **ppTuningSettingBuffer, uint8_t *pUseInternalTuningSettings)
{
	VL53L0X_Error Status = VL53L0X_ERROR_NONE;

	LOG_FUNCTION_START("");

	*ppTuningSettingBuffer = PALDevDataGet(Dev, pTuningSettingsPointer);
	*pUseInternalTuningSettings = PALDevDataGet(Dev,
		UseInternalTuningSettings);

	LOG_FUNCTION_END(Status);
	return Status;
}

VL53L0X_Error VL53L0X_StaticInit(VL53L0X_DEV Dev)
{
	VL53L0X_Error Status = VL53L0X_ERROR_NONE;
	VL53L0X_DeviceParameters_t CurrentParameters = {0};
	uint8_t *pTuningSettingBuffer;
	uint16_t tempword = 0;
	uint8_t tempbyte = 0;
	uint8_t UseInternalTuningSettings = 0;
	uint32_t count = 0;
	uint8_t ApertureSpads = 0;
	uint8_t vcselPulsePeriodPCLK;
	uint32_t seqTimeoutMicroSecs;

	LOG_FUNCTION_START("");

	Status = configuration_status(Dev);
	if (Status != VL53L0X_ERROR_NONE)
		return Status;

	PALDevDataSet(Dev, RangeResultState, VL53L0X_RESULT_DISCARDED);
	Status = VL53L0X_get_info_from_device(Dev, 1);
	if (Status != VL53L0X_ERROR_NONE)
		return Status; /* Do not overwrite an NVM strobe timeout. */

	/* set the ref spad from NVM */
	count	= (uint32_t)VL53L0X_GETDEVICESPECIFICPARAMETER(Dev,
		ReferenceSpadCount);
	ApertureSpads = VL53L0X_GETDEVICESPECIFICPARAMETER(Dev,
		ReferenceSpadType);

	/* SPAD management performs a ranging measurement. At this point
	 * neither VCSEL periods nor integration times have been loaded. */
	if (ApertureSpads > 1 || !count || count > (ApertureSpads ? 32U : 12U))
		return VL53L0X_ERROR_REF_SPAD_INIT;
	Status = VL53L0X_set_reference_spads(Dev, count, ApertureSpads);


	/* Initialize tuning settings buffer to prevent compiler warning. */
	pTuningSettingBuffer = DefaultTuningSettings;

	if (Status == VL53L0X_ERROR_NONE) {
		UseInternalTuningSettings = PALDevDataGet(Dev,
			UseInternalTuningSettings);

		if (UseInternalTuningSettings == 0)
			pTuningSettingBuffer = PALDevDataGet(Dev,
				pTuningSettingsPointer);
		else
			pTuningSettingBuffer = DefaultTuningSettings;

	}

	if (Status == VL53L0X_ERROR_NONE)
		Status = VL53L0X_load_tuning_settings(Dev, pTuningSettingBuffer);


	/* Set interrupt config to new sample ready */
	if (Status == VL53L0X_ERROR_NONE) {
		Status = VL53L0X_SetGpioConfig(Dev, 0, 0,
		VL53L0X_REG_SYSTEM_INTERRUPT_GPIO_NEW_SAMPLE_READY,
		VL53L0X_INTERRUPTPOLARITY_LOW);
	}

	if (Status == VL53L0X_ERROR_NONE) {
		Status = VL53L0X_WrByte(Dev, 0xFF, 0x01);
		Status |= VL53L0X_RdWord(Dev, 0x84, &tempword);
		Status |= VL53L0X_WrByte(Dev, 0xFF, 0x00);
	}

	if (Status == VL53L0X_ERROR_NONE) {
		VL53L0X_SETDEVICESPECIFICPARAMETER(Dev, OscFrequencyMHz,
			VL53L0X_FIXPOINT412TOFIXPOINT1616(tempword));
	}

	/* After static init, some device parameters may be changed,
	 * so update them */
	if (Status == VL53L0X_ERROR_NONE)
		Status = VL53L0X_GetDeviceParameters(Dev, &CurrentParameters);


	if (Status == VL53L0X_ERROR_NONE) {
		Status = VL53L0X_GetFractionEnable(Dev, &tempbyte);
		if (Status == VL53L0X_ERROR_NONE)
			PALDevDataSet(Dev, RangeFractionalEnable, tempbyte);

	}

	if (Status == VL53L0X_ERROR_NONE)
		PALDevDataSet(Dev, CurrentParameters, CurrentParameters);


	/* read the sequence config and save it */
	if (Status == VL53L0X_ERROR_NONE) {
		Status = VL53L0X_RdByte(Dev,
		VL53L0X_REG_SYSTEM_SEQUENCE_CONFIG, &tempbyte);
		if (Status == VL53L0X_ERROR_NONE)
			PALDevDataSet(Dev, SequenceConfig, tempbyte);

	}

	/* Disable MSRC and TCC by default */
	if (Status == VL53L0X_ERROR_NONE)
		Status = VL53L0X_SetSequenceStepEnable(Dev,
					VL53L0X_SEQUENCESTEP_TCC, 0);


	if (Status == VL53L0X_ERROR_NONE)
		Status = VL53L0X_SetSequenceStepEnable(Dev,
		VL53L0X_SEQUENCESTEP_MSRC, 0);


	/* Set PAL State to standby */
	if (Status == VL53L0X_ERROR_NONE)
		PALDevDataSet(Dev, PalState, VL53L0X_STATE_IDLE);



	/* Store pre-range vcsel period */
	if (Status == VL53L0X_ERROR_NONE) {
		Status = VL53L0X_GetVcselPulsePeriod(
			Dev,
			VL53L0X_VCSEL_PERIOD_PRE_RANGE,
			&vcselPulsePeriodPCLK);
	}

	if (Status == VL53L0X_ERROR_NONE) {
			VL53L0X_SETDEVICESPECIFICPARAMETER(
				Dev,
				PreRangeVcselPulsePeriod,
				vcselPulsePeriodPCLK);
	}

	/* Store final-range vcsel period */
	if (Status == VL53L0X_ERROR_NONE) {
		Status = VL53L0X_GetVcselPulsePeriod(
			Dev,
			VL53L0X_VCSEL_PERIOD_FINAL_RANGE,
			&vcselPulsePeriodPCLK);
	}

	if (Status == VL53L0X_ERROR_NONE) {
			VL53L0X_SETDEVICESPECIFICPARAMETER(
				Dev,
				FinalRangeVcselPulsePeriod,
				vcselPulsePeriodPCLK);
	}

	/* Store pre-range timeout */
	if (Status == VL53L0X_ERROR_NONE) {
		Status = get_sequence_step_timeout(
			Dev,
			VL53L0X_SEQUENCESTEP_PRE_RANGE,
			&seqTimeoutMicroSecs);
	}

	if (Status == VL53L0X_ERROR_NONE) {
		VL53L0X_SETDEVICESPECIFICPARAMETER(
			Dev,
			PreRangeTimeoutMicroSecs,
			seqTimeoutMicroSecs);
	}

	/* Store final-range timeout */
	if (Status == VL53L0X_ERROR_NONE) {
		Status = get_sequence_step_timeout(
			Dev,
			VL53L0X_SEQUENCESTEP_FINAL_RANGE,
			&seqTimeoutMicroSecs);
	}

	if (Status == VL53L0X_ERROR_NONE) {
		VL53L0X_SETDEVICESPECIFICPARAMETER(
			Dev,
			FinalRangeTimeoutMicroSecs,
			seqTimeoutMicroSecs);
	}

	LOG_FUNCTION_END(Status);
	return Status;
}

VL53L0X_Error VL53L0X_WaitDeviceBooted(VL53L0X_DEV Dev)
{
	VL53L0X_Error Status = VL53L0X_ERROR_NOT_IMPLEMENTED;
	LOG_FUNCTION_START("");

	/* not implemented on VL53L0X */

	LOG_FUNCTION_END(Status);
	return Status;
}

VL53L0X_Error VL53L0X_ResetDevice(VL53L0X_DEV Dev)
{
	VL53L0X_Error Status = VL53L0X_ERROR_NONE;
	uint8_t Byte;
	uint32_t attempts = 0;
	LOG_FUNCTION_START("");

	/* Set reset bit */
	Status = VL53L0X_WrByte(Dev, VL53L0X_REG_SOFT_RESET_GO2_SOFT_RESET_N,
		0x00);

	/* Wait for some time */
	if (Status == VL53L0X_ERROR_NONE) {
		do {
			Status = VL53L0X_RdByte(Dev,
			VL53L0X_REG_IDENTIFICATION_MODEL_ID, &Byte);
		} while (Status == VL53L0X_ERROR_NONE && Byte != 0x00 &&
			 ++attempts < VL53L0X_DEFAULT_MAX_LOOP);
		if (attempts == VL53L0X_DEFAULT_MAX_LOOP)
			return VL53L0X_ERROR_TIME_OUT;
	}
	if (Status != VL53L0X_ERROR_NONE)
		return Status;

	VL53L0X_PollingDelay(Dev);

	/* Release reset */
	attempts = 0;
	Status = VL53L0X_WrByte(Dev, VL53L0X_REG_SOFT_RESET_GO2_SOFT_RESET_N,
		0x01);

	/* Wait until correct boot-up of the device */
	if (Status == VL53L0X_ERROR_NONE) {
		do {
			Status = VL53L0X_RdByte(Dev,
			VL53L0X_REG_IDENTIFICATION_MODEL_ID, &Byte);
		} while (Status == VL53L0X_ERROR_NONE && Byte == 0x00 &&
			 ++attempts < VL53L0X_DEFAULT_MAX_LOOP);
		if (attempts == VL53L0X_DEFAULT_MAX_LOOP)
			return VL53L0X_ERROR_TIME_OUT;
	}

	VL53L0X_PollingDelay(Dev);

	/* Set PAL State to VL53L0X_STATE_POWERDOWN */
	if (Status == VL53L0X_ERROR_NONE)
		PALDevDataSet(Dev, PalState, VL53L0X_STATE_POWERDOWN);


	LOG_FUNCTION_END(Status);
	return Status;
}
/* End Group PAL Init Functions */

/* Group PAL Parameters Functions */
/* The timer stores a 32-bit count. Separate conversion from writing so a
 * batch can reject a period before changing the device mode. */
static VL53L0X_Error encode_period(VL53L0X_DEV Dev, uint32_t ms, uint32_t *ticks)
{
	uint16_t factor;
	uint64_t scaled;
	VL53L0X_Error status = VL53L0X_RdWord(Dev,
		VL53L0X_REG_OSC_CALIBRATE_VAL, &factor);

	if (status != VL53L0X_ERROR_NONE)
		return status;
	scaled = (uint64_t)ms * (factor ? factor : 1U);
	if (scaled > UINT32_MAX)
		return VL53L0X_ERROR_INVALID_PARAMS;
	*ticks = (uint32_t)scaled;
	return VL53L0X_ERROR_NONE;
}

static VL53L0X_Error write_period(VL53L0X_DEV Dev, uint32_t ms, uint32_t ticks)
{
	VL53L0X_Error status = VL53L0X_WrDWord(Dev,
		VL53L0X_REG_SYSTEM_INTERMEASUREMENT_PERIOD, ticks);

	if (status == VL53L0X_ERROR_NONE)
		VL53L0X_SETPARAMETERFIELD(Dev, InterMeasurementPeriodMilliSeconds, ms);
	return status;
}

/* The tuning sequence can change both active-low enables after DataInit. */
#define MSRC_DISABLE       0x02U
#define PRE_RANGE_DISABLE  0x10U
static VL53L0X_Error refresh_signal_checks(VL53L0X_DEV Dev)
{
	uint8_t control;
	VL53L0X_Error status = VL53L0X_RdByte(Dev, VL53L0X_REG_MSRC_CONFIG_CONTROL,
		&control);

	if (status == VL53L0X_ERROR_NONE) {
		VL53L0X_SETARRAYPARAMETERFIELD(Dev, LimitChecksEnable,
			VL53L0X_CHECKENABLE_SIGNAL_RATE_MSRC, !(control & MSRC_DISABLE));
		VL53L0X_SETARRAYPARAMETERFIELD(Dev, LimitChecksEnable,
			VL53L0X_CHECKENABLE_SIGNAL_RATE_PRE_RANGE, !(control & PRE_RANGE_DISABLE));
	}
	return status;
}

static VL53L0X_Error decode_sequence(VL53L0X_DEV Dev, uint8_t config,
		VL53L0X_SchedulerSequenceSteps_t *steps);

static VL53L0X_Error prepare_sequence(VL53L0X_DEV Dev, uint8_t config,
		uint32_t budget, struct VL53L0X_range_timing *timing)
{
	VL53L0X_SchedulerSequenceSteps_t steps;
	VL53L0X_Error status = decode_sequence(Dev, config, &steps);

	if (status != VL53L0X_ERROR_NONE)
		return status;
	return VL53L0X_prepare_timing_budget(Dev, budget, &steps, timing);
}

/* An externally modified sequence changes how the total timeout is
 * interpreted. Require a fresh timing check before the next start. */
static void cache_sequence(VL53L0X_DEV Dev, uint8_t config)
{
	if (!(config & 0x80) || config != PALDevDataGet(Dev, SequenceConfig))
		VL53L0X_invalidate_final_timing(Dev);
	PALDevDataSet(Dev, SequenceConfig, config);
	VL53L0X_SETPARAMETERFIELD(Dev, WrapAroundCheckEnable, config >> 7);
}

/* When removing pre-ranging, its clocks must no longer count against
 * the new total even if the second write fails. For the inverse change
 * load the longer total first. Never issue a rollback after a bus fault. */
static VL53L0X_Error apply_sequence(VL53L0X_DEV Dev, uint8_t current,
		uint8_t config, uint32_t budget, const struct VL53L0X_range_timing *timing)
{
	VL53L0X_Error status = VL53L0X_ERROR_NONE;
	uint8_t drop_pre = (current & 0x40) && !(config & 0x40);

	if (drop_pre)
		status = VL53L0X_WrByte(Dev, VL53L0X_REG_SYSTEM_SEQUENCE_CONFIG, config);
	if (status == VL53L0X_ERROR_NONE && timing && timing->final_period)
		status = VL53L0X_WrWord(Dev,
			VL53L0X_REG_FINAL_RANGE_CONFIG_TIMEOUT_MACROP_HI, timing->encoded);
	if (status == VL53L0X_ERROR_NONE && !drop_pre && current != config)
		status = VL53L0X_WrByte(Dev, VL53L0X_REG_SYSTEM_SEQUENCE_CONFIG, config);
	if (status == VL53L0X_ERROR_NONE) {
		cache_sequence(Dev, config);
		if (timing)
			VL53L0X_commit_timing_budget(Dev, budget, timing);
	}
	return status;
}

/* Hardware signal limits are Q9.7, supplied as Q16.16. An explicit
 * zero is meaningful, but a nonzero request must never become zero. */
static int signal_limit_fits(FixPoint1616_t value)
{
	return value == 0 || (value >= (1U << 9) && value < (1U << 25));
}

static int valid_signal_limits(const VL53L0X_DeviceParameters_t *params)
{
	const uint16_t final = VL53L0X_CHECKENABLE_SIGNAL_RATE_FINAL_RANGE;
	FixPoint1616_t rate = params->LimitChecksValue[final];
	FixPoint1616_t msrc = params->LimitChecksValue[VL53L0X_CHECKENABLE_SIGNAL_RATE_MSRC];
	FixPoint1616_t pre = params->LimitChecksValue[VL53L0X_CHECKENABLE_SIGNAL_RATE_PRE_RANGE];

	return signal_limit_fits(rate) && (!params->LimitChecksEnable[final] || rate) &&
		signal_limit_fits(msrc) && signal_limit_fits(pre) &&
		(msrc >> 9) == (pre >> 9);
}

static VL53L0X_Error write_final_limit(VL53L0X_DEV Dev, uint8_t enabled,
	FixPoint1616_t rate)
{
	const uint16_t id = VL53L0X_CHECKENABLE_SIGNAL_RATE_FINAL_RANGE;
	VL53L0X_Error status;

	if (!signal_limit_fits(rate) || (enabled && !rate))
		return VL53L0X_ERROR_INVALID_PARAMS;
	status = VL53L0X_WrWord(Dev,
		VL53L0X_REG_FINAL_RANGE_CONFIG_MIN_COUNT_RATE_RTN_LIMIT,
		enabled ? VL53L0X_FIXPOINT1616TOFIXPOINT97(rate) : 0);
	if (status == VL53L0X_ERROR_NONE) {
		VL53L0X_SETARRAYPARAMETERFIELD(Dev, LimitChecksValue, id, rate);
		VL53L0X_SETARRAYPARAMETERFIELD(Dev, LimitChecksEnable, id, !!enabled);
	}
	return status;
}

static void cache_shared_limit(VL53L0X_DEV Dev, FixPoint1616_t rate)
{
	VL53L0X_SETARRAYPARAMETERFIELD(Dev, LimitChecksValue,
		VL53L0X_CHECKENABLE_SIGNAL_RATE_MSRC, rate);
	VL53L0X_SETARRAYPARAMETERFIELD(Dev, LimitChecksValue,
		VL53L0X_CHECKENABLE_SIGNAL_RATE_PRE_RANGE, rate);
}

VL53L0X_Error VL53L0X_SetDeviceParameters(VL53L0X_DEV Dev,
	const VL53L0X_DeviceParameters_t *pDeviceParameters)
{
	if (single_pending(Dev))
		return VL53L0X_ERROR_INVALID_COMMAND;

	VL53L0X_Error Status;
	uint16_t gain = PALDevDataGet(Dev, LinearityCorrectiveGain);
	int i;
	uint32_t ticks;
	uint32_t period = pDeviceParameters->InterMeasurementPeriodMilliSeconds;
	uint32_t budget = pDeviceParameters->MeasurementTimingBudgetMicroSeconds;
	uint8_t current, config;
	struct VL53L0X_range_timing timing;

	LOG_FUNCTION_START("");
	/* Validate simple bounds before any I/O. Then check the scaled
	 * period and sequence-dependent timing before the first write. */
	if (budget < VL53L0X_MIN_TIMING_BUDGET_US ||
			!valid_signal_limits(pDeviceParameters) ||
			!valid_xtalk(gain, pDeviceParameters->XTalkCompensationEnable,
				pDeviceParameters->XTalkCompensationRateMegaCps))
		return VL53L0X_ERROR_INVALID_PARAMS;
	Status = encode_period(Dev, period, &ticks);
	if (Status == VL53L0X_ERROR_NONE)
		Status = VL53L0X_RdByte(Dev, VL53L0X_REG_SYSTEM_SEQUENCE_CONFIG, &current);
	if (Status != VL53L0X_ERROR_NONE)
		return Status;
	config = pDeviceParameters->WrapAroundCheckEnable ? current | 0x80 : current & 0x7f;
	Status = prepare_sequence(Dev, config, budget, &timing);
	if (Status == VL53L0X_ERROR_NONE)
		Status = VL53L0X_SetDeviceMode(Dev, pDeviceParameters->DeviceMode);
	if (Status == VL53L0X_ERROR_NONE)
		Status = write_period(Dev, period, ticks);

	if (Status == VL53L0X_ERROR_NONE)
		Status = set_xtalk(Dev, gain,
			pDeviceParameters->XTalkCompensationEnable,
			pDeviceParameters->XTalkCompensationRateMegaCps);


	if (Status == VL53L0X_ERROR_NONE)
		Status = VL53L0X_SetOffsetCalibrationDataMicroMeter(Dev,
			pDeviceParameters->RangeOffsetMicroMeters);


	/* Program each physical threshold exactly once. MSRC and pre-range
	 * have independent switches but always share register 0x64. */
	for (i = 0; i < VL53L0X_CHECKENABLE_NUMBER_OF_CHECKS &&
			Status == VL53L0X_ERROR_NONE; ++i) {
		if (i == VL53L0X_CHECKENABLE_SIGNAL_RATE_FINAL_RANGE) {
			Status = write_final_limit(Dev, pDeviceParameters->LimitChecksEnable[i],
				pDeviceParameters->LimitChecksValue[i]);
			continue;
		}
		if (i != VL53L0X_CHECKENABLE_SIGNAL_RATE_PRE_RANGE)
			Status = VL53L0X_SetLimitCheckValue(Dev, i,
				pDeviceParameters->LimitChecksValue[i]);
		if (Status == VL53L0X_ERROR_NONE)
			Status = VL53L0X_SetLimitCheckEnable(Dev, i,
				pDeviceParameters->LimitChecksEnable[i]);
	}

	if (Status == VL53L0X_ERROR_NONE)
		Status = apply_sequence(Dev, current, config, budget, &timing);


	LOG_FUNCTION_END(Status);
	return Status;
}

VL53L0X_Error VL53L0X_GetDeviceParameters(VL53L0X_DEV Dev,
	VL53L0X_DeviceParameters_t *output)
{
	VL53L0X_Error Status = VL53L0X_ERROR_NONE;
	/* The last read can reject an externally changed timeout. Publish
	 * only a complete snapshot, preserving the caller's recovery copy. */
	VL53L0X_DeviceParameters_t snapshot = {0};
	FixPoint1616_t readback;
	uint32_t budget_us;
	int i;

	LOG_FUNCTION_START("");

	/* Neither legacy field is implemented on this sensor. */
	snapshot.HistogramMode = VL53L0X_HISTOGRAMMODE_DISABLED;
	snapshot.XTalkCompensationRangeMilliMeter = 0;

	Status = VL53L0X_GetDeviceMode(Dev, &(snapshot.DeviceMode));

	if (Status == VL53L0X_ERROR_NONE)
		Status = VL53L0X_GetInterMeasurementPeriodMilliSeconds(Dev,
		&(snapshot.InterMeasurementPeriodMilliSeconds));


	/* Refresh the cache from hardware first. A restorable snapshot needs
	 * the full configured rate, even when readback lost three low bits. */
	if (Status == VL53L0X_ERROR_NONE)
		Status = VL53L0X_GetXTalkCompensationRateMegaCps(Dev, &readback);
	if (Status == VL53L0X_ERROR_NONE) {
		VL53L0X_GETPARAMETERFIELD(Dev, XTalkCompensationRateMegaCps,
			snapshot.XTalkCompensationRateMegaCps);
		VL53L0X_GETPARAMETERFIELD(Dev, XTalkCompensationEnable,
			snapshot.XTalkCompensationEnable);
	}


	if (Status == VL53L0X_ERROR_NONE)
		Status = VL53L0X_GetOffsetCalibrationDataMicroMeter(Dev,
			&(snapshot.RangeOffsetMicroMeters));


	/* MSRC and pre-range share a threshold and a control register. Read
	 * each once so the snapshot contains both independent enable bits. */
	if (Status == VL53L0X_ERROR_NONE)
		Status = refresh_signal_checks(Dev);
	for (i = 0; i < VL53L0X_CHECKENABLE_NUMBER_OF_CHECKS &&
			Status == VL53L0X_ERROR_NONE; ++i) {
		if (i == VL53L0X_CHECKENABLE_SIGNAL_RATE_PRE_RANGE)
			snapshot.LimitChecksValue[i] =
				snapshot.LimitChecksValue[VL53L0X_CHECKENABLE_SIGNAL_RATE_MSRC];
		else
			Status = VL53L0X_GetLimitCheckValue(Dev, i,
				&snapshot.LimitChecksValue[i]);
		/* Read the enable after the value: the final threshold may
		 * update its corresponding enable in the cache. */
		if (Status == VL53L0X_ERROR_NONE)
			VL53L0X_GETARRAYPARAMETERFIELD(Dev, LimitChecksEnable, i,
				snapshot.LimitChecksEnable[i]);
		if (Status == VL53L0X_ERROR_NONE)
			Status = VL53L0X_GetLimitCheckStatus(Dev, i,
				&snapshot.LimitChecksStatus[i]);
	}

	if (Status == VL53L0X_ERROR_NONE) {
		Status = VL53L0X_GetWrapAroundCheckEnable(Dev,
			&(snapshot.WrapAroundCheckEnable));
	}

	/* Refresh last, after VCSEL settings. Restore the matching request
	 * rather than a rounded budget that may fall below the minimum. */
	if (Status == VL53L0X_ERROR_NONE)
		Status = VL53L0X_GetMeasurementTimingBudgetMicroSeconds(Dev, &budget_us);
	if (Status == VL53L0X_ERROR_NONE)
		VL53L0X_GETPARAMETERFIELD(Dev, MeasurementTimingBudgetMicroSeconds,
			snapshot.MeasurementTimingBudgetMicroSeconds);

	if (Status == VL53L0X_ERROR_NONE)
		*output = snapshot;

	LOG_FUNCTION_END(Status);
	return Status;
}

VL53L0X_Error VL53L0X_SetDeviceMode(VL53L0X_DEV Dev, VL53L0X_DeviceModes DeviceMode)
{
	VL53L0X_Error Status = VL53L0X_ERROR_NONE;

	LOG_FUNCTION_START("%d", (int)DeviceMode);

	if (PALDevDataGet(Dev, PalState) == VL53L0X_STATE_RUNNING)
		return VL53L0X_ERROR_INVALID_COMMAND;
	switch (DeviceMode) {
	case VL53L0X_DEVICEMODE_SINGLE_RANGING:
	case VL53L0X_DEVICEMODE_CONTINUOUS_RANGING:
	case VL53L0X_DEVICEMODE_CONTINUOUS_TIMED_RANGING:
	case VL53L0X_DEVICEMODE_GPIO_DRIVE:
	case VL53L0X_DEVICEMODE_GPIO_OSC:
		/* Supported modes */
		VL53L0X_SETPARAMETERFIELD(Dev, DeviceMode, DeviceMode);
		break;
	default:
		/* Unsupported mode */
		Status = VL53L0X_ERROR_MODE_NOT_SUPPORTED;
	}

	LOG_FUNCTION_END(Status);
	return Status;
}

VL53L0X_Error VL53L0X_GetDeviceMode(VL53L0X_DEV Dev,
	VL53L0X_DeviceModes *pDeviceMode)
{
	VL53L0X_Error Status = VL53L0X_ERROR_NONE;
	LOG_FUNCTION_START("");

	VL53L0X_GETPARAMETERFIELD(Dev, DeviceMode, *pDeviceMode);

	LOG_FUNCTION_END(Status);
	return Status;
}

VL53L0X_Error VL53L0X_SetRangeFractionEnable(VL53L0X_DEV Dev, uint8_t Enable)
{
	VL53L0X_Error Status;

	LOG_FUNCTION_START("%d", (int)Enable);

	if (PALDevDataGet(Dev, PalState) == VL53L0X_STATE_RUNNING)
		return VL53L0X_ERROR_INVALID_COMMAND;
	if (Enable > 1)
		return VL53L0X_ERROR_INVALID_PARAMS;
	Status = VL53L0X_WrByte(Dev, VL53L0X_REG_SYSTEM_RANGE_CONFIG, Enable);

	if (Status == VL53L0X_ERROR_NONE)
		PALDevDataSet(Dev, RangeFractionalEnable, Enable);

	LOG_FUNCTION_END(Status);
	return Status;
}

VL53L0X_Error VL53L0X_GetFractionEnable(VL53L0X_DEV Dev, uint8_t *pEnabled)
{
	VL53L0X_Error Status = VL53L0X_ERROR_NONE;
	LOG_FUNCTION_START("");

	Status = VL53L0X_RdByte(Dev, VL53L0X_REG_SYSTEM_RANGE_CONFIG, pEnabled);

	if (Status == VL53L0X_ERROR_NONE)
		*pEnabled = (*pEnabled & 1);

	LOG_FUNCTION_END(Status);
	return Status;
}

VL53L0X_Error VL53L0X_SetHistogramMode(VL53L0X_DEV Dev,
	VL53L0X_HistogramModes HistogramMode)
{
	VL53L0X_Error Status = VL53L0X_ERROR_NOT_IMPLEMENTED;
	LOG_FUNCTION_START("");

	/* not implemented on VL53L0X */

	LOG_FUNCTION_END(Status);
	return Status;
}

VL53L0X_Error VL53L0X_GetHistogramMode(VL53L0X_DEV Dev,
	VL53L0X_HistogramModes *pHistogramMode)
{
	VL53L0X_Error Status = VL53L0X_ERROR_NOT_IMPLEMENTED;
	LOG_FUNCTION_START("");

	/* not implemented on VL53L0X */

	LOG_FUNCTION_END(Status);
	return Status;
}

VL53L0X_Error VL53L0X_SetMeasurementTimingBudgetMicroSeconds(VL53L0X_DEV Dev,
	uint32_t MeasurementTimingBudgetMicroSeconds)
{
	if (single_pending(Dev))
		return VL53L0X_ERROR_INVALID_COMMAND;

	VL53L0X_Error Status = VL53L0X_ERROR_NONE;
	LOG_FUNCTION_START("");

	Status = VL53L0X_set_measurement_timing_budget_micro_seconds(Dev,
		MeasurementTimingBudgetMicroSeconds);

	LOG_FUNCTION_END(Status);

	return Status;
}

VL53L0X_Error VL53L0X_GetMeasurementTimingBudgetMicroSeconds(VL53L0X_DEV Dev,
	uint32_t *pMeasurementTimingBudgetMicroSeconds)
{
	VL53L0X_Error Status = VL53L0X_ERROR_NONE;
	LOG_FUNCTION_START("");

	Status = VL53L0X_get_measurement_timing_budget_micro_seconds(Dev,
		pMeasurementTimingBudgetMicroSeconds);

	LOG_FUNCTION_END(Status);
	return Status;
}

VL53L0X_Error VL53L0X_SetVcselPulsePeriod(VL53L0X_DEV Dev,
	VL53L0X_VcselPeriod VcselPeriodType, uint8_t VCSELPulsePeriodPCLK)
{
	VL53L0X_Error Status = VL53L0X_ERROR_NONE;
	LOG_FUNCTION_START("");

	Status = VL53L0X_set_vcsel_pulse_period(Dev, VcselPeriodType,
		VCSELPulsePeriodPCLK);

	LOG_FUNCTION_END(Status);
	return Status;
}

VL53L0X_Error VL53L0X_GetVcselPulsePeriod(VL53L0X_DEV Dev,
	VL53L0X_VcselPeriod VcselPeriodType, uint8_t *pVCSELPulsePeriodPCLK)
{
	VL53L0X_Error Status = VL53L0X_ERROR_NONE;
	LOG_FUNCTION_START("");

	Status = VL53L0X_get_vcsel_pulse_period(Dev, VcselPeriodType,
		pVCSELPulsePeriodPCLK);

	LOG_FUNCTION_END(Status);
	return Status;
}

VL53L0X_Error VL53L0X_SetSequenceStepEnable(VL53L0X_DEV Dev,
		VL53L0X_SequenceStepId SequenceStepId, uint8_t SequenceStepEnabled)
{
	if (single_pending(Dev))
		return VL53L0X_ERROR_INVALID_COMMAND;

	uint8_t current, config, mask;
	uint32_t budget;
	struct VL53L0X_range_timing timing;
	VL53L0X_Error status;

	switch (SequenceStepId) {
	case VL53L0X_SEQUENCESTEP_TCC:         mask = 0x10; break;
	case VL53L0X_SEQUENCESTEP_DSS:         mask = 0x28; break;
	case VL53L0X_SEQUENCESTEP_MSRC:        mask = 0x04; break;
	case VL53L0X_SEQUENCESTEP_PRE_RANGE:   mask = 0x40; break;
	case VL53L0X_SEQUENCESTEP_FINAL_RANGE: mask = 0x80; break;
	default:
		return VL53L0X_ERROR_INVALID_PARAMS;
	}
	status = VL53L0X_RdByte(Dev, VL53L0X_REG_SYSTEM_SEQUENCE_CONFIG, &current);
	if (status != VL53L0X_ERROR_NONE)
		return status;
	config = SequenceStepEnabled == 1 ? current | mask : current & ~mask;
	/* A raw write may have re-enabled the final step without restoring
	 * its cached timing. Honor an explicit enable even on a bit match. */
	if ((config == current && (!(config & 0x80) ||
			(config == PALDevDataGet(Dev, SequenceConfig) &&
			 VL53L0X_GETDEVICESPECIFICPARAMETER(Dev, FinalRangeTimeoutMicroSecs)))) ||
			(SequenceStepId == VL53L0X_SEQUENCESTEP_FINAL_RANGE && !(config & 0x80)))
		return apply_sequence(Dev, current, config, 0, NULL);

	VL53L0X_GETPARAMETERFIELD(Dev, MeasurementTimingBudgetMicroSeconds, budget);
	status = prepare_sequence(Dev, config, budget, &timing);
	if (status != VL53L0X_ERROR_NONE)
		return status;
	return apply_sequence(Dev, current, config, budget, &timing);
}

VL53L0X_Error sequence_step_enabled(VL53L0X_DEV Dev,
	VL53L0X_SequenceStepId SequenceStepId, uint8_t SequenceConfig,
	uint8_t *pSequenceStepEnabled)
{
	VL53L0X_Error Status = VL53L0X_ERROR_NONE;
	*pSequenceStepEnabled = 0;
	LOG_FUNCTION_START("");

	switch (SequenceStepId) {
	case VL53L0X_SEQUENCESTEP_TCC:
		*pSequenceStepEnabled = (SequenceConfig & 0x10) >> 4;
		break;
	case VL53L0X_SEQUENCESTEP_DSS:
		*pSequenceStepEnabled = (SequenceConfig & 0x08) >> 3;
		break;
	case VL53L0X_SEQUENCESTEP_MSRC:
		*pSequenceStepEnabled = (SequenceConfig & 0x04) >> 2;
		break;
	case VL53L0X_SEQUENCESTEP_PRE_RANGE:
		*pSequenceStepEnabled = (SequenceConfig & 0x40) >> 6;
		break;
	case VL53L0X_SEQUENCESTEP_FINAL_RANGE:
		*pSequenceStepEnabled = (SequenceConfig & 0x80) >> 7;
		break;
	default:
		Status = VL53L0X_ERROR_INVALID_PARAMS;
	}

	LOG_FUNCTION_END(Status);
	return Status;
}

VL53L0X_Error VL53L0X_GetSequenceStepEnable(VL53L0X_DEV Dev,
	VL53L0X_SequenceStepId SequenceStepId, uint8_t *pSequenceStepEnabled)
{
	VL53L0X_Error Status = VL53L0X_ERROR_NONE;
	uint8_t SequenceConfig = 0;
	LOG_FUNCTION_START("");

	Status = VL53L0X_RdByte(Dev, VL53L0X_REG_SYSTEM_SEQUENCE_CONFIG,
		&SequenceConfig);

	if (Status == VL53L0X_ERROR_NONE) {
		cache_sequence(Dev, SequenceConfig);
		Status = sequence_step_enabled(Dev, SequenceStepId,
			SequenceConfig, pSequenceStepEnabled);
	}

	LOG_FUNCTION_END(Status);
	return Status;
}

static VL53L0X_Error decode_sequence(VL53L0X_DEV Dev, uint8_t SequenceConfig,
		VL53L0X_SchedulerSequenceSteps_t *pSchedulerSequenceSteps)
{
	VL53L0X_Error Status = VL53L0X_ERROR_NONE;

	if (Status == VL53L0X_ERROR_NONE) {
		Status = sequence_step_enabled(Dev,
		VL53L0X_SEQUENCESTEP_TCC, SequenceConfig,
			&pSchedulerSequenceSteps->TccOn);
	}
	if (Status == VL53L0X_ERROR_NONE) {
		Status = sequence_step_enabled(Dev,
		VL53L0X_SEQUENCESTEP_DSS, SequenceConfig,
			&pSchedulerSequenceSteps->DssOn);
	}
	if (Status == VL53L0X_ERROR_NONE) {
		Status = sequence_step_enabled(Dev,
		VL53L0X_SEQUENCESTEP_MSRC, SequenceConfig,
			&pSchedulerSequenceSteps->MsrcOn);
	}
	if (Status == VL53L0X_ERROR_NONE) {
		Status = sequence_step_enabled(Dev,
		VL53L0X_SEQUENCESTEP_PRE_RANGE, SequenceConfig,
			&pSchedulerSequenceSteps->PreRangeOn);
	}
	if (Status == VL53L0X_ERROR_NONE) {
		Status = sequence_step_enabled(Dev,
		VL53L0X_SEQUENCESTEP_FINAL_RANGE, SequenceConfig,
			&pSchedulerSequenceSteps->FinalRangeOn);
	}

	return Status;
}

VL53L0X_Error VL53L0X_GetSequenceStepEnables(VL53L0X_DEV Dev,
		VL53L0X_SchedulerSequenceSteps_t *pSchedulerSequenceSteps)
{
	uint8_t config;
	VL53L0X_Error status = VL53L0X_RdByte(Dev,
		VL53L0X_REG_SYSTEM_SEQUENCE_CONFIG, &config);

	if (status != VL53L0X_ERROR_NONE)
		return status;
	status = decode_sequence(Dev, config, pSchedulerSequenceSteps);
	if (status == VL53L0X_ERROR_NONE) {
		/* Phase calibration restores this sequence after a VCSEL change. */
		cache_sequence(Dev, config);
	}
	return status;
}

VL53L0X_Error VL53L0X_GetNumberOfSequenceSteps(VL53L0X_DEV Dev,
	uint8_t *pNumberOfSequenceSteps)
{
	VL53L0X_Error Status = VL53L0X_ERROR_NONE;
	LOG_FUNCTION_START("");

	*pNumberOfSequenceSteps = VL53L0X_SEQUENCESTEP_NUMBER_OF_CHECKS;

	LOG_FUNCTION_END(Status);
	return Status;
}

VL53L0X_Error VL53L0X_GetSequenceStepsInfo(VL53L0X_SequenceStepId SequenceStepId,
	char *pSequenceStepsString)
{
	VL53L0X_Error Status = VL53L0X_ERROR_NONE;
	LOG_FUNCTION_START("");

	Status = VL53L0X_get_sequence_steps_info(
			SequenceStepId,
			pSequenceStepsString);

	LOG_FUNCTION_END(Status);

	return Status;
}

VL53L0X_Error VL53L0X_SetSequenceStepTimeout(VL53L0X_DEV Dev,
	VL53L0X_SequenceStepId SequenceStepId, FixPoint1616_t TimeOutMilliSecs)
{
	if (single_pending(Dev))
		return VL53L0X_ERROR_INVALID_COMMAND;

	uint32_t us = (uint32_t)(((uint64_t)TimeOutMilliSecs * 1000U + 0x8000U) >> 16);

	return set_sequence_step_timeout(Dev, SequenceStepId, us);
}

VL53L0X_Error VL53L0X_GetSequenceStepTimeout(VL53L0X_DEV Dev,
	VL53L0X_SequenceStepId SequenceStepId, FixPoint1616_t *pTimeOutMilliSecs)
{
	VL53L0X_Error Status = VL53L0X_ERROR_NONE;
	uint32_t TimeoutMicroSeconds;
	LOG_FUNCTION_START("");

	Status = get_sequence_step_timeout(Dev, SequenceStepId,
		&TimeoutMicroSeconds);
	if (Status == VL53L0X_ERROR_NONE) {
		/* Keep the original 1/256 ms rounding, even for long timeouts. */
		*pTimeOutMilliSecs = ((((uint64_t)TimeoutMicroSeconds << 8)
			+ 500)/1000) << 8;
	}

	LOG_FUNCTION_END(Status);
	return Status;
}

VL53L0X_Error VL53L0X_SetInterMeasurementPeriodMilliSeconds(VL53L0X_DEV Dev,
	uint32_t InterMeasurementPeriodMilliSeconds)
{
	if (single_pending(Dev))
		return VL53L0X_ERROR_INVALID_COMMAND;

	VL53L0X_Error Status;
	uint32_t ticks;

	LOG_FUNCTION_START("");
	Status = encode_period(Dev, InterMeasurementPeriodMilliSeconds, &ticks);
	if (Status == VL53L0X_ERROR_NONE)
		Status = write_period(Dev, InterMeasurementPeriodMilliSeconds, ticks);

	LOG_FUNCTION_END(Status);
	return Status;
}

VL53L0X_Error VL53L0X_GetInterMeasurementPeriodMilliSeconds(VL53L0X_DEV Dev,
	uint32_t *pInterMeasurementPeriodMilliSeconds)
{
	VL53L0X_Error Status = VL53L0X_ERROR_NONE;
	uint16_t osc_calibrate_val;
	uint32_t IMPeriodMilliSeconds;

	LOG_FUNCTION_START("");

	Status = VL53L0X_RdWord(Dev, VL53L0X_REG_OSC_CALIBRATE_VAL,
		&osc_calibrate_val);

	if (Status == VL53L0X_ERROR_NONE) {
		Status = VL53L0X_RdDWord(Dev,
		VL53L0X_REG_SYSTEM_INTERMEASUREMENT_PERIOD,
			&IMPeriodMilliSeconds);
	}

	if (Status == VL53L0X_ERROR_NONE) {
		/* Match the setter's unscaled register when calibration is zero. */
		if (osc_calibrate_val != 0)
			IMPeriodMilliSeconds /= osc_calibrate_val;
		*pInterMeasurementPeriodMilliSeconds = IMPeriodMilliSeconds;
		VL53L0X_SETPARAMETERFIELD(Dev,
			InterMeasurementPeriodMilliSeconds,
			IMPeriodMilliSeconds);
	}

	LOG_FUNCTION_END(Status);
	return Status;
}

VL53L0X_Error VL53L0X_SetXTalkCompensationEnable(VL53L0X_DEV Dev,
	uint8_t XTalkCompensationEnable)
{
	if (single_pending(Dev))
		return VL53L0X_ERROR_INVALID_COMMAND;

	VL53L0X_Error Status;
	LOG_FUNCTION_START("");

	Status = set_xtalk(Dev, PALDevDataGet(Dev, LinearityCorrectiveGain),
		XTalkCompensationEnable,
		PALDevDataGet(Dev, CurrentParameters).XTalkCompensationRateMegaCps);

	LOG_FUNCTION_END(Status);
	return Status;
}

VL53L0X_Error VL53L0X_GetXTalkCompensationEnable(VL53L0X_DEV Dev,
	uint8_t *pXTalkCompensationEnable)
{
	VL53L0X_Error Status = VL53L0X_ERROR_NONE;
	uint8_t Temp8;
	LOG_FUNCTION_START("");

	VL53L0X_GETPARAMETERFIELD(Dev, XTalkCompensationEnable, Temp8);
	*pXTalkCompensationEnable = Temp8;

	LOG_FUNCTION_END(Status);
	return Status;
}

VL53L0X_Error VL53L0X_SetXTalkCompensationRateMegaCps(VL53L0X_DEV Dev,
	FixPoint1616_t XTalkCompensationRateMegaCps)
{
	if (single_pending(Dev))
		return VL53L0X_ERROR_INVALID_COMMAND;

	VL53L0X_Error Status = VL53L0X_ERROR_NONE;
	uint8_t enabled;
	LOG_FUNCTION_START("");

	VL53L0X_GETPARAMETERFIELD(Dev, XTalkCompensationEnable, enabled);
	if (!enabled) {
		/* Stage the value for the next enable without bus traffic. */
		VL53L0X_SETPARAMETERFIELD(Dev, XTalkCompensationRateMegaCps,
			XTalkCompensationRateMegaCps);
	} else {
		Status = set_xtalk(Dev, PALDevDataGet(Dev, LinearityCorrectiveGain),
			XTalkCompensationRateMegaCps != 0, XTalkCompensationRateMegaCps);
	}

	LOG_FUNCTION_END(Status);
	return Status;
}

VL53L0X_Error VL53L0X_GetXTalkCompensationRateMegaCps(VL53L0X_DEV Dev,
	FixPoint1616_t *pXTalkCompensationRateMegaCps)
{
	VL53L0X_Error Status = VL53L0X_ERROR_NONE;
	FixPoint1616_t cached;
	uint16_t value = 0;
	uint16_t gain = PALDevDataGet(Dev, LinearityCorrectiveGain);
	LOG_FUNCTION_START("");

	VL53L0X_GETPARAMETERFIELD(Dev, XTalkCompensationRateMegaCps, cached);
	/* Software mode deliberately holds the device register at zero. */
	if (gain == 1000)
		Status = VL53L0X_RdWord(Dev,
			VL53L0X_REG_CROSSTALK_COMPENSATION_PEAK_RATE_MCPS, &value);
	if (Status == VL53L0X_ERROR_NONE) {
		if (gain == 1000)
			VL53L0X_SETPARAMETERFIELD(Dev, XTalkCompensationEnable, value != 0);
		if (value) {
			/* Report the device value. Preserve the three low bits for
			 * software unless the register was changed externally. */
			*pXTalkCompensationRateMegaCps = VL53L0X_FIXPOINT313TOFIXPOINT1616(value);
			if ((cached >> 3) != value)
				VL53L0X_SETPARAMETERFIELD(Dev, XTalkCompensationRateMegaCps,
					*pXTalkCompensationRateMegaCps);
		} else {
			*pXTalkCompensationRateMegaCps = cached;
		}
	}

	LOG_FUNCTION_END(Status);
	return Status;
}

VL53L0X_Error VL53L0X_SetRefCalibration(VL53L0X_DEV Dev, uint8_t VhvSettings,
	uint8_t PhaseCal)
{
	if (single_pending(Dev))
		return VL53L0X_ERROR_INVALID_COMMAND;

	VL53L0X_Error Status = VL53L0X_ERROR_NONE;
	LOG_FUNCTION_START("");

	Status = VL53L0X_set_ref_calibration(Dev, VhvSettings, PhaseCal);

	LOG_FUNCTION_END(Status);
	return Status;
}

VL53L0X_Error VL53L0X_GetRefCalibration(VL53L0X_DEV Dev, uint8_t *pVhvSettings,
	uint8_t *pPhaseCal)
{
	VL53L0X_Error Status = VL53L0X_ERROR_NONE;
	LOG_FUNCTION_START("");

	Status = VL53L0X_get_ref_calibration(Dev, pVhvSettings, pPhaseCal);

	LOG_FUNCTION_END(Status);
	return Status;
}

/*
 * CHECK LIMIT FUNCTIONS
 */

VL53L0X_Error VL53L0X_GetNumberOfLimitCheck(uint16_t *pNumberOfLimitCheck)
{
	VL53L0X_Error Status = VL53L0X_ERROR_NONE;
	LOG_FUNCTION_START("");

	*pNumberOfLimitCheck = VL53L0X_CHECKENABLE_NUMBER_OF_CHECKS;

	LOG_FUNCTION_END(Status);
	return Status;
}

VL53L0X_Error VL53L0X_GetLimitCheckInfo(VL53L0X_DEV Dev, uint16_t LimitCheckId,
	char *pLimitCheckString)
{
	VL53L0X_Error Status = VL53L0X_ERROR_NONE;

	LOG_FUNCTION_START("");

	Status = VL53L0X_get_limit_check_info(Dev, LimitCheckId,
		pLimitCheckString);

	LOG_FUNCTION_END(Status);
	return Status;
}

VL53L0X_Error VL53L0X_GetLimitCheckStatus(VL53L0X_DEV Dev, uint16_t LimitCheckId,
	uint8_t *pLimitCheckStatus)
{
	uint8_t enabled, failed;

	if (LimitCheckId >= VL53L0X_CHECKENABLE_NUMBER_OF_CHECKS)
		return VL53L0X_ERROR_INVALID_PARAMS;
	VL53L0X_GETARRAYPARAMETERFIELD(Dev, LimitChecksEnable, LimitCheckId, enabled);
	VL53L0X_GETARRAYPARAMETERFIELD(Dev, LimitChecksStatus, LimitCheckId, failed);
	*pLimitCheckStatus = !enabled || failed;
	return VL53L0X_ERROR_NONE;
}

VL53L0X_Error VL53L0X_SetLimitCheckEnable(VL53L0X_DEV Dev, uint16_t LimitCheckId,
	uint8_t LimitCheckEnable)
{
	if (single_pending(Dev))
		return VL53L0X_ERROR_INVALID_COMMAND;

	VL53L0X_Error status = VL53L0X_ERROR_NONE;
	FixPoint1616_t rate;
	uint8_t mask;

	if (LimitCheckId >= VL53L0X_CHECKENABLE_NUMBER_OF_CHECKS)
		return VL53L0X_ERROR_INVALID_PARAMS;
	switch (LimitCheckId) {
	case VL53L0X_CHECKENABLE_SIGNAL_RATE_FINAL_RANGE:
		VL53L0X_GETARRAYPARAMETERFIELD(Dev, LimitChecksValue, LimitCheckId, rate);
		return write_final_limit(Dev, LimitCheckEnable, rate);
	case VL53L0X_CHECKENABLE_SIGNAL_RATE_MSRC:
	case VL53L0X_CHECKENABLE_SIGNAL_RATE_PRE_RANGE:
		mask = LimitCheckId == VL53L0X_CHECKENABLE_SIGNAL_RATE_MSRC ?
			MSRC_DISABLE : PRE_RANGE_DISABLE;
		status = VL53L0X_UpdateByte(Dev, VL53L0X_REG_MSRC_CONFIG_CONTROL,
			(uint8_t)~mask, LimitCheckEnable ? 0U : mask);
		break;
	default:
		/* Software-only checks. */
		break;
	}
	if (status == VL53L0X_ERROR_NONE)
		VL53L0X_SETARRAYPARAMETERFIELD(Dev, LimitChecksEnable,
			LimitCheckId, !!LimitCheckEnable);
	return status;
}

VL53L0X_Error VL53L0X_GetLimitCheckEnable(VL53L0X_DEV Dev, uint16_t LimitCheckId,
	uint8_t *pLimitCheckEnable)
{
	VL53L0X_Error Status = VL53L0X_ERROR_NONE;
	LOG_FUNCTION_START("");

	if (LimitCheckId >= VL53L0X_CHECKENABLE_NUMBER_OF_CHECKS) {
		*pLimitCheckEnable = 0;
		return VL53L0X_ERROR_INVALID_PARAMS;
	}
	if (LimitCheckId == VL53L0X_CHECKENABLE_SIGNAL_RATE_MSRC ||
			LimitCheckId == VL53L0X_CHECKENABLE_SIGNAL_RATE_PRE_RANGE)
		Status = refresh_signal_checks(Dev);
	if (Status == VL53L0X_ERROR_NONE)
		VL53L0X_GETARRAYPARAMETERFIELD(Dev, LimitChecksEnable,
			LimitCheckId, *pLimitCheckEnable);

	LOG_FUNCTION_END(Status);
	return Status;
}

VL53L0X_Error VL53L0X_SetLimitCheckValue(VL53L0X_DEV Dev, uint16_t LimitCheckId,
	FixPoint1616_t LimitCheckValue)
{
	if (single_pending(Dev))
		return VL53L0X_ERROR_INVALID_COMMAND;

	VL53L0X_Error status;
	uint8_t enabled;
	uint16_t raw;

	if (LimitCheckId >= VL53L0X_CHECKENABLE_NUMBER_OF_CHECKS)
		return VL53L0X_ERROR_INVALID_PARAMS;
	switch (LimitCheckId) {
	case VL53L0X_CHECKENABLE_SIGNAL_RATE_FINAL_RANGE:
		if (!signal_limit_fits(LimitCheckValue))
			return VL53L0X_ERROR_INVALID_PARAMS;
		VL53L0X_GETARRAYPARAMETERFIELD(Dev, LimitChecksEnable, LimitCheckId, enabled);
		if (enabled)
			return write_final_limit(Dev, 1, LimitCheckValue);
		break; /* Stage the rate until the next enable. */
	case VL53L0X_CHECKENABLE_SIGNAL_RATE_MSRC:
	case VL53L0X_CHECKENABLE_SIGNAL_RATE_PRE_RANGE:
		if (!signal_limit_fits(LimitCheckValue))
			return VL53L0X_ERROR_INVALID_PARAMS;
		/* This register is independent of the two enable bits. Restore
		 * it even if neither check is running at the moment. */
		raw = VL53L0X_FIXPOINT1616TOFIXPOINT97(LimitCheckValue);
		status = VL53L0X_WrWord(Dev,
			VL53L0X_REG_PRE_RANGE_MIN_COUNT_RATE_RTN_LIMIT, raw);
		if (status == VL53L0X_ERROR_NONE)
			cache_shared_limit(Dev, VL53L0X_FIXPOINT97TOFIXPOINT1616(raw));
		return status;
	default:
		break;
	}
	VL53L0X_SETARRAYPARAMETERFIELD(Dev, LimitChecksValue, LimitCheckId,
		LimitCheckValue);
	return VL53L0X_ERROR_NONE;
}

VL53L0X_Error VL53L0X_GetLimitCheckValue(VL53L0X_DEV Dev, uint16_t LimitCheckId,
	FixPoint1616_t *pLimitCheckValue)
{
	VL53L0X_Error Status = VL53L0X_ERROR_NONE;
	uint8_t EnableZeroValue = 0;
	uint16_t Temp16;
	FixPoint1616_t TempFix1616=0;

	LOG_FUNCTION_START("");

	switch (LimitCheckId) {

	case VL53L0X_CHECKENABLE_SIGMA_FINAL_RANGE:
		/* internal computation: */
		VL53L0X_GETARRAYPARAMETERFIELD(Dev, LimitChecksValue,
			VL53L0X_CHECKENABLE_SIGMA_FINAL_RANGE, TempFix1616);
		EnableZeroValue = 0;
		break;

	case VL53L0X_CHECKENABLE_SIGNAL_RATE_FINAL_RANGE:
		Status = VL53L0X_RdWord(Dev,
		VL53L0X_REG_FINAL_RANGE_CONFIG_MIN_COUNT_RATE_RTN_LIMIT,
			&Temp16);
		if (Status == VL53L0X_ERROR_NONE)
			TempFix1616 = VL53L0X_FIXPOINT97TOFIXPOINT1616(Temp16);


		EnableZeroValue = 1;
		break;

	case VL53L0X_CHECKENABLE_SIGNAL_REF_CLIP:
		/* internal computation: */
		VL53L0X_GETARRAYPARAMETERFIELD(Dev, LimitChecksValue,
			VL53L0X_CHECKENABLE_SIGNAL_REF_CLIP, TempFix1616);
		EnableZeroValue = 0;
		break;

	case VL53L0X_CHECKENABLE_RANGE_IGNORE_THRESHOLD:
		/* internal computation: */
		VL53L0X_GETARRAYPARAMETERFIELD(Dev, LimitChecksValue,
			VL53L0X_CHECKENABLE_RANGE_IGNORE_THRESHOLD, TempFix1616);
		EnableZeroValue = 0;
		break;

	case VL53L0X_CHECKENABLE_SIGNAL_RATE_MSRC:
	case VL53L0X_CHECKENABLE_SIGNAL_RATE_PRE_RANGE:
		Status = VL53L0X_RdWord(Dev,
			VL53L0X_REG_PRE_RANGE_MIN_COUNT_RATE_RTN_LIMIT,
			&Temp16);
		if (Status == VL53L0X_ERROR_NONE) {
			TempFix1616 = VL53L0X_FIXPOINT97TOFIXPOINT1616(Temp16);
			cache_shared_limit(Dev, TempFix1616);
		}
		EnableZeroValue = 0;
		break;

	default:
		Status = VL53L0X_ERROR_INVALID_PARAMS;

	}

	if (Status == VL53L0X_ERROR_NONE) {

		if (EnableZeroValue == 1) {

			if (TempFix1616 == 0) {
				/* disabled: return value from memory */
				VL53L0X_GETARRAYPARAMETERFIELD(Dev,
					LimitChecksValue, LimitCheckId,
					TempFix1616);
				*pLimitCheckValue = TempFix1616;
				VL53L0X_SETARRAYPARAMETERFIELD(Dev,
					LimitChecksEnable, LimitCheckId, 0);
			} else {
				*pLimitCheckValue = TempFix1616;
				VL53L0X_SETARRAYPARAMETERFIELD(Dev,
					LimitChecksValue, LimitCheckId,
					TempFix1616);
				VL53L0X_SETARRAYPARAMETERFIELD(Dev,
					LimitChecksEnable, LimitCheckId, 1);
			}
		} else {
			*pLimitCheckValue = TempFix1616;
		}
	}

	LOG_FUNCTION_END(Status);
	return Status;

}

VL53L0X_Error VL53L0X_GetLimitCheckCurrent(VL53L0X_DEV Dev, uint16_t LimitCheckId,
	FixPoint1616_t *pLimitCheckCurrent)
{
	VL53L0X_Error Status = VL53L0X_ERROR_NONE;
	VL53L0X_RangingMeasurementData_t LastRangeDataBuffer;

	LOG_FUNCTION_START("");

	if (LimitCheckId >= VL53L0X_CHECKENABLE_NUMBER_OF_CHECKS) {
		Status = VL53L0X_ERROR_INVALID_PARAMS;
	} else {
		switch (LimitCheckId) {
		case VL53L0X_CHECKENABLE_SIGMA_FINAL_RANGE: {
			uint8_t enabled;
			VL53L0X_GETARRAYPARAMETERFIELD(Dev, LimitChecksEnable,
				LimitCheckId, enabled);
			*pLimitCheckCurrent = enabled ? PALDevDataGet(Dev, SigmaEstimate) : 0;
			break;
		}

		case VL53L0X_CHECKENABLE_SIGNAL_RATE_FINAL_RANGE:
			/* Need to run a ranging to have the latest values */
			LastRangeDataBuffer = PALDevDataGet(Dev,
				LastRangeMeasure);
			*pLimitCheckCurrent =
				LastRangeDataBuffer.SignalRateRtnMegaCps;

			break;

		case VL53L0X_CHECKENABLE_SIGNAL_REF_CLIP:
			/* Need to run a ranging to have the latest values */
			*pLimitCheckCurrent = PALDevDataGet(Dev,
				LastSignalRefMcps);

			break;

		case VL53L0X_CHECKENABLE_RANGE_IGNORE_THRESHOLD:
			/* Need to run a ranging to have the latest values */
			LastRangeDataBuffer = PALDevDataGet(Dev,
				LastRangeMeasure);
			*pLimitCheckCurrent = VL53L0X_signal_rate_per_spad(
				LastRangeDataBuffer.SignalRateRtnMegaCps,
				LastRangeDataBuffer.EffectiveSpadRtnCount);

			break;

		case VL53L0X_CHECKENABLE_SIGNAL_RATE_MSRC:
			/* Need to run a ranging to have the latest values */
			LastRangeDataBuffer = PALDevDataGet(Dev,
				LastRangeMeasure);
			*pLimitCheckCurrent =
				LastRangeDataBuffer.SignalRateRtnMegaCps;

			break;

		case VL53L0X_CHECKENABLE_SIGNAL_RATE_PRE_RANGE:
			/* Need to run a ranging to have the latest values */
			LastRangeDataBuffer = PALDevDataGet(Dev,
				LastRangeMeasure);
			*pLimitCheckCurrent =
				LastRangeDataBuffer.SignalRateRtnMegaCps;

			break;

		default:
			Status = VL53L0X_ERROR_INVALID_PARAMS;
		}
	}

	LOG_FUNCTION_END(Status);
	return Status;

}

/*
 * WRAPAROUND Check
 */
VL53L0X_Error VL53L0X_SetWrapAroundCheckEnable(VL53L0X_DEV Dev,
	uint8_t WrapAroundCheckEnable)
{
	return VL53L0X_SetSequenceStepEnable(Dev, VL53L0X_SEQUENCESTEP_FINAL_RANGE,
		WrapAroundCheckEnable != 0);
}

VL53L0X_Error VL53L0X_GetWrapAroundCheckEnable(VL53L0X_DEV Dev,
	uint8_t *pWrapAroundCheckEnable)
{
	VL53L0X_Error Status = VL53L0X_ERROR_NONE;
	uint8_t data;

	LOG_FUNCTION_START("");

	Status = VL53L0X_RdByte(Dev, VL53L0X_REG_SYSTEM_SEQUENCE_CONFIG, &data);
	if (Status == VL53L0X_ERROR_NONE) {
		cache_sequence(Dev, data);
		*pWrapAroundCheckEnable = data >> 7;
	}

	LOG_FUNCTION_END(Status);
	return Status;
}

VL53L0X_Error VL53L0X_SetDmaxCalParameters(VL53L0X_DEV Dev,
	uint16_t RangeMilliMeter, FixPoint1616_t SignalRateRtnMegaCps)
{
	if (Dev->io_error)
		return VL53L0X_ERROR_CONTROL_INTERFACE;
	if (single_pending(Dev))
		return VL53L0X_ERROR_INVALID_COMMAND;

	VL53L0X_Error Status = VL53L0X_ERROR_NONE;
	FixPoint1616_t SignalRateRtnMegaCpsTemp = 0;

	LOG_FUNCTION_START("");

	/* Check if one of input parameter is zero, in that case the
	 * value are get from NVM */
	if ((RangeMilliMeter == 0) || (SignalRateRtnMegaCps == 0)) {
		/* Request only the 400 mm calibration group. The helper
		 * checks the transport latch before using cached data. */
		Status = VL53L0X_get_info_from_device(Dev, 4);
		if (Status != VL53L0X_ERROR_NONE)
			return Status;

		SignalRateRtnMegaCpsTemp = VL53L0X_GETDEVICESPECIFICPARAMETER(
			Dev, SignalRateMeasFixed400mm);

		PALDevDataSet(Dev, DmaxCalRangeMilliMeter, 400);
		PALDevDataSet(Dev, DmaxCalSignalRateRtnMegaCps,
			SignalRateRtnMegaCpsTemp);
	} else {
		/* User parameters */
		PALDevDataSet(Dev, DmaxCalRangeMilliMeter, RangeMilliMeter);
		PALDevDataSet(Dev, DmaxCalSignalRateRtnMegaCps,
			SignalRateRtnMegaCps);
	}

	LOG_FUNCTION_END(Status);
	return Status;
}

VL53L0X_Error VL53L0X_GetDmaxCalParameters(VL53L0X_DEV Dev,
	uint16_t *pRangeMilliMeter, FixPoint1616_t *pSignalRateRtnMegaCps)
{
	VL53L0X_Error Status = VL53L0X_ERROR_NONE;

	LOG_FUNCTION_START("");

	*pRangeMilliMeter = PALDevDataGet(Dev, DmaxCalRangeMilliMeter);
	*pSignalRateRtnMegaCps = PALDevDataGet(Dev,
		DmaxCalSignalRateRtnMegaCps);

	LOG_FUNCTION_END(Status);
	return Status;
}

/* End Group PAL Parameters Functions */

/* Group PAL Measurement Functions */
/* Never publish a calibration result or a stale distance as a new sample. */
static VL53L0X_Error ranging_status(VL53L0X_DEV Dev, uint8_t allow_running)
{
	VL53L0X_State state = PALDevDataGet(Dev, PalState);

	if (Dev->io_error)
		return VL53L0X_ERROR_CONTROL_INTERFACE;
	if (state != VL53L0X_STATE_IDLE && !(allow_running && state == VL53L0X_STATE_RUNNING))
		return VL53L0X_ERROR_INVALID_COMMAND;
	/* An explicit sequence read can also reveal an external enable.
	 * Re-read the live integration times before trusting that bit. */
	if (state == VL53L0X_STATE_IDLE && (PALDevDataGet(Dev, SequenceConfig) & 0x80) &&
			!VL53L0X_GETDEVICESPECIFICPARAMETER(Dev, FinalRangeTimeoutMicroSecs)) {
		uint32_t actual;
		VL53L0X_Error status = VL53L0X_GetMeasurementTimingBudgetMicroSeconds(
			Dev, &actual);
		/* Block the shot without retiring a recoverable context. */
		if (status == VL53L0X_ERROR_INVALID_PARAMS)
			return VL53L0X_ERROR_INVALID_COMMAND;
		if (status != VL53L0X_ERROR_NONE)
			return status;
	}
	if (!(PALDevDataGet(Dev, SequenceConfig) & 0x80) ||
			!VL53L0X_GETDEVICESPECIFICPARAMETER(Dev, FinalRangeTimeoutMicroSecs))
		return VL53L0X_ERROR_INVALID_COMMAND;
	return VL53L0X_ERROR_NONE;
}

VL53L0X_Error VL53L0X_PerformSingleMeasurement(VL53L0X_DEV Dev)
{
	VL53L0X_Error Status = VL53L0X_ERROR_NONE;
	VL53L0X_DeviceModes DeviceMode;

	LOG_FUNCTION_START("");

	Status = ranging_status(Dev, 1);
	if (Status != VL53L0X_ERROR_NONE)
		return Status;

	/* Get Current DeviceMode */
	Status = VL53L0X_GetDeviceMode(Dev, &DeviceMode);

	/* Start immediately to run a single ranging measurement in case of
	 * single ranging or single histogram */
	if (Status == VL53L0X_ERROR_NONE
		&& DeviceMode == VL53L0X_DEVICEMODE_SINGLE_RANGING)
		Status = VL53L0X_StartMeasurement(Dev);


	if (Status == VL53L0X_ERROR_NONE) {
		Status = VL53L0X_measurement_poll_for_completion(Dev);
		/* Only a completed measurement makes the single-shot result
		 * readable. A failed shot still needs its error IRQ cleared. */
		if (DeviceMode == VL53L0X_DEVICEMODE_SINGLE_RANGING &&
				Status == VL53L0X_ERROR_NONE) {
			PALDevDataSet(Dev, RangeResultState, VL53L0X_RESULT_SINGLE_COMPLETE);
			PALDevDataSet(Dev, PalState, VL53L0X_STATE_IDLE);
		}
	}


	LOG_FUNCTION_END(Status);
	return Status;
}

VL53L0X_Error VL53L0X_PerformSingleHistogramMeasurement(VL53L0X_DEV Dev,
	VL53L0X_HistogramMeasurementData_t *pHistogramMeasurementData)
{
	VL53L0X_Error Status = VL53L0X_ERROR_NOT_IMPLEMENTED;
	LOG_FUNCTION_START("");

	/* not implemented on VL53L0X */

	LOG_FUNCTION_END(Status);
	return Status;
}

VL53L0X_Error VL53L0X_PerformRefCalibration(VL53L0X_DEV Dev, uint8_t *pVhvSettings,
	uint8_t *pPhaseCal)
{
	VL53L0X_Error Status = VL53L0X_ERROR_NONE;
	LOG_FUNCTION_START("");

	Status = VL53L0X_perform_ref_calibration(Dev, pVhvSettings,
		pPhaseCal, 1);

	LOG_FUNCTION_END(Status);
	return Status;
}

VL53L0X_Error VL53L0X_PerformXTalkMeasurement(VL53L0X_DEV Dev,
	uint32_t TimeoutMs, FixPoint1616_t *pXtalkPerSpad,
	uint8_t *pAmbientTooHigh)
{
	VL53L0X_Error Status = VL53L0X_ERROR_NOT_IMPLEMENTED;
	LOG_FUNCTION_START("");

	/* not implemented on VL53L0X */

	LOG_FUNCTION_END(Status);
	return Status;
}

VL53L0X_Error VL53L0X_PerformXTalkCalibration(VL53L0X_DEV Dev,
	FixPoint1616_t XTalkCalDistance,
	FixPoint1616_t *pXTalkCompensationRateMegaCps)
{
	VL53L0X_Error Status = VL53L0X_ERROR_NONE;
	LOG_FUNCTION_START("");

	Status = ranging_status(Dev, 0);
	if (Status != VL53L0X_ERROR_NONE)
		return Status;
	Status = VL53L0X_perform_xtalk_calibration(Dev, XTalkCalDistance,
		pXTalkCompensationRateMegaCps);

	LOG_FUNCTION_END(Status);
	return Status;
}

VL53L0X_Error VL53L0X_PerformOffsetCalibration(VL53L0X_DEV Dev,
	FixPoint1616_t CalDistanceMilliMeter, int32_t *pOffsetMicroMeter)
{
	VL53L0X_Error Status = VL53L0X_ERROR_NONE;
	LOG_FUNCTION_START("");

	Status = ranging_status(Dev, 0);
	if (Status != VL53L0X_ERROR_NONE)
		return Status;
	Status = VL53L0X_perform_offset_calibration(Dev, CalDistanceMilliMeter,
		pOffsetMicroMeter);

	LOG_FUNCTION_END(Status);
	return Status;
}

VL53L0X_Error VL53L0X_CheckAndLoadInterruptSettings(VL53L0X_DEV Dev,
	uint8_t StartNotStopFlag)
{
	uint8_t InterruptConfig;
	FixPoint1616_t ThresholdLow;
	FixPoint1616_t ThresholdHigh;
	VL53L0X_Error Status = VL53L0X_ERROR_NONE;

	InterruptConfig = VL53L0X_GETDEVICESPECIFICPARAMETER(Dev,
		Pin0GpioFunctionality);

	if ((InterruptConfig ==
		VL53L0X_GPIOFUNCTIONALITY_THRESHOLD_CROSSED_LOW) ||
		(InterruptConfig ==
		VL53L0X_GPIOFUNCTIONALITY_THRESHOLD_CROSSED_HIGH) ||
		(InterruptConfig ==
		VL53L0X_GPIOFUNCTIONALITY_THRESHOLD_CROSSED_OUT)) {

		Status = VL53L0X_GetInterruptThresholds(Dev,
			VL53L0X_DEVICEMODE_CONTINUOUS_RANGING,
			&ThresholdLow, &ThresholdHigh);

		if (((ThresholdLow > 255*65536) ||
			(ThresholdHigh > 255*65536)) &&
			(Status == VL53L0X_ERROR_NONE)) {

			if (StartNotStopFlag != 0) {
				Status = VL53L0X_load_tuning_settings(Dev,
					InterruptThresholdSettings);
			} else {
				Status |= VL53L0X_WrByte(Dev, 0xFF, 0x04);
				Status |= VL53L0X_WrByte(Dev, 0x70, 0x00);
				Status |= VL53L0X_WrByte(Dev, 0xFF, 0x00);
				Status |= VL53L0X_WrByte(Dev, 0x80, 0x00);
			}

		}


	}

	return Status;

}


/* Explicit cancellation and a new continuous run must retire the old
 * latch. The public ClearInterruptMask still protects unread single shots. */
static VL53L0X_Error clear_measurement_irq(VL53L0X_DEV Dev, int verify_ready)
{
	VL53L0X_Error Status;
	uint8_t LoopCount, Byte;

	for (LoopCount = 0; LoopCount < 3; ++LoopCount) {
		/* Clear both range and error interrupts and verify both groups. */
		Status = VL53L0X_WrByte(Dev, VL53L0X_REG_SYSTEM_INTERRUPT_CLEAR, 0x03);
		if (Status == VL53L0X_ERROR_NONE)
			Status = VL53L0X_WrByte(Dev, VL53L0X_REG_SYSTEM_INTERRUPT_CLEAR, 0x00);
		if (Status == VL53L0X_ERROR_NONE)
			Status = VL53L0X_RdByte(Dev, VL53L0X_REG_RESULT_INTERRUPT_STATUS, &Byte);
		if (Status != VL53L0X_ERROR_NONE)
			return Status;
		if (Byte & 0x1f)
			continue;
		/* Threshold and disabled GPIO modes use a separate ready bit.
		 * Only check it at a run boundary, never race a live stream. */
		if (!verify_ready || VL53L0X_GETDEVICESPECIFICPARAMETER(Dev,
				Pin0GpioFunctionality) == VL53L0X_REG_SYSTEM_INTERRUPT_GPIO_NEW_SAMPLE_READY)
			return VL53L0X_ERROR_NONE;
		Status = VL53L0X_RdByte(Dev, VL53L0X_REG_RESULT_RANGE_STATUS, &Byte);
		if (Status != VL53L0X_ERROR_NONE || !(Byte & 1))
			return Status;
	}
	return VL53L0X_ERROR_INTERRUPT_NOT_CLEARED;
}

/* A stopped stream can still own a readable frame. Keep the units that
 * produced it even if the caller configures another resolution for later. */
static void begin_range(VL53L0X_DEV Dev)
{
	PALDevDataSet(Dev, ResultFractionalEnable,
		PALDevDataGet(Dev, RangeFractionalEnable));
	PALDevDataSet(Dev, RangeResultState, VL53L0X_RESULT_CHECK_READY);
	PALDevDataSet(Dev, PalState, VL53L0X_STATE_RUNNING);
}

VL53L0X_Error VL53L0X_StartMeasurement(VL53L0X_DEV Dev)
{
	VL53L0X_Error Status = VL53L0X_ERROR_NONE;
	VL53L0X_DeviceModes DeviceMode;
	uint8_t Byte;
	uint8_t StartStopByte = VL53L0X_REG_SYSRANGE_MODE_START_STOP;
	uint32_t LoopNb;
	LOG_FUNCTION_START("");

	Status = ranging_status(Dev, 0);
	if (Status != VL53L0X_ERROR_NONE)
		return Status;

	/* Get Current DeviceMode */
	VL53L0X_GetDeviceMode(Dev, &DeviceMode);

	Status = VL53L0X_WrByte(Dev, 0x80, 0x01);
	Status = VL53L0X_WrByte(Dev, 0xFF, 0x01);
	Status = VL53L0X_WrByte(Dev, 0x00, 0x00);
	Status = VL53L0X_WrByte(Dev, 0x91, PALDevDataGet(Dev, StopVariable));
	Status = VL53L0X_WrByte(Dev, 0x00, 0x01);
	Status = VL53L0X_WrByte(Dev, 0xFF, 0x00);
	Status = VL53L0X_WrByte(Dev, 0x80, 0x00);

	switch (DeviceMode) {
	case VL53L0X_DEVICEMODE_SINGLE_RANGING:
		Status = VL53L0X_WrByte(Dev, VL53L0X_REG_SYSRANGE_START, 0x01);

		Byte = StartStopByte;
		if (Status == VL53L0X_ERROR_NONE) {
			begin_range(Dev);
			/* Wait until start bit has been cleared */
			for (LoopNb = 0; LoopNb < VL53L0X_DEFAULT_MAX_LOOP; ++LoopNb) {
				Status = VL53L0X_RdByte(Dev,
					VL53L0X_REG_SYSRANGE_START, &Byte);
				if (Status != VL53L0X_ERROR_NONE || !(Byte & StartStopByte))
					break;
			}
			if (LoopNb == VL53L0X_DEFAULT_MAX_LOOP)
				Status = VL53L0X_ERROR_TIME_OUT;

		}

		break;
	case VL53L0X_DEVICEMODE_CONTINUOUS_RANGING:
	case VL53L0X_DEVICEMODE_CONTINUOUS_TIMED_RANGING:
		/* No frame from an earlier run may satisfy this run's first poll. */
		if (Status == VL53L0X_ERROR_NONE)
			Status = clear_measurement_irq(Dev, 1);
		if (Status == VL53L0X_ERROR_NONE)
			Status = VL53L0X_CheckAndLoadInterruptSettings(Dev, 1);
		if (Status == VL53L0X_ERROR_NONE)
			Status = VL53L0X_WrByte(Dev, VL53L0X_REG_SYSRANGE_START,
				DeviceMode == VL53L0X_DEVICEMODE_CONTINUOUS_RANGING ?
				VL53L0X_REG_SYSRANGE_MODE_BACKTOBACK :
				VL53L0X_REG_SYSRANGE_MODE_TIMED);
		if (Status == VL53L0X_ERROR_NONE)
			begin_range(Dev);
		break;
	default:
		/* Selected mode not supported */
		Status = VL53L0X_ERROR_MODE_NOT_SUPPORTED;
	}


	LOG_FUNCTION_END(Status);
	return Status;
}

VL53L0X_Error VL53L0X_StopMeasurement(VL53L0X_DEV Dev)
{
	VL53L0X_Error Status = VL53L0X_ERROR_NONE;
	int running = PALDevDataGet(Dev, PalState) == VL53L0X_STATE_RUNNING;
	int cancel = single_pending(Dev);
	LOG_FUNCTION_START("");

	if (running)
		PALDevDataSet(Dev, RangeResultState, VL53L0X_RESULT_STOPPING);

	Status = VL53L0X_WrByte(Dev, VL53L0X_REG_SYSRANGE_START,
	VL53L0X_REG_SYSRANGE_MODE_SINGLESHOT);

	Status = VL53L0X_WrByte(Dev, 0xFF, 0x01);
	Status = VL53L0X_WrByte(Dev, 0x00, 0x00);
	Status = VL53L0X_WrByte(Dev, 0x91, 0x00);
	Status = VL53L0X_WrByte(Dev, 0x00, 0x01);
	Status = VL53L0X_WrByte(Dev, 0xFF, 0x00);

	/* Do not release the software lock until the last in-flight frame
	 * has stopped updating the status and result registers. */
	if (Status == VL53L0X_ERROR_NONE && running) {
		uint32_t busy, attempt;
		for (attempt = 0; attempt < VL53L0X_DEFAULT_MAX_LOOP; ++attempt) {
			Status = VL53L0X_GetStopCompletedStatus(Dev, &busy);
			if (Status != VL53L0X_ERROR_NONE || !busy)
				break;
			VL53L0X_PollingDelay(Dev);
		}
		if (attempt == VL53L0X_DEFAULT_MAX_LOOP)
			return VL53L0X_ERROR_TIME_OUT;
	}

	if (Status == VL53L0X_ERROR_NONE)
		Status = VL53L0X_CheckAndLoadInterruptSettings(Dev, 0);
	if (Status == VL53L0X_ERROR_NONE && running) {
		/* Keep a normal continuous frame until acknowledged. A cancelled
		 * single shot or an error must not survive the stop. */
		if (!cancel) {
			uint32_t mask;
			Status = VL53L0X_GetInterruptMaskStatus(Dev, &mask);
		}
		if (cancel || Status == VL53L0X_ERROR_RANGE_ERROR) {
			PALDevDataSet(Dev, RangeResultState, VL53L0X_RESULT_DISCARDED);
			Status = clear_measurement_irq(Dev, 1);
		} else if (Status == VL53L0X_ERROR_NONE) {
			PALDevDataSet(Dev, RangeResultState, VL53L0X_RESULT_CHECK_READY);
		}
		if (Status == VL53L0X_ERROR_NONE)
			PALDevDataSet(Dev, PalState, VL53L0X_STATE_IDLE);
	}

	LOG_FUNCTION_END(Status);
	return Status;
}

VL53L0X_Error VL53L0X_GetMeasurementDataReady(VL53L0X_DEV Dev,
	uint8_t *pMeasurementDataReady)
{
	VL53L0X_Error Status = VL53L0X_ERROR_NONE;
	uint8_t SysRangeStatusRegister;
	uint8_t InterruptConfig;
	uint32_t InterruptMask;
	LOG_FUNCTION_START("");

	*pMeasurementDataReady = 0;
	InterruptConfig = VL53L0X_GETDEVICESPECIFICPARAMETER(Dev,
		Pin0GpioFunctionality);
	if (InterruptConfig == VL53L0X_REG_SYSTEM_INTERRUPT_GPIO_NEW_SAMPLE_READY) {
		Status = VL53L0X_GetInterruptMaskStatus(Dev, &InterruptMask);
		if (Status == VL53L0X_ERROR_NONE && InterruptMask ==
				VL53L0X_REG_SYSTEM_INTERRUPT_GPIO_NEW_SAMPLE_READY)
			*pMeasurementDataReady = 1;
	} else {
		/* GPIO off and threshold modes use the status bit for readiness.
		 * The error interrupt remains authoritative in every mode. */
		Status = VL53L0X_RdByte(Dev, VL53L0X_REG_RESULT_RANGE_STATUS,
			&SysRangeStatusRegister);
		if (Status == VL53L0X_ERROR_NONE)
			Status = VL53L0X_GetInterruptMaskStatus(Dev, &InterruptMask);
		if (Status == VL53L0X_ERROR_NONE && (SysRangeStatusRegister & 0x01))
			*pMeasurementDataReady = 1;
	}

	LOG_FUNCTION_END(Status);
	return Status;
}

VL53L0X_Error VL53L0X_WaitDeviceReadyForNewMeasurement(VL53L0X_DEV Dev,
	uint32_t MaxLoop)
{
	VL53L0X_Error Status = VL53L0X_ERROR_NOT_IMPLEMENTED;
	LOG_FUNCTION_START("");

	/* not implemented for VL53L0X */

	LOG_FUNCTION_END(Status);
	return Status;
}


/* Keep the device's whole- or quarter-mm units until the final split.
 * Both the Q16.16 rate times Q8.8 SPADs and range times signal can
 * exceed 32 bits. A nonpositive residual cannot yield a valid range. */
static int compensate_range(uint16_t *range, FixPoint1616_t signal,
		FixPoint1616_t rate, uint16_t spads_q8)
{
	uint64_t xtalk = ((uint64_t)rate * spads_q8) >> 8;
	uint64_t corrected;

	if (xtalk >= signal)
		return 0;
	corrected = ((uint64_t)*range * signal) / (signal - xtalk);
	if (corrected > UINT16_MAX)
		return 0;
	*range = (uint16_t)corrected;
	return 1;
}

VL53L0X_Error VL53L0X_GetRangingMeasurementData(VL53L0X_DEV Dev,
	VL53L0X_RangingMeasurementData_t *pRangingMeasurementData)
{
	VL53L0X_Error Status = VL53L0X_ERROR_NONE;
	uint8_t DeviceRangeStatus;
	uint8_t RangeFractionalEnable;
	uint8_t PalRangeStatus;
	uint8_t XTalkCompensationEnable;
	uint16_t AmbientRate;
	FixPoint1616_t SignalRate;
	FixPoint1616_t XTalkCompensationRateMegaCps;
	uint16_t EffectiveSpadRtnCount;
	uint16_t range;
	uint16_t LinearityCorrectiveGain;
	uint8_t localBuffer[12];
	VL53L0X_RangingMeasurementData_t LastRangeDataBuffer;

	LOG_FUNCTION_START("");

	Status = ranging_status(Dev, 1);
	if (Status != VL53L0X_ERROR_NONE)
		return Status;

	if (PALDevDataGet(Dev, RangeResultState) == VL53L0X_RESULT_CHECK_READY) {
		uint8_t ready;
		Status = VL53L0X_GetMeasurementDataReady(Dev, &ready);
		if (Status != VL53L0X_ERROR_NONE)
			return Status;
		if (!ready)
			return VL53L0X_ERROR_INVALID_COMMAND;
	} else if (PALDevDataGet(Dev, RangeResultState) != VL53L0X_RESULT_SINGLE_COMPLETE) {
		return VL53L0X_ERROR_INVALID_COMMAND;
	}

	/* Read the 12-byte result block (0x14 through 0x1f) in one burst. */
	Status = VL53L0X_ReadMulti(Dev, 0x14, localBuffer, sizeof localBuffer);

	if (Status == VL53L0X_ERROR_NONE) {

		pRangingMeasurementData->ZoneId = 0; /* Only one zone */
		pRangingMeasurementData->TimeStamp = 0; /* Not Implemented */

		range = VL53L0X_MAKEUINT16(localBuffer[11], localBuffer[10]);

		pRangingMeasurementData->MeasurementTimeUsec = 0;

		SignalRate = VL53L0X_FIXPOINT97TOFIXPOINT1616(
			VL53L0X_MAKEUINT16(localBuffer[7], localBuffer[6]));
		/* peak_signal_count_rate_rtn_mcps */
		pRangingMeasurementData->SignalRateRtnMegaCps = SignalRate;

		AmbientRate = VL53L0X_MAKEUINT16(localBuffer[9], localBuffer[8]);
		pRangingMeasurementData->AmbientRateRtnMegaCps =
			VL53L0X_FIXPOINT97TOFIXPOINT1616(AmbientRate);

		EffectiveSpadRtnCount = VL53L0X_MAKEUINT16(localBuffer[3],
			localBuffer[2]);
		/* EffectiveSpadRtnCount is 8.8 format */
		pRangingMeasurementData->EffectiveSpadRtnCount =
			EffectiveSpadRtnCount;

		DeviceRangeStatus = localBuffer[0];

		/* Get Linearity Corrective Gain */
		LinearityCorrectiveGain = PALDevDataGet(Dev,
			LinearityCorrectiveGain);

		RangeFractionalEnable = PALDevDataGet(Dev, ResultFractionalEnable);

		if (LinearityCorrectiveGain != 1000) {

			range = (uint16_t)(((uint32_t)LinearityCorrectiveGain
				* range + 500U) / 1000U);

			/* Implement Xtalk */
			VL53L0X_GETPARAMETERFIELD(Dev,
				XTalkCompensationRateMegaCps,
				XTalkCompensationRateMegaCps);
			VL53L0X_GETPARAMETERFIELD(Dev, XTalkCompensationEnable,
				XTalkCompensationEnable);

			if (XTalkCompensationEnable &&
			    !compensate_range(&range, SignalRate,
				    XTalkCompensationRateMegaCps, EffectiveSpadRtnCount)) {
				/* Let the PAL report signal failure (RangeStatus 2)
				 * without masking an existing device error. */
				range = 0;
				if (((DeviceRangeStatus & 0x78) >> 3) ==
				    VL53L0X_DEVICEERROR_RANGECOMPLETE)
					DeviceRangeStatus = VL53L0X_DEVICEERROR_MSRCNOTARGET << 3;
			}

		}

		if (RangeFractionalEnable) {
			pRangingMeasurementData->RangeMilliMeter = range >> 2;
			pRangingMeasurementData->RangeFractionalPart =
				(uint8_t)((range & 0x03) << 6);
		} else {
			pRangingMeasurementData->RangeMilliMeter = range;
			pRangingMeasurementData->RangeFractionalPart = 0;
		}

		/*
		 * For a standard definition of RangeStatus, this should
		 * return 0 in case of good result after a ranging
		 * The range status depends on the device so call a device
		 * specific function to obtain the right Status.
		 */
		Status |= VL53L0X_get_pal_range_status(Dev, DeviceRangeStatus,
			SignalRate, EffectiveSpadRtnCount,
			pRangingMeasurementData, &PalRangeStatus);

		if (Status == VL53L0X_ERROR_NONE)
			pRangingMeasurementData->RangeStatus = PalRangeStatus;

	}

	if (Status == VL53L0X_ERROR_NONE) {
		/* Copy last read data into Dev buffer */
		LastRangeDataBuffer = PALDevDataGet(Dev, LastRangeMeasure);

		LastRangeDataBuffer.RangeMilliMeter =
			pRangingMeasurementData->RangeMilliMeter;
		LastRangeDataBuffer.RangeFractionalPart =
			pRangingMeasurementData->RangeFractionalPart;
		LastRangeDataBuffer.RangeDMaxMilliMeter =
			pRangingMeasurementData->RangeDMaxMilliMeter;
		LastRangeDataBuffer.MeasurementTimeUsec =
			pRangingMeasurementData->MeasurementTimeUsec;
		LastRangeDataBuffer.SignalRateRtnMegaCps =
			pRangingMeasurementData->SignalRateRtnMegaCps;
		LastRangeDataBuffer.AmbientRateRtnMegaCps =
			pRangingMeasurementData->AmbientRateRtnMegaCps;
		LastRangeDataBuffer.EffectiveSpadRtnCount =
			pRangingMeasurementData->EffectiveSpadRtnCount;
		LastRangeDataBuffer.RangeStatus =
			pRangingMeasurementData->RangeStatus;

		PALDevDataSet(Dev, LastRangeMeasure, LastRangeDataBuffer);
		if (single_pending(Dev)) {
			PALDevDataSet(Dev, RangeResultState, VL53L0X_RESULT_SINGLE_COMPLETE);
			PALDevDataSet(Dev, PalState, VL53L0X_STATE_IDLE);
		}
	}

	LOG_FUNCTION_END(Status);
	return Status;
}

VL53L0X_Error VL53L0X_GetMeasurementRefSignal(VL53L0X_DEV Dev,
	FixPoint1616_t *pMeasurementRefSignal)
{
	VL53L0X_Error Status = VL53L0X_ERROR_NONE;
	uint8_t SignalRefClipLimitCheckEnable = 0;
	LOG_FUNCTION_START("");

	Status = VL53L0X_GetLimitCheckEnable(Dev,
			VL53L0X_CHECKENABLE_SIGNAL_REF_CLIP,
			&SignalRefClipLimitCheckEnable);
	if (SignalRefClipLimitCheckEnable != 0) {
		*pMeasurementRefSignal = PALDevDataGet(Dev, LastSignalRefMcps);
	} else {
		Status = VL53L0X_ERROR_INVALID_COMMAND;
	}
	LOG_FUNCTION_END(Status);

	return Status;
}

VL53L0X_Error VL53L0X_GetHistogramMeasurementData(VL53L0X_DEV Dev,
	VL53L0X_HistogramMeasurementData_t *pHistogramMeasurementData)
{
	VL53L0X_Error Status = VL53L0X_ERROR_NOT_IMPLEMENTED;
	LOG_FUNCTION_START("");

	LOG_FUNCTION_END(Status);
	return Status;
}

VL53L0X_Error VL53L0X_PerformSingleRangingMeasurement(VL53L0X_DEV Dev,
	VL53L0X_RangingMeasurementData_t *pRangingMeasurementData)
{
	VL53L0X_Error Status = VL53L0X_ERROR_NONE;

	LOG_FUNCTION_START("");

	Status = ranging_status(Dev, 0);
	if (Status != VL53L0X_ERROR_NONE)
		return Status;

	/* This function will do a complete single ranging
	 * Here we fix the mode! */
	Status = VL53L0X_SetDeviceMode(Dev, VL53L0X_DEVICEMODE_SINGLE_RANGING);

	if (Status == VL53L0X_ERROR_NONE)
		Status = VL53L0X_PerformSingleMeasurement(Dev);


	if (Status == VL53L0X_ERROR_NONE)
		Status = VL53L0X_GetRangingMeasurementData(Dev,
			pRangingMeasurementData);


	if (Status == VL53L0X_ERROR_NONE)
		Status = VL53L0X_ClearInterruptMask(Dev, 0);


	LOG_FUNCTION_END(Status);
	return Status;
}

VL53L0X_Error VL53L0X_SetNumberOfROIZones(VL53L0X_DEV Dev,
	uint8_t NumberOfROIZones)
{
	VL53L0X_Error Status = VL53L0X_ERROR_NONE;

	LOG_FUNCTION_START("");

	if (NumberOfROIZones != 1)
		Status = VL53L0X_ERROR_INVALID_PARAMS;


	LOG_FUNCTION_END(Status);
	return Status;
}

VL53L0X_Error VL53L0X_GetNumberOfROIZones(VL53L0X_DEV Dev,
	uint8_t *pNumberOfROIZones)
{
	VL53L0X_Error Status = VL53L0X_ERROR_NONE;

	LOG_FUNCTION_START("");

	*pNumberOfROIZones = 1;

	LOG_FUNCTION_END(Status);
	return Status;
}

VL53L0X_Error VL53L0X_GetMaxNumberOfROIZones(VL53L0X_DEV Dev,
	uint8_t *pMaxNumberOfROIZones)
{
	VL53L0X_Error Status = VL53L0X_ERROR_NONE;

	LOG_FUNCTION_START("");

	*pMaxNumberOfROIZones = 1;

	LOG_FUNCTION_END(Status);
	return Status;
}

/* End Group PAL Measurement Functions */

VL53L0X_Error VL53L0X_SetGpioConfig(VL53L0X_DEV Dev, uint8_t Pin,
	VL53L0X_DeviceModes DeviceMode, VL53L0X_GpioFunctionality Functionality,
	VL53L0X_InterruptPolarity Polarity)
{
	if (single_pending(Dev))
		return VL53L0X_ERROR_INVALID_COMMAND;

	VL53L0X_Error Status = VL53L0X_ERROR_NONE;
	uint8_t data;

	LOG_FUNCTION_START("");

	if (Pin != 0) {
		Status = VL53L0X_ERROR_GPIO_NOT_EXISTING;
	} else if (DeviceMode == VL53L0X_DEVICEMODE_GPIO_DRIVE) {
		if (Polarity == VL53L0X_INTERRUPTPOLARITY_LOW)
			data = 0x10;
		else
			data = 1;

		Status = VL53L0X_WrByte(Dev,
		VL53L0X_REG_GPIO_HV_MUX_ACTIVE_HIGH, data);

	} else if (DeviceMode == VL53L0X_DEVICEMODE_GPIO_OSC) {

		Status |= VL53L0X_WrByte(Dev, 0xff, 0x01);
		Status |= VL53L0X_WrByte(Dev, 0x00, 0x00);

		Status |= VL53L0X_WrByte(Dev, 0xff, 0x00);
		Status |= VL53L0X_WrByte(Dev, 0x80, 0x01);
		Status |= VL53L0X_WrByte(Dev, 0x85, 0x02);

		Status |= VL53L0X_WrByte(Dev, 0xff, 0x04);
		Status |= VL53L0X_WrByte(Dev, 0xcd, 0x00);
		Status |= VL53L0X_WrByte(Dev, 0xcc, 0x11);

		Status |= VL53L0X_WrByte(Dev, 0xff, 0x07);
		Status |= VL53L0X_WrByte(Dev, 0xbe, 0x00);

		Status |= VL53L0X_WrByte(Dev, 0xff, 0x06);
		Status |= VL53L0X_WrByte(Dev, 0xcc, 0x09);

		Status |= VL53L0X_WrByte(Dev, 0xff, 0x00);
		Status |= VL53L0X_WrByte(Dev, 0xff, 0x01);
		Status |= VL53L0X_WrByte(Dev, 0x00, 0x00);

	} else {

		if (Status == VL53L0X_ERROR_NONE) {
			switch (Functionality) {
			case VL53L0X_GPIOFUNCTIONALITY_OFF:
				data = 0x00;
				break;
			case VL53L0X_GPIOFUNCTIONALITY_THRESHOLD_CROSSED_LOW:
				data = 0x01;
				break;
			case VL53L0X_GPIOFUNCTIONALITY_THRESHOLD_CROSSED_HIGH:
				data = 0x02;
				break;
			case VL53L0X_GPIOFUNCTIONALITY_THRESHOLD_CROSSED_OUT:
				data = 0x03;
				break;
			case VL53L0X_GPIOFUNCTIONALITY_NEW_MEASURE_READY:
				data = 0x04;
				break;
			default:
				Status =
				VL53L0X_ERROR_GPIO_FUNCTIONALITY_NOT_SUPPORTED;
			}
		}

		if (Status == VL53L0X_ERROR_NONE)
			Status = VL53L0X_WrByte(Dev,
			VL53L0X_REG_SYSTEM_INTERRUPT_CONFIG_GPIO, data);

		if (Status == VL53L0X_ERROR_NONE) {
			if (Polarity == VL53L0X_INTERRUPTPOLARITY_LOW)
				data = 0;
			else
				data = (uint8_t)(1 << 4);

			Status = VL53L0X_UpdateByte(Dev,
			VL53L0X_REG_GPIO_HV_MUX_ACTIVE_HIGH, 0xEF, data);
		}

		if (Status == VL53L0X_ERROR_NONE)
			VL53L0X_SETDEVICESPECIFICPARAMETER(Dev,
				Pin0GpioFunctionality, Functionality);

		if (Status == VL53L0X_ERROR_NONE)
			Status = VL53L0X_ClearInterruptMask(Dev, 0);

	}

	LOG_FUNCTION_END(Status);
	return Status;
}

VL53L0X_Error VL53L0X_GetGpioConfig(VL53L0X_DEV Dev, uint8_t Pin,
	VL53L0X_DeviceModes *pDeviceMode,
	VL53L0X_GpioFunctionality *pFunctionality,
	VL53L0X_InterruptPolarity *pPolarity)
{
	VL53L0X_Error Status = VL53L0X_ERROR_NONE;
	VL53L0X_GpioFunctionality GpioFunctionality = VL53L0X_GPIOFUNCTIONALITY_OFF;
	uint8_t data;

	LOG_FUNCTION_START("");

	/* pDeviceMode not managed by Ewok it return the current mode */

	Status = VL53L0X_GetDeviceMode(Dev, pDeviceMode);

	if (Status == VL53L0X_ERROR_NONE) {
		if (Pin != 0) {
			Status = VL53L0X_ERROR_GPIO_NOT_EXISTING;
		} else {
			Status = VL53L0X_RdByte(Dev,
			VL53L0X_REG_SYSTEM_INTERRUPT_CONFIG_GPIO, &data);
		}
	}

	if (Status == VL53L0X_ERROR_NONE) {
		switch (data & 0x07) {
		case 0x00:
			GpioFunctionality = VL53L0X_GPIOFUNCTIONALITY_OFF;
			break;
		case 0x01:
			GpioFunctionality =
			VL53L0X_GPIOFUNCTIONALITY_THRESHOLD_CROSSED_LOW;
			break;
		case 0x02:
			GpioFunctionality =
			VL53L0X_GPIOFUNCTIONALITY_THRESHOLD_CROSSED_HIGH;
			break;
		case 0x03:
			GpioFunctionality =
			VL53L0X_GPIOFUNCTIONALITY_THRESHOLD_CROSSED_OUT;
			break;
		case 0x04:
			GpioFunctionality =
			VL53L0X_GPIOFUNCTIONALITY_NEW_MEASURE_READY;
			break;
		default:
			Status = VL53L0X_ERROR_GPIO_FUNCTIONALITY_NOT_SUPPORTED;
		}
	}

	if (Status == VL53L0X_ERROR_NONE)
		Status = VL53L0X_RdByte(Dev, VL53L0X_REG_GPIO_HV_MUX_ACTIVE_HIGH,
			&data);

	if (Status == VL53L0X_ERROR_NONE) {
		if ((data & (uint8_t)(1 << 4)) == 0)
			*pPolarity = VL53L0X_INTERRUPTPOLARITY_LOW;
		else
			*pPolarity = VL53L0X_INTERRUPTPOLARITY_HIGH;
	}

	if (Status == VL53L0X_ERROR_NONE) {
		*pFunctionality = GpioFunctionality;
		VL53L0X_SETDEVICESPECIFICPARAMETER(Dev, Pin0GpioFunctionality,
			GpioFunctionality);
	}

	LOG_FUNCTION_END(Status);
	return Status;
}

VL53L0X_Error VL53L0X_SetInterruptThresholds(VL53L0X_DEV Dev,
	VL53L0X_DeviceModes DeviceMode, FixPoint1616_t ThresholdLow,
	FixPoint1616_t ThresholdHigh)
{
	if (single_pending(Dev))
		return VL53L0X_ERROR_INVALID_COMMAND;

	VL53L0X_Error Status = VL53L0X_ERROR_NONE;
	uint16_t Threshold16;
	LOG_FUNCTION_START("");

	/* no dependency on DeviceMode for Ewok */
	/* Need to divide by 2 because the FW will apply a x2 */
	Threshold16 = (uint16_t)((ThresholdLow >> 17) & 0x00fff);
	Status = VL53L0X_WrWord(Dev, VL53L0X_REG_SYSTEM_THRESH_LOW, Threshold16);

	if (Status == VL53L0X_ERROR_NONE) {
		/* Need to divide by 2 because the FW will apply a x2 */
		Threshold16 = (uint16_t)((ThresholdHigh >> 17) & 0x00fff);
		Status = VL53L0X_WrWord(Dev, VL53L0X_REG_SYSTEM_THRESH_HIGH,
			Threshold16);
	}

	LOG_FUNCTION_END(Status);
	return Status;
}

VL53L0X_Error VL53L0X_GetInterruptThresholds(VL53L0X_DEV Dev,
	VL53L0X_DeviceModes DeviceMode, FixPoint1616_t *pThresholdLow,
	FixPoint1616_t *pThresholdHigh)
{
	VL53L0X_Error Status = VL53L0X_ERROR_NONE;
	uint16_t Threshold16;
	LOG_FUNCTION_START("");

	/* no dependency on DeviceMode for Ewok */

	Status = VL53L0X_RdWord(Dev, VL53L0X_REG_SYSTEM_THRESH_LOW, &Threshold16);
	/* Need to multiply by 2 because the FW will apply a x2 */
	*pThresholdLow = (FixPoint1616_t)((0x00fff & Threshold16) << 17);

	if (Status == VL53L0X_ERROR_NONE) {
		Status = VL53L0X_RdWord(Dev, VL53L0X_REG_SYSTEM_THRESH_HIGH,
			&Threshold16);
		/* Need to multiply by 2 because the FW will apply a x2 */
		*pThresholdHigh =
			(FixPoint1616_t)((0x00fff & Threshold16) << 17);
	}

	LOG_FUNCTION_END(Status);
	return Status;
}

VL53L0X_Error VL53L0X_GetStopCompletedStatus(VL53L0X_DEV Dev,
	uint32_t *pStopStatus)
{
	VL53L0X_Error Status = VL53L0X_ERROR_NONE;
	uint8_t Byte = 0;
	LOG_FUNCTION_START("");

	Status = VL53L0X_WrByte(Dev, 0xFF, 0x01);

	if (Status == VL53L0X_ERROR_NONE)
		Status = VL53L0X_RdByte(Dev, 0x04, &Byte);

	if (Status == VL53L0X_ERROR_NONE)
		Status = VL53L0X_WrByte(Dev, 0xFF, 0x0);

	*pStopStatus = Byte;

	if (Byte == 0) {
		Status = VL53L0X_WrByte(Dev, 0x80, 0x01);
		Status = VL53L0X_WrByte(Dev, 0xFF, 0x01);
		Status = VL53L0X_WrByte(Dev, 0x00, 0x00);
		Status = VL53L0X_WrByte(Dev, 0x91,
			PALDevDataGet(Dev, StopVariable));
		Status = VL53L0X_WrByte(Dev, 0x00, 0x01);
		Status = VL53L0X_WrByte(Dev, 0xFF, 0x00);
		Status = VL53L0X_WrByte(Dev, 0x80, 0x00);
	}

	LOG_FUNCTION_END(Status);
	return Status;
}

/* Group PAL Interrupt Functions */
VL53L0X_Error VL53L0X_ClearInterruptMask(VL53L0X_DEV Dev, uint32_t InterruptMask)
{
	VL53L0X_Error Status = VL53L0X_ERROR_NONE;
	int pending = single_pending(Dev);
	LOG_FUNCTION_START("");

	/* A stop timeout requires a completed stop or a reset. */
	if (PALDevDataGet(Dev, PalState) == VL53L0X_STATE_RUNNING &&
			PALDevDataGet(Dev, RangeResultState) == VL53L0X_RESULT_STOPPING)
		return VL53L0X_ERROR_INVALID_COMMAND;

	/* A normal one-shot owns its ready indication until the data are
	 * read. Only an error may be acknowledged in place of that read. */
	if (pending && PALDevDataGet(Dev, RangeResultState) != VL53L0X_RESULT_DISCARDED) {
		uint32_t interrupt;
		Status = VL53L0X_GetInterruptMaskStatus(Dev, &interrupt);
		if (Status == VL53L0X_ERROR_NONE)
			return VL53L0X_ERROR_INVALID_COMMAND;
		if (Status != VL53L0X_ERROR_RANGE_ERROR)
			return Status;
	}

	Status = clear_measurement_irq(Dev, pending ||
		(PALDevDataGet(Dev, PalState) == VL53L0X_STATE_IDLE &&
		 PALDevDataGet(Dev, RangeResultState) == VL53L0X_RESULT_CHECK_READY));
	if (Status == VL53L0X_ERROR_NONE) {
		if (pending)
			PALDevDataSet(Dev, PalState, VL53L0X_STATE_IDLE);
		if (PALDevDataGet(Dev, PalState) == VL53L0X_STATE_IDLE &&
				PALDevDataGet(Dev, RangeResultState) == VL53L0X_RESULT_CHECK_READY)
			PALDevDataSet(Dev, RangeResultState, VL53L0X_RESULT_DISCARDED);
	}

	LOG_FUNCTION_END(Status);
	return Status;
}

VL53L0X_Error VL53L0X_GetInterruptMaskStatus(VL53L0X_DEV Dev,
	uint32_t *pInterruptMaskStatus)
{
	VL53L0X_Error Status = VL53L0X_ERROR_NONE;
	uint8_t Byte;
	LOG_FUNCTION_START("");

	Status = VL53L0X_RdByte(Dev, VL53L0X_REG_RESULT_INTERRUPT_STATUS, &Byte);
	*pInterruptMaskStatus = Byte & 0x07;

	if (Byte & 0x18)
		Status = VL53L0X_ERROR_RANGE_ERROR;

	LOG_FUNCTION_END(Status);
	return Status;
}

VL53L0X_Error VL53L0X_EnableInterruptMask(VL53L0X_DEV Dev, uint32_t InterruptMask)
{
	VL53L0X_Error Status = VL53L0X_ERROR_NOT_IMPLEMENTED;
	LOG_FUNCTION_START("");

	/* not implemented for VL53L0X */

	LOG_FUNCTION_END(Status);
	return Status;
}

/* End Group PAL Interrupt Functions */

/* Group SPAD functions */

VL53L0X_Error VL53L0X_SetSpadAmbientDamperThreshold(VL53L0X_DEV Dev,
	uint16_t SpadAmbientDamperThreshold)
{
	if (single_pending(Dev))
		return VL53L0X_ERROR_INVALID_COMMAND;

	VL53L0X_Error Status = VL53L0X_ERROR_NONE;
	LOG_FUNCTION_START("");

	Status = VL53L0X_WrByte(Dev, 0xFF, 0x01);
	Status |= VL53L0X_WrWord(Dev, 0x40, SpadAmbientDamperThreshold);
	Status |= VL53L0X_WrByte(Dev, 0xFF, 0x00);

	LOG_FUNCTION_END(Status);
	return Status;
}

VL53L0X_Error VL53L0X_GetSpadAmbientDamperThreshold(VL53L0X_DEV Dev,
	uint16_t *pSpadAmbientDamperThreshold)
{
	VL53L0X_Error Status = VL53L0X_ERROR_NONE;
	LOG_FUNCTION_START("");

	Status = VL53L0X_WrByte(Dev, 0xFF, 0x01);
	Status |= VL53L0X_RdWord(Dev, 0x40, pSpadAmbientDamperThreshold);
	Status |= VL53L0X_WrByte(Dev, 0xFF, 0x00);

	LOG_FUNCTION_END(Status);
	return Status;
}

VL53L0X_Error VL53L0X_SetSpadAmbientDamperFactor(VL53L0X_DEV Dev,
	uint16_t SpadAmbientDamperFactor)
{
	if (single_pending(Dev))
		return VL53L0X_ERROR_INVALID_COMMAND;

	VL53L0X_Error Status = VL53L0X_ERROR_NONE;
	uint8_t Byte;
	LOG_FUNCTION_START("");

	Byte = (uint8_t)(SpadAmbientDamperFactor & 0x00FF);

	Status = VL53L0X_WrByte(Dev, 0xFF, 0x01);
	Status |= VL53L0X_WrByte(Dev, 0x42, Byte);
	Status |= VL53L0X_WrByte(Dev, 0xFF, 0x00);

	LOG_FUNCTION_END(Status);
	return Status;
}

VL53L0X_Error VL53L0X_GetSpadAmbientDamperFactor(VL53L0X_DEV Dev,
	uint16_t *pSpadAmbientDamperFactor)
{
	VL53L0X_Error Status = VL53L0X_ERROR_NONE;
	uint8_t Byte;
	LOG_FUNCTION_START("");

	Status = VL53L0X_WrByte(Dev, 0xFF, 0x01);
	Status |= VL53L0X_RdByte(Dev, 0x42, &Byte);
	Status |= VL53L0X_WrByte(Dev, 0xFF, 0x00);
	*pSpadAmbientDamperFactor = (uint16_t)Byte;

	LOG_FUNCTION_END(Status);
	return Status;
}

/* END Group SPAD functions */

/*****************************************************************************
 * Internal functions
 *****************************************************************************/

VL53L0X_Error VL53L0X_SetReferenceSpads(VL53L0X_DEV Dev, uint32_t count,
	uint8_t isApertureSpads)
{
	VL53L0X_Error Status = configuration_status(Dev);
	LOG_FUNCTION_START("");

	if (Status != VL53L0X_ERROR_NONE)
		return Status;
	if (PALDevDataGet(Dev, PalState) != VL53L0X_STATE_IDLE)
		return VL53L0X_ERROR_INVALID_COMMAND;
	/* A saved profile requires at least three. StaticInit accepts
	 * factory counts of one or two through the internal setter. */
	if (isApertureSpads > 1 || count < 3 || count > (isApertureSpads ? 32U : 12U))
		return VL53L0X_ERROR_INVALID_PARAMS;

	Status = VL53L0X_set_reference_spads(Dev, count, isApertureSpads);

	LOG_FUNCTION_END(Status);

	return Status;
}

VL53L0X_Error VL53L0X_GetReferenceSpads(VL53L0X_DEV Dev, uint32_t *pSpadCount,
	uint8_t *pIsApertureSpads)
{
	VL53L0X_Error Status = VL53L0X_ERROR_NONE;
	LOG_FUNCTION_START("");

	if (Dev->io_error)
		return VL53L0X_ERROR_CONTROL_INTERFACE;
	if (PALDevDataGet(Dev, PalState) == VL53L0X_STATE_UNKNOWN)
		return VL53L0X_ERROR_INVALID_COMMAND;
	Status = VL53L0X_get_reference_spads(Dev, pSpadCount, pIsApertureSpads);

	LOG_FUNCTION_END(Status);

	return Status;
}

VL53L0X_Error VL53L0X_PerformRefSpadManagement(VL53L0X_DEV Dev,
	uint32_t *refSpadCount, uint8_t *isApertureSpads)
{
	VL53L0X_Error Status = VL53L0X_ERROR_NONE;
	LOG_FUNCTION_START("");

	Status = ranging_status(Dev, 0);
	if (Status != VL53L0X_ERROR_NONE)
		return Status;
	Status = VL53L0X_perform_ref_spad_management(Dev, refSpadCount,
		isApertureSpads);

	LOG_FUNCTION_END(Status);

	return Status;
}
