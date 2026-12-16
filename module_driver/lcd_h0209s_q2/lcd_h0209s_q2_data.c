#include <linux/delay.h>
#include <linux/gpio.h>
#include <linux/module.h>
#include <linux/device.h>
#include <linux/regulator/consumer.h>
#include <utils/gpio.h>
#include <utils/i2c.h>

#include "soc/x2000/fb/lcdc_data.h"
#include "soc/x2000/mipi_dsi/jz_mipi_dsi.h"

static struct regulator* lcd3v_power_vdd = NULL;
static struct regulator* lcd2v8_power_vdd = NULL;



int gpio_lcd_power_en = -1; // GPIO_PB(8)
int gpio_lcd_rst = -1; // GPIO_PB(21)
int gpio_lcd_backlight_pwm = -1; // GPIO_PC(5)
int gpio_lcd_backlight_en = -1; // GPIO_PC(8)

module_param_gpio(gpio_lcd_power_en, 0644);
module_param_gpio(gpio_lcd_rst, 0644);
module_param_gpio(gpio_lcd_backlight_pwm, 0644);
module_param_gpio(gpio_lcd_backlight_en, 0644);
//****************************************
struct dsi_cmd_packet h0209s_cmd_list[]={
	{0x39, 0x02, 0x00, (uint8_t[]){0xDE,0x00}},
	{0x39, 0x03, 0x00, (uint8_t[]){0xDF,0x98,0x55}},
	{0x39, 0x02, 0x00, (uint8_t[]){0xB2,0x2C}},
	{0x39, 0x05, 0x00, (uint8_t[]){0xB7,0x01,0x3D,0x01,0x65}},
	{0x39, 0x07, 0x00, (uint8_t[]){0xBB,0x23,0x64,0xE3,0x34,0x3E,0xF3}},
	{0x39, 0x05, 0x00, (uint8_t[]){0xBC,0x00,0x1A,0xF3,0xC0}},
	{0x39, 0x03, 0x00, (uint8_t[]){0xC0,0x22,0xC1}},
	{0x39, 0x0C, 0x00, (uint8_t[]){0xC3,0x00,0x01,0xCA,0x0B,0x08,0x48,0x06,0x04,0x62,0x30,0x30}},
	{0x39, 0x0C, 0x00, (uint8_t[]){0xC4,0x40,0x00,0xA8,0x77,0x41,0x04,0x07,0x16,0x41,0x04,0x07}},
	{0x39, 0x21, 0x00, (uint8_t[]){0xC8,0x3F,0x2B,0x20,0x1A,0x1B,0x1D,0x19,0x1A,0x1A,0x1A,0x17,0x0C,0x09,0x05,0x02,0x02,0x3F,0x2B,0x20,0x1A,0x1B,0x1D,0x19,0x1A,0x1A,0x1A,0x17,0x0C,0x09,0x05,0x02,0x02}},
	{0x39, 0x03, 0x00, (uint8_t[]){0xD3,0x28,0x13}},
	{0x39, 0x07, 0x00, (uint8_t[]){0xD9,0x00,0x00,0xFF,0x00,0xF0,0x00}},
	{0x39, 0x02, 0x00, (uint8_t[]){0xDE,0x01}},
	{0x39, 0x09, 0x00, (uint8_t[]){0xB7,0x17,0xA7,0x64,0x3B,0x06,0x36,0x18,0x18}},
	{0x39, 0x02, 0x00, (uint8_t[]){0xBE,0x00}},
	{0x39, 0x05, 0x00, (uint8_t[]){0xC1,0x04,0x40,0x90,0x08}},
	{0x39, 0x05, 0x00, (uint8_t[]){0xC2,0x00,0x16,0xDA,0xE7}},
	{0x39, 0x03, 0x00, (uint8_t[]){0xC4,0x72,0x12}},
	{0x39, 0x07, 0x00, (uint8_t[]){0xC7,0x00,0x00,0x0C,0x39,0x08,0x39}},
	{0x39, 0x07, 0x00, (uint8_t[]){0xC8,0x00,0x00,0x0B,0x39,0x08,0x39}},
	{0x39, 0x06, 0x00, (uint8_t[]){0xC9,0x00,0x0A,0x08,0x06,0x04}},
	{0x39, 0x06, 0x00, (uint8_t[]){0xCA,0x1E,0x1F,0x10,0x17,0x18}},
	{0x39, 0x06, 0x00, (uint8_t[]){0xCB,0x01,0x0B,0x09,0x07,0x05}},
	{0x39, 0x06, 0x00, (uint8_t[]){0xCC,0x1E,0x1F,0x11,0x17,0x18}},
	{0x39, 0x06, 0x00, (uint8_t[]){0xCD,0x31,0x2B,0x25,0x27,0x29}},
	{0x39, 0x06, 0x00, (uint8_t[]){0xCE,0x3F,0x3E,0x21,0x37,0x38}},
	{0x39, 0x06, 0x00, (uint8_t[]){0xCF,0x30,0x2A,0x24,0x26,0x28}},
	{0x39, 0x06, 0x00, (uint8_t[]){0xD0,0x3F,0x3E,0x20,0x37,0x38}},
	{0x39, 0x06, 0x00, (uint8_t[]){0xD1,0x0C,0x30,0xA5,0xFF,0x30}},
	{0x39, 0x07, 0x00, (uint8_t[]){0xD3,0x3B,0x0E,0x00,0x00,0x00,0x00}},
	{0x39, 0x07, 0x00, (uint8_t[]){0xD4,0x67,0x00,0x00,0x01,0x00,0x01}},
	{0x39, 0x08, 0x00, (uint8_t[]){0xD5,0x10,0x10,0x07,0x07,0x0F,0x94,0x26}},
	{0x39, 0x04, 0x00, (uint8_t[]){0xD6,0x00,0x00,0x40}},
	{0x39, 0x04, 0x00, (uint8_t[]){0xD7,0x01,0x84,0x20}},
	{0x39, 0x02, 0x00, (uint8_t[]){0xDE,0x02}},
	{0x39, 0x02, 0x00, (uint8_t[]){0xB6,0x1C}},
	{0x39, 0x02, 0x00, (uint8_t[]){0xDE,0x00}},
	{0x39, 0x02, 0x00, (uint8_t[]){0x4D,0x00}},
	{0x39, 0x02, 0x00, (uint8_t[]){0x4E,0x00}},
	{0x39, 0x02, 0x00, (uint8_t[]){0x4F,0x00}},
	{0x39, 0x02, 0x00, (uint8_t[]){0x4C,0x01}},
};

struct dsi_cmd_packet h0209s_cmd_list2[]={
	{0x39, 0x02, 0x00, (uint8_t[]){0x4C,0x00}},
	{0x39, 0x05, 0x00, (uint8_t[]){0x2A,0x00,0x00,0x01,0x3F}},
	{0x39, 0x05, 0x00, (uint8_t[]){0x2B,0x00,0x00,0x01,0x76}},
	{0x05, 0x35,0x00},
	{0x39, 0x02, 0x00, (uint8_t[]){0x36,0x00}},
	{0x39, 0x02, 0x00, (uint8_t[]){0x3A,0x55}},
};

static inline int m_gpio_request(int gpio, const char *name)
{
    if (gpio < 0)
        return 0;

    int ret = gpio_request(gpio, name);
    if (ret) {
        char buf[20];
        printk(KERN_ERR "ma0060: failed to request %s: %s\n", name, gpio_to_str(gpio, buf));
        return ret;
    }

    return 0;
}

static inline void m_gpio_free(int gpio)
{
    if (gpio >= 0)
        gpio_free(gpio);
}


static inline void m_gpio_direction_output(int gpio, int value)
{
    if (gpio >= 0) {
        gpio_direction_output(gpio, value);
    }
}
static void h0209s_init(void)
{
	int j;
	struct dsi_cmd_packet lcd_frist_cmd  = {0x05, 0x01, 0x00};
    struct dsi_cmd_packet lcd_sleep_out  = {0x05, 0x11, 0x00};
    struct dsi_cmd_packet lcd_display_on = {0x05, 0x29, 0x00};
	
	printk("=======fun[%s]======\n",__FUNCTION__);

	dsi_write_cmd(&lcd_frist_cmd);
	msleep(5);
	for (j = 0; j < ARRAY_SIZE(h0209s_cmd_list); j++)
	{
		dsi_write_cmd(&h0209s_cmd_list[j]);
	}
	msleep(5);
	for (j = 0; j < ARRAY_SIZE(h0209s_cmd_list2); j++)
	{
		dsi_write_cmd(&h0209s_cmd_list2[j]);
	}
    dsi_write_cmd(&lcd_sleep_out);
	msleep(80);
	dsi_write_cmd(&lcd_display_on);

}

static int h0209s_power_on(struct lcdc *lcdc)
{
	printk("=======fun[%s]======\n",__FUNCTION__);
	if(lcd2v8_power_vdd != NULL)
	{
		regulator_enable(lcd2v8_power_vdd);
		msleep(15);
	}
	if(lcd3v_power_vdd != NULL)
	{
		regulator_enable(lcd3v_power_vdd);
	}

    m_gpio_direction_output(gpio_lcd_power_en, 1);
    m_gpio_direction_output(gpio_lcd_backlight_pwm, 1);
    m_gpio_direction_output(gpio_lcd_backlight_en, 1);
 	m_gpio_direction_output(gpio_lcd_rst,1);
    msleep(10);
    m_gpio_direction_output(gpio_lcd_rst, 0);
    msleep(10);
    m_gpio_direction_output(gpio_lcd_rst,1);
    msleep(10);	
    return 0;
}

static int h0209s_power_off(struct lcdc *lcdc)
{
	printk("=======fun[%s]======\n",__FUNCTION__);

	struct dsi_cmd_packet lcd_display_off = {0x05, 0x28, 0x00};
	struct dsi_cmd_packet lcd_sleep_in	  = {0x05, 0x10, 0x00};
	dsi_write_cmd(&lcd_display_off);
	msleep(10);
	dsi_write_cmd(&lcd_sleep_in);
	msleep(20);
	m_gpio_direction_output(gpio_lcd_rst, 0);
	msleep(10);
	
    m_gpio_direction_output(gpio_lcd_power_en, 0);
    m_gpio_direction_output(gpio_lcd_backlight_pwm, 0);
    m_gpio_direction_output(gpio_lcd_backlight_en, 0);
	if(lcd3v_power_vdd != NULL)
	{
		if(regulator_is_enabled(lcd3v_power_vdd))       regulator_disable(lcd3v_power_vdd);
	}
	if(lcd2v8_power_vdd != NULL)
	{
		if(regulator_is_enabled(lcd2v8_power_vdd))       regulator_disable(lcd2v8_power_vdd);
	}
    return 0;
}


static struct lcdc_data lcdc_data = {
    .name = "h0209s_q2",
    .refresh = 45,
	.xres = 320,
    .yres = 375,
    .pixclock = 0, // 自动计算
    .fb_fmt = fb_fmt_ARGB8888,
    .lcd_mode = TFT_MIPI,
     .out_format = OUT_FORMAT_RGB888, 
	.left_margin = 24,
	.right_margin = 20,
	.upper_margin = 12,
	.lower_margin = 16,
	.hsync_len = 20,
	.vsync_len = 2,
    .mipi = {
        .num_of_lanes = 1,
        .virtual_channel = 0,
        .color_coding = COLOR_CODE_24BIT,
        .data_en_polarity = AT_RISING_EDGE,
        .byte_clock = 0,
        .max_hs_to_lp_cycles = 100,
        .max_lp_to_hs_cycles = 40,
        .max_bta_cycles = 4095,
        .color_mode_polarity = AT_RISING_EDGE,
        .shut_down_polarity = AT_RISING_EDGE,
        .video_mode = VIDEO_BURST_WITH_SYNC_PULSES,
        
	   	.slcd_te_pin_mode = TE_NOT_EANBLE,		
		.hsync_active_level = AT_HIGH_LEVEL,
       	.vsync_active_level = AT_HIGH_LEVEL,
    },
    .power_on = h0209s_power_on,
    .power_off = h0209s_power_off,
    .lcd_init = h0209s_init,
};

static int lcd_h0209s_init(void)
{
    int ret;
	printk("=======fun[%s]======\n",__FUNCTION__);

	if(lcd3v_power_vdd == NULL)
	{
		lcd3v_power_vdd = regulator_get(NULL,"axp2101-aldo4");
		if(lcd3v_power_vdd != NULL)
		{
			regulator_set_voltage(lcd3v_power_vdd,3300000,3300000);
		}
		else
		{
			printk("====lcd3v_power_vdd=====null==\n");
		}
	}	
	if(lcd2v8_power_vdd == NULL)
	{
		lcd2v8_power_vdd = regulator_get(NULL,"axp2101-aldo2");
		if(lcd2v8_power_vdd != NULL)
		{
			regulator_set_voltage(lcd2v8_power_vdd,2800000,2800000);
		}
		else 
		{
			printk("====lcd2v8_power_vdd=====null==\n");
		}
	}		
    ret = m_gpio_request(gpio_lcd_power_en, "gpio_lcd_power_en");
    if(ret)
        return -1;

    ret = m_gpio_request(gpio_lcd_rst, "gpio_lcd_rst");
    if (ret)
        goto rst_err;

    ret = m_gpio_request(gpio_lcd_backlight_pwm, "gpio_lcd_backlight_pwm");
    if (ret)
        goto pwm_err;

    ret = m_gpio_request(gpio_lcd_backlight_en, "gpio_lcd_backlight_en");
    if(ret)
        goto backlight_err;
	
    ret = jzfb_register_lcd(&lcdc_data);
    if (ret < 0) {
        goto register_err;
    }
	
    return 0;


register_err:
    gpio_free(gpio_lcd_backlight_en);
backlight_err:
    gpio_free(gpio_lcd_backlight_pwm);
pwm_err:
    gpio_free(gpio_lcd_rst);
rst_err:
    gpio_free(gpio_lcd_power_en);
    return -1;
}


static void lcd_h0209s_exit(void)
{
    jzfb_unregister_lcd(&lcdc_data);

    m_gpio_free(gpio_lcd_backlight_en);
    m_gpio_free(gpio_lcd_backlight_pwm);
    m_gpio_free(gpio_lcd_rst);
    m_gpio_free(gpio_lcd_power_en);
}


module_init(lcd_h0209s_init);
module_exit(lcd_h0209s_exit);

MODULE_DESCRIPTION("chenyou Soc lcd_h0209s driver");
MODULE_LICENSE("GPL");
