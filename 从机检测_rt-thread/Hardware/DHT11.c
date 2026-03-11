#include "stm32f10x.h"                  // Device header
#include "dht11.h"
#include "delay.h"
#include <rtthread.h>
#include <stdio.h>
#include "ad.h"
#include <rthw.h>
#include "OLED.h"

uint8_t wendu,shidu;

static rt_sem_t sem_dht11;
extern rt_mq_t mq_sensor_to_read;   /* 传感器 -> 采集器 */
static rt_timer_t timer_dht11;
static void sensor_DHT11_Enter(void *param);

//复位DHT11
void DHT11_Rst(void)	   
{                 
	DHT11_Mode(OUT); 	//SET OUTPUT
	DHT11_Low; 	      //拉低DQ
	Delay_ms(20);    	//主机拉低18~30ms
	DHT11_High; 			//DQ=1 
	Delay_us(13);     	//主机拉高10~35us
}

//等待DHT11的回应
//返回1:未检测到DHT11的存在
//返回0:存在
u8 DHT11_Check(void) 	   
{   
	u8 retry=0;
	DHT11_Mode(IN);//SET INPUT	 
    while (GPIO_ReadInputDataBit(DHT11_GPIO_PORT,DHT11_GPIO_PIN)&&retry<100)//DHT11会拉低40~80us
	{
		retry++;
		Delay_us(1);
	};	 
	if(retry>=100)return 1;
	else retry=0;
    while (!GPIO_ReadInputDataBit(DHT11_GPIO_PORT,DHT11_GPIO_PIN)&&retry<100)//DHT11拉低后会再次拉高40~80us
	{
		retry++;
		Delay_us(1);
	};
	if(retry>=100)return 1;	    
	return 0;
}

//从DHT11读取一个位
//返回值：1/0
u8 DHT11_Read_Bit(void) 			 
{
 	u8 retry=0;
	while(GPIO_ReadInputDataBit(DHT11_GPIO_PORT,DHT11_GPIO_PIN)&&retry<100)//等待变为低电平
	{
		retry++;
		Delay_us(1);
	}
	retry=0;
	while(!GPIO_ReadInputDataBit(DHT11_GPIO_PORT,DHT11_GPIO_PIN)&&retry<100)//等待变高电平
	{
		retry++;
		Delay_us(1);
	}
	Delay_us(40);//等待40us
	if(GPIO_ReadInputDataBit(DHT11_GPIO_PORT,DHT11_GPIO_PIN))return 1;
	else return 0;		   
}

//从DHT11读取一个字节
//返回值：读到的数据
u8 DHT11_Read_Byte(void)    
{        
	u8 i,dat;
	dat=0;
	for (i=0;i<8;i++) 
	{
		dat<<=1; 
		dat|=DHT11_Read_Bit();
	}						    
	return dat;
}

//从DHT11读取一次数据
//temp:温度值(范围:0~50°)
//humi:湿度值(范围:20%~90%)
//返回值：0,正常;1,读取失败
u8 DHT11_Read_Data(u8 *temp,u8 *humi)    
{        
 	u8 buf[5];
	u8 i;
	rt_base_t level;
	
	DHT11_Rst();
	
	level = rt_hw_interrupt_disable();  // 关闭中断，开始关键时序区
	if(DHT11_Check()==0)
	{
		for(i=0;i<5;i++)//读取40位数据
		{
			buf[i]=DHT11_Read_Byte();
		}
		if((buf[0]+buf[1]+buf[2]+buf[3])==buf[4])
		{
			*humi=buf[0];
			*temp=buf[2];
		}
		rt_hw_interrupt_enable(level); // 恢复中断
	}
	else 
	{
        rt_hw_interrupt_enable(level); // 恢复中断
        return 1;
    }
	return 0;	    
}

static void timer_dht11_callback(void *parameter)
{
    // 等待数据更新信号量
     rt_sem_release(sem_dht11);    
}
/* dht11传感器读取线程入口 */
static void sensor_DHT11_Enter(void *param)
{
    struct sensor_msg msg;
    uint8_t temp, humi;
    while (1)
    {
        rt_sem_take(sem_dht11, RT_WAITING_FOREVER);
		
        if (DHT11_Read_Data(&temp, &humi) == 0)
        {
            msg.type = SENSOR_TYPE_TEMP;
            msg.value = (float)temp;
			OLED_ShowNum(1,1,temp,3);
			rt_mq_send(mq_sensor_to_read, &msg, sizeof(msg));

            msg.type = SENSOR_TYPE_HUMI;
            msg.value = (float)humi;
			OLED_ShowNum(1,7,humi,3);
            rt_mq_send(mq_sensor_to_read, &msg, sizeof(msg));
        }
    }
}
//初始化DHT11的IO口 DQ 同时检测DHT11的存在
//返回1:不存在
//返回0:存在    	 
u8 DHT11_Init(void)
{	 
 	GPIO_InitTypeDef  GPIO_InitStructure;	
 	RCC_APB2PeriphClockCmd(DHT11_GPIO_CLK, ENABLE);	 //使能PA端口时钟
 	GPIO_InitStructure.GPIO_Pin = DHT11_GPIO_PIN;				 //PG11端口配置
 	GPIO_InitStructure.GPIO_Mode = GPIO_Mode_Out_PP; 		 //推挽输出
 	GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
 	GPIO_Init(DHT11_GPIO_PORT, &GPIO_InitStructure);				 //初始化IO口
 	GPIO_SetBits(DHT11_GPIO_PORT,DHT11_GPIO_PIN);						 //PG11 输出高
			    
	DHT11_Rst();  //复位DHT11
	
	mq_sensor_to_read = rt_mq_create("mq_read", sizeof(struct sensor_msg), 5, RT_IPC_FLAG_FIFO);
	sem_dht11 = rt_sem_create("dht11_sem", 0, RT_IPC_FLAG_FIFO);
	
	rt_thread_t DHT11_tid = rt_thread_create("DHT11",
                                              sensor_DHT11_Enter, RT_NULL,
                                              1024, 9, 5);
	
	timer_dht11 = rt_timer_create("tmr_dht11", timer_dht11_callback, RT_NULL,
                                  1000,         /* 周期1000ms */
                                  RT_TIMER_FLAG_PERIODIC | RT_TIMER_FLAG_SOFT_TIMER);
	
	if (DHT11_tid!=RT_NULL) rt_thread_startup(DHT11_tid);
	if (timer_dht11!=RT_NULL) rt_timer_start(timer_dht11);
	
	return DHT11_Check();//等待DHT11的回应
} 

void DHT11_Mode(u8 mode)
{
	GPIO_InitTypeDef GPIO_InitStructure;
	
	if(mode)
	{
		GPIO_InitStructure.GPIO_Pin = DHT11_GPIO_PIN;
		GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
		GPIO_InitStructure.GPIO_Mode = GPIO_Mode_Out_PP;
	}
	else
	{
		GPIO_InitStructure.GPIO_Pin =  DHT11_GPIO_PIN;
		GPIO_InitStructure.GPIO_Mode = GPIO_Mode_IN_FLOATING;
	}
	GPIO_Init(DHT11_GPIO_PORT, &GPIO_InitStructure);
}
