#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/init.h>

MODULE_LICENSE("GPL");
MODULE_AUTHOR("Uvarov Artyom");
MODULE_DESCRIPTION("A very important description");
MODULE_VERSION("1.0");

static int __init hello_init(void)
{
    printk(KERN_INFO "Hello world! Я родился\n");
    return 0;
}

static void __exit hello_cleanup(void)
{
    printk(KERN_INFO "Cleaning! Вычищаем помоечку\n");
}

module_init(hello_init);
module_exit(hello_cleanup);