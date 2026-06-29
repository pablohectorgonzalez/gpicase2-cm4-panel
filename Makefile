## Makefile out-of-tree (Kbuild externo) para panel-auo-a030vvn01.ko
##
## Uso:
##   make            # compila contra el kernel en ejecucion
##   make install    # copia el .ko a /lib/modules/<ver>/extra y corre depmod
##   make clean
##
## Headers ya presentes en /lib/modules/$(uname -r)/build

obj-m += panel-auo-a030vvn01.o

KVER  ?= $(shell uname -r)
KDIR  ?= /lib/modules/$(KVER)/build
PWD   := $(shell pwd)

all:
	$(MAKE) -C $(KDIR) M=$(PWD) modules

clean:
	$(MAKE) -C $(KDIR) M=$(PWD) clean

install: all
	install -d /lib/modules/$(KVER)/extra
	install -m 0644 panel-auo-a030vvn01.ko /lib/modules/$(KVER)/extra/
	depmod -a $(KVER)

.PHONY: all clean install