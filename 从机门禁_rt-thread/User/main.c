#include "stm32f10x.h"                  // Device header
#include "Delay.h"
#include "OLED.h"
#include "math.h"
#include <stdio.h>
#include "Lora.h"
#include "key.h"
#include "gate.h"
#include "AS608.h"
#include "PWM.h"
#include "PID.h"
#include "OPENMV.h"
#include <rtthread.h>

static rt_timer_t timer_reset_ac_face;

extern rt_mq_t mq_sensor_to_read;   /* 传感器 -> 采集器 */
rt_mq_t mq_read_to_send;
extern rt_event_t event_group;

int x = 0,y = 0;

#define THREAD_PRIORITY         10	// 线程优先级
#define THREAD_TIMESLICE        5	// 线程时间片 5ms

// 传感器读取线程入口
static void sensor_read_thread(void *param);
static void sensor_send_thread(void *param);
static void AS_Face_thread(void *param);
static void timer_ac_face_callback(void *parameter);

void AS608_SendPacket(void);
uint8_t AS608_read(void);
void Lora_SendData(uint8_t addrH,uint8_t addrL,uint8_t toun,uint8_t begin,uint8_t end,char* Lora_RxPacket);
void Openmv_read(void);
int main(void)
{
	OLED_Init();
	Serial_Init(57600);
	Seria2_Init(115200);
	Seria3_Init(9600);
	GATE_Init();
	Key_Init();
	PWM_Init();

	// 初始化发送消息队列
	mq_read_to_send = rt_mq_create("mq_send", sizeof(struct all_sensor_data), 5, RT_IPC_FLAG_FIFO);
	
	timer_reset_ac_face = rt_timer_create("timer_ac_face", timer_ac_face_callback, RT_NULL,
                                  2000,         /* 周期2000ms */
                                  RT_TIMER_FLAG_PERIODIC | RT_TIMER_FLAG_SOFT_TIMER);
	// 数据发送线程			   
    rt_thread_t send_tid = rt_thread_create("send",
                                              sensor_send_thread, RT_NULL,
                                              1024, THREAD_PRIORITY - 1, THREAD_TIMESLICE);
	// 传感器读取线程
    rt_thread_t read_tid = rt_thread_create("read",
                                                sensor_read_thread, RT_NULL,
                                                1024, THREAD_PRIORITY - 1, THREAD_TIMESLICE);
	// Openmv读取线程
    rt_thread_t as_face_tid = rt_thread_create("as_face",
                                                AS_Face_thread, RT_NULL,
                                                1024, THREAD_PRIORITY - 3, THREAD_TIMESLICE);				   
   if (send_tid!=RT_NULL) rt_thread_startup(send_tid);
   if (read_tid!=RT_NULL) rt_thread_startup(read_tid);
   if (read_tid!=RT_NULL) rt_thread_startup(as_face_tid);
   if (timer_reset_ac_face!=RT_NULL) rt_timer_start(timer_reset_ac_face);
   
}
static void sensor_read_thread(void *param)
{
	struct sensor_msg s_msg;
    struct all_sensor_data all_data = {0};  /* 初始化为0 */
    while (1)
    {
        /* 阻塞等待传感器消息 */
        if (rt_mq_recv(mq_sensor_to_read, &s_msg, sizeof(s_msg), RT_WAITING_FOREVER) == RT_EOK)
        {
            /* 更新对应数据 */
            switch (s_msg.type)
            {
                case SENSOR_TYPE_GT: all_data.gt = s_msg.value; break;
                case SENSOR_TYPE_AS_FACE: all_data.as_face = s_msg.value; break;
                default: break;
            }			
		
        /* 将最新汇总数据发送给发送线程 */
         rt_mq_send(mq_read_to_send, &all_data, sizeof(all_data));
		
		}
    }
}
/* 数据发送线程入口 */
static void sensor_send_thread(void *param)
{
	struct all_sensor_data all_data;
    char str_n[16];	
	while(1)
	{
        if (rt_mq_recv(mq_read_to_send, &all_data, sizeof(all_data), RT_WAITING_FOREVER) == RT_EOK)
        {
            sprintf(str_n,"%u %u",all_data.gt, all_data.as_face);
			Lora_SendData(0x00,0x05,0x14,0xfe,0xff,str_n);
        }		
	}
}
static void AS_Face_thread(void *param)
{
    rt_uint32_t recved_set;
    rt_err_t result;
	struct sensor_msg msg;
    msg.type = SENSOR_TYPE_AS_FACE;
    while (1)
    {
        /* 等待事件 0x01 和 0x02 同时发生，并自动清除标志位 */
        result = rt_event_recv(event_group,
                               0x01 | 0x02,                       /* 要等待的事件位 */
                               RT_EVENT_FLAG_AND | RT_EVENT_FLAG_CLEAR, /* 选项 */
                               RT_WAITING_FOREVER,                /* 永久等待 */
                               &recved_set);
        if (result == RT_EOK)
        {
			msg.value = 1;
            OLED_ShowNum(2,1,msg.value,3);
			rt_mq_send(mq_sensor_to_read, &msg, sizeof(msg));
        }
    }	
}

void Lora_SendData(uint8_t addrH,uint8_t addrL,uint8_t toun,uint8_t begin,uint8_t end,char* Lora_RxPacket)
{
	Seria3_SendByte(addrH);
	Seria3_SendByte(addrL);
	Seria3_SendByte(toun);
	Seria3_SendByte(begin);
	Seria3_SendString(Lora_RxPacket);
	Seria3_SendByte(end);
}

static void timer_ac_face_callback(void *parameter)
{
    // 清除指纹和人脸标志位
	struct sensor_msg msg;
    msg.type = SENSOR_TYPE_AS_FACE;

	msg.value = 0;
	rt_mq_send(mq_sensor_to_read, &msg, sizeof(msg));
}
