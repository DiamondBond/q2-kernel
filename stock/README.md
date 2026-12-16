# Stock Q2 firmware

The Q2 uses an Ingenic X2000. Its built-in device tree describes the SoC
and AXP2101 power management chip. The board drivers for the screen,
wheel, keys and DAC get their wiring from the module loader in the root
filesystem.

## Device tree

[`q2-v9.1S.dts`](q2-v9.1S.dts) is the output of `dtc -I dtb -O dts` on
the V9.1S device tree. **V1.39 contains the same 30,446-byte blob**.
Both kernels are Linux 5.10.21+ SMP PREEMPT, built with Codescape GNU
Tools 2020.06-01 for MIPS MTI Linux, GCC 9.3.0.

| Firmware | Kernel build | gzip offset in `recovery-update/xImage` | DTB offset after decompression |
| --- | --- | --- | --- |
| V9.1S | #251, 10 Aug 2026 | `0x4260` | `0xb6cba0` |
| V1.39 | #333, 30 Nov 2026 | `0x4260` | `0xb81ca0` |

To recover the binary tree from V1.39, run this from the directory
containing the unpacked `update.tar` contents. For V9.1S change the
second offset to `0xb6cba0`.

```sh
python3 - <<'PY'
from hashlib import sha256
from pathlib import Path
import zlib

image = Path("recovery-update/xImage").read_bytes()
kernel = zlib.decompress(image[0x4260:], 31)
start = 0xb81ca0
dtb = kernel[start:start + 30446]
assert sha256(dtb).hexdigest() == "130bc3e42d371ff712beade04c8dcf7cd336def8b89d2da53d36b4c6c06aa8a6"
Path("q2.dtb").write_bytes(dtb)
PY
dtc -I dtb -O dts q2.dtb -o q2.dts
```

## V1.39 modules

`/module_driver/driver_default_init_script.sh` runs 24 shell scripts in
the order below. The table maps the files they load to Shanling's
[source archive](../README.md#source-archives). A matching name identifies
the driver family. Revisions differ even where the C filenames match.

| Stock file | Source under `module_driver/` | V1.39 detail |
| --- | --- | --- |
| `utils.ko` | Missing | Shared helpers used by other modules |
| `rmem_manager.ko` | Missing | Reserved memory used by the framebuffer |
| `soc_utils.ko` | [soc/x2000/utils](../module_driver/soc/x2000/utils/) | Separate from `utils.ko` |
| `soc_i2c.ko` | [soc/x2000/i2c](../module_driver/soc/x2000/i2c/) | Buses 0, 2, 3 and 5 enabled |
| `soc_gpio.ko` | [soc/x2000/gpio](../module_driver/soc/x2000/gpio/) | GPIO controller |
| `soc_pwm.ko` | [soc/x2000/pwm](../module_driver/soc/x2000/pwm/) | Pulse width modulation |
| `soc_rotator.ko` | [soc/x2000/rotator](../module_driver/soc/x2000/rotator/) | Rotation disabled in `soc_fb.sh` |
| `soc_mcu.ko` | [soc/x2000/mcu](../module_driver/soc/x2000/mcu/) | Microcontroller |
| `soc_fb_layer_mixer.ko` | [soc/x2000/fb_layer_mixer](../module_driver/soc/x2000/fb_layer_mixer/) | Mixer disabled in `soc_fb.sh` |
| `soc_fb.ko` | [soc/x2000/fb](../module_driver/soc/x2000/fb/) | Two frames on layer 0 |
| `lcd_h0209s.ko` | [lcd_h0209s_q2](../module_driver/lcd_h0209s_q2/) | 320 × 375, reset PA13 |
| `soc_audio_dma.ko` | [soc/x2000/audio_dma](../module_driver/soc/x2000/audio_dma/) | Audio DMA |
| `soc_aic.ko` | [soc/x2000/aic](../module_driver/soc/x2000/aic/) | I²S audio controller |
| `soc_msc.ko` | [soc/x2000/msc](../module_driver/soc/x2000/msc/) | MSC1 for SDIO, MSC2 for microSD |
| `soc_adc.ko` | [soc/x2000/adc](../module_driver/soc/x2000/adc/) | `adc_vref=1800` |
| `keyboard_gpio_add.ko` | [keyboard_gpio](../module_driver/keyboard_gpio/) | Button assignments come from `keyboard_gpio_add.sh` |
| `codec_cs43131.ko` | [q2_cs43131](../module_driver/q2_cs43131/) | [DAC controls](audio.md) on I²C 5 |
| `cw2015_driver.ko` | [cw2015](../module_driver/cw2015/) | Battery gauge on I²C 0 |
| `hyn_touch.ko` | [hyn_touch](../module_driver/hyn_touch/) | `gt9xx_touch.sh` selects I²C 3, reset PA14, IRQ PA15 |
| `hci_uart_h5_kernel_5_10_21.ko` | [hci_uart_h5_kernel_5_10_21](../module_driver/hci_uart_h5_kernel_5_10_21/) | Bluetooth H5 transport |
| `hyn_slider.ko` | [hyn_sliderbar](../module_driver/hyn_sliderbar/) | Wheel on I²C 2, reset PB20, IRQ PB21 |
| `rtl8733bs.ko` | [rtl8733BS_WiFi_linux_v5.10](../module_driver/rtl8733BS_WiFi_linux_v5.10/) | Internal name `8733bs`, Wi-Fi PD01 and Bluetooth PD20 |
| `soc_watchdog.ko` | [soc/x2000/watchdog](../module_driver/soc/x2000/watchdog/) | Stock module targets 5.10.21+ |
| `x2000_510_cs4308p_sound_card.ko` | [cs4308p](../module_driver/cs4308p/) | Links the audio controller to the CS43131 codec |

## Source and stock differences

* **Panel.** [The supplied panel table](../module_driver/lcd_h0209s_q2/lcd_h0209s_q2_data.c#L187-L201)
  sets `refresh = 45`. V1.39's `lcd_h0209s.ko` stores **60** at
  `lcdc_data + 4`, followed by 320 and 375. These are configured values.
  The module alone cannot tell us the measured refresh rate.
* **Audio.** The [volume tables](audio.md#volume-and-gain) match. V1.39
  has extra line-out and voltage control logic.
* **Wi-Fi.** The [supplied driver](../module_driver/rtl8733BS_WiFi_linux_v5.10/include/rtw_version.h)
  identifies itself as `v5.14.1.1-29-ga4429ac3f.20230614_COEX20211210-2706`.
  Stock reports `v5.15.17-113-g1924716b3.20250521_COEX20241204-390f`.
  Its ELF symbol table names eight C files absent from the supplied
  tree, including `rtw_chset.c` and `rtw_txpwr.c`.
* **Prebuilt modules.** The ZIP's `keyboard_gpio_add.ko` matches stock byte
  for byte. Its `soc_watchdog.ko` has version magic for 4.4.94+ MIPS32_R2.
  V1.39 uses 5.10.21+ MIPS32_R5. Both prebuilts were left out of the import.

To check a local copy of V1.39, run these commands from the unpacked
update directory. The first two rows of the panel data contain the
refresh, dimensions and some margins in little-endian order.

```sh
unsquashfs -d q2-root recovery-update/rootfs.squashfs module_driver
cd q2-root/module_driver
cat driver_default_init_script.sh
readelf -p .modinfo rtl8733bs.ko
readelf -sW lcd_h0209s.ko | grep lcdc_data
readelf -x .data lcd_h0209s.ko | head
```

## Reading the drivers

**Wheel and touchscreen.** The [wheel](../module_driver/hyn_sliderbar/hyn_core.c#L291-L314)
uses the [CST8xxT reader](../module_driver/hyn_sliderbar/hyn_chips/hyn_cst8xxT.c#L440-L450).
It reads one byte from register `0x21`, retries once on failure and drops
a failed report. Zero releases contact with `ABS_PRESSURE=0`. A nonzero
byte gives `ABS_X` with `ABS_Y=0` and `ABS_PRESSURE=1`. A release carries
no new X coordinate. The [touchscreen](../module_driver/hyn_touch/hyn_core.c)
uses separate multitouch events. V1.39 and the ZIP agree on the Hynitron
version strings for both drivers.

**Display.** V1.39 sets `pan_display_sync=1`. In
[`lcdc_pan_display`](../module_driver/soc/x2000/fb/jzfb.c#L977-L1003)
the wait for display completion has a 300 ms timeout. The interrupt
handler wakes the waiters. [`FBIO_WAITFORVSYNC`](../module_driver/soc/x2000/fb/jzfb.c#L1194-L1195)
returns zero immediately. Measure the pan call when investigating frame timing.

**Battery and storage.** The [CW2015 worker](../module_driver/cw2015/cw2015_battery.c#L385-L407)
refreshes cached voltage and capacity and queues another read after ten
seconds. The [voltage calculation](../module_driver/cw2015/cw2015_battery.c#L307-L339)
takes the median of three samples. For microSD the stock loader sets
`msc2_cd_method=broken-cd`, which [enables polling](../module_driver/soc/x2000/msc/msc.c#L756-L770).
