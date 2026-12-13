/**
 * @file sfoc_codec.h
 * @brief SiliconFOC 通用通信帧编解码实现
 */

#ifndef SFOC_CODEC_H
#define SFOC_CODEC_H

#include <stddef.h>
#include <stdint.h>

#define SFOC_FRAME_MAGIC       0x74U   // 协议魔数
#define SFOC_FRAME_HDR_SIZE    3U      // 帧头长度：magic(1)+cmd(1)+len(1)
#define SFOC_FRAME_CRC_SIZE    2U      // 帧尾 CRC 长度
#define SFOC_MAX_PAYLOAD_LEN   64U     // 最大 payload 长度
#define SFOC_FRAME_OVERHEAD    (SFOC_FRAME_HDR_SIZE + SFOC_FRAME_CRC_SIZE) // 最小帧长度
#define SFOC_MAX_FRAME_SIZE    (SFOC_FRAME_OVERHEAD + SFOC_MAX_PAYLOAD_LEN) // 最大帧总字节数

/**
 * @brief 错误码
 */
typedef enum {
	SFOC_CODEC_OK              = 0,  // 成功
	SFOC_CODEC_ERR_PARAM       = -1, // 参数非法
	SFOC_CODEC_ERR_BUF_SMALL   = -2, // 输出缓冲区空间不足
	SFOC_CODEC_ERR_MAGIC       = -3, // 帧头 magic 不等于 0x74
	SFOC_CODEC_ERR_LEN         = -4, // 输入字节不足一帧，或 len 不符约定
	SFOC_CODEC_ERR_CRC         = -5, // CRC-16 校验失败
	SFOC_CODEC_ERR_UNKNOWN_CMD = -6, // 指令码未在内部驱动表中注册
} sfoc_codec_err_t;

/**
 * @brief 通用指令码定义
 */
typedef enum {
	SFOC_CMD_VERSION   = 0x00U, // 版本校验
	SFOC_CMD_ESTOP     = 0x01U, // 电机急停
	SFOC_CMD_CH_INIT   = 0x02U, // 通道初始化
	SFOC_CMD_SET_STATE = 0x03U, // 工作状态设置
	SFOC_CMD_GET_STATE = 0x04U, // 工作状态查询
	SFOC_CMD_FAULT_OP  = 0x05U, // 故障查询与清除
} sfoc_cmd_t;

/**
 * @brief 线上统一响应状态码
 */
typedef enum {
	SFOC_STATUS_OK            = 0x00U, // 成功
	SFOC_STATUS_CRC_ERR       = 0x01U, // CRC 校验失败
	SFOC_STATUS_UNVERIFIED    = 0x02U, // 未通过版本校验
	SFOC_STATUS_INVALID_PARAM = 0x03U, // 参数或模式非法
	SFOC_STATUS_INVALID_STATE = 0x04U, // 状态不允许
	SFOC_STATUS_HW_FAIL       = 0x05U, // 硬件执行失败
} sfoc_status_t;

/**
 * @brief 解码后数据结构
 */
typedef struct {
	uint8_t        cmd;     // 指令类型码
	uint8_t        len;     // payload 有效字节数
	const uint8_t *payload; // 指向输入缓冲区中的 payload 起始位置；len=0 时为 NULL
} sfoc_frame_view_t;

/**
 * @brief 响应帧解码结果结构体
 */
typedef struct {
	uint8_t cmd;    			// 命中的指令类型码
	uint8_t status; 			// 线上响应状态码（0x00 无此字节时默认置为 SFOC_STATUS_OK）
	union {
		struct {
			uint32_t fpga_hash; // 0x00: FPGA 侧 32 位 SiliconFOC 指纹
		} version;

		struct {
			uint8_t cur_state;  // 0x03: 当前工作状态 (0x00=停 / 0xFF=启动)
		} set_state;

		struct {
			uint8_t cur_state;  // 0x04: 当前状态 (0x00=停 / 0xFF=运 / 0xFE=故障)
			uint8_t fault_flag; // 0x04: 故障标志（非 0 表示存在故障）
		} get_state;

		struct {
			uint16_t fault_map; // 0x05: 故障位图 (b0过流/b1传感/b2堵转/b3压/b4狗/b5急停)
		} fault;
	} data;
} sfoc_resp_t;

/* ###########################################################################
								小端序读写辅助函数
############################################################################### */

/** @brief 按小端序写入 uint16_t */
static inline void sfoc_put_u16_le(uint8_t *dst, uint16_t val)
{
	dst[0] = (uint8_t)(val & 0xFFU);
	dst[1] = (uint8_t)((val >> 8U) & 0xFFU);
}

/** @brief 按小端序写入 int16_t */
static inline void sfoc_put_i16_le(uint8_t *dst, int16_t val)
{
	sfoc_put_u16_le(dst, (uint16_t)val);
}

/** @brief 按小端序写入 uint32_t */
static inline void sfoc_put_u32_le(uint8_t *dst, uint32_t val)
{
	dst[0] = (uint8_t)(val & 0xFFU);
	dst[1] = (uint8_t)((val >> 8U) & 0xFFU);
	dst[2] = (uint8_t)((val >> 16U) & 0xFFU);
	dst[3] = (uint8_t)((val >> 24U) & 0xFFU);
}

/** @brief 按小端序写入 int32_t */
static inline void sfoc_put_i32_le(uint8_t *dst, int32_t val)
{
	sfoc_put_u32_le(dst, (uint32_t)val);
}

/** @brief 按小端序读取 uint16_t */
static inline uint16_t sfoc_get_u16_le(const uint8_t *src)
{
	return (uint16_t)((uint16_t)src[0] | ((uint16_t)src[1] << 8U));
}

/** @brief 按小端序读取 int16_t */
static inline int16_t sfoc_get_i16_le(const uint8_t *src)
{
	return (int16_t)sfoc_get_u16_le(src);
}

/** @brief 按小端序读取 uint32_t */
static inline uint32_t sfoc_get_u32_le(const uint8_t *src)
{
	return ((uint32_t)src[0]) |
	       ((uint32_t)src[1] << 8U) |
	       ((uint32_t)src[2] << 16U) |
	       ((uint32_t)src[3] << 24U);
}

/** @brief 按小端序读取 int32_t */
static inline int32_t sfoc_get_i32_le(const uint8_t *src)
{
	return (int32_t)sfoc_get_u32_le(src);
}

/* ###########################################################################
								核心编解码 API
############################################################################### */

/**
 * @brief 将指令码与负载编码为完整的 SiliconFOC 协议帧
 * @param cmd      指令类型码
 * @param payload  负载数据指针（当 len == 0 时允许为 NULL）
 * @param len      负载长度（0 ~ SFOC_MAX_PAYLOAD_LEN）
 * @param out_buf  输出帧缓冲区
 * @param out_cap  输出缓冲区容量（至少为 len + SFOC_FRAME_OVERHEAD）
 * @param out_size [输出] 编码后的完整帧总字节数（允许为 NULL）
 * @return sfoc_codec_err_t 编解码状态码
 */
sfoc_codec_err_t sfoc_frame_encode(uint8_t cmd,
                                   const uint8_t *payload,
                                   uint8_t len,
                                   uint8_t *out_buf,
                                   size_t out_cap,
                                   size_t *out_size);

/**
 * @brief 外层帧格式拆包
 * @param in_buf    接收到的原始字节流缓冲区
 * @param in_size   缓冲区有效字节数
 * @param out_frame [输出] 拆包后的零拷贝帧视图结构体
 * @return sfoc_codec_err_t 拆包校验状态码
 */
sfoc_codec_err_t sfoc_frame_unpack(const uint8_t *in_buf,
                                   size_t in_size,
                                   sfoc_frame_view_t *out_frame);

/**
 * @brief 解码一帧响应数据
 * @param in_buf   接收到的原始字节流缓冲区
 * @param in_size  缓冲区有效字节数
 * @param out_resp [输出] 解析后的响应结果结构体
 * @return sfoc_codec_err_t 校验与解码结果
 */
sfoc_codec_err_t sfoc_frame_decode(const uint8_t *in_buf,
                                   size_t in_size,
                                   sfoc_resp_t *out_resp);

#endif /* SFOC_CODEC_H */
