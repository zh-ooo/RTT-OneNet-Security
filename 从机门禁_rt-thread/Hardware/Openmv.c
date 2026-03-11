#include "stm32f10x.h"                  // Device header
#include <stdio.h>
#include <stdarg.h>
#include <rtthread.h>
#include "OLED.h"
#include "PID.h"

static rt_mutex_t Seria2_mutex = RT_NULL;
rt_mq_t mq_Seria2_to_read;
extern rt_event_t event_group;

static void Openmv_read_thread(void *param);

void Seria2_Init(uint32_t Baud)
{
	RCC_APB1PeriphClockCmd(RCC_APB1Periph_USART2, ENABLE);
	RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOA, ENABLE);
	
	GPIO_InitTypeDef GPIO_InitStructure;
	GPIO_InitStructure.GPIO_Mode = GPIO_Mode_AF_PP;
	GPIO_InitStructure.GPIO_Pin = GPIO_Pin_2;//stm32的TX
	GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
	GPIO_Init(GPIOA, &GPIO_InitStructure);
	
	GPIO_InitStructure.GPIO_Mode = GPIO_Mode_IPU;
	GPIO_InitStructure.GPIO_Pin = GPIO_Pin_3;//STM32的RX
	GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
	GPIO_Init(GPIOA, &GPIO_InitStructure);
	
	USART_InitTypeDef USART_InitStructure;
	USART_InitStructure.USART_BaudRate = Baud;//这个是通信速度
	USART_InitStructure.USART_HardwareFlowControl = USART_HardwareFlowControl_None;
	USART_InitStructure.USART_Mode = USART_Mode_Tx | USART_Mode_Rx;
	USART_InitStructure.USART_Parity = USART_Parity_No;
	USART_InitStructure.USART_StopBits = USART_StopBits_1;//停止位一位
	USART_InitStructure.USART_WordLength = USART_WordLength_8b;//发送的字节两位
	USART_Init(USART2, &USART_InitStructure);
	
	USART_ITConfig(USART2, USART_IT_RXNE, ENABLE);
	
	NVIC_PriorityGroupConfig(NVIC_PriorityGroup_2);
	
	NVIC_InitTypeDef NVIC_InitStructure;
	NVIC_InitStructure.NVIC_IRQChannel = USART2_IRQn;
	NVIC_InitStructure.NVIC_IRQChannelCmd = ENABLE;
	NVIC_InitStructure.NVIC_IRQChannelPreemptionPriority = 2;
	NVIC_InitStructure.NVIC_IRQChannelSubPriority = 2;
	NVIC_Init(&NVIC_InitStructure);
	
	USART_Cmd(USART2, ENABLE);
	
	Seria2_mutex = rt_mutex_create("Seria2_mutex", RT_IPC_FLAG_FIFO);
	
	mq_Seria2_to_read = rt_mq_create("mq_Seria2_to_read", sizeof(char[3]), 5, RT_IPC_FLAG_FIFO);
	
	rt_thread_t Openmv_read_tid = rt_thread_create("Openmv_read_tid",
                                                Openmv_read_thread, RT_NULL,
                                                1024, 7, 5);
	if (Openmv_read_tid!=RT_NULL) rt_thread_startup(Openmv_read_tid);
}

void Seria2_SendByte(uint8_t Byte)
{
	rt_mutex_take(Seria2_mutex, RT_WAITING_FOREVER);
	USART_SendData(USART1, Byte);
	while (USART_GetFlagStatus(USART1, USART_FLAG_TXE) == RESET);
	rt_mutex_release(Seria2_mutex);
}

void Seria2_SendArray(uint8_t *Array, uint16_t Length)
{
	uint16_t i;
	for (i = 0; i < Length; i ++)
	{
		Seria2_SendByte(Array[i]);
	}
}

void Seria2_SendString(char *String)
{
	uint8_t i;
	for (i = 0; String[i] != '\0'; i ++)
	{
		Seria2_SendByte(String[i]);
	}
}

static void Openmv_read_thread(void *param)
{
	char Seria2_RxPacket[3];
	int x = 0,y = 0;
	while(1)
	{
        /* 阻塞等待串口中断消息 */
        if (rt_mq_recv(mq_Seria2_to_read, &Seria2_RxPacket, sizeof(Seria2_RxPacket), RT_WAITING_FOREVER) == RT_EOK)	
		{
			x=Seria2_RxPacket[0];
			y=Seria2_RxPacket[1];
			rt_event_send(event_group, 0x02);
			if(x != 0)
			{
				pid_S_X(x,120);
			}
			if(y != 0)
			{
				pid_S_Y(y,80);
			}
			y=0;
			x=0;
		}			
	}	
}

void USART2_IRQHandler(void)
{
	char Seria2_RxPacket[3];
	uint8_t data;
	static uint8_t RxState = 0;
	static uint8_t pRxPacket = 0;
	/* 进入中断，通知 RT-Thread 内核 */
	rt_interrupt_enter();
	if (USART_GetITStatus(USART2, USART_IT_RXNE) == SET)
	{
		data = USART_ReceiveData(USART2);
		if (RxState == 0 && data == 0xF3)
		{
			RxState = 1;
			pRxPacket = 0;
		}
		else if (RxState == 1)
		{
			Seria2_RxPacket[pRxPacket] = data;
			pRxPacket ++;
			if(pRxPacket==3)
			{
				RxState=2;
			}
		}
		else if (RxState == 2 && data == 0xF4)
		{
				RxState = 0;
				rt_mq_send(mq_Seria2_to_read, &Seria2_RxPacket, sizeof(Seria2_RxPacket));
		}
		USART_ClearITPendingBit(USART2, USART_IT_RXNE);
	}
	 /* 退出中断，并触发调度（如有需要） */
    rt_interrupt_leave();
}
