#ifndef __LORA__
#define __LORA__

#include <stdint.h>
/* 传感器类型枚举 */
enum sensor_type {
    SENSOR_TYPE_GT = 1,
    SENSOR_TYPE_AS_FACE,
};

/* 单个传感器消息结构 */
struct sensor_msg {
    enum sensor_type type;
    uint8_t value;
};

/* 所有传感器数据汇总结构 */
struct all_sensor_data {
    uint8_t gt;
	uint8_t as_face;
};

void Seria3_Init(uint32_t Baud);
void Seria3_SendByte(uint8_t Byte);
void Seria3_SendArray(uint8_t *Array, uint16_t Length);
void Seria3_SendString(char *String);

#endif