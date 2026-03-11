#include "stm32f10x.h"                  // Device header
#include "Delay.h"
#include <rtthread.h>
#include <LORA.h>
#include "OLED.h"
uint8_t GT;
rt_mq_t mq_sensor_to_read;   /* 传感器 -> 采集器 */
// 传感器读取线程入口
static void sensor_GT_thread(void *param);

void GATE_Init(void)
{
	RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOB, ENABLE);
	
	GPIO_InitTypeDef GPIO_InitStructure;
	GPIO_InitStructure.GPIO_Mode = GPIO_Mode_IPU;
	GPIO_InitStructure.GPIO_Pin = GPIO_Pin_15;
	GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
	GPIO_Init(GPIOB, &GPIO_InitStructure);
	
	mq_sensor_to_read = rt_mq_create("mq_read", sizeof(struct sensor_msg), 5, RT_IPC_FLAG_FIFO);
	// 门状态读取线程			   
    rt_thread_t send_tid = rt_thread_create("send",
                                              sensor_GT_thread, RT_NULL,
                                              1024, 10, 5);
   if (send_tid!=RT_NULL) rt_thread_startup(send_tid);
}

static void sensor_GT_thread(void *param)
{
	struct sensor_msg msg;
    msg.type = SENSOR_TYPE_GT;
	while(1)
	{
		if((GPIO_ReadInputDataBit(GPIOB,GPIO_Pin_15))==1)
		{
			Delay_ms(10);//去抖动
			if((GPIO_ReadInputDataBit(GPIOB,GPIO_Pin_15))==1)
			msg.value = 1;
			else
			msg.value = 0;
		}
		else
			msg.value = 0;
		OLED_ShowNum(2,1,msg.value,3);
		rt_mq_send(mq_sensor_to_read, &msg, sizeof(msg));
		rt_thread_mdelay(10);
	}
}

uint8_t GATE_GetData(void)
{
	if((GPIO_ReadInputDataBit(GPIOB,GPIO_Pin_15))==1)
	{
		Delay_ms(10);//去抖动
		if((GPIO_ReadInputDataBit(GPIOB,GPIO_Pin_15))==1)
		return 1;
	}
	return 0;
}

