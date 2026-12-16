#ifndef _cw2015_battery_H_
#define _cw2015_battery_H_
#include <linux/module.h>
#include <linux/moduleparam.h>
#include <linux/kernel.h>
#include <linux/device.h>
#include <linux/gpio.h>
#include <linux/fs.h>
#include <linux/errno.h>
#include <linux/slab.h>
#include <linux/types.h>
#include <linux/fcntl.h>
#include <linux/delay.h>
#include <linux/miscdevice.h>
#include <linux/vmalloc.h>
#include <linux/i2c.h>


#define I2C_ADDR_CW2015_ONE         0x62
#define	READ_CW2015				0xc5
#define	WRITE_CW2015			0xc4

#define REG_VERSION             0x0
#define REG_VCELL               0x2
#define REG_SOC                 0x4
#define REG_RRT_ALERT           0x6
#define REG_CONFIG              0x8
#define REG_MODE                0xA
#define REG_BATINFO             0x10

#define MODE_SLEEP_MASK         (0x3<<6)
#define MODE_SLEEP              (0x3<<6)
#define MODE_NORMAL             (0x0<<6)
#define MODE_QUICK_START        (0x3<<4)
#define MODE_RESTART            (0xf<<0)

#define CONFIG_UPDATE_FLG       (0x1<<1)

#define ATHD                    (0x0<<3)        //ATHD = 0%

#define SIZE_BATINFO        64
#define BATTERY_CAPACITY_ERROR  25
#define BATTERY_CHARGING_ZERO  (30 * 60)
#define BATTERY_UP_MAX_CHANGE   720             // the max time allow battery change quantity
#define BATTERY_DOWN_MIN_CHANGE 60             // the min time allow battery change quantity when run
#define BATTERY_DOWN_MIN_CHANGE_SLEEP 1800      // the min time allow battery change quantity when run 30min
//#define BAT_LOW_INTERRUPT    1
//#define CW2015_GET_RRT
static unsigned char cw_bat_config_info[SIZE_BATINFO] = {
0x18  ,0x0A  ,0x67  ,0x68  ,0x6B  ,0x6B  ,0x6A  ,
0x68  ,0x64  ,0x63  ,0x67  ,0x5C  ,0x5D  ,0x55  ,
0x49  ,0x41  ,0x3A  ,0x31  ,0x29  ,0x25  ,0x26  ,
0x35  ,0x43  ,0x4B  ,0x1E  ,0x4F  ,0x0B  ,0x85  ,
0x2C  ,0x4D  ,0x4A  ,0x57  ,0x69  ,0x6B  ,0x6A  ,
0x6D  ,0x3F  ,0x1B  ,0x60  ,0x42  ,0x0A  ,0x40  ,
0x1A  ,0x50  ,0x76  ,0x97  ,0xA8  ,0x11  ,0x2A  ,
0x82  ,0x95  ,0x97  ,0x80  ,0xCB  ,0xF8  ,0xCB  ,
0x2F  ,0x00  ,0x64  ,0xA5  ,0xB5  ,0xC1  ,0x46  ,
0xAE
};

//****************************struct*********************************/
struct cw_battery {
    struct workqueue_struct *battery_workqueue;
    struct delayed_work battery_delay_work;
	struct i2c_client *client;
	unsigned char usb_online;
	unsigned int capacity;
	unsigned int voltage;
	unsigned int time_to_empty;
};


static struct cw_battery* cw2015_battery = NULL;
static struct i2c_client *cw2015_client = NULL;


#endif


