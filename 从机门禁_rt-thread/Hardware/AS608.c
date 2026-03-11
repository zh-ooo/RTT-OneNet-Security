#include "stm32f10x.h"                  // Device header
#include <stdio.h>
#include <stdarg.h>
#include <rtthread.h>
#include "OLED.h"

static rt_mutex_t Seria1_mutex = RT_NULL;
rt_mq_t mq_Serial_to_read;
rt_event_t event_group;

static void AS_send_thread(void *param);
static void AS_read_thread(void *param);

void Serial_Init(uint32_t Baud)
{
	/*开启时钟*/
	RCC_APB2PeriphClockCmd(RCC_APB2Periph_USART1, ENABLE);	//开启USART1的时钟
	RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOA, ENABLE);	//开启GPIOA的时钟
	
	/*GPIO初始化*/
	GPIO_InitTypeDef GPIO_InitStructure;
	GPIO_InitStructure.GPIO_Mode = GPIO_Mode_AF_PP;
	GPIO_InitStructure.GPIO_Pin = GPIO_Pin_9;
	GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
	GPIO_Init(GPIOA, &GPIO_InitStructure);					//将PA9引脚初始化为复用推挽输出
	
	GPIO_InitStructure.GPIO_Mode = GPIO_Mode_IPU;
	GPIO_InitStructure.GPIO_Pin = GPIO_Pin_10;
	GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
	GPIO_Init(GPIOA, &GPIO_InitStructure);					//将PA10引脚初始化为上拉输入
	
	GPIO_InitStructure.GPIO_Mode = GPIO_Mode_IPU;
	GPIO_InitStructure.GPIO_Pin = GPIO_Pin_11;
	GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
	GPIO_Init(GPIOA, &GPIO_InitStructure);		
	/*USART初始化*/
	USART_InitTypeDef USART_InitStructure;					//定义结构体变量
	USART_InitStructure.USART_BaudRate = Baud;				//波特率
	USART_InitStructure.USART_HardwareFlowControl = USART_HardwareFlowControl_None;	//硬件流控制，不需要
	USART_InitStructure.USART_Mode = USART_Mode_Tx | USART_Mode_Rx;	//模式，发送模式和接收模式均选择
	USART_InitStructure.USART_Parity = USART_Parity_No;		//奇偶校验，不需要
	USART_InitStructure.USART_StopBits = USART_StopBits_1;	//停止位，选择1位
	USART_InitStructure.USART_WordLength = USART_WordLength_8b;		//字长，选择8位
	USART_Init(USART1, &USART_InitStructure);				//将结构体变量交给USART_Init，配置USART1
	
	/*中断输出配置*/
	USART_ITConfig(USART1, USART_IT_RXNE, ENABLE);			//开启串口接收数据的中断
	
	/*NVIC中断分组*/
	NVIC_PriorityGroupConfig(NVIC_PriorityGroup_2);			//配置NVIC为分组2
	
	/*NVIC配置*/
	NVIC_InitTypeDef NVIC_InitStructure;					//定义结构体变量
	NVIC_InitStructure.NVIC_IRQChannel = USART1_IRQn;		//选择配置NVIC的USART1线
	NVIC_InitStructure.NVIC_IRQChannelCmd = ENABLE;			//指定NVIC线路使能
	NVIC_InitStructure.NVIC_IRQChannelPreemptionPriority = 1;		//指定NVIC线路的抢占优先级为1
	NVIC_InitStructure.NVIC_IRQChannelSubPriority = 1;		//指定NVIC线路的响应优先级为1
	NVIC_Init(&NVIC_InitStructure);							//将结构体变量交给NVIC_Init，配置NVIC外设
	
	/*USART使能*/
	USART_Cmd(USART1, ENABLE);	
	//使能USART1，串口开始运行
	Seria1_mutex = rt_mutex_create("Seria1_mutex", RT_IPC_FLAG_FIFO);
	
	mq_Serial_to_read = rt_mq_create("mq_Serial_to_read", sizeof(uint8_t[15]), 5, RT_IPC_FLAG_FIFO);
	
	event_group = rt_event_create("evt_grp", RT_IPC_FLAG_FIFO);
	// 指纹发送线程
    rt_thread_t AS_send_tid = rt_thread_create("AS_send",
                                                AS_send_thread, RT_NULL,
                                                1024, 10, 5);
    rt_thread_t AS_read_tid = rt_thread_create("AS_read",
                                                AS_read_thread, RT_NULL,
                                                1024, 10, 5);
	if (AS_send_tid!=RT_NULL) rt_thread_startup(AS_send_tid);
	if (AS_read_tid!=RT_NULL) rt_thread_startup(AS_read_tid);
}

void Serial_SendByte(uint8_t Byte)
{
	rt_mutex_take(Seria1_mutex, RT_WAITING_FOREVER);
	USART_SendData(USART1, Byte);		//将字节数据写入数据寄存器，写入后USART自动生成时序波形
	while (USART_GetFlagStatus(USART1, USART_FLAG_TXE) == RESET);	//等待发送完成
	/*下次写入数据寄存器会自动清除发送完成标志位，故此循环后，无需清除标志位*/
	rt_mutex_release (Seria1_mutex);
}

void Serial_SendArray(uint8_t *Array, uint16_t Length)
{
	uint16_t i;
	for (i = 0; i < Length; i ++)		//遍历数组
	{
		Serial_SendByte(Array[i]);		//依次调用Serial_SendByte发送每个字节数据
	}
}

static void AS_send_thread(void *param)
{
	uint8_t Serial_TxPacket[12]={0XEF ,0X01, 0XFF, 0XFF, 0XFF ,0XFF, 0X01,0X00,0X03, 0X11 ,0X00, 0X15 };	
	while(1)
	{
		if(GPIO_ReadInputDataBit(GPIOA,GPIO_Pin_11)==1)
		{
			Serial_SendArray(Serial_TxPacket, 12);
		}
		rt_thread_mdelay(10);
	}
}

static void AS_read_thread(void *param)
{
	uint8_t Serial_RxPacket[15];
	while(1)
	{
        /* 阻塞等待串口中断消息 */
        if (rt_mq_recv(mq_Serial_to_read, &Serial_RxPacket, sizeof(Serial_RxPacket), RT_WAITING_FOREVER) == RT_EOK)	
		{
			if(Serial_RxPacket[8]==0X00)
				{
				  OLED_ShowNum(2,1,1,1);
				  rt_event_send(event_group, 0x01);
				}
				else//否则就是指纹不匹配
			    {
				  OLED_ShowNum(2,1,0,1);
				  
			    } 
		}			
	}	
}

void USART1_IRQHandler(void)
{
	uint8_t Serial_RxPacket[15];
	uint8_t data;
	static uint8_t RxState = 0;		//定义表示当前状态机状态的静态变量
	static uint8_t pRxPacket = 0;	//定义表示当前接收数据位置的静态变量
	/* 进入中断，通知 RT-Thread 内核 */
	rt_interrupt_enter();
	if (USART_GetITStatus(USART1, USART_IT_RXNE) == SET)		//判断是否是USART1的接收事件触发的中断
	{
		data = USART_ReceiveData(USART1);				//读取数据寄存器，存放在接收的数据变量
		
		/*当前状态为0，接收数据包包头*/
		if (RxState == 0 && data == 0xEF )
		{
				RxState = 1;			//置下一个状态
				pRxPacket = 0;			//数据包的位置归零
		}
		/*当前状态为1，接收数据包数据*/
		else if (RxState == 1)
		{
			Serial_RxPacket[pRxPacket] = data;	//将数据存入数据包数组的指定位置
			pRxPacket ++;				//数据包的位置自增
			if (pRxPacket >= 15)		//如果收够10个数据
			{
				RxState = 0;			//状态归0
				rt_mq_send(mq_Serial_to_read, &Serial_RxPacket, sizeof(Serial_RxPacket));
			}
		}
		USART_ClearITPendingBit(USART1, USART_IT_RXNE);		//清除标志位
	}
	 /* 退出中断，并触发调度（如有需要） */
    rt_interrupt_leave();
}