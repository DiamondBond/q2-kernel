#include "../hyn_core.h"
#include "cst8xxT_fw.h"


#define CUSTOM_SENSOR_NUM  	(12)

#define BOOT_I2C_ADDR   (0x6A)
#define MAIN_I2C_ADDR   (0x15)
#define RW_REG_LEN   (2)

#define MODULE_ID_EN  (0)

#define CST8xxT_BIN_SIZE    (15*1024)
static struct hyn_ts_data *hyn_8xxTdata = NULL;

static int cst8xxT_updata_judge(u8 *p_fw, u16 len);
static u32 cst8xxT_read_checksum(void);
static int cst8xxT_updata_tpinfo(void);
static int cst8xxT_enter_boot(void);
static int cst8xxT_get_module_id(u8* module_id);
static int cst8xxT_set_workmode(enum work_mode mode,u8 enable);
static void cst8xxT_rst(void);


static const struct hyn_chip_series cst8xx_fw_list[] = {
    {0,0xFF,"cst8xx id0",(u8*)fw_bin}, //default bin
    {1,0x01,"cst8xx id0",(u8*)fw_bin},  
    {2,0x02,"cst8xx id1",(u8*)fw_bin},
    {3,0x02,"cst8xx id0",(u8*)fw_bin},
    {0xFF,0,"null",NULL}
};



static int cst8xxT_init(struct hyn_ts_data* ts_data)
{
    int ret = 0;
    struct tp_info *ic = &ts_data->hw_info;
    u8 buf[4];
    HYN_ENTER();
    hyn_8xxTdata = ts_data;
    ret = cst8xxT_enter_boot();
    if(ret == FALSE){
        HYN_ERROR("cst8xxT_enter_boot failed");
        return FALSE;
    }

    hyn_8xxTdata->fw_updata_addr = cst8xx_fw_list[0].fw_bin; //set default fw
    hyn_8xxTdata->fw_updata_len = CST8xxT_BIN_SIZE;
    hyn_8xxTdata->hw_info.ic_fw_checksum = cst8xxT_read_checksum();
    if(cst8xxT_get_module_id(&buf[0])==0){
        ic->fw_module_id = buf[0];
        #if MODULE_ID_EN
        {
            u8 i = 0;
            ret=-1;
            for(i = 0; ;i++){
                if(cst8xx_fw_list[i].fw_bin== NULL){
                    break;
                }
                if(cst8xx_fw_list[i].moudle_id == ic->fw_module_id){
                    hyn_8xxTdata->fw_updata_addr = cst8xx_fw_list[i].fw_bin;
                    ret = 0;
                    break;
                }
            }
            HYN_INFO("module id:0x%02x match fw%d %s\n",ic->fw_module_id,i,ret ? "faild":"success");
        }
        #endif
    }
    if(hyn_8xxTdata->need_updata_fw ==0){
        hyn_wr_reg(hyn_8xxTdata,0xA006EE,3,buf,0); //exit boot
        cst8xxT_rst();
        mdelay(50);
        hyn_set_i2c_addr(hyn_8xxTdata,MAIN_I2C_ADDR);
        ret = cst8xxT_updata_tpinfo();
        cst8xxT_set_workmode(NOMAL_MODE,1);
        hyn_8xxTdata->need_updata_fw = cst8xxT_updata_judge((u8*)hyn_8xxTdata->fw_updata_addr,CST8xxT_BIN_SIZE);
    }
    else{
        HYN_INFO("need updata FW !!!");
    }
    hyn_set_i2c_addr(hyn_8xxTdata,MAIN_I2C_ADDR);
    return TRUE;
}

static int cst8xxT_get_module_id(u8* module_id)
{
    int ret,retry=3;
    u8 buf[4];
    while(retry--){
        ret = hyn_wr_reg(hyn_8xxTdata, 0xCA30, RW_REG_LEN, buf, 2);
        if(ret==0  &&  buf[0]+0x55 == buf[1]){
            *module_id = buf[0];
            break;
        }
        ret = -1;
    }
    // hyn_wr_reg(hyn_8xxTdata, 0xA003, 2, 0, 0); //re enter  boot
    return ret;
}


static int  cst8xxT_enter_boot(void)
{
    uint8_t t;
    hyn_set_i2c_addr(hyn_8xxTdata,BOOT_I2C_ADDR);
    for (t = 5;; t += 2)
    {
        int ok = FALSE;
        uint8_t i2c_buf[4] = {0};

        if (t >= 15){
            return FALSE;
        }

        cst8xxT_rst();
        mdelay(t);

        ok = hyn_wr_reg(hyn_8xxTdata, 0xA001AB, 3, i2c_buf, 0);
        if(ok == FALSE){
            continue;
        }

        ok = hyn_wr_reg(hyn_8xxTdata, 0xA003,  2, i2c_buf, 1);
        if(ok == FALSE){
            continue;
        }

        if (i2c_buf[0] != 0xC1){
            continue;
        }
        break;
    }
    return TRUE;
}


static int write_code(u8 *bin_addr,uint8_t retry)
{
    uint16_t i,t;//,j;
    int ok = FALSE;
    u8 i2c_buf[512+2];
	
	bin_addr+=6;
	
    for ( i = 0;i < CST8xxT_BIN_SIZE; i += 512)
    {
        i2c_buf[0] = 0xA0;
        i2c_buf[1] = 0x14;
        i2c_buf[2] = i;
        i2c_buf[3] = i >> 8;
        ok = hyn_write_data(hyn_8xxTdata, i2c_buf,RW_REG_LEN, 4);
        if (ok == FALSE){
            break;
        }

        i2c_buf[0] = 0xA0;
        i2c_buf[1] = 0x18;
		if(0 == hyn_8xxTdata->fw_file_name[0]){
			memcpy(i2c_buf + 2, bin_addr + i, 512); 
		}
		else{
			ok = copy_for_updata(hyn_8xxTdata,i2c_buf + 2,i+6,512);
			if(ok)break;
		}
        ok = hyn_write_data(hyn_8xxTdata, i2c_buf,RW_REG_LEN, 514);
        if (ok == FALSE){
            break;
        }

        ok = hyn_wr_reg(hyn_8xxTdata, 0xA004EE, 3,i2c_buf,0);
        if (ok == FALSE){
            break;
        }

        mdelay(100 * retry);

        for (t = 0;; t ++)
        {
            if (t >= 50){
                return FALSE;
            }
            mdelay(5);

            ok = hyn_wr_reg(hyn_8xxTdata,0xA005,2,i2c_buf,1);
            if (ok == FALSE){
                continue;
            }
            if (i2c_buf[0] != 0x55){
                continue;
            }
            break;
        }
    }
    return ok;
}


static uint32_t cst8xxT_read_checksum(void)
{
    int ok = FALSE,t;
    uint8_t i2c_buf[4] = {0};
    uint32_t value = 0;
    int chip_checksum_ok = FALSE;
    // firmware checksum
    ok = hyn_wr_reg(hyn_8xxTdata, 0xA00300,  3, i2c_buf, 0);
    if (ok == FALSE){
        return value;
    }

    mdelay(100);

    for (t = 0;; t += 10)
    {
        if (t >= 1000){
            //return FALSE;
            break;
        }

        mdelay(10);

        ok = hyn_wr_reg(hyn_8xxTdata, 0xA000,  2, i2c_buf, 1);
        if (ok == FALSE){
            continue;
        }

        if (i2c_buf[0] == 1 || i2c_buf[0] == 2){
            chip_checksum_ok = i2c_buf[0] == 1  ? TRUE:FALSE;
            break;
        }
    }

    if(chip_checksum_ok == FALSE){
        hyn_8xxTdata->need_updata_fw = 1;
    }
    else{
        ok = hyn_wr_reg(hyn_8xxTdata, 0xA008,  2, i2c_buf, 2);
        if (ok == FALSE){
            //return FALSE;
            return value;
        }
        value = i2c_buf[0];
        value |= (uint16_t)(i2c_buf[1]) << 8;
    }

    return value;
}


static int cst8xxT_updata_fw(u8 *bin_addr, u32 len)
{ 
    int retry = 0;
    int ok_copy = TRUE;
    int ok = FALSE;
    u8 i2c_buf[4];
    u32 fw_checksum = 0;
    // len = len;
    HYN_ENTER();
    if(0 == hyn_8xxTdata->fw_file_name[0]){
        fw_checksum =U8TO16(bin_addr[5],bin_addr[4]);
    }
    else{
        ok = copy_for_updata(hyn_8xxTdata,i2c_buf,4,2);
        if(ok)  goto UPDATA_END;
        fw_checksum = U8TO16(i2c_buf[1],i2c_buf[0]);
    }
    hyn_irq_set(hyn_8xxTdata,DISABLE);

    for(retry = 1; retry<10; retry++){
        ok = cst8xxT_enter_boot();
        if (ok == FALSE){
            continue;
        }

        ok = write_code(bin_addr,retry);
        if (ok == FALSE){
            continue;
        }

        hyn_8xxTdata->hw_info.ic_fw_checksum = cst8xxT_read_checksum();
        if(fw_checksum != hyn_8xxTdata->hw_info.ic_fw_checksum){
            continue;
        }
            
        if(retry>=5){
            ok_copy = FALSE;
            break;
        }
        break;
    }
    UPDATA_END:
    hyn_wr_reg(hyn_8xxTdata,0xA006EE,3,i2c_buf,0); //exit boot
    mdelay(2);
    cst8xxT_rst();
    mdelay(50);

    hyn_set_i2c_addr(hyn_8xxTdata,MAIN_I2C_ADDR);   
    if(ok_copy == TRUE){
        cst8xxT_updata_tpinfo();
        HYN_INFO("updata_fw success");
    }
    else{
        HYN_ERROR("updata_fw failed");
    }

    hyn_irq_set(hyn_8xxTdata,ENABLE);

    return ok_copy;
}




static int cst8xxT_updata_tpinfo(void)
{
    u8 buf[8];
    struct tp_info *ic = &hyn_8xxTdata->hw_info;
    int ret = 0;

    ret = hyn_wr_reg(hyn_8xxTdata,0xA7,1,buf,4);
    if(ret == FALSE){
        HYN_ERROR("cst8xxT_updata_tpinfo failed");
        return FALSE;
    }

    ic->fw_sensor_txnum = CUSTOM_SENSOR_NUM/2;
    ic->fw_sensor_rxnum = 2;
    ic->fw_key_num = hyn_8xxTdata->plat_data.key_num;
    ic->fw_res_y = hyn_8xxTdata->plat_data.y_resolution;
    ic->fw_res_x = hyn_8xxTdata->plat_data.x_resolution;
    ic->fw_project_id = buf[1];
    ic->fw_chip_type = buf[0];
    ic->fw_ver = buf[2];

    HYN_INFO("IC_info fw_project_id:%04x ictype:%04x fw_ver:%x checksum:%#x",ic->fw_project_id,ic->fw_chip_type,ic->fw_ver,ic->ic_fw_checksum);
    return TRUE;
}

static int cst8xxT_updata_judge(u8 *p_fw, u16 len)
{
    u32 f_checksum,f_fw_ver,f_ictype,f_fw_project_id;
    u8 *p_data = p_fw ; 
    struct tp_info *ic = &hyn_8xxTdata->hw_info;

    f_checksum = U8TO16(p_data[5],p_data[4]);

    p_data = p_fw + 6 + CST8xxT_BIN_SIZE - 1 - 15 ; 

    f_ictype = p_data[0];
    f_fw_project_id = (p_data[1]<<24) + (p_data[2]<<16) + (p_data[3]<<8) + (p_data[4]<<0);
    f_fw_ver = p_data[5];

    HYN_INFO("Bin_info fw_project_id:%04x ictype:%04x fw_ver:%x checksum:%#x",f_fw_project_id,f_ictype,f_fw_ver,f_checksum);

    if(f_checksum != ic->ic_fw_checksum && f_fw_ver >= ic->fw_ver){
        return 1; //need updata
    }
    return 0;
}

//------------------------------------------------------------------------------//

static int cst8xxT_set_workmode(enum work_mode mode,u8 enable)
{
    int ret = 0;
    if(hyn_wr_reg(hyn_8xxTdata,0x00,1,NULL,0)){ //check_lp mode
        cst8xxT_rst();
        mdelay(80);
    }
    msleep(1); //trig task switch
    hyn_esdcheck_switch(hyn_8xxTdata,mode==NOMAL_MODE? enable : DISABLE);
    switch(mode){
        case NOMAL_MODE:
            hyn_wr_reg(hyn_8xxTdata,0xFF00,2,NULL,0);
            break;
        case GESTURE_MODE:
            ret = hyn_wr_reg(hyn_8xxTdata,0xE501,2,NULL,0);
            break;
        case LP_MODE:
            break;
        case DIFF_MODE:
        case RAWDATA_MODE:
            ret = hyn_wr_reg(hyn_8xxTdata,0xFEF8,2,NULL,0);
            break;
        case FAC_TEST_MODE:
            hyn_write_data(hyn_8xxTdata,(u8[]){0xc0,0x80,0x20,0x30,0x00},1,5);
            hyn_wr_reg(hyn_8xxTdata,0xFF01,2,NULL,0);
            msleep(50);
            break;
        case ENTER_BOOT_MODE:
            ret = cst8xxT_enter_boot();
            break;
        case DEEPSLEEP:
            ret = hyn_wr_reg(hyn_8xxTdata,0xE503,2,NULL,0);
            break;
        case CHARGE_EXIT:
        case CHARGE_ENTER:
            hyn_8xxTdata->charge_is_enable = mode&0x01;
            ret = hyn_wr_reg(hyn_8xxTdata,(mode&0x01)? 0xE601:0xE600,2,0,0); //charg mode
            mode = hyn_8xxTdata->work_mode; //not switch work mode
            HYN_INFO("set_charge:%d",hyn_8xxTdata->charge_is_enable);
            break;
        default :
            ret = -2;
            break;
    }
    if(ret != -2){
        hyn_8xxTdata->work_mode = mode;
    }
    return ret;
}

static void cst8xxT_rst(void)
{
    if(hyn_8xxTdata->work_mode==ENTER_BOOT_MODE){
        hyn_set_i2c_addr(hyn_8xxTdata,MAIN_I2C_ADDR);
    }
    gpio_set_value(hyn_8xxTdata->plat_data.reset_gpio,0);
    msleep(11);
    gpio_set_value(hyn_8xxTdata->plat_data.reset_gpio,1);
}

static int cst8xxT_supend(void)
{
    HYN_ENTER();
    cst8xxT_set_workmode(DEEPSLEEP,0);
    return 0;
}

static int cst8xxT_resum(void)
{
    cst8xxT_rst();
    msleep(50);
    cst8xxT_set_workmode(NOMAL_MODE,1);
    return 0;
}


static int cst8xxT_report(void)
{
    uint8_t i2c_buf[3] = {0};
	if(hyn_wr_reg(hyn_8xxTdata,0x21,1,i2c_buf,1)){
		if(hyn_wr_reg(hyn_8xxTdata,0x21,1,i2c_buf,1)){
			HYN_ERROR("read report data failed");
			return -1;
		}
	}
    return i2c_buf[0];	
}

static u32 cst8xxT_check_esd(void)
{
    return TRUE;
}

static int cst8xxT_prox_handle(u8 cmd)
{
    return TRUE;
}


static int cst8xxT_get_dbg_data(u8 *buf, u16 len)
{
    int ret = -1,read_len = len;
    switch (hyn_8xxTdata->work_mode){
        case DIFF_MODE:
            ret = hyn_wr_reg(hyn_8xxTdata, 0x41, 1,buf,read_len);
            break;
        case RAWDATA_MODE:
            ret = hyn_wr_reg(hyn_8xxTdata, 0x61, 1,buf,read_len); 
            break;
        default:
            HYN_ERROR("work_mode:%d",hyn_8xxTdata->work_mode);
            break;
    }
    return ret==0 ? read_len:-1;
}

static int cst8xxT_get_test_result(u8 *buf, u16 len)
{
    int ret = -1;
    u8 time_out = 200;
    if(len > CUSTOM_SENSOR_NUM*2){
        len = CUSTOM_SENSOR_NUM*2;
    }
    while(--time_out){
        msleep(10);
        ret = hyn_wr_reg(hyn_8xxTdata, 0xFF, 1,buf,1); 
        if(ret == 0 && buf[0]==0){
            break;
        }
        ret = FAC_GET_DATA_FAIL;
    }
    if(ret==0){
        ret = hyn_wr_reg(hyn_8xxTdata, 0x40, 1,buf,len); 
        if(ret==0){
            exchange_byte(buf,len);
        }
    }
    cst8xxT_resum();
    return ret;
}

const struct hyn_ts_fuc cst8xxT_fuc = {
    .tp_rest = cst8xxT_rst,
    .tp_report = cst8xxT_report,
    .tp_supend = cst8xxT_supend,
    .tp_resum = cst8xxT_resum,
    .tp_chip_init = cst8xxT_init,
    .tp_updata_fw = cst8xxT_updata_fw,
    .tp_set_workmode = cst8xxT_set_workmode,
    .tp_check_esd = cst8xxT_check_esd,
    .tp_prox_handle = cst8xxT_prox_handle,
    .tp_get_dbg_data = cst8xxT_get_dbg_data,
    .tp_get_test_result = cst8xxT_get_test_result
};


