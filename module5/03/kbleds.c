#include <linux/module.h>
#include <linux/init.h>
#include <linux/tty.h>
#include <linux/kd.h>
#include <linux/console.h>
#include <linux/console_struct.h>
#include <linux/vt_kern.h>
#include <linux/workqueue.h>
#include <linux/jiffies.h>
#include <linux/kobject.h>
#include <linux/sysfs.h>
#include <linux/kstrtox.h>

MODULE_LICENSE("GPL");
MODULE_AUTHOR("Uvarov Artyom");
MODULE_DESCRIPTION("A very important description");
MODULE_VERSION("1.0");

#define BLINK_DELAY_MS 500
#define MAX_MASK (LED_SCR | LED_NUM | LED_CAP)
#define RESTORE_LEDS 0xff

static struct tty_struct *keyboard_tty;
static struct kobject *kbleds_kobject;
static struct delayed_work blink_work;

static unsigned int mask;
static bool leds_on;

static void set_keyboard_leds(unsigned int value)
{
    int ret;

    ret = keyboard_tty->ops->ioctl(keyboard_tty, KDSETLED, value);

    if (ret)
        pr_warn_ratelimited("KDSETLED failed: %d\n", ret);
}

static void blink_worker(struct work_struct *work)
{
    unsigned int value = READ_ONCE(mask);

    leds_on = value != 0 && !leds_on;

    set_keyboard_leds(leds_on ? value : 0);

    schedule_delayed_work(to_delayed_work(work), msecs_to_jiffies(BLINK_DELAY_MS));
}

static ssize_t mask_show(struct kobject *kobj, struct kobj_attribute *attr, char *buf)
{
    return sysfs_emit(buf, "%u\n", READ_ONCE(mask));
}

static ssize_t mask_store(struct kobject *kobj, struct kobj_attribute *attr, const char *buf, size_t count)
{
    unsigned int value;
    int ret;

    ret = kstrtouint(buf, 10, &value);
    
    if (ret)
        return ret;

    if (value > MAX_MASK)
        return -EINVAL;

    WRITE_ONCE(mask, value);

    return count;
}

static struct kobj_attribute mask_attribute = __ATTR_RW(mask);

static int __init kbleds_init(void)
{
    int ret;

    console_lock();

    if (vc_cons[fg_console].d)
        keyboard_tty = tty_kref_get(vc_cons[fg_console].d->port.tty);

    console_unlock();

    if (!keyboard_tty) 
    {
        pr_err("Active console TTY not found\n");
        return -ENODEV;
    }

    if (!keyboard_tty->ops->ioctl) 
    {
        ret = -EOPNOTSUPP;
        goto err_tty;
    }

    kbleds_kobject = kobject_create_and_add("kbleds", kernel_kobj);
    
    if (!kbleds_kobject) 
    {
        ret = -ENOMEM;
        goto err_tty;
    }

    ret = sysfs_create_file(kbleds_kobject, &mask_attribute.attr);
    
    if (ret)
        goto err_kobject;

    INIT_DELAYED_WORK(&blink_work, blink_worker);
    schedule_delayed_work(&blink_work, 0);

    pr_info("Модуль загружен)\n");

    return 0;

err_kobject:
    kobject_put(kbleds_kobject);
err_tty:
    tty_kref_put(keyboard_tty);

    return ret;
}

static void __exit kbleds_exit(void)
{
    sysfs_remove_file(kbleds_kobject, &mask_attribute.attr);

    cancel_delayed_work_sync(&blink_work);
    set_keyboard_leds(RESTORE_LEDS);

    kobject_put(kbleds_kobject);
    tty_kref_put(keyboard_tty);

    pr_info("Модуль выгружен(\n");
}

module_init(kbleds_init);
module_exit(kbleds_exit);