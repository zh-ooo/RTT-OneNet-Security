#include "stm32f10x.h"                  // Device header
#include "Delay.h"
#include "OLED.h"
#include "Serial.h"
#include "math.h"
#include "stdio.h"
#include "stdlib.h"
#include "BEEP.h"
#include "LED.h"
#include "Driver_wireless.h"
#include "STEP.h"
#include "LORA.h"
#include <rtthread.h>

rt_sem_t wifi_rx_sem;


#define THREAD_PRIORITY         10	 // 线程优先级 10
#define THREAD_TIMESLICE        5    // 线程时间片 5ms


static void wifi_thread_entry(void *param);

int main(void)
{
	OLED_Init();
	LED_Init();
	BEEP_Init();
	Serial_Init(115200);
	Seria3_Init(9600);
	wireless_init();
	OLED_Clear();
	Stepper_Init();
	
	wifi_rx_sem = rt_sem_create("wifi_rx", 0, RT_IPC_FLAG_FIFO);
	/* 传感器读取线程，名称是 sns_read，入口是 sensor_read_thread */
	
	rt_thread_t wifi_tid = rt_thread_create("wifi", wifi_thread_entry, RT_NULL,
                                        1024, 10, 10);  // 优先级设为10，略高于普通任务

	if (wifi_tid) rt_thread_startup(wifi_tid);

}

static void wifi_thread_entry(void *param)
{
    while (1) {
        // 等待信号量（永久等待）
        rt_sem_take(wifi_rx_sem, RT_WAITING_FOREVER);
        
        // 处理接收到的数据
        wireless_receive_data_handler();
        
    }
}




/**
  * @简要：USART1中断函数
  * @参数：无
  * @注意：此函数为中断函数，无需调用，中断触发后自动执行
  *        函数名为预留的指定名称，可以从启动文件复制
  *        请确保函数名正确，不能有任何差异，否则中断函数将不能进入
  *@返回值 无 
  */
void USART1_IRQHandler(void)
{
	/* 进入中断，通知 RT-Thread 内核 */
	rt_interrupt_enter();
	uint8_t data = 0;
	if (USART_GetITStatus(USART1, USART_IT_RXNE) == SET)		
	{
		data = USART_ReceiveData(USART1);
		usart1_receive_callback(data);			
		USART_ClearITPendingBit(USART1, USART_IT_RXNE);																	
	}
	 /* 退出中断，并触发调度（如有需要） */
    rt_interrupt_leave();
}

/**  
  * @简要  串口2接收中断服务函数
  * @参数  	无
  * @注意	将无线模块接收函数放在此中断的接收中
  * @返回值 无  
  */
void USART2_IRQHandler(void)
{
	/* 进入中断，通知 RT-Thread 内核 */
	rt_interrupt_enter();
	uint8_t data = 0;
	if (USART_GetITStatus(USART2, USART_IT_RXNE) == SET)		
	{
		data = USART_ReceiveData(USART2);	
		wireless_receive_callback(data);	/* 将无线模块接收数据函数放在串口接收中断中，接收数据 */
		rt_sem_release(wifi_rx_sem);   // 通知线程有数据到达		
		USART_ClearITPendingBit(USART1, USART_IT_RXNE);																	
	}
	 /* 退出中断，并触发调度（如有需要） */
    rt_interrupt_leave();
}



