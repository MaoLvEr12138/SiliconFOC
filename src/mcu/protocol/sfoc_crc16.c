/**
 * @file sfoc_crc16.c
 * @brief SiliconFOC 通用 CRC-16/CCITT-FALSE 实现
 */

#include "sfoc_crc16.h"

#define SFOC_CRC16_POLY 0x1021U // 生成多项式：x^16 + x^12 + x^5 + 1
#define SFOC_CRC16_INIT 0xFFFFU // CRC-16/CCITT-FALSE 初始值

/**
 * @brief 计算缓冲区的 CRC-16/CCITT-FALSE 校验值
 * @param data 待校验数据指针
 * @param len  待校验字节数
 * @return uint16_t 16 位 CRC 校验值
 */
uint16_t sfoc_crc16_calc(const uint8_t *data, size_t len)
{
	uint16_t crc = SFOC_CRC16_INIT;

	if ((data == NULL) || (len == 0U)) {
		return crc;
	}

	for (size_t i = 0U; i < len; i++) {
		crc ^= (uint16_t)((uint16_t)data[i] << 8U);

		for (uint8_t bit = 0U; bit < 8U; bit++) {
			if ((crc & 0x8000U) != 0U) {
				crc = (uint16_t)((crc << 1U) ^ SFOC_CRC16_POLY);
			} else {
				crc = (uint16_t)(crc << 1U);
			}
		}
	}

	return crc;
}
