/**
 * @file sfoc_codec.c
 * @brief SiliconFOC 通用通信帧编解码实现
 */

#include "sfoc_codec.h"
#include "sfoc_crc16.h"

#include <string.h>

/* ###########################################################################
								各指令专属响应解码函数
############################################################################### */

/**
 * @brief 版本指纹校验
 * @param frame    帧视图
 * @param out_resp [输出] 解码结果
 * @return sfoc_codec_err_t 解码状态码
 */
static sfoc_codec_err_t decode_resp_version(const sfoc_frame_view_t *frame,
                                            sfoc_resp_t *out_resp)
{
	out_resp->status                 = SFOC_STATUS_OK;
	out_resp->data.version.fpga_hash = sfoc_get_u32_le(&frame->payload[0]);
	return SFOC_CODEC_OK;
}

/**
 * @brief 单字节状态响应（急停 / 通道初始化）
 * @param frame    帧视图
 * @param out_resp [输出] 解码结果
 * @return sfoc_codec_err_t 解码状态码
 */
static sfoc_codec_err_t decode_resp_status_only(const sfoc_frame_view_t *frame,
                                                sfoc_resp_t *out_resp)
{
	out_resp->status = frame->payload[0];
	return SFOC_CODEC_OK;
}

/**
 * @brief 工作状态设置
 * @param frame    帧视图
 * @param out_resp [输出] 解码结果
 * @return sfoc_codec_err_t 解码状态码
 */
static sfoc_codec_err_t decode_resp_set_state(const sfoc_frame_view_t *frame,
                                              sfoc_resp_t *out_resp)
{
	out_resp->status = frame->payload[0];
	if (out_resp->status != SFOC_STATUS_OK) {
		return SFOC_CODEC_OK;
	}
	if (frame->len < 2U) {
		return SFOC_CODEC_ERR_LEN;
	}

	out_resp->data.set_state.cur_state = frame->payload[1];
	return SFOC_CODEC_OK;
}

/**
 * @brief 工作状态查询
 * @param frame    帧视图
 * @param out_resp [输出] 解码结果
 * @return sfoc_codec_err_t 解码状态码
 */
static sfoc_codec_err_t decode_resp_get_state(const sfoc_frame_view_t *frame,
                                              sfoc_resp_t *out_resp)
{
	out_resp->status = frame->payload[0];
	if (out_resp->status != SFOC_STATUS_OK) {
		return SFOC_CODEC_OK;
	}
	if (frame->len < 3U) {
		return SFOC_CODEC_ERR_LEN;
	}

	out_resp->data.get_state.cur_state  = frame->payload[1];
	out_resp->data.get_state.fault_flag = frame->payload[2];
	return SFOC_CODEC_OK;
}

/**
 * @brief 故障查询与清除
 * @param frame    帧视图
 * @param out_resp [输出] 解码结果
 * @return sfoc_codec_err_t 解码状态码
 */
static sfoc_codec_err_t decode_resp_fault_op(const sfoc_frame_view_t *frame,
                                             sfoc_resp_t *out_resp)
{
	out_resp->status = frame->payload[0];
	if (out_resp->status != SFOC_STATUS_OK) {
		return SFOC_CODEC_OK;
	}
	if (frame->len < 3U) {
		return SFOC_CODEC_ERR_LEN;
	}

	out_resp->data.fault.fault_map = sfoc_get_u16_le(&frame->payload[1]);
	return SFOC_CODEC_OK;
}

/* ###########################################################################
								指令驱动表及查表函数
############################################################################### */

/**
 * @brief 驱动表单条指令解码回调函数原型
 */
typedef sfoc_codec_err_t (*sfoc_decode_fn_t)(const sfoc_frame_view_t *frame, sfoc_resp_t *out_resp);

/**
 * @brief 驱动表表项定义
 */
typedef struct {
	uint8_t          cmd;     // 指令类型码
	uint8_t          min_len; // 允许的最小 payload 字节数
	uint8_t          max_len; // 允许的最大 payload 字节数
	sfoc_decode_fn_t handler; // 该指令专属解码函数
} sfoc_cmd_desc_t;

/**
 * @brief 全局指令解码驱动表
 *
 * 后续扩展六步换相（0x20~0x3F）、有感 FOC（0x40~0x7F）、无感 FOC（0x80~0xBF）时，
 * 只需在此表中追加条目（或配合条件编译宏按需挂载），无需修改解码主流程。
 */
static const sfoc_cmd_desc_t g_cmd_decode_table[] = {
	/* cmd,                 min_len, max_len, handler */
	{ SFOC_CMD_VERSION,     4U,      4U,      decode_resp_version     },
	{ SFOC_CMD_ESTOP,       1U,      1U,      decode_resp_status_only },
	{ SFOC_CMD_CH_INIT,     1U,      1U,      decode_resp_status_only },
	{ SFOC_CMD_SET_STATE,   1U,      2U,      decode_resp_set_state   },
	{ SFOC_CMD_GET_STATE,   1U,      3U,      decode_resp_get_state   },
	{ SFOC_CMD_FAULT_OP,    1U,      3U,      decode_resp_fault_op    },
};

/**
 * @brief 在内部驱动表中按 cmd 查找对应的解码描述符
 * @param cmd 指令类型码
 * @return const sfoc_cmd_desc_t* 找到时返回对应描述符指针，未注册返回 NULL
 */
static const sfoc_cmd_desc_t *find_cmd_desc(uint8_t cmd)
{
	const size_t table_len = sizeof(g_cmd_decode_table) / sizeof(g_cmd_decode_table[0]);

	for (size_t i = 0U; i < table_len; i++) {
		if (g_cmd_decode_table[i].cmd == cmd) {
			return &g_cmd_decode_table[i];
		}
	}
	return NULL;
}

/* ###########################################################################
								对外api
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
                                   size_t *out_size)
{
	// 合法性检查
	if (out_buf == NULL) {
		return SFOC_CODEC_ERR_PARAM;
	}
	if ((len > 0U) && (payload == NULL)) {
		return SFOC_CODEC_ERR_PARAM;
	}
	if (len > SFOC_MAX_PAYLOAD_LEN) {
		return SFOC_CODEC_ERR_PARAM;
	}

	const size_t body_size  = SFOC_FRAME_HDR_SIZE + (size_t)len;
	const size_t total_size = body_size + SFOC_FRAME_CRC_SIZE;

	if (out_cap < total_size) {
		return SFOC_CODEC_ERR_BUF_SMALL;
	}

	/* 写入 3 字节固定帧头 */
	out_buf[0] = SFOC_FRAME_MAGIC;
	out_buf[1] = cmd;
	out_buf[2] = len;

	/* 拷贝负载数据 */
	if (len > 0U) {
		(void)memcpy(&out_buf[SFOC_FRAME_HDR_SIZE], payload, (size_t)len);
	}

	/* 计算并写入小端 CRC-16 */
	const uint16_t crc = sfoc_crc16_calc(out_buf, body_size);
	sfoc_put_u16_le(&out_buf[body_size], crc);

	if (out_size != NULL) {
		*out_size = total_size;
	}

	return SFOC_CODEC_OK;
}

/**
 * @brief 外层帧格式拆包
 * @param in_buf    接收到的原始字节流缓冲区
 * @param in_size   缓冲区有效字节数
 * @param out_frame [输出] 拆包后的零拷贝帧视图结构体
 * @return sfoc_codec_err_t 拆包校验状态码
 */
sfoc_codec_err_t sfoc_frame_unpack(const uint8_t *in_buf,
                                   size_t in_size,
                                   sfoc_frame_view_t *out_frame)
{
	const size_t body_size  = SFOC_FRAME_HDR_SIZE + (size_t)payload_len;

	if ((in_buf == NULL) || (out_frame == NULL)) {
		return SFOC_CODEC_ERR_PARAM;
	}

	/* 最小帧长度校验 */
	if (in_size < SFOC_FRAME_OVERHEAD || in_size < body_size + SFOC_FRAME_CRC_SIZE) {
		return SFOC_CODEC_ERR_LEN;
	}

	/* 魔数校验 */
	if (in_buf[0] != SFOC_FRAME_MAGIC) {
		return SFOC_CODEC_ERR_MAGIC;
	}

	/* payload 长度校验 */
	const uint8_t payload_len = in_buf[2];
	if (payload_len > SFOC_MAX_PAYLOAD_LEN) {
		return SFOC_CODEC_ERR_LEN;
	}	

	/* crc校验 */
	const uint16_t calc_crc = sfoc_crc16_calc(in_buf, body_size);
	const uint16_t recv_crc = sfoc_get_u16_le(&in_buf[body_size]);

	if (calc_crc != recv_crc) {
		return SFOC_CODEC_ERR_CRC;
	}

	/* 字段填充 */
	out_frame->cmd     = in_buf[1];
	out_frame->len     = payload_len;
	out_frame->payload = (payload_len > 0U) ? &in_buf[SFOC_FRAME_HDR_SIZE] : NULL;

	return SFOC_CODEC_OK;
}

/**
 * @brief 解码一帧响应数据
 * @param in_buf   接收到的原始字节流缓冲区
 * @param in_size  缓冲区有效字节数
 * @param out_resp [输出] 解析后的响应结果结构体
 * @return sfoc_codec_err_t 校验与解码结果
 */
sfoc_codec_err_t sfoc_frame_decode(const uint8_t *in_buf,
                                   size_t in_size,
                                   sfoc_resp_t *out_resp)
{
	if (out_resp == NULL) {
		return SFOC_CODEC_ERR_PARAM;
	}

	/* 外层帧格式拆包 */
	sfoc_frame_view_t view;
	const sfoc_codec_err_t err = sfoc_frame_unpack(in_buf, in_size, &view);
	if (err != SFOC_CODEC_OK) {
		return err;
	}

	/* 根据指令码匹配执行函数 */
	const sfoc_cmd_desc_t *desc = find_cmd_desc(view.cmd);
	if ((desc == NULL) || (desc->handler == NULL)) {
		return SFOC_CODEC_ERR_UNKNOWN_CMD;
	}

	/* 清理输出结构体 */
	(void)memset(out_resp, 0, sizeof(*out_resp));
	out_resp->cmd = view.cmd;

	return desc->handler(&view, out_resp);
}
