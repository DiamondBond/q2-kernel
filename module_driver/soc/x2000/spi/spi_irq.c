static void jzspi_hal_read_rx_fifo(int id, int bits_per_word, void *buf, int len)
{
    int i = 0;
    unsigned char *p8 = buf;
    unsigned short *p16 = buf;
    unsigned int *p32 = buf;
    unsigned int bytes_per_word = to_bytes(bits_per_word);

    switch (bytes_per_word)
    {
        case 1:
            for (i = 0; i < len; i++) {
                p8[i] = spi_hal_read_fifo(id) & 0xff;
            }
            break;

        case 2:
            for (i = 0; i < len; i++)
                p16[i] = spi_hal_read_fifo(id) & 0xffff;
            break;

        case 4:
            for (i = 0; i < len; i++)
                p32[i] = spi_hal_read_fifo(id);
            break;

        default:
            break;
    }
}

static void jzspi_hal_write_tx_fifo(int id, int bits_per_word, const void *buf, int len)
{
    int i = 0;
    unsigned char *p8 = (unsigned char *)buf;
    unsigned short *p16 = (unsigned short *)buf;
    unsigned int *p32 = (unsigned int *)buf;
    unsigned int bytes_per_word = to_bytes(bits_per_word);

    switch (bytes_per_word)
    {
        case 1:
            for (i = 0; i < len; i++) {
                spi_hal_write_fifo(id, p8[i]);
            }
            break;

        case 2:
            for (i = 0; i < len; i++)
                spi_hal_write_fifo(id, p16[i]);
            break;

        case 4:
            for (i = 0; i < len; i++)
                spi_hal_write_fifo(id, p32[i]);
            break;

        default:
            break;
    }
}

static void jzspi_hal_write_tx_fifo_only(int id, unsigned int len, unsigned int val)
{
    int i = 0;

    for (i = 0; i < len; i++)
        spi_hal_write_fifo(id, val);
}

volatile unsigned int val_xxxx;

static void jzspi_hal_read_rx_fifo_only(int id, int len)
{
    int i = 0;

    for (i = 0; i < len; i++)
        val_xxxx = spi_hal_read_fifo(id);
}

static void jzspi_write_fifo(struct jz_spi_drv *hw, int bits_per_word, int len, const void *buf, int tlen, int n)
{
    int id = hw->config.id;
    if(len < n) {
        n = len;
    }

    if (tlen > 0) {
        if (tlen > n) {
            jzspi_hal_write_tx_fifo(id,bits_per_word, buf, n);
        } else {
            jzspi_hal_write_tx_fifo(id,bits_per_word, buf, tlen);
            jzspi_hal_write_tx_fifo_only(id, n - tlen, 0x0);
        }

    } else {
        jzspi_hal_write_tx_fifo_only(id, n, 0x0);
    }
}

static void jzspi_read_fifo(struct jz_spi_drv *hw, int bits_per_word, void *buf, int rlen, int n)
{
    int id = hw->config.id;
    if (rlen > 0) {
        if (rlen < n) {
            jzspi_hal_read_rx_fifo(id, bits_per_word, buf, rlen);
            jzspi_hal_read_rx_fifo_only(id, n - rlen);
        } else {
            jzspi_hal_read_rx_fifo(id, bits_per_word, buf, n);
        }

    } else {
        jzspi_hal_read_rx_fifo_only(id, n);
    }
}

static irqreturn_t spi_intr_handler(int irq, void *dev)
{
    int len;
    int l = 0;
    struct jz_spi_drv * drv = (struct jz_spi_drv *)dev;
    int id = drv->config.id;
    int bytes_per_word = to_bytes(drv->config.bits_per_word);
    int n = drv->fifo_per_rw_size;

    spi_hal_clear_transmit_fifo_underrrun_flag(id);
    spi_hal_clear_receive_fifo_overrun_flag(id);

    if (spi_hal_get_receive_fifo_more_threshold_flag(id) && spi_hal_get_receive_interrupt_control_value(id)) {

        if (drv->len > 0) {
            len = spi_hal_get_receive_fifo_number(id);
            jzspi_read_fifo(drv, drv->config.bits_per_word, drv->rbuff, drv->rlen, len);
            drv->rlen -= len;
            drv->total_len -= len;
            drv->rbuff += (len * bytes_per_word);

            jzspi_write_fifo(drv, drv->config.bits_per_word, drv->len, drv->tbuff, drv->tlen, len);
            drv->tlen -= len;
            drv->tbuff += (len * bytes_per_word);
            drv->len -= len;

        } else {
            len = spi_hal_get_receive_fifo_number(id);
            jzspi_read_fifo(drv, drv->config.bits_per_word, drv->rbuff, drv->rlen, len);
            drv->rlen -= len;
            drv->total_len -= len;
            drv->rbuff += (len * bytes_per_word);

            /* 判断传输完成，设置状态，若传输完成则调用 回调函数 */
            if (drv->tlen <= 0 && drv->rlen <= 0) {
                spi_hal_disable_receive_interrupt(id);
                drv->working_flag = 0;
                wake_up(&drv->idle_wait);
            }
        }

        l = drv->len > drv->rlen ? drv->len : drv->rlen;

        /* 根据 len 大小设置 阈值 */
        if (l > MAX_FIFO_LEN) {
            spi_hal_set_receive_threshold(id, n);
        } else {
            spi_hal_set_receive_threshold(id, l);
        }
    }

    return IRQ_HANDLED;
}

static int spi_write_read_inr(struct jz_spi_drv * hw,
    void * tx_buf, int tlen, void * rx_buf, int rlen)
{
    int len;
    int timeout;
    struct spi_config_data *config = &hw->config;
    int id = config->id;
    int bytes_per_word = to_bytes(config->bits_per_word);
    int n = hw->fifo_per_rw_size;

    if (tx_buf == NULL)
        tlen = 0;
    if (rx_buf == NULL)
        rlen = 0;

    len = tlen > rlen ? tlen : rlen;
    if (!len)
        return 0;

    if (hw->working_flag) {
        printk(KERN_ERR "SPI%d busy.\n", id);
        return 0;
    }

    hw->tbuff  = tx_buf ? tx_buf : hw->tx_buffer;
    hw->rbuff  = rx_buf ? rx_buf : hw->rx_buffer;
    hw->tlen   = tlen;
    hw->rlen   = rlen;
    hw->len    = len;
    hw->total_len = len;
    hw->working_flag = 1;

    spi_hal_set_transmit_threshold(id, 0);
    if (len > MAX_FIFO_LEN) {
        spi_hal_set_receive_threshold(id, n);
    } else {
        spi_hal_set_receive_threshold(id, len);
    }

    /* 第一次 写FIFO 写满 */
    jzspi_write_fifo(hw, config->bits_per_word, len, hw->tbuff, hw->tlen, MAX_FIFO_LEN);
    hw->tlen -= MAX_FIFO_LEN;
    hw->tbuff += (MAX_FIFO_LEN * bytes_per_word);
    hw->len -= MAX_FIFO_LEN;

    spi_hal_enable_receive_interrupt(id);

    timeout = wait_event_timeout(hw->idle_wait, !hw->working_flag, HZ);
    if (timeout == 0) {
        printk(KERN_ERR "SPI: spi transfer timeout\n");
        return hw->len;
    }

    return len * bytes_per_word;
}
