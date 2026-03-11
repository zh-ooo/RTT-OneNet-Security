#ifndef __AD_H
#define __AD_H

volatile extern uint16_t AD_Value[3];

extern float MQ2_PPM;
extern float FR;
extern float MQ7_PPM;

/* 传感器类型枚举 */
enum sensor_type {
    SENSOR_TYPE_TEMP = 1,
    SENSOR_TYPE_HUMI,
    SENSOR_TYPE_MQ7,
    SENSOR_TYPE_MQ2,
    SENSOR_TYPE_FIRE
};

/* 单个传感器消息结构 */
struct sensor_msg {
    enum sensor_type type;
    float value;
};

/* 所有传感器数据汇总结构 */
struct all_sensor_data {
    float temp;
    float humi;
    float mq7;
    float mq2;
    float fire;
};

void AD_Init(void);
void AD_GetValue(void);
float MQ7_GetData_PPM(void);
float Fire_GetData(void);
float MQ2_GetData_PPM(void);

#endif