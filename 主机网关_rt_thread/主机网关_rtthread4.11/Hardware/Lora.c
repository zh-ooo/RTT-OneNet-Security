#include "stm32f10x.h"                  // Device header
#include <stdio.h>
#include <string.h>
#include <stdarg.h>
#include <LORA.h>
#include <rtthread.h>
#include "Driver_wireless.h"
#include "OLED.h"
#include "STEP.h"
#include "BEEP.h"
#include "LED.h"

float MQ2_PPM,MQ7_PPM,FR;
unsigned int wendu,shidu;
unsigned int GT,Pass_status;

static void data_system_Enter(void *param);
void Report_Move(uint8_t wendu_r,uint8_t shidu_r,uint8_t MQ7_PPM_r,uint8_t MQ2_PPM_r,uint16_t FR_r);

rt_mq_t mq_Seria3_to_sensor;
rt_mq_t mq_Seria3_to_as_face;
static rt_event_t data_event;

static rt_mutex_t Seria3_mutex = RT_NULL;

//Lora
void Seria3_Init(uint32_t Baud)
{
	RCC_APB1PeriphClockCmd(RCC_APB1Periph_USART3, ENABLE);
	RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOB, ENABLE);
	
	GPIO_InitTypeDef GPIO_InitStructure;
	GPIO_InitStructure.GPIO_Mode = GPIO_Mode_AF_PP;
	GPIO_InitStructure.GPIO_Pin = GPIO_Pin_10;		//TX
	GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
	GPIO_Init(GPIOB, &GPIO_InitStructure);
	
	GPIO_InitStructure.GPIO_Mode = GPIO_Mode_IPU;
	GPIO_InitStructure.GPIO_Pin = GPIO_Pin_11;		//RX
	GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
	GPIO_Init(GPIOB, &GPIO_InitStructure);
	
	USART_InitTypeDef USART_InitStructure;
	USART_InitStructure.USART_BaudRate = Baud;
	USART_InitStructure.USART_HardwareFlowControl = USART_HardwareFlowControl_None;
	USART_InitStructure.USART_Mode = USART_Mode_Tx | USART_Mode_Rx;
	USART_InitStructure.USART_Parity = USART_Parity_No;
	USART_InitStructure.USART_StopBits = USART_StopBits_1;
	USART_InitStructure.USART_WordLength = USART_WordLength_8b;
	USART_Init(USART3, &USART_InitStructure);
	
	USART_ITConfig(USART3, USART_IT_RXNE, ENABLE);
	
	NVIC_PriorityGroupConfig(NVIC_PriorityGroup_2);
	
	NVIC_InitTypeDef NVIC_InitStructure;
	NVIC_InitStructure.NVIC_IRQChannel = USART3_IRQn;
	NVIC_InitStructure.NVIC_IRQChannelCmd = ENABLE;
	NVIC_InitStructure.NVIC_IRQChannelPreemptionPriority = 0;
	NVIC_InitStructure.NVIC_IRQChannelSubPriority = 0;
	NVIC_Init(&NVIC_InitStructure);
	
	USART_Cmd(USART3, ENABLE);

	Seria3_mutex = rt_mutex_create("Seria3_mutex", RT_IPC_FLAG_FIFO);
    /* 创建事件组 */
    data_event = rt_event_create("data_event", RT_IPC_FLAG_FIFO);
	
	mq_Seria3_to_as_face = rt_mq_create("mq_Seria3_to_as_face", sizeof(char[16]), 5, RT_IPC_FLAG_FIFO);
	mq_Seria3_to_sensor = rt_mq_create("mq_Seria3_to_sensor", sizeof(char[50]), 5, RT_IPC_FLAG_FIFO);
	
	rt_thread_t data_tid = rt_thread_create("data_tid",
                                              data_system_Enter, RT_NULL,
                                              1024, 9, 5);
	if (data_tid!=RT_NULL) rt_thread_startup(data_tid);
}

//发送一个字节
void Seria3_SendByte(uint8_t Byte)
{
	rt_mutex_take(Seria3_mutex, RT_WAITING_FOREVER);
	USART_SendData(USART3, Byte);
	while (USART_GetFlagStatus(USART3, USART_FLAG_TXE) == RESET);
	rt_mutex_release(Seria3_mutex);
}

//发送一组数据
void Seria3_SendArray(uint8_t *Array, uint16_t Length)
{
	uint16_t i;
	for (i = 0; i < Length; i ++)
	{
		Seria3_SendByte(Array[i]);
	}
}
//发送一个字符串
void Seria3_SendString(char *String)
{
	uint8_t i;
	for (i = 0; String[i] != '\0'; i ++)
	{
		Seria3_SendByte(String[i]);
	}
}

uint32_t Seria3_Pow(uint32_t X, uint32_t Y)
{
	uint32_t Result = 1;
	while (Y --)
	{
		Result *= X;
	}
	return Result;
}

void Seria3_SendNumber(uint32_t Number, uint8_t Length)
{
	uint8_t i;
	for (i = 0; i < Length; i ++)
	{
		Seria3_SendByte(Number / Seria3_Pow(10, Length - i - 1) % 10 + '0');
	}
}

void USART3_IRQHandler(void) //中断里执行接受数据的功能
{
	char str_n[16],str_m[50];
	static uint8_t pRxPacket1 = 0;
	static uint8_t action1 = 0;
	static uint8_t pRxPacket2 = 0;
	static uint8_t action2 = 0;
	uint8_t data=0;
	/* 进入中断，通知 RT-Thread 内核 */
	rt_interrupt_enter();
	if (USART_GetITStatus(USART3, USART_IT_RXNE) == SET)
	{
		data = USART_ReceiveData(USART3);
		
		if (action1==0 && data==0xfa)
		{
			action1=1;
			pRxPacket1 = 0;
		}
		else if (action1==1 && data!=0xff)
		{
			str_m[pRxPacket1] = data;//把接收到的数据放到数组里面
			pRxPacket1 ++;
		}
		else if(action1==1 && data==0xff)
		{
			action1=0;
			str_m[pRxPacket1] = '\0';
			pRxPacket1 = 0;
			rt_mq_send(mq_Seria3_to_sensor, &str_m, sizeof(str_m));
			rt_event_send(data_event, 0x01);
		}
		
		if (action2==0 && data==0xfe)
		{
			action2=1;
			pRxPacket2 = 0;
		}
		else if (action2==1 && data!=0xff)
		{
			str_n[pRxPacket2] = data;//把接收到的数据放到数组里面
			pRxPacket2 ++;
		}
		else if(action2==1 && data==0xff)
		{
			action2=0;
			str_n[pRxPacket2] = '\0';
			pRxPacket2 = 0;
			rt_mq_send(mq_Seria3_to_as_face, &str_n, sizeof(str_n));
			rt_event_send(data_event, 0x02);			
		}
		USART_ClearITPendingBit(USART3, USART_IT_RXNE);
	}
	 /* 退出中断，并触发调度（如有需要） */
    rt_interrupt_leave();
}

static void data_system_Enter(void *param)
{
	rt_uint32_t recved_set;
	char str_n[16],str_m[50];
	while(1)
	{
		if (rt_event_recv(data_event,0x01|0x02, RT_EVENT_FLAG_AND | RT_EVENT_FLAG_CLEAR, RT_WAITING_FOREVER,&recved_set)== RT_EOK)
		{
			/* 阻塞等待串口中断消息 */
			if (rt_mq_recv(mq_Seria3_to_sensor, &str_m, sizeof(str_m), RT_WAITING_FOREVER) == RT_EOK)	
			{
				sscanf(str_m,"%u %u %f %f %f",&wendu,&shidu,&MQ7_PPM,&MQ2_PPM,&FR);	
			}
			/* 阻塞等待串口中断消息 */
			if (rt_mq_recv(mq_Seria3_to_as_face, &str_n, sizeof(str_n), RT_WAITING_FOREVER) == RT_EOK)	
			{
				sscanf(str_n,"%u %u",&GT,&Pass_status);
			}				
		}
		OLED_ShowNum(1,1,wendu,3);
		OLED_ShowNum(1,8,shidu,3);
		OLED_ShowNum(2,1,MQ7_PPM,4);
		OLED_ShowNum(2,8,MQ2_PPM,4);
		OLED_ShowNum(3,1,FR,4);
		OLED_ShowNum(4,1,GT,1);
		OLED_ShowNum(4,8,Pass_status,1);
		Report_Move(50,50,70,70,4000);
		wireless_system_handler();		//执行无线模块相关事件
		wireless_onenet_data_handler();	//处理有关onenet的数据
		if((WirelessStatus.error_code & ERROR_MQTT_CONNECT) == 0)  wireless_publish_data(); 	//发布数据测试			
		
	}	
}

void Report_Move(uint8_t wendu_r,uint8_t shidu_r,uint8_t MQ7_PPM_r,uint8_t MQ2_PPM_r,uint16_t FR_r)
{
	static uint8_t D4=0;//判断门开后，门关次数
	static uint8_t R1=0;//门开标志
	static uint8_t R2=0;//窗关标志

	//温度、湿度、识别不通过但门开报警
	if(wendu>wendu_r || shidu>shidu_r||(Pass_status==0&&GT==1&&R1==0))
	{
			Beep_ON();
			LED_ON();		
	}
	//一氧化碳、烟雾、火焰报警、窗关
	if((MQ7_PPM>MQ7_PPM_r)||(FR>FR_r)||(MQ2_PPM>MQ2_PPM_r))
	{
		if(R2==0)
		{
			Stepper2_Run(1,1,100);
			Beep_ON();
			LED_ON();
			R2=1;
		}
	}

	//正常阈值关闭报警
	if(MQ7_PPM<MQ7_PPM_r&&FR<FR_r&&MQ2_PPM<MQ2_PPM_r&&wendu<wendu_r&&shidu<shidu_r&&GT==0)
	{
		Beep_OFF();
		LED_OFF();	
		if(R2==1)
		{
			R2=0;
			Stepper2_Run(0,1,100);
		}		
	}		
	//门开
	if(Pass_status==1&&R1==0)
	{
			Stepper1_Run(1,1,100);
			R1=1;
	}
	//门开后，门关
	if(R1==1&&Pass_status==0)
	{
		D4++;
		if(D4==3)
		{
			D4=0;
			R1=0;
			Stepper1_Run(0,1,100);	
		}
	}
}
