obj-m += netlink_kernel.o

all: module netlink_user

module:
	make -C /lib/modules/$(shell uname -r)/build M=$(PWD) modules

netlink_user: netlink_user.c
	$(CC) $(CPPFLAGS) $(CFLAGS) -Wall -Wextra -Wpedantic -o $@ $<

clean:
	make -C /lib/modules/$(shell uname -r)/build M=$(PWD) clean
	rm netlink_user