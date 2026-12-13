# SiliconFOC 通用通信协议规范（Common）

本文档定义 SiliconFOC 中 **MCU（主机）** 与 **FPGA/CPLD（从机）** 间的通用帧约定。

---

## 一、通用帧头与传输约定

### 1.1 物理层与基本规则

| 项目 | 约定 | 说明 |
| :--- | :--- | :--- |
| **物理接口** | 4 线标准 SPI（`SCK`、`MOSI`、`MISO`、`CS_N`） | MCU 为主机，FPGA/CPLD 为从机 |
| **SPI 模式** | Mode 0（`CPOL = 0`, `CPHA = 0`），MSB | 空闲时钟低电平，上升沿采样，下降沿更新 |
| **字节序** | 小端序（Little-Endian） | - |
| **交互方式** | 两次片选（`CS_N`）/ 问答模式 | 即发送帧与响应帧分为两次cs窗口 |
| **校验算法** | **`CRC-16/CCITT-FALSE`** | 覆盖 `magic` 至 `payload` 末尾 |

### 1.2 通用帧格式

所有请求帧（MCU → FPGA）与响应帧（FPGA → MCU）均采用 **3 字节固定帧头 + 可变负载 + 2 字节 CRC16** 的统一封装：

<table class="reg-table">
  <tr>
    <th colspan="3">固定帧头（3 字节）</th>
    <th>可变负载（0 ~ N 字节）</th>
    <th>帧尾（2 字节）</th>
  </tr>
  <tr>
    <td class="cell-hl"><code>magic</code> (u8)</td>
    <td class="cell-hl"><code>cmd</code> (u8)</td>
    <td class="cell-hl"><code>len</code> (u8)</td>
    <td><code>payload[0 .. len-1]</code></td>
    <td class="cell-hl"><code>crc16</code> (u16)</td>
  </tr>
  <tr>
    <td>固定 <code>0x74</code></td>
    <td>指令类型码</td>
    <td><code>payload</code> 字节数</td>
    <td>指令专属数据（小端序）</td>
    <td>CRC-16 校验值</td>
  </tr>
</table>

### 1.3 统一响应状态码 `status (u8)`

| 编码值 | 含义 | 说明 |
| :---: | :--- | :--- |
| `0x00` | 成功 | 指令校验通过并已生效 |
| `0x01` | CRC 校验失败 | 请求帧数据出错，FPGA 已丢弃该帧 |
| `0x02` | 未通过版本校验 | 上电后尚未完成 `0x00` 版本指纹匹配，拒绝业务指令 |
| `0x03` | 参数或模式非法 | 通道号越界、控制模式不支持或负载长度不符 |
| `0x04` | 状态不允许 | 当前处于故障锁存态或未初始化态，需先清故障/初始化 |
| `0x05` | 硬件执行失败 | 底层驱动或硬件自检异常 |

---

## 二、子指令空间划分与通用指令表

为了保证三大控制协议与通用指令长期演进互不冲突，`cmd (u8)` 按功能号段严格划分：

<table class="reg-table" style="text-align:left;">
  <tr>
    <th style="width:11%; text-align:center;">大类</th>
    <th style="width:11%; text-align:center;">cmd</th>
    <th style="width:12%;">指令名称</th>
    <th style="width:26%;">请求 <code>payload</code> (MCU→FPGA)</th>
    <th style="width:26%;">响应 <code>payload</code> (FPGA→MCU)</th>
    <th style="width:14%;">说明</th>
  </tr>
  <tr>
    <td rowspan="6" style="text-align:center;" class="cell-hl"><strong>通用指令</strong></td>
    <td style="text-align:center;"><code>0x00</code></td>
    <td>版本校验</td>
    <td><code>[0]-[3]</code>: <code>mcu_hash</code> MCU侧SiliconFOC指纹</td>
    <td><code>[0]-[3]</code>: <code>fpga_hash</code> FPGA侧SiliconFOC指纹</td>
    <td>指纹一致后放行后续业务</td>
  </tr>
  <tr>
    <td style="text-align:center;"><code>0x01</code></td>
    <td>电机急停</td>
    <td><code>[0]</code>: <code>ch</code> 通道号 (<code>0xFF</code>=全轴)</td>
    <td><code>[0]</code>: <code>status</code> 响应状态码</td>
    <td>立即封锁PWM并锁存故障</td>
  </tr>
  <tr>
    <td style="text-align:center;"><code>0x02</code></td>
    <td>通道初始化</td>
    <td><code>[0]</code>: <code>ch</code> 通道号<br><code>[1]</code>: <code>mode</code> 控制模式 (<code>1</code>=六步 <code>2</code>=有感FOC <code>3</code>=无感FOC)</td>
    <td><code>[0]</code>: <code>status</code> 响应状态码</td>
    <td>选定通道控制大类</td>
  </tr>
  <tr>
    <td style="text-align:center;"><code>0x03</code></td>
    <td>工作状态设置</td>
    <td><code>[0]</code>: <code>ch</code> 通道号 (<code>0xFF</code>=全轴)<br><code>[1]</code>: <code>state</code> 状态 (<code>0x00</code>=停止 <code>0xFF</code>=启动)</td>
    <td><code>[0]</code>: <code>status</code> 响应状态码<br><code>[1]</code>: <code>cur_state</code> 当前状态</td>
    <td>启停指定或全部通道</td>
  </tr>
  <tr>
    <td style="text-align:center;"><code>0x04</code></td>
    <td>工作状态查询</td>
    <td><code>[0]</code>: <code>ch</code> 通道号</td>
    <td><code>[0]</code>: <code>status</code> 响应状态码<br><code>[1]</code>: <code>cur_state</code> 当前状态 (<code>0x00</code>停/<code>0xFF</code>运/<code>0xFE</code>故障)<br><code>[2]</code>: <code>fault_flag</code> 故障标志 (非0有故障)</td>
    <td>查询运行与故障摘要</td>
  </tr>
  <tr>
    <td style="text-align:center;"><code>0x05</code></td>
    <td>故障查询与清除</td>
    <td><code>[0]</code>: <code>ch</code> 通道号 (<code>0xFF</code>=全轴)<br><code>[1]</code>: <code>action</code> 动作 (<code>0</code>=查询 <code>1</code>=清故障)</td>
    <td><code>[0]</code>: <code>status</code> 响应状态码<br><code>[1]-[2]</code>: <code>fault_map</code> 故障位图 (u16)</td>
    <td>b0过流/b1传感/b2堵转/b3压/b4狗/b5急停</td>
  </tr>
  <tr>
    <td style="text-align:center;" class="cell-hl"><strong>六步换相</strong></td>
    <td style="text-align:center;"><code>0x20 ~ 0x3F</code></td>
    <td colspan="4">详见《六步换相协议》</td>
  </tr>
  <tr>
    <td style="text-align:center;" class="cell-hl"><strong>有感 FOC</strong></td>
    <td style="text-align:center;"><code>0x40 ~ 0x7F</code></td>
    <td colspan="4">详见《有感 FOC 协议》</td>
  </tr>
  <tr>
    <td style="text-align:center;" class="cell-hl"><strong>无感 FOC</strong></td>
    <td style="text-align:center;"><code>0x80 ~ 0xBF</code></td>
    <td colspan="4">详见《无感 FOC 协议》</td>
  </tr>
  <tr>
    <td style="text-align:center;" class="cell-rsvd"><strong>扩展与高速帧</strong></td>
    <td style="text-align:center;"><code>0xC0 ~ 0xFF</code></td>
    <td colspan="4">预留</td>
  </tr>
</table>

---

## 三、指令详细说明


