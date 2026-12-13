/**
 * @file sfoc_crc16.h
 * @brief SiliconFOC 通用 CRC-16/CCITT-FALSE 校验接口
 *
 * 协议约定参数：
 *   - 算法标准：CRC-16/CCITT-FALSE
 *   - 生成多项式：0x1021
 *   - 初始值：0xFFFF
 *   - 输入/输出反转：无
 *   - 结果异或值：0x0000
 */

#ifndef SFOC_CRC16_H
#define SFOC_CRC16_H

#include <stddef.h>
#include <stdint.h>

/**
 * @brief 计算缓冲区的 CRC-16/CCITT-FALSE 校验值
 * @param data 待校验数据指针
 * @param len  待校验字节数
 * @return uint16_t 16 位 CRC 校验值
 */
uint16_t sfoc_crc16_calc(const uint8_t *data, size_t len);

#endif /* SFOC_CRC16_H */
