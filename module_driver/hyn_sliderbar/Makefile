include $(DRIVERS_DIR)/tools/common_module.mk

EXTRA_CFLAGS +=-Wno-error=date-time
MODULE_NAME:= hyn_slider

module-y += hyn_core.o hyn_lib/hyn_i2c.o hyn_lib/hyn_spi.o hyn_lib/hyn_ts_ext.o hyn_lib/hyn_fs_node.o
module-y += hyn_lib/hyn_tool.o
module-y += hyn_lib/hyn_gesture.o
module-y += hyn_lib/hyn_prox.o
module-y += hyn_chips/hyn_cst66xx.o
module-y += hyn_chips/hyn_cst3240.o 
module-y += hyn_chips/hyn_cst923xx.o
module-y += hyn_chips/hyn_cst3xx.o
module-y += hyn_chips/hyn_cst7xx.o
module-y += hyn_chips/hyn_cst8xxT.o
module-y += hyn_chips/hyn_cst226se.o
module-y += hyn_chips/hyn_cst36xxes.o
module-y += hyn_chips/hyn_cst840u.o
module-y += hyn_chips/hyn_cst76xx.o

KBUILD_EXTRA_SYMBOLS := $(DRIVERS_DIR)/drivers/utils/Module.symvers

obj-m = $(MODULE_NAME).o
$(MODULE_NAME)-y = $(module-y)
