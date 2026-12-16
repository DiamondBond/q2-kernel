#include <linux/module.h>
#include <linux/init.h>
#include <linux/kernel.h>
#include <linux/spinlock.h>
#include <linux/workqueue.h>
#include <linux/device.h>
#include <linux/platform_device.h>
#include <linux/clk.h>
#include <linux/irq.h>
#include <linux/interrupt.h>
#include <linux/wait.h>
#include <soc/gpio.h>
#include <linux/gpio.h>
#include <utils/gpio.h>

#include <linux/spi/spi.h>
#include <linux/spi/spi_bitbang.h>
#include <linux/dmaengine.h>
#include <linux/dma-mapping.h>
#include <linux/delay.h>
#include "spi_hal.h"
#include "spi.h"

#define IRQ_SSI0    (IRQ_INTC_BASE + 9)
#define IRQ_SSI1    (IRQ_INTC_BASE + 8)

#ifndef CONFIG_SPI_BITBANG
#error "CONFIG_SPI_BITBANG shoule be selected in kernel!\n"
#endif

#define DMA_REQ_TYPE_SSI0_TX 0x16
#define DMA_REQ_TYPE_SSI0_RX 0x17
#define DMA_REQ_TYPE_SSI1_TX 0x18
#define DMA_REQ_TYPE_SSI1_RX 0x19

static unsigned int spi_dma_type[] = {
    DMA_REQ_TYPE_SSI0_TX,
    /* DMA_REQ_TYPE_SSI0_RX, */
    DMA_REQ_TYPE_SSI1_TX,
    /* DMA_REQ_TYPE_SSI1_RX */
};

#define BUFFER_SIZE	PAGE_SIZE
#define MAX_FIFO_LEN 128

#define DMA_BURST   32

static DEFINE_MUTEX(spi_lock);

static struct clk *spi_div_clk;
static struct clk *spi_mux_clk;

static int spi_clk_rate;
static int cgu_clk_rate;
static int spi_is_enable_dma = 1;

struct jz_func_alter {
    int pin;
    int function;
    const char *name;
};

struct jz_spi_pin {
    struct jz_func_alter spi_pins[3];
};

struct jz_spi_drv {
    //spi_bitbang 结构体必须放在 第一个!
    struct spi_bitbang  bitbang;

    int id;
    int irq;
    int status;
    int is_enable;
    int is_finish;
    int spi_miso;
    int spi_mosi;
    int spi_clk;
    struct clk *clk;
    const char *irq_name;

    int alter_num;
    struct jz_spi_pin *alter_pin;

    int tlen;
    int rlen;
    int len;
    int total_len;
    void *tbuff;
    void *rbuff;
    int fifo_per_rw_size;

    struct spi_master *master;
    struct spi_config_data config;
    unsigned int working_flag;  //工作状态：    1：繁忙，0：空闲
    wait_queue_head_t idle_wait;

    spinlock_t spin_lock;
    struct dma_chan *txchan;
    struct dma_chan *rxchan;
    struct scatterlist  sg_rx;  // I/O scatter list
    struct scatterlist  sg_tx;  // I/O scatter list
    struct completion	done_txrx_dma;
    struct device   *dev;
    void *tx_buffer;// dma temp tbuff
    void *rx_buffer;// dma temp rbuff
};

struct jz_spi_drv *jzspi_handle[2];

static struct jz_spi_pin jz_spi0_pin[2] = {
    {
        {
            {GPIO_PB(31), GPIO_FUNC_1, "spi0_clk"},
            {GPIO_PB(29), GPIO_FUNC_1, "spi0_miso"},
            {GPIO_PB(30), GPIO_FUNC_1, "spi0_mosi"},
        },
    },

    {
        {
            {GPIO_PD(8), GPIO_FUNC_1, "spi0_clk"},
            {GPIO_PD(10), GPIO_FUNC_1, "spi0_miso"},
            {GPIO_PD(9), GPIO_FUNC_1, "spi0_mosi"},
        },
    },
};

static struct jz_spi_pin jz_spi1_pin[3] = {
    {
        {
            {GPIO_PC(12), GPIO_FUNC_2, "spi1_clk"},
            {GPIO_PC(10), GPIO_FUNC_2, "spi1_miso"},
            {GPIO_PC(11), GPIO_FUNC_2, "spi1_mosi"},
        },
    },

    {
        {
            {GPIO_PD(17), GPIO_FUNC_2, "spi1_clk"},
            {GPIO_PD(19), GPIO_FUNC_2, "spi1_miso"},
            {GPIO_PD(18), GPIO_FUNC_2, "spi1_mosi"},
        },
    },
    {
        {
            {GPIO_PE(16), GPIO_FUNC_1, "spi1_clk"},
            {GPIO_PE(18), GPIO_FUNC_1, "spi1_miso"},
            {GPIO_PE(17), GPIO_FUNC_1, "spi1_mosi"},
        },
    },
};

struct jz_spi_drv jzspi_dev[] = {
    {
        .id = 0,
        .irq = IRQ_SSI0,
        .irq_name = "SSI0",
        .alter_pin = jz_spi0_pin,
        .alter_num = ARRAY_SIZE(jz_spi0_pin),
    },
    {
        .id = 1,
        .irq = IRQ_SSI1,
        .irq_name = "SSI1",
        .alter_pin = jz_spi1_pin,
        .alter_num = ARRAY_SIZE(jz_spi1_pin),
    }
};

module_param_named(div_ssi_rate, spi_clk_rate, int, 0644);
module_param_named(spi0_is_enable, jzspi_dev[0].is_enable, int, 0644);
module_param_gpio_named(spi0_miso, jzspi_dev[0].spi_miso, 0644);
module_param_gpio_named(spi0_mosi, jzspi_dev[0].spi_mosi, 0644);
module_param_gpio_named(spi0_clk, jzspi_dev[0].spi_clk, 0644);

module_param_named(spi1_is_enable, jzspi_dev[1].is_enable, int, 0644);
module_param_gpio_named(spi1_miso, jzspi_dev[1].spi_miso, 0644);
module_param_gpio_named(spi1_mosi, jzspi_dev[1].spi_mosi, 0644);
module_param_gpio_named(spi1_clk, jzspi_dev[1].spi_clk, 0644);

static struct clk *clk_cgu;

static void m_release(struct device *dev)
{

}

struct platform_device jz_spi_device[] = {
    {
        .name = "jz-spi0",
        .id = 0,
        .dev = {
            .release = m_release,
        },
    },
    {
        .name = "jz-spi1",
        .id = 1,
        .dev = {
            .release = m_release,
        },
    },
};

static inline int to_bytes(int bits_per_word)
{
    if (bits_per_word <= 8)
        return 1;
    else if (bits_per_word <= 16)
        return 2;
    else
        return 4;
}

static inline int gpio_init(int gpio, enum gpio_function func, const char *name)
{
    int ret = 0;
    ret = gpio_request(gpio, name);
    if (ret < 0)
        return ret;

    gpio_set_func(gpio , func);


    return 0;
}

static int jzspi_get_cgv(int id, int clk_rate)
{
    int cgv;
    int real_set_rate;
    int set_rate = clk_rate;
    int prev_rate = clk_rate;

    if (cgu_clk_rate < clk_rate)
        printk(KERN_ERR "spi set speed invalid , try to set spi speed %d but max speed is %d \n" ,
        clk_rate, cgu_clk_rate / 2);

    cgv = cgu_clk_rate / 2 / clk_rate - 1;

    real_set_rate = cgu_clk_rate / 2 / (cgv + 1);
    if (real_set_rate != clk_rate)
        prev_rate = cgu_clk_rate / 2 / (cgv + 2);

    if ((clk_rate - prev_rate) < (real_set_rate - clk_rate))
        cgv = cgu_clk_rate / 2 / prev_rate - 1;

    if (cgv < 0)
        cgv = 0;
    if (cgv > 255)
        cgv = 255;

    real_set_rate = cgu_clk_rate / 2 / (cgv + 1);

    /* 实际输出频率与设置的频率超过10%的情况才会打印 */
    int diff = real_set_rate > set_rate ? real_set_rate - set_rate : -1 * (real_set_rate - set_rate);
    if (diff * 100 / set_rate > 10) {
        printk(KERN_DEBUG "SPI%d :user set frequency: %d, the real frequency: %d\n",
                id, set_rate, real_set_rate);
    }

    return cgv;
}

static void jzspi_hal_enable_transfer(struct spi_config_data *config)
{
    int id = config->id;
    int cgv;
    int bits_per_word = config->bits_per_word;

    spi_hal_disable(id);
    spi_hal_disable_transmit_interrupt(id);
    spi_hal_disable_transmit_error_interrupt(id);
    spi_hal_disable_receive_interrupt(id);
    spi_hal_disable_receive_error_interrupt(id);

    spi_hal_set_transfer_endian(id, config->tx_endian, config->rx_endian);
    spi_hal_set_loop_mode(id, 0);

    spi_hal_select_frame_valid_level(id, 0, 0);

    spi_hal_set_clk_pha(id, config->spi_pha);
    spi_hal_set_clk_pol(id, config->spi_pol);
    spi_hal_set_loop_mode(id, config->loop_mode);

    spi_hal_clear_transmit_fifo(id);
    spi_hal_clear_receive_fifo(id);

    spi_hal_set_transmit_fifo_empty_transfer_finish(id);

    spi_hal_set_data_unit_bits_len(id, bits_per_word);

    if (!config->clk_rate)
        config->clk_rate = 1 * 1000 * 1000;

    cgv = jzspi_get_cgv(id, config->clk_rate);

    spi_hal_set_clock_dividing_number(id, cgv);

    spi_hal_enable(id);
}

#include "spi_irq.c"

static void dma_rx_callback(void *data)
{
    struct jz_spi_drv *hw = data;

    dma_unmap_sg(hw->txchan->device->dev, &hw->sg_tx, 1, DMA_TO_DEVICE);
    dma_unmap_sg(hw->rxchan->device->dev, &hw->sg_rx, 1, DMA_FROM_DEVICE);
    complete(&hw->done_txrx_dma);
}

static int do_spi_write_read_dma(struct jz_spi_drv * hw,
    void * tx_buf, void * rx_buf, int len)
{
    struct dma_async_tx_descriptor *rxdesc;
    struct dma_async_tx_descriptor *txdesc;
    struct dma_chan *rxchan = hw->rxchan;
    struct dma_chan *txchan = hw->txchan;

    struct spi_config_data *config = &hw->config;
    int id = config->id;
    int ret = 0;

    sg_init_one(&hw->sg_tx, tx_buf, len);
    if (dma_map_sg(hw->txchan->device->dev,
            &hw->sg_tx, 1, DMA_TO_DEVICE) != 1) {
        printk(KERN_ERR "SPI%d dma_map_sg tx error.\n", id);
        BUG();
    }

    txdesc = txchan->device->device_prep_slave_sg(txchan,
            &hw->sg_tx, 1,
            DMA_TO_DEVICE, DMA_PREP_INTERRUPT | DMA_CTRL_ACK,NULL);
    if (!txdesc) {
        printk(KERN_ERR "SPI%d device_prep_slave_sg error.\n", id);
        BUG();
    }

    sg_init_one(&hw->sg_rx, rx_buf, len);
    if (dma_map_sg(hw->rxchan->device->dev,
            &hw->sg_rx, 1, DMA_FROM_DEVICE) != 1) {
        printk(KERN_ERR "SPI%d dma_map_sg rx error.\n", id);
        BUG();
    }

    rxdesc = rxchan->device->device_prep_slave_sg(rxchan,
            &hw->sg_rx, 1,
            DMA_FROM_DEVICE,
            DMA_PREP_INTERRUPT | DMA_CTRL_ACK,NULL);
    if (!rxdesc) {
        printk(KERN_ERR "SPI%d device_prep_slave_sg error.\n", id);
        BUG();
    }

    txdesc->callback = NULL;
    txdesc->callback_param = NULL;

    rxdesc->callback = dma_rx_callback;
    rxdesc->callback_param = hw;

    dmaengine_submit(txdesc);
    dmaengine_submit(rxdesc);
    dma_async_issue_pending(rxchan);
    dma_async_issue_pending(txchan);
    ret = wait_for_completion_interruptible_timeout(&hw->done_txrx_dma, 10 * HZ);
    if (ret <= 0) {
        printk(KERN_ERR "SPI: spi transfer timeout\n");
        goto dma_txrx_err;
    }

    return len;

dma_txrx_err:
    dma_unmap_sg(rxchan->device->dev, &hw->sg_rx, 1, DMA_FROM_DEVICE);
    dma_unmap_sg(txchan->device->dev, &hw->sg_tx, 1, DMA_TO_DEVICE);

    return 0;
}

static int spi_write_read_dma(struct jz_spi_drv * hw,
    void * tx_buf, int tlen, void * rx_buf, int rlen)
{
    struct dma_slave_config rx_config, tx_config;
    struct dma_chan *rxchan = hw->rxchan;
    struct dma_chan *txchan = hw->txchan;
    struct spi_config_data *config = &hw->config;
    unsigned int bytes_per_word = to_bytes(config->bits_per_word);

    int id = config->id;
    int txrx_len = 0;
    int total_len = 0;
    int ret = 0;

    if (tx_buf == NULL)
        tlen = 0;

    if (rx_buf == NULL)
        rlen = 0;

    int len = tlen > rlen ? tlen : rlen;
    if (!len)
        return 0;

    int maxburst = len % DMA_BURST ? 1 : DMA_BURST;
    total_len = len * bytes_per_word;

    if (bytes_per_word == 1) {
        tx_config.dst_addr_width = DMA_SLAVE_BUSWIDTH_1_BYTE;
        tx_config.src_addr_width = DMA_SLAVE_BUSWIDTH_1_BYTE;
        rx_config.src_addr_width = DMA_SLAVE_BUSWIDTH_1_BYTE;
        rx_config.dst_addr_width = DMA_SLAVE_BUSWIDTH_1_BYTE;
    } else if (bytes_per_word == 2) {
        tx_config.dst_addr_width = DMA_SLAVE_BUSWIDTH_2_BYTES;
        tx_config.src_addr_width = DMA_SLAVE_BUSWIDTH_2_BYTES;
        rx_config.src_addr_width = DMA_SLAVE_BUSWIDTH_2_BYTES;
        rx_config.dst_addr_width = DMA_SLAVE_BUSWIDTH_2_BYTES;
    } else {
        tx_config.dst_addr_width = DMA_SLAVE_BUSWIDTH_4_BYTES;
        tx_config.src_addr_width = DMA_SLAVE_BUSWIDTH_4_BYTES;
        rx_config.src_addr_width = DMA_SLAVE_BUSWIDTH_4_BYTES;
        rx_config.dst_addr_width = DMA_SLAVE_BUSWIDTH_4_BYTES;
    }

    tx_config.dst_maxburst = maxburst;
    tx_config.src_maxburst = maxburst;
    rx_config.src_maxburst = maxburst;
    rx_config.dst_maxburst = maxburst;


    tx_config.dst_addr = (dma_addr_t)spi_hal_get_dma_ssidr_addr(id);
    rx_config.src_addr = (dma_addr_t)spi_hal_get_dma_ssidr_addr(id);

    tx_config.direction = DMA_MEM_TO_DEV;
    rx_config.direction = DMA_DEV_TO_MEM;

    tx_config.slave_id = spi_dma_type[id];
    rx_config.slave_id = spi_dma_type[id] + 1;

    dmaengine_slave_config(txchan, &tx_config);
    dmaengine_slave_config(rxchan, &rx_config);

    hw->tbuff = hw->tx_buffer;
    hw->rbuff = hw->rx_buffer;

    spi_hal_set_receive_threshold(id, maxburst / bytes_per_word);
    spi_hal_set_transmit_threshold(id, MAX_FIFO_LEN - (maxburst / bytes_per_word));

    while (total_len) {
        if (total_len > BUFFER_SIZE)
            txrx_len = BUFFER_SIZE;
        else
            txrx_len = total_len;

        if (tlen != 0)
            memcpy(hw->tbuff, tx_buf, txrx_len);
        else
            memset(hw->tbuff, 0, txrx_len);

        ret = do_spi_write_read_dma(hw, hw->tbuff, hw->rbuff, txrx_len);
        if (ret != txrx_len)
            return len * bytes_per_word - total_len;
        total_len -= txrx_len;

        if (rlen != 0)
            memcpy(rx_buf, hw->rbuff, txrx_len);

        tx_buf = tx_buf + txrx_len;
        rx_buf = rx_buf + txrx_len;
    }

    return len * bytes_per_word;
}

static int jz_spi_setupxfer(struct spi_device *spi, struct spi_transfer *t)
{
    struct jz_spi_drv * hw = spi_master_get_devdata(spi->master);

    unsigned char bpw;
    unsigned int hz;

    //更新传输信息
    bpw = spi->bits_per_word;
    hz  = spi->max_speed_hz;

    if (t) {
        if (t->bits_per_word)
            bpw = t->bits_per_word;
        if (t->speed_hz)
            hz = t->speed_hz;
    }

    BUG_ON(bpw < 2 || bpw > 32);

    hw->config.bits_per_word = bpw;

    hw->config.clk_rate = hz;

    if (hz > 10*1000*1000)
        hw->fifo_per_rw_size = MAX_FIFO_LEN / 2;
    else
        hw->fifo_per_rw_size = MAX_FIFO_LEN * 3 / 4;

    if (spi->mode & SPI_LSB_FIRST) {
        hw->config.tx_endian = Spi_endian_lsb_first;
        hw->config.rx_endian = Spi_endian_lsb_first;
    } else {
        hw->config.tx_endian = Spi_endian_msb_first;
        hw->config.rx_endian = Spi_endian_msb_first;
    }

    hw->config.spi_pha = !!(spi->mode & SPI_CPHA);

    hw->config.spi_pol = !!(spi->mode & SPI_CPOL);

    hw->config.loop_mode = !!(spi->mode & SPI_LOOP);

    BUG_ON(spi->chip_select >= 8);

    hw->config.chipsel = spi->chip_select;

    return 0;
}

static int jz_spi_setup(struct spi_device *spi)
{
    int ret = 0;
    struct jz_spi_drv * hw = spi_master_get_devdata(spi->master);
    int cs_pin = (int)spi->controller_data;
    unsigned int idle_level = spi->mode & SPI_CS_HIGH ? 0 : 1;

    if (spi->controller_state == NULL) {
        if (cs_pin >= 0) {
            ret = gpio_request(cs_pin, "SPI_CS");
            if (ret) {
                printk(KERN_ERR "SPI: spi request cs_pin failed.\n");
                return ret;
            }
            gpio_direction_output(cs_pin, idle_level);
            spi->controller_state = spi->controller_data;
        }
    }

    mutex_lock(&hw->bitbang.lock);
    if (!hw->bitbang.busy) {
        hw->bitbang.chipselect(spi, BITBANG_CS_INACTIVE);
        /* need to ndelay for 0.5 clocktick ? */
    }
    mutex_unlock(&hw->bitbang.lock);

    return 0;
}

static void jz_spi_cleanup(struct spi_device *spi)
{
    int cs_pin = (int)spi->controller_data;

    if (cs_pin >= 0)
        gpio_free(cs_pin);

    spi->controller_state = NULL;
}

static int check_transfer_len(struct spi_transfer *t)
{
    int bytes_per_word = to_bytes(t->bits_per_word);

    if (t->len % bytes_per_word) {
        printk(KERN_ERR "len=%d must ALIGN %d\n", t->len, bytes_per_word);
        return -1;
    }

    return t->len / bytes_per_word;
}

static int jz_spi_txrx(struct spi_device * spi, struct spi_transfer *t)
{
    int len;
    int ret = 0;

    struct jz_spi_drv * hw = spi_master_get_devdata(spi->master);

    len = check_transfer_len(t);
    if(len < 0)
        return -1;

    if (spi_is_enable_dma)
        ret = spi_write_read_dma(hw, (void *)t->tx_buf, len, t->rx_buf, len);
    else
        ret = spi_write_read_inr(hw, (void *)t->tx_buf, len, t->rx_buf, len);

    return ret;
}

static void jz_spi_chipsel(struct spi_device *spi, int value)
{
    int id;
    unsigned int level = spi->mode & SPI_CS_HIGH ? 1 : 0;
    int cs_pin = (int)spi->controller_data;

    struct jz_spi_drv * hw = spi_master_get_devdata(spi->master);
    id = hw->config.id;

    if (value) {
        jzspi_hal_enable_transfer(&hw->config);
    } else {
        spi_hal_disable(id);
        level = !level;
    }

    if (cs_pin >= 0)
        gpio_set_value(cs_pin, level);
}

static void jz_spi_init_setting(int id)
{
    spi_hal_disable(id);
    spi_hal_set_auto_clear_transmit_fifo_empty_flag(id);
    spi_hal_clear_transmit_fifo(id);
    spi_hal_clear_receive_fifo(id);

    spi_hal_disable_transmit_interrupt(id);

    spi_hal_disable_receive_finish_control(id);
    spi_hal_set_receive_continue(id);
    spi_hal_receive_counter_unvalid(id);
    spi_hal_set_transmit_fifo_empty_mode(id, 0);

    /* 设置 TTRG RTRG */
    spi_hal_set_transmit_threshold(id, 0);
    spi_hal_set_receive_threshold(id, 0);

    spi_hal_set_start_delay_clk(id, 0);
    spi_hal_set_stop_delay_clk(id, 0);

    /* standard spi format */
    spi_hal_set_standard_transfer_format(id);

    /* disable interval mode */
    spi_hal_set_interval_time(id, 0);

    spi_hal_enable(id);
}

static int m_gpio_request(int gpio, struct jz_spi_drv *drv, int id)
{
    int i;
    int ret = 0;
    char buf[10];
    int num = drv->alter_num;
    struct jz_spi_pin *spi_pin_alter = drv->alter_pin;
    struct jz_func_alter *spi_pin;

    if (gpio < 0)
        return 0;

    for (i = 0; i < num; i++) {
        spi_pin = spi_pin_alter[i].spi_pins;
        if (gpio == spi_pin[id].pin) {
            ret = gpio_init(gpio, spi_pin[id].function, spi_pin[id].name);
            if (ret < 0) {
                printk(KERN_ERR "SPI failed to request %s: %s!\n", spi_pin[id].name, gpio_to_str(gpio, buf));
                return -EINVAL;
            }

            return 0;
        }
    }

    printk(KERN_ERR "SPI %s(%s) is invaild!\n", spi_pin[id].name, gpio_to_str(gpio, buf));
    return -EINVAL;
}

static int spi_gpio_request(struct jz_spi_drv *drv)
{
    int ret = 0;
    int id = drv->id;

    if (drv->spi_clk < 0) {
        printk(KERN_ERR "SPI%d spi_clk no be set.\n", id);
        return -EINVAL;
    }

    ret = m_gpio_request(drv->spi_clk, drv, 0);
    if (ret)
        return -EINVAL;

    ret = m_gpio_request(drv->spi_miso, drv, 1);
    if (ret)
        goto err_miso;

    ret = m_gpio_request(drv->spi_mosi, drv, 2);
    if (ret)
        goto err_mosi;


    return 0;

err_mosi:
    if (drv->spi_miso >= 0 )
        gpio_free(drv->spi_miso);
err_miso:
    gpio_free(drv->spi_clk);

    return -EINVAL;
}

static void spi_gpio_release(int id)
{
    if (jzspi_dev[id].spi_miso >= 0 )
        gpio_free(jzspi_dev[id].spi_miso);
    if (jzspi_dev[id].spi_mosi >= 0)
        gpio_free(jzspi_dev[id].spi_mosi);
    if (jzspi_dev[id].spi_clk >= 0)
        gpio_free(jzspi_dev[id].spi_clk);
}

static void spi_dma_init(struct jz_spi_drv *drv)
{
    dma_cap_mask_t mask;
    int id = drv->id;

    dma_cap_zero(mask);
    dma_cap_set(DMA_SLAVE, mask);

    drv->txchan = dma_request_channel(mask, NULL, drv);
    if(!drv->txchan) {
        printk(KERN_ERR "SPI%d request dma tx channel failed.\n", id);
        BUG();
    }

    drv->rxchan = dma_request_channel(mask, NULL, drv);
    if(!drv->rxchan) {
        printk(KERN_ERR "SPI%d request dma rx channel failed.\n", id);
        BUG();
    }

    drv->tx_buffer = kmalloc(BUFFER_SIZE, GFP_KERNEL);
    if (!drv->tx_buffer) {
        printk(KERN_ERR "SPI%d Failed to alloc dma temp tx_buffer.\n", id);
        BUG();
    }
    BUG_ON(drv->tx_buffer % DMA_BURST);

    drv->rx_buffer = kmalloc(BUFFER_SIZE, GFP_KERNEL);
    if (!drv->rx_buffer) {
        printk(KERN_ERR "SPI%d Failed to alloc dma temp rx_buffer.\n", id);
        BUG();
    }
    BUG_ON(drv->rx_buffer % DMA_BURST);

    memset(drv->tx_buffer, 0, BUFFER_SIZE);
    memset(drv->rx_buffer, 0, BUFFER_SIZE);

    init_completion(&drv->done_txrx_dma);
}

static void spi_dma_deinit(struct jz_spi_drv *drv)
{
    kfree(drv->tx_buffer);
    kfree(drv->rx_buffer);

    if(drv->rxchan)
        dma_release_channel(drv->rxchan);
    if(drv->txchan)
        dma_release_channel(drv->txchan);
}

static void spi_init(int id)
{
    int ret;
    struct jz_spi_drv *spi;
    struct jz_spi_drv *drv = &jzspi_dev[id];
    struct spi_master * master;
    char tmp_name[128];

    ret = spi_gpio_request(drv);
    if (ret < 0) {
        printk(KERN_ERR "spi%d gpio requeset failed\n", id);
        return;
    }

    ret = platform_device_register(&jz_spi_device[id]);
    BUG_ON(ret);

    master = spi_alloc_master(&jz_spi_device[id].dev, sizeof(struct jz_spi_drv));
    BUG_ON(master == NULL);

    spi = spi_master_get_devdata(master);
    spi->master = spi_master_get(master);

    init_waitqueue_head(&spi->idle_wait);

    sprintf(tmp_name, "gate_ssi%d", id);
    spi->clk = clk_get(NULL, tmp_name);
    BUG_ON(IS_ERR(spi->clk));

    clk_prepare_enable(spi->clk);

    jz_spi_init_setting(id);

    master->mode_bits = (SPI_CPOL | SPI_CPHA | SPI_CS_HIGH | SPI_LSB_FIRST | SPI_LOOP);
    master->bus_num = id;
    master->num_chipselect = 8;

    spi->bitbang.master = spi->master;
    spi->bitbang.setup_transfer = jz_spi_setupxfer;
    spi->bitbang.chipselect = jz_spi_chipsel;
    spi->bitbang.txrx_bufs = jz_spi_txrx;
    spi->bitbang.master->setup = jz_spi_setup;
    spi->master->cleanup = jz_spi_cleanup;

    spi->config.id = id;
    spi->irq = jzspi_dev[id].irq;

    ret = spi_bitbang_start(&spi->bitbang);
    BUG_ON(ret);

    spi->dev = &jz_spi_device[id].dev;

    if (spi_is_enable_dma) {
        spi_dma_init(spi);
    } else {
        ret = request_irq(jzspi_dev[id].irq, spi_intr_handler, 0, jzspi_dev[id].irq_name , spi);
        BUG_ON(ret);
    }

    jzspi_handle[id] = spi;

    drv->is_finish = 1;
}

static void spi_exit(int id)
{
    struct jz_spi_drv *spi = jzspi_handle[id];

    spi_dma_deinit(spi);
    spi_bitbang_stop(&spi->bitbang);
    spi_master_put(spi->master);
    free_irq(spi->irq, spi);
    clk_disable_unprepare(spi->clk);
    clk_put(spi->clk);
    spi_gpio_release(id);
    platform_device_unregister(&jz_spi_device[id]);
}

static int __init jz_spi_init(void)
{

    struct clk *sclka_clk;

    spi_mux_clk = clk_get(NULL, "mux_ssi");
    BUG_ON(IS_ERR(spi_mux_clk));

    sclka_clk = clk_get(NULL, "sclka");
    BUG_ON(IS_ERR(sclka_clk));

    clk_set_parent(spi_mux_clk, sclka_clk);
    clk_prepare_enable(spi_mux_clk);
    clk_put(sclka_clk);

    spi_div_clk = clk_get(NULL, "div_ssi");
    BUG_ON(IS_ERR(spi_div_clk));

    clk_set_rate(spi_div_clk, spi_clk_rate);
    cgu_clk_rate = clk_get_rate(spi_div_clk);

    clk_prepare_enable(clk_cgu);

    if (jzspi_dev[0].is_enable)
        spi_init(0);

    if (jzspi_dev[1].is_enable)
        spi_init(1);

    return 0;
}

static void __exit jz_spi_exit(void)
{
    if (jzspi_dev[0].is_finish)
        spi_exit(0);
    if (jzspi_dev[1].is_finish)
        spi_exit(1);

    clk_disable_unprepare(clk_cgu);
    clk_put(clk_cgu);
}

module_init(jz_spi_init);
module_exit(jz_spi_exit);

MODULE_DESCRIPTION("JZ x2000 SPI Controller Driver");
MODULE_LICENSE("GPL");
