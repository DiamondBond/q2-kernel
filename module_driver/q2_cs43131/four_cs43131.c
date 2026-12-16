/*
 * es9219.c  --  audio driver for ES9219
 *
 * Copyright (C) 2018 Asahi Kasei Microdevices Corporation
 *  Author             Date      Revision      kernel version
 * ~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~
 *                   18/02/07      1.0          3.18.XX
 *                     18/03/07      1.1          4.4.XX
 * ~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~
 *
 *  This program is free software; you can redistribute  it and/or modify it
 *  under  the terms of  the GNU General  Public License as published by the
 *  Free Software Foundation;  either version 2 of the  License, or (at your
 *  option) any later version.
 *
 */

#include <linux/module.h>
#include <linux/init.h>
#include <linux/delay.h>
#include <linux/slab.h>
#include <sound/soc.h>
#include <sound/soc-dapm.h>
#include <sound/initval.h>
#include <sound/tlv.h>
#include <linux/of_gpio.h>
#include <linux/regmap.h>
#include <linux/pm_runtime.h>
#include <linux/soundcard.h>
#include <linux/miscdevice.h>
#include <linux/regulator/consumer.h>

#include <utils/gpio.h>
#include <utils/i2c.h>
#include <common.h>
#include <linux/version.h>


#define CS43131_DEBUG 1

#define	CS43131_ADDR1		0x31 //HP3 (L)
#define	CS43131_ADDR2		0x32 //HP4 (R)
#define CS43131_ADDR3 		0x30 //HP1 (L1)
#define	CS43131_ADDR4		0x33 //HP2 (R1)

#define  OUTPUTWAY_PO			0
#define  OUTPUTWAY_BAL 			1


#ifdef CS43131_DEBUG
#define akdbgprt printk
#else
#define akdbgprt(format, arg...) do {} while (0)
#endif



static int i2c_bus_num = -1;   

static int dac_en_gpio    = -1;    	//dac en
static int dac_rst_gpio    = -1;    //dac pdn
static int po_mute_gpio    = -1;    //po mute
static int dac_mode_gpio   = -1;    //dac_mode_gpio
static int dac_vcpen_gpio   = -1;   //vcp en




module_param(i2c_bus_num, int, 0644);

module_param_gpio(dac_en_gpio, 0644);
module_param_gpio(dac_rst_gpio, 0644);
module_param_gpio(po_mute_gpio, 0644);
module_param_gpio(dac_mode_gpio, 0644);
module_param_gpio(dac_vcpen_gpio, 0644);

u8 dsd_flag = 0;
static u8 gloal_headphonetype = OUTPUTWAY_PO; //0 单端  1平衡
static volatile bool mute_status = true; //false umute  true mute 
static u8  dac_power = 0;      //dac power flag
static bool mclk_enable = false; 
static int gloal_samprate = 44100;      //samprate
static u8 gloal_gain   = 0; //增益
static int gloal_balance = 0; //-10-10
static u8  gloal_leftvol  = 0;
static u8  gloal_rightvol = 0;
static u8 gloal_filter = 0;      //filter

static char driver_name[] = "shanling_dac";
struct mutex ioctl_mutex;


static struct i2c_client *i2c_cs43131_dev = NULL;
static struct delayed_work pop_delayed_work;
static struct regulator* regulator_bten = NULL;  //BT_1V8   aldo1


static struct reg_default cs43131_left[] = {
	{0x20052,0x04},		//Bias current set to 12.5uA
	{0xf0010,0xE7},		//Enable XTAL_READY&XTAL_ERROR interrupt
	{0x20000,0xF6},		//Power up XTAL driver
	{0x1000B,0x02},		//Freq 48K
	{0x1000C,0x00},		//32bits
	{0x40010,0x01},		//LSB of ASP sample rate fractional divide numerator
	{0x40011,0x00},		//MSB of ASP sample rate fractional divide numerator
	{0x40012,0x08},		//LSB of ASP sample rate fractional divide denominator
	{0x40013,0x00},		//MSB of ASP sample rate fractional divide denominator	
	{0x40014,0x1F},		//LSB of ASP LRCK high time duration
	{0x40015,0x00},		//MSB of ASP LRCK high time duration
	{0x40016,0x3F},		//LSB of ASP LRCK period
	{0x40017,0x00},		//MSB of ASP LRCK period
	{0x40018,0x0C},		//Set ASP port to be slave, configure clock polarity for I2S input
	{0x40019,0x0A},		//Confiigure ASP port to accept I2S input
	{0x50000,0x00},		//APS Channel 1 starts on SCLK0
	{0x50001,0x00},		//APS Channel 2 starts on SCLK0
	{0x5000A,0x07},		//ASP Channel 1 Enable, 32bits
	{0x5000B,0x0F},		//ASP Channel 2 Enable, 32bits
	
	{0x90000,0xC2},		//PCM Filter Option
	{0x90003,0xA0},		//
	{0x90004,(1<<0)|(1<<2)},		//PCM Signal Control2 0x00

	{0xB0000,0x1E}, 	//Output signal determines voltage level, high voltage mode enabled
	{0x80000,0x31}, 	//Set headphone output to full scale(1.732Vrms)    +1dB_EN
	{0xD0000,0x04},
	{0xC0000,0xC4},

	{0x70002,0xCC},
	{0x70003,0x00},
	{0x70004,0x13},	
	{0x70006,0xC5},			//Left	
	
	{0xf0010,0x87},
	{0xf0011,0x07},
	{0x10006,0x04},// Switch MCLK to XTAL
};


static struct reg_default cs43131_right[] = {
	{0x20052,0x04}, 	//Bias current set to 12.5uA
	{0xf0010,0xE7}, 	//Enable XTAL_READY&XTAL_ERROR interrupt
	{0x20000,0xF6}, 	//Power up XTAL driver
	{0x1000B,0x02}, 	//Freq 48K
	{0x1000C,0x00}, 	//32bits
	{0x40010,0x01}, 	//LSB of ASP sample rate fractional divide numerator
	{0x40011,0x00}, 	//MSB of ASP sample rate fractional divide numerator
	{0x40012,0x08}, 	//LSB of ASP sample rate fractional divide denominator
	{0x40013,0x00}, 	//MSB of ASP sample rate fractional divide denominator	
	{0x40014,0x1F}, 	//LSB of ASP LRCK high time duration
	{0x40015,0x00}, 	//MSB of ASP LRCK high time duration
	{0x40016,0x3F}, 	//LSB of ASP LRCK period
	{0x40017,0x00}, 	//MSB of ASP LRCK period
	{0x40018,0x0C}, 	//Set ASP port to be slave, configure clock polarity for I2S input
	{0x40019,0x0A}, 	//Confiigure ASP port to accept I2S input
	{0x50000,0x00}, 	//APS Channel 1 starts on SCLK0
	{0x50001,0x00}, 	//APS Channel 2 starts on SCLK0
	{0x5000A,0x07}, 	//ASP Channel 1 Enable, 32bits
	{0x5000B,0x0F}, 	//ASP Channel 2 Enable, 32bits
	
	
	{0x90000,0xC2}, 	//PCM Filter Option
	{0x90003,0xA0}, 	//
	{0x90004,(1<<0)|(1<<1)|(1<<2)}, 	//PCM Signal Control2 (inverted)	0x0C

	{0xB0000,0x1E}, 	//Output signal determines voltage level, high voltage mode enabled
	{0x80000,0x31}, 	//Set headphone output to full scale(1.732Vrms)    +1dB_EN
	{0xD0000,0x04},
	{0xC0000,0xC4},

	{0x70002,0xCC},
	{0x70003,0x00},
	{0x70004,0x13}, 
	{0x70006,0xC7}, 		//Right 
	
	{0xf0010,0x87},
	{0xf0011,0x07},
	{0x10006,0x04},// Switch MCLK to XTAL
};

#if 1

unsigned int low_volume_table[] =
{
	 255,
	 169,141,131,121,111,101,99,97,95,93,
	 91,89,87,85,83,81,79,77,76,75,
	 74,73,72,71,70,69,68,67,66,65,
	 64,63,62,61,60,59,58,57,56,55,
	 54,53,52,51,50,49,48,47,46,45,
	 44,43,42,41,40,39,38,37,36,35,
	 34,33,32,31,30,29,28,27,26,25,
	 24,23,22,21,20,19,18,17,16,15,
	 14,13,12,11,10, 9, 8,7,  6, 5,
	 4,4,3,3,2,2,1,1,0,0
};

unsigned int high_volume_table[] =
{
	255,
	169,141,131,121,115,109,106,103,101,99,
	97,95,93,91,89,87,85,83,81,79,
	77,76,75,74,73,72,71,70,69,68,
	67,66,65,64,63,62,61,60,59,58,
	57,56,55,54,53,52,51,50,49,48,
	47,46,45,44,43,42,41,40,39,38,
	37,36,35,34,33,32,31,30,29,28,
	27,26,25,24,23,22,21,20,19,18,
	17,16,15,14,13,12,11,10, 9, 8,
	 7, 6, 5, 4, 3, 2, 1, 1, 0, 0
};

#endif
#if 0//B型
unsigned int volume_table[] =
{
	 255,
	 169,154,139,131,123,115,112,109,106,103,
	101,99,97,95,93,91,89,87,85,83,
	 81,79,77,76,75,74,73,72,71,70,
	 69,68,67,66,65,64,63,62,61,60,
	 59,58,57,56,55,54,53,52,51,50,
	 49,48,47,46,45,44,43,42,41,40,
	 39,38,37,36,35,34,33,32,31,30,
	 29,28,27,26,25,24,23,22,21,20,
	 19,18,17,16,15,14,13,12,11,10,
	 9,8,7,6,5,4,3,2,1,0
};
#endif
#if 0 //A型
unsigned int volume_table[] =
{
	 255,
	 169,154,139,131,123,115,111,107,103,99,
	 98,97,96,95,94,93,92,91,90,89,
	 88,87,86,85,84,83,82,81,80,79,
	 78,77,76,75,74,73,72,71,70,69,
	 68,67,66,65,64,63,62,61,60,59,
	 58,57,56,55,54,53,52,51,50,49,
	 48,47,46,45,44,43,42,41,40,39,
	 38,37,36,35,34,33,32,31,30,29,
	 28,27,26,25,24,23,22,21,20,19,
	 18,16,14,12,10,8 , 6, 4, 2,0
};
#endif
#if 0 //C型
unsigned int volume_table[] =
{
	 255,
	 169,154,139,131,123,115,111,107,103,99,
	 97,95,93,91,89,87,85,83,81,79,
	 78,77,76,75,74,73,72,71,70,69,
	 68,67,66,65,64,63,62,61,60,59,
	 58,57,56,55,54,53,52,51,50,49,
	 48,47,46,45,44,43,42,41,40,39,
	 38,37,36,35,34,33,32,31,30,29,
	 28,27,26,25,24,23,22,21,20,19,
	 18,17,16,15,14,13,12,11,10,9,
	  8, 7, 6, 5, 4, 3, 2, 1, 0,0
};
#endif



static int cs43131_i2c_write(unsigned char iicaddress,unsigned int reg,unsigned char value)
{
	int ret = -EIO;
	struct i2c_msg msg;
	u8 retries;
	u8 buf[5];

	if(dac_power != 2 || mclk_enable == false)	return 0;

	buf[0]=(unsigned char)(reg>>16&0xff);
	buf[1]=(unsigned char)(reg>>8&0xff);
	buf[2]=(unsigned char)(reg&0xff);
	buf[3]=0x01;
	buf[4]=value;
	msg.flags = !I2C_M_RD;
	msg.addr = iicaddress;
	msg.len = 5;
	msg.buf = buf;

	for (retries = 0; retries < 5; retries++) {
		ret = i2c_transfer(i2c_cs43131_dev->adapter, &msg, 1);
		if (ret == 1)
			break;
	}
	return ret;
}

static unsigned char cs43131_i2c_read(unsigned char iicaddress,unsigned int reg)
{
	int ret = -EIO;
	u8 retries;
	u8 buf[4];
	u8 value = 0;
	struct i2c_msg msgs[4]; 

	if(dac_power != 2 || mclk_enable == false)	return 0;

	buf[0]=(unsigned char)(reg>>16&0xff);
	buf[1]=(unsigned char)(reg>>8&0xff);
	buf[2]=(unsigned char)(reg&0xff);
	buf[3]=0x01;

	msgs[0].flags	= !I2C_M_RD;
	msgs[0].addr	= iicaddress;
	msgs[0].len = 4;
	msgs[0].buf = buf;
	
	msgs[1].flags	= I2C_M_RD;
	msgs[1].addr	= iicaddress;
	msgs[1].len = 1;
	msgs[1].buf = &value;
	
	for (retries = 0; retries < 5; retries++) {
		ret = i2c_transfer(i2c_cs43131_dev->adapter, msgs, 2);
		if (ret == 2)
			break;
	}
	return value;
}

static inline void m_gpio_direction_output(int gpio, int value)
{
    if (gpio >= 0) {
        gpio_direction_output(gpio, value);
    }
}


static void pop_delayedwork_func(struct work_struct *work)
{	
	akdbgprt("=====pop_delayedwork_func====mute_status[%d]===\n",mute_status);
	if(mute_status)
	{	
		m_gpio_direction_output(po_mute_gpio,1);
		msleep(100);
	}
	else
	{		
		m_gpio_direction_output(po_mute_gpio,0);
	}
}


static u8 cs43131_volume(unsigned char left_vol,unsigned char right_vol)
{
	cs43131_i2c_write(CS43131_ADDR1,0x070000,left_vol);
	cs43131_i2c_write(CS43131_ADDR1,0x070001,left_vol);
	cs43131_i2c_write(CS43131_ADDR1,0x090001,left_vol);
	cs43131_i2c_write(CS43131_ADDR1,0x090002,left_vol);

	cs43131_i2c_write(CS43131_ADDR2,0x070000,right_vol);
	cs43131_i2c_write(CS43131_ADDR2,0x070001,right_vol);
	cs43131_i2c_write(CS43131_ADDR2,0x090001,right_vol);
	cs43131_i2c_write(CS43131_ADDR2,0x090002,right_vol);

	cs43131_i2c_write(CS43131_ADDR3,0x070000,left_vol);
	cs43131_i2c_write(CS43131_ADDR3,0x070001,left_vol);
	cs43131_i2c_write(CS43131_ADDR3,0x090001,left_vol);
	cs43131_i2c_write(CS43131_ADDR3,0x090002,left_vol);

	cs43131_i2c_write(CS43131_ADDR4,0x070000,right_vol);
	cs43131_i2c_write(CS43131_ADDR4,0x070001,right_vol);
	cs43131_i2c_write(CS43131_ADDR4,0x090001,right_vol);
	cs43131_i2c_write(CS43131_ADDR4,0x090002,right_vol);
	return 1;
}

static u8 dac_set_volume(u8 vol_left,u8 vol_right,u8 saveflag)
{	

	u8 ret=0;
	if(vol_left > 100 || vol_right > 100)
	{
		return 1;
	}
	int left_value,right_value;
	//**********高增益******
	if(gloal_gain == 1)
	{
		left_value =  high_volume_table[vol_left];
		right_value = high_volume_table[vol_right];
	}
	else
	{
		left_value = low_volume_table[vol_left];
		right_value = low_volume_table[vol_right];
	}
	//********增益*******
	if(gloal_gain == 0) //低增益音量减6db
	{
		left_value  += 12;
		right_value += 12;
	}
	
	//********声道平衡*****
	if(gloal_balance < 0)
	{
		right_value -= (gloal_balance*2);
	}
	else if(gloal_balance > 0)
	{
		left_value += (gloal_balance*2);	
	}
	if(left_value > 255)	left_value = 255;
	if(right_value > 255)	right_value = 255;
	

	cs43131_volume(left_value&0xFF,right_value&0xFF);


	akdbgprt("==dac==left[%d]==right[%d]==volvalue[%d][%d]===\n",vol_left,vol_right,left_value,right_value);

	if(saveflag == 1)
	{
		gloal_leftvol = vol_left;
		gloal_rightvol = vol_right;
	}
	return ret;
}

void dac_set_filter(unsigned char filter)
{
	unsigned char TempChar = 0x02;//High-pass filter enable
	switch(filter)
	{
		case 0: //FAST_FILTER
			TempChar |= (0<<7)|(1<<6);
			break;
		case 1: //SLOW_FILTER
			TempChar |= (1<<7)|(1<<6);
			break;
		case 2: //LOW_LATENCY_FAST_FILTER
			TempChar |= (0<<7)|(0<<6);
			break;
		case 3: //LOW_LATENCY_SLOW_FILTER
			TempChar |= (1<<7)|(0<<6);
			break;	
		case 4: //NOS_FILTER  have pop and low noise,remove
			TempChar |= (1<<5);
			break;
		default: //LOW_LATENCY_FAST_FILTER
			TempChar |= (0<<7)|(0<<6);
			break;
	}
	
	gloal_filter = filter;
	cs43131_i2c_write(CS43131_ADDR1,0x090000,TempChar);
	cs43131_i2c_write(CS43131_ADDR2,0x090000,TempChar);
	cs43131_i2c_write(CS43131_ADDR3,0x090000,TempChar);
	cs43131_i2c_write(CS43131_ADDR4,0x090000,TempChar);
	printk("====gloal_filter[%d]===\n",gloal_filter);
	
}


static int user_mute(int mute,bool config_flag)
{
	printk("====fun[%s]====mute[%d]==\n",__FUNCTION__,mute);
	if(mute == 2)
	{
		if(config_flag)
		{
			mute_status = true;
		}
		//************淡出******
		{
			int i=0;
			int tmp_vol = 255;
			if(gloal_gain == 1)
			{
				tmp_vol =  high_volume_table[gloal_leftvol];
			}
			else
			{
				tmp_vol = low_volume_table[gloal_leftvol];
			}
			for(i=0;i<6;i++)
			{
				tmp_vol += 15;
				if(tmp_vol >= 255)	break;
				cs43131_volume(tmp_vol&0xFF,tmp_vol&0xFF);
				msleep(5);
			}
			tmp_vol = 255;
			cs43131_volume(tmp_vol&0xFF,tmp_vol&0xFF);
		}
		//****************************
		m_gpio_direction_output(po_mute_gpio,1);
	}
	else if(mute == 1)
	{
		if(config_flag)
		{
			mute_status = true;
		}
		m_gpio_direction_output(po_mute_gpio,1);
	}
	else
	{
		if(config_flag)
		{
			mute_status = false;
		}
		dac_set_volume(gloal_leftvol,gloal_rightvol,0);
		schedule_delayed_work(&pop_delayed_work,msecs_to_jiffies(100));
	}
	return 1;
}


static int cs43131_outputway_switch(int outputway)
{
	gloal_headphonetype = outputway;			
	if(gloal_headphonetype == OUTPUTWAY_BAL)
	{
		m_gpio_direction_output(dac_mode_gpio,1);
	}
	else
	{
		m_gpio_direction_output(dac_mode_gpio,0);
	}
	akdbgprt("=====gloal_headphonetype[%d]==\n",gloal_headphonetype);
	return 0;
}

static int cs43431_samprate(int addr,int samprate)
{
	switch(samprate)
	{
		case 32000:
			cs43131_i2c_write(addr,0x070004,0x40);
			cs43131_i2c_write(addr,0x01002c,0x00);
			cs43131_i2c_write(addr,0x070002,0xA8);
			cs43131_i2c_write(addr,0x01000b,0x00);
			break;
		case 44100:
			cs43131_i2c_write(addr,0x070004,0x40);
			cs43131_i2c_write(addr,0x01002c,0x00);
			cs43131_i2c_write(addr,0x070002,0xA8);
			cs43131_i2c_write(addr,0x01000b,0x01);
			break;
		case 48000:
		case 64000:
			cs43131_i2c_write(addr,0x070004,0x40);
			cs43131_i2c_write(addr,0x01002c,0x00);
			cs43131_i2c_write(addr,0x070002,0xA8);
			cs43131_i2c_write(addr,0x01000b,0x02);
			break;
		case 88200:
			cs43131_i2c_write(addr,0x070004,0x40);
			cs43131_i2c_write(addr,0x01002c,0x00);
			cs43131_i2c_write(addr,0x070002,0xA8);
			cs43131_i2c_write(addr,0x01000b,0x03);
			break;
		case 96000:
		case 128000:
			cs43131_i2c_write(addr,0x070004,0x40);
			cs43131_i2c_write(addr,0x01002c,0x00);
			cs43131_i2c_write(addr,0x070002,0xA8);
			cs43131_i2c_write(addr,0x01000b,0x04);
			break;
		case 176400:
			if(dsd_flag == 1) //DOP
			{
				cs43131_i2c_write(addr,0x070004,0x40); //不加此句，切换同DSD会无声
				msleep(10);
				cs43131_i2c_write(addr,0x070004,0X53);
				cs43131_i2c_write(addr,0x01002c,0x00);
				cs43131_i2c_write(addr,0x070002,0xA8);
				cs43131_i2c_write(addr,0x01000b,0x05);
			}
			else
			{
				cs43131_i2c_write(addr,0x070004,0x40);
				cs43131_i2c_write(addr,0x01002c,0x00);
				cs43131_i2c_write(addr,0x070002,0xA8);
				cs43131_i2c_write(addr,0x01000b,0x05);
			}
			break;
		case 192000:
			cs43131_i2c_write(addr,0x070004,0x40);
			cs43131_i2c_write(addr,0x01002c,0x00);
			cs43131_i2c_write(addr,0x070002,0xA8);
			cs43131_i2c_write(addr,0x01000b,0x06);
			break;
		case 352800:
			if(dsd_flag == 1) //DOP
			{
				cs43131_i2c_write(addr,0x070004,0x40); //不加此句，切换同DSD会无声
				msleep(10);
				cs43131_i2c_write(addr,0x070004,0X57);
				cs43131_i2c_write(addr,0x01002c,0x00);
				cs43131_i2c_write(addr,0x070002,0xA8);
				cs43131_i2c_write(addr,0x01000b,0x07);
			}
			else
			{
				cs43131_i2c_write(addr,0x070004,0x40);
				cs43131_i2c_write(addr,0x01002c,0x00);
				cs43131_i2c_write(addr,0x070002,0xA8);
				cs43131_i2c_write(addr,0x01000b,0x07);
			}
			break;
		case 384000:
			cs43131_i2c_write(addr,0x070004,0x40);
			cs43131_i2c_write(addr,0x01002c,0x00);
			cs43131_i2c_write(addr,0x070002,0xA8);
			cs43131_i2c_write(addr,0x01000b,0x08);
			break;
		case 705600:
		case 768000:
			cs43131_i2c_write(addr,0x070004,0x40);
			cs43131_i2c_write(addr,0x01002c,0x00);
			cs43131_i2c_write(addr,0x070002,0xA8);
			cs43131_i2c_write(addr,0x01000b,0x08);
			break;	
	}
	return 1;
}

static int dac_set_samprate(int samprate)
{
#if 0
	int i=0;
	for(i=0;i<ARRAY_SIZE(cs43131_left);i++)
	{
		printk("===dac_set_samprate==reg[%X]=[%02X]====\n",cs43131_left[i].reg,cs43131_i2c_read(CS43131_ADDR1,cs43131_left[i].reg));
	}
#endif
	cs43431_samprate(CS43131_ADDR1,samprate);
	cs43431_samprate(CS43131_ADDR2,samprate);
	cs43431_samprate(CS43131_ADDR3,samprate);
	cs43431_samprate(CS43131_ADDR4,samprate);
	return 1;
}


void cs43131_dac_init(void)
{
	if(dac_power == 1)
	{
		int i;
		unsigned char value;
		dac_power = 2;
		
		m_gpio_direction_output(dac_rst_gpio,0);
		msleep(20);
		m_gpio_direction_output(dac_rst_gpio,1);
		msleep(20);
		m_gpio_direction_output(dac_rst_gpio,0);
		msleep(20);
		for(i=0;i<ARRAY_SIZE(cs43131_left);i++)
		{
			cs43131_i2c_write(CS43131_ADDR1,cs43131_left[i].reg,cs43131_left[i].def);
			cs43131_i2c_write(CS43131_ADDR3,cs43131_left[i].reg,cs43131_left[i].def);
		}
		for(i=0;i<ARRAY_SIZE(cs43131_right);i++)
		{
			cs43131_i2c_write(CS43131_ADDR2,cs43131_right[i].reg,cs43131_right[i].def);
			cs43131_i2c_write(CS43131_ADDR4,cs43131_right[i].reg,cs43131_right[i].def);
		}
		msleep(50);
		//********POWER ON*******
		for(i=0;i<4;i++)
		{
			cs43131_i2c_write(CS43131_ADDR3+i,0x010010,0x99);
			cs43131_i2c_write(CS43131_ADDR3+i,0x080032,0x20);
			value = cs43131_i2c_read(CS43131_ADDR3+i,0x020000);
			value &= 0x9F;
			cs43131_i2c_write(CS43131_ADDR3+i,0x020000,value);
			msleep(2);
			value &= 0xEF;
			cs43131_i2c_write(CS43131_ADDR3+i,0x020000,value);
		}
		msleep(10);
		for(i=0;i<4;i++)
		{
			cs43131_i2c_write(CS43131_ADDR3+i,0x080032,0x00);
			cs43131_i2c_write(CS43131_ADDR3+i,0x010010,0x00);
			cs43131_i2c_write(CS43131_ADDR3+i,0x020000,0x86);
		}		
		//************************
		dac_set_volume(gloal_leftvol,gloal_rightvol,0);
		dac_set_filter(gloal_filter);
	}
}



static int dac_pwr(int on)
{
	printk("======dac_pwr===on[%d]=mclk_enable[%d]==\n",on,mclk_enable);
	if(on == 1)
	{
		m_gpio_direction_output(po_mute_gpio,1);
		msleep(200);
		m_gpio_direction_output(dac_en_gpio, 1);
		msleep(50);
		cs43131_outputway_switch(gloal_headphonetype);
		if(mclk_enable)
		{
			cs43131_dac_init();
			dac_set_samprate(gloal_samprate);
			msleep(50);
		}
	}
	else
	{
		m_gpio_direction_output(po_mute_gpio,1);
		msleep(300);
		m_gpio_direction_output(dac_mode_gpio,0);
		m_gpio_direction_output(dac_en_gpio, 0);
		m_gpio_direction_output(dac_rst_gpio,1);
	}
	return 1;
}

static long codec_cs43131_ioctl(struct file *file, unsigned int cmd, unsigned long arg)
{
	int ret;
	long val = 0;
	u8 temp_l;
	u8 temp_r;

	mutex_lock(&ioctl_mutex);
	switch(cmd)
	{	
		case SOUND_MIXER_WRITE_DACPWR: //dac上电
			ret = get_user(val, (long *) arg);
			if(val == 0 && dac_power > 0) //掉电
			{
				dac_pwr(val);
				dac_power = 0;
			}
			else if(val == 1 && dac_power == 0)
			{
				dac_power = 1;
				dac_pwr(val);
			}
			break;
	
		case SOUND_MIXER_WRITE_MUTE: //设置mute与umute
			ret = get_user(val, (long *) arg);
			if(val == 0 || val == 1 || val == 2)		//mute/unmute
			{
				user_mute(val,true);
			}
			break;
			
		case SOUND_MIXER_WRITE_OUTPUTWAY: //设置输出
			ret = get_user(val, (long *) arg);
			if(val == OUTPUTWAY_PO || val == OUTPUTWAY_BAL)
			{
				user_mute(1,false);
				msleep(100);
				cs43131_outputway_switch(val);
				if(dac_power == 2)
				{
					dac_set_volume(gloal_leftvol,gloal_rightvol,0);
				}
				user_mute(0,false);
			}
			break;
		case SOUND_MIXER_WRITE_DSDMODE: //设置DSD模式
			ret = get_user(val, (long *) arg);
			dsd_flag = (u8)val&0xFF;
			akdbgprt("======dsd[%ld]===\n",val);
			break;
		case SOUND_MIXER_WRITE_PCM: //配置成PCM(蓝牙接收时调用)
			dsd_flag = 0;
			dac_set_samprate(gloal_samprate);
			break;
		case SOUND_MIXER_WRITE_VOLUME: //设置音量
			ret = get_user(val, (long *) arg);
			temp_l = (val>>8)&0xff;
			temp_r = val&0xff;
			dac_set_volume(temp_l,temp_r,1);
			break;
	
		case SOUND_MIXER_WRITE_OGAIN:  //设置增益
			ret = get_user(val, (long *) arg);
			if(val >= 0 && val <= 1) 
			{
				gloal_gain = val&0xFF;
				if(dac_power == 2)
				{
					dac_set_volume(gloal_leftvol,gloal_rightvol,0);
				}
			}
			break;
		case SOUND_MIXER_WRITE_BASS: //设置声道平衡
			ret = get_user(val, (long *) arg);
			if(val >= -10 && val <= 10)
			{
				gloal_balance = val;
				if(dac_power == 2)
				{
					dac_set_volume(gloal_leftvol,gloal_rightvol,0);
				}
				akdbgprt("====gloal_balance[%d]===\n",gloal_balance);
			}
			break;
		case SOUND_MIXER_WRITE_FILTER:      //滤波器; 
			ret = get_user(val, (long *) arg);
			if(val >= 0 && val <= 3)
			{
				dac_set_filter(val&0xFF);
			}
			break;
		case SOUND_MIXER_WRITE_IMIX:
			ret = get_user(val, (long *) arg);
			if(regulator_bten != NULL)
			{
				if(val == 1) //上电
				{
					regulator_enable(regulator_bten);
					//printk("==otg==enable======\n");
				}
				else
				{
					if(regulator_is_enabled(regulator_bten))  
					{
						regulator_disable(regulator_bten);
						//printk("==otg==disable======\n");
					}
				}
			}
			break;	
		default:
			akdbgprt("====codec_cs43131_ioctl==unknow_cmd[%X]===\n",cmd);
			break;
	}
	mutex_unlock(&ioctl_mutex);
	return 0;
}



static struct file_operations codec_cs43131_opt_fops = {
		.owner			=	THIS_MODULE,
		.unlocked_ioctl =	codec_cs43131_ioctl,
};


static struct miscdevice codec_cs43131_misc = {	
	.minor	=		MISC_DYNAMIC_MINOR,
	.name	=		(char *)driver_name,
	.fops	=		&codec_cs43131_opt_fops, 
};



static int cs43131_hw_params(struct snd_pcm_substream *substream,
        struct snd_pcm_hw_params *params,
        struct snd_soc_dai *dai)
{
	int nfs1;	
    nfs1 = params_rate(params);
	akdbgprt("\t %s=====rate[%d]===\n",__FUNCTION__,nfs1);
	gloal_samprate = nfs1;
	mclk_enable = true;
	if(dac_power > 0)
	{
		mutex_lock(&ioctl_mutex);
		cs43131_dac_init();
		dac_set_samprate(gloal_samprate);
		mutex_unlock(&ioctl_mutex);
	}
	return 0;
}

static int cs43131_set_dai_mute(struct snd_soc_dai *dai, int mute,int direction)
{
	akdbgprt("\t%s mute[%s]\n",__FUNCTION__, mute ? "ON":"OFF");
	return 0;
}

int cs43131_startup(struct snd_pcm_substream *substream,struct snd_soc_dai *dai)
{
	 akdbgprt("\t %s(%d)\n",__FUNCTION__,__LINE__);
	return 0;
}
void cs43131_shutdown(struct snd_pcm_substream *substream ,struct snd_soc_dai *dai)
{
	 akdbgprt("\t %s(%d)\n",__FUNCTION__,__LINE__);
}

static struct snd_soc_dai_ops cs43131_dai_ops = {
	.startup      = cs43131_startup,
	.shutdown     = cs43131_shutdown,
    .hw_params    = cs43131_hw_params,
    .mute_stream = cs43131_set_dai_mute,
};


#define CS43131_RATES SNDRV_PCM_RATE_8000_768000

#define CS43131_FORMATS        SNDRV_PCM_FMTBIT_S16_LE | SNDRV_PCM_FMTBIT_S24_LE | SNDRV_PCM_FMTBIT_S32_LE

static struct snd_soc_dai_driver cs43131_dai = {
    .name = "cs43131-aif",
    .playback = {
           .stream_name = "Playback",
           .channels_min = 1,
           .channels_max = 2,
           .rates = CS43131_RATES,
           .formats = CS43131_FORMATS,
    },
    .ops = &cs43131_dai_ops,
};

static DECLARE_TLV_DB_SCALE(dac_tlv, -12750, 50, 1);

static const char *cs43131_dac_enable_texts[] = {"Off", "On"};
static const struct soc_enum cs43131_dac_enable_enum = SOC_ENUM_SINGLE(0, 1,ARRAY_SIZE(cs43131_dac_enable_texts),cs43131_dac_enable_texts);

static const struct snd_kcontrol_new cs43131_dac_enable_control[] = {
    SOC_DOUBLE_R_TLV("DAC Playback Volume", 15,
             16, 0, 0xFF, 0, dac_tlv),
	SOC_ENUM("DAC Switch", cs43131_dac_enable_enum),

};



static const struct snd_soc_dapm_widget cs43131_dapm_widgets[] = {
	SND_SOC_DAPM_DAC("cs43131 DAC",NULL,0,1,0),
    SND_SOC_DAPM_AIF_IN("cs43131 SDTI", "Playback", 0, SND_SOC_NOPM, 0, 0),
    SND_SOC_DAPM_OUTPUT("cs43131 AOUT"),
};

static const struct snd_soc_dapm_route cs43131_intercon[] =
{
    {"cs43131 DAC", NULL, "cs43131 SDTI"},
    {"cs43131 AOUT", NULL, "cs43131 DAC"},
};


static int cs43131_probe(struct snd_soc_component *component)
{
    int ret = 0;
	if(dac_en_gpio != -1){
		ret = gpio_request(dac_en_gpio, "dac_en");
        gpio_direction_output(dac_en_gpio, 0);
	}
	if(dac_rst_gpio != -1){
		ret = gpio_request(dac_rst_gpio, "dac_rst");
        gpio_direction_output(dac_rst_gpio, 1);
	}
	if(po_mute_gpio != -1){
		ret = gpio_request(po_mute_gpio, "po_mute");
        gpio_direction_output(po_mute_gpio, 1);
	}
	if(dac_mode_gpio != -1){
		ret = gpio_request(dac_mode_gpio, "dac_mode");
        gpio_direction_output(dac_mode_gpio, 0);
	}
	if(dac_vcpen_gpio != -1){
		ret = gpio_request(dac_vcpen_gpio, "vcp_en");
        gpio_direction_output(dac_vcpen_gpio, 0);
	}
	INIT_DELAYED_WORK(&pop_delayed_work,pop_delayedwork_func);
	
    return ret;
}

static void cs43131_remove(struct snd_soc_component *component)
{
	if(dac_en_gpio  > 0) {
		gpio_free(dac_en_gpio);
	}
	if(dac_rst_gpio > 0) {
		gpio_free(dac_rst_gpio);
	}
	if(po_mute_gpio > 0) {
		gpio_free(po_mute_gpio);
	}
	if(dac_mode_gpio > 0) {
		gpio_free(dac_mode_gpio);
	}
	if(dac_vcpen_gpio > 0) {
		gpio_free(dac_vcpen_gpio);
	}
}



static const struct snd_soc_component_driver soc_component_drv_cs43131 = {
    .probe = cs43131_probe,
    .remove = cs43131_remove,
    .controls       = cs43131_dac_enable_control,
    .num_controls       = ARRAY_SIZE(cs43131_dac_enable_control),
    .dapm_widgets = cs43131_dapm_widgets,
    .num_dapm_widgets = ARRAY_SIZE(cs43131_dapm_widgets),
    .dapm_routes = cs43131_intercon,
    .num_dapm_routes = ARRAY_SIZE(cs43131_intercon),
    .idle_bias_on       = 1,
    .use_pmdown_time    = 1,
    .endianness     = 1,
	.non_legacy_dai_naming  = 1,
};


static int cs43131_i2c_probe(struct i2c_client *i2c,
                            const struct i2c_device_id *id)
{
    int ret=0;
    akdbgprt("\t %s(%d)\n",__FUNCTION__,__LINE__);

	ret = devm_snd_soc_register_component(&i2c->dev,&soc_component_drv_cs43131,&cs43131_dai,1);
    if (ret < 0){
        akdbgprt("\t[Error!] %s(%d)\n",__FUNCTION__,__LINE__);
    }
    akdbgprt("%s ok, dev_name: %s\n",__FUNCTION__,dev_name(&i2c->dev));
    return ret;
}

static int cs43131_i2c_remove(struct i2c_client *client)
{
    kfree(i2c_get_clientdata(client));
    return 0;
}



static const struct i2c_device_id cs43131_i2c_id[] = {
    { "4xcs43131", 0 },
    { }
};
MODULE_DEVICE_TABLE(i2c, cs43131_i2c_id);

static struct i2c_driver cs43131_i2c_driver = {
    .driver = {
        .name = "4xcs43131",
    },
  	.probe = cs43131_i2c_probe,
  	.remove = cs43131_i2c_remove,
    .id_table = cs43131_i2c_id,
};



static struct i2c_board_info codec_cs43131_info = {
    .type = "4xcs43131",
    .addr = CS43131_ADDR1
};


static int __init cs43431_codec_init(void)
{
	int ret = 0;		
	akdbgprt("\t %s(%d)\n", __FUNCTION__,__LINE__);
	
	if(i2c_bus_num < 0)
	{
	   akdbgprt(KERN_ERR "%s: i2c_bus_num must be set\n",__FUNCTION__);
	   return -EINVAL;
	}

	ret = i2c_add_driver(&cs43131_i2c_driver);
	if (ret) {
	   akdbgprt(KERN_ERR "%s: failed to register i2c driver\n",__FUNCTION__);
	   return ret;
	}

	i2c_cs43131_dev = i2c_register_device(&codec_cs43131_info, i2c_bus_num);
	if (i2c_cs43131_dev == NULL) {
	   akdbgprt(KERN_ERR "%s: failed to register i2c device\n",__FUNCTION__);
	   i2c_del_driver(&cs43131_i2c_driver);
	   return -EINVAL;
	}

	//******蓝牙WIFI模组供电******
	regulator_bten = regulator_get(NULL,"axp2101-aldo1");
	if(regulator_bten != NULL)
	{
		regulator_set_voltage(regulator_bten,1800000,1800000);
	}

	mutex_init(&ioctl_mutex);
	ret = misc_register(&codec_cs43131_misc);
	
	return ret;
}

static void __exit cs43431_codec_exit(void)
{
	misc_deregister(&codec_cs43131_misc);

	i2c_unregister_device(i2c_cs43131_dev);
	i2c_del_driver(&cs43131_i2c_driver);
}



module_init(cs43431_codec_init);
module_exit(cs43431_codec_exit);


MODULE_DESCRIPTION("ASoC four cs43131 codec driver");
MODULE_LICENSE("GPL v2");






