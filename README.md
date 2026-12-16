# Shanling Q2 kernel and drivers

Shanling shared [Q2 board drivers](module_driver/) and an Ingenic Linux SDK
with custom firmware developers. The drivers cover **22 of the 24 module
names** in Q2 firmware V1.39. The [stock comparison](stock/README.md) maps
each module to its source and records where the versions differ.

**Build status** — The Q2 runs Linux **5.10.21+ on X2000**. The kernel at
the root of this repository is **5.10.186** with an **X2600** configuration.
The supplied files alone cannot reproduce the stock kernel or a compatible
set of modules. Keep the stock kernel and modules together on the player.

## Where to start

| Path | Contents |
| --- | --- |
| [`module_driver/`](module_driver/) | Q2 board drivers from the ZIP, including the DAC, sound card, wheel, touchscreen, buttons, LCD, battery gauge and radios |
| [`module_driver/soc/x2000/`](module_driver/soc/x2000/) | X2000 peripheral drivers, including the audio controller, DMA, I²C, framebuffer and SD host |
| [`stock/`](stock/README.md) | Device tree from the player, V1.39 driver inventory and [audio interface](stock/audio.md) |
| [`module_drivers/`](module_drivers/) | Ingenic drivers and device trees that shipped inside the SDK |
| [`.config`](.config) and [`Makefile`](Makefile) | SDK configuration and kernel build entry point. The original [Linux README](README) is unchanged. |

## What a stock build still needs

* The X2000 5.10.21+ tree used for the player, including the AXP2101 power
  management driver, Shanling's sound ioctl definitions, production kernel
  configuration and board sources.
* The external module build files and headers. For example, the
  [codec Makefile](module_driver/q2_cs43131/Makefile) includes
  `$(DRIVERS_DIR)/tools/common_module.mk`. Drivers also include
  `utils/gpio.h`, `utils/i2c.h` and `drivers/rmem_manager/rmem_manager.h`.
* The separate `utils` and `rmem_manager` sources, the driver revisions used
  by the target firmware and the build settings for the kernel and modules.
  The matching kernel build supplies generated headers and symbol versions.

## Source archives

Thanks to Frankie and Shanling's software team for
[sharing the archives](https://drive.google.com/drive/folders/12TkY-ioxU5cKVMPtFnhsGt2U30m9pKTo)
on 16 December 2026. SHA-256 digests of the downloaded files follow.

```text
8bf8b016b30a070b4cf172dbf3455b86fec12a39f39f551c1471b66b4a73e386  module_driver.zip
52826ebbb351a44881e62141411456de95cffe7e67ff344591cc8fb876fc35ee  kernel_q2.tar
```

The [module import](https://github.com/DiamondBond/q2-kernel/commit/b595c1d8d27b235f3cb3d2e23f96f46f568080ac)
preserves 934 files byte for byte, including firmware headers, Makefiles and vendor
notes. It omits 33 temporary or generated files and two prebuilt camera ISP
libraries. The optional camera targets reference those libraries. V1.39
loads neither camera target.

All 80,018 files shared with the
[earlier SDK import](https://github.com/DiamondBond/q2-kernel/commit/6aaaee98aadd88fd071e8dd8c835a3ee6262e80a)
match byte for byte. The extra files in `kernel_q2.tar` are generated
configuration and build products. The SDK retains the upstream
`.gitignore` files. The original upstream base is tagged `v5.10.186`.
