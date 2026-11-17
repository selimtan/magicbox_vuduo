ifneq ($(KERNELRELEASE),)
obj-m := magicbox_present.o
else
KERNEL_SRC ?= $(if $(KERNEL_PATH),$(KERNEL_PATH),/lib/modules/$(shell uname -r)/build)
all:
	$(MAKE) -C $(KERNEL_SRC) M=$(CURDIR) modules
modules_install:
	$(MAKE) -C $(KERNEL_SRC) M=$(CURDIR) modules_install
clean:
	$(MAKE) -C $(KERNEL_SRC) M=$(CURDIR) clean
.PHONY: all modules_install clean
endif
