KDIR := /lib/modules/$(shell uname -r)/build
PWD := $(shell pwd)
obj-m := f310_driver.o

default:
	$(MAKE) -C $(KDIR) M=$(PWD) modules
