ifneq ($(KERNELRELEASE),)
obj-m := magicbox_xpad.o
magicbox_xpad-y := xpad.o
else
KERNEL_SRC ?= $(KERNEL_PATH)
all:
	$(MAKE) -C $(KERNEL_SRC) M=$(CURDIR) modules
modules_install:
	$(MAKE) -C $(KERNEL_SRC) M=$(CURDIR) modules_install
clean:
	$(MAKE) -C $(KERNEL_SRC) M=$(CURDIR) clean
.PHONY: all modules_install clean
endif
