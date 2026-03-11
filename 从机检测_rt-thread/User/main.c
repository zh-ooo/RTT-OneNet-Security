#include "stm32f10x.h"                  // Device header
#include "Delay.h"
#include "OLED.h"
#include "dht11.h"
#include "AD.h"
#include "math.h"
#include <stdio.h>
#include "Lora.h"
#include <rtthread.h>

extern rt_mq_t mq_sensor_to_read;
rt_mq_t mq_read_to_send;

void Lora_SendData(uint8_t addrH, uint8_t addrL, uint8_t toun, uint8_t begin, uint8_t end, char* Lora_RxPacket);

#define THREAD_PRIORITY         10	// 线程优先级
#define THREAD_TIMESLICE        5	// 线程时间片

static void sensor_read_thread(void *param);
static void sensor_send_thread(void *param);

int main(void)
{
    OLED_Init();
    Seria3_Init(9600);
    DHT11_Init();
    AD_Init();
		
	// 初始化发送消息队列
	mq_read_to_send = rt_mq_create("mq_send", sizeof(struct all_sensor_data), 5, RT_IPC_FLAG_FIFO);
	
	// 数据发送线程			   
    rt_thread_t send_tid = rt_thread_create("send",
                                              sensor_send_thread, RT_NULL,
                                              1024, THREAD_PRIORITY - 3, THREAD_TIMESLICE);
	// 传感器读取线程
    rt_thread_t read_tid = rt_thread_create("read",
                                                sensor_read_thread, RT_NULL,
                                                1024, THREAD_PRIORITY - 2, THREAD_TIMESLICE);
				   
   if (send_tid!=RT_NULL) rt_thread_startup(send_tid);
   if (read_tid!=RT_NULL) rt_thread_startup(read_tid);
			   
}

/* 传感器读取线程入口 */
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
                case SENSOR_TYPE_TEMP: all_data.temp = s_msg.value; break;
                case SENSOR_TYPE_HUMI: all_data.humi = s_msg.value; break;
                case SENSOR_TYPE_MQ7:  all_data.mq7  = s_msg.value; break;
                case SENSOR_TYPE_MQ2:  all_data.mq2  = s_msg.value; break;
                case SENSOR_TYPE_FIRE: all_data.fire = s_msg.value; break;
                default: break;
            }			
		
        /* 将最新汇总数据发送给发送线程和OLED线程 */
         rt_mq_send(mq_read_to_send, &all_data, sizeof(all_data));
		
		}
    }
}

/* 数据发送线程入口 */
static void sensor_send_thread(void *param)
{
	struct all_sensor_data all_data;
    char str_m[50];
    while (1)
    {
        if (rt_mq_recv(mq_read_to_send, &all_data, sizeof(all_data), RT_WAITING_FOREVER) == RT_EOK)
        {
            sprintf(str_m, "%.0f %.0f %.2f %.2f %.0f",
                    all_data.temp, all_data.humi,
                    all_data.mq7, all_data.mq2,
                    all_data.fire);
            Lora_SendData(0x00, 0x05, 0x14, 0xfa, 0xff, str_m);
        }
    }
}
//LoRa传输协议+自定义协议
void Lora_SendData(uint8_t addrH, uint8_t addrL, uint8_t toun, uint8_t begin, uint8_t end, char* Lora_RxPacket)
{
    Seria3_SendByte(addrH);
    Seria3_SendByte(addrL);
    Seria3_SendByte(toun);
    Seria3_SendByte(begin);
    Seria3_SendString(Lora_RxPacket);
    Seria3_SendByte(end);
}

