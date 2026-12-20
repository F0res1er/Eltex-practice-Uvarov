#include <linux/atomic.h>
#include <linux/device.h>
#include <linux/err.h>
#include <linux/errno.h>
#include <linux/fs.h>
#include <linux/init.h>
#include <linux/kdev_t.h>
#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/printk.h>
#include <linux/sprintf.h>
#include <linux/string.h>
#include <linux/uaccess.h>

MODULE_LICENSE("GPL");
MODULE_AUTHOR("Uvarov Artyom");
MODULE_DESCRIPTION("A very important description");
MODULE_VERSION("1.0");

static int device_open(struct inode *, struct file *);
static int device_release(struct inode *, struct file *);
static ssize_t device_read(struct file *, char __user *, size_t, loff_t *);
static ssize_t device_write(struct file *, const char __user *, size_t, loff_t *);

#define DEVICE_NAME "ALLMIGHTY_MEGA_ELTEX_chardev"
#define BUF_LEN 80

static int major;
static struct class *cls;

enum {
	CDEV_NOT_USED = 0,
	CDEV_EXCLUSIVE_OPEN = 1,
};

static atomic_t already_open = ATOMIC_INIT(CDEV_NOT_USED);

static char msg[BUF_LEN];
static size_t msg_len;
static bool user_message;

static DEFINE_MUTEX(msg_lock);

static const struct file_operations chardev_fops = {
	.owner = THIS_MODULE,
	.read = device_read,
	.write = device_write,
	.open = device_open,
	.release = device_release,
};

static int __init chardev_init(void)
{
	struct device *dev;
	int ret;

	major = register_chrdev(0, DEVICE_NAME, &chardev_fops);

	if (major < 0) 
    {
		pr_err("chardev: Failed to register device: %d\n", major);
		return major;
	}

	cls = class_create(DEVICE_NAME);

	if (IS_ERR(cls)) 
    {
		ret = PTR_ERR(cls);
		pr_err("chardev: Failed to create class: %d\n", ret);
		goto err_unregister;
	}

	dev = device_create(cls, NULL, MKDEV(major, 0), NULL, "%s", DEVICE_NAME);

	if (IS_ERR(dev)) 
    {
		ret = PTR_ERR(dev);
		pr_err("chardev: Failed to create device: %d\n", ret);
		goto err_class;
	}

	pr_info("chardev: Модуль загружен), major = %d\n", major);

	return 0;

err_class:
	class_destroy(cls);

err_unregister:
	unregister_chrdev(major, DEVICE_NAME);

	return ret;
}

static void __exit chardev_exit(void)
{
	device_destroy(cls, MKDEV(major, 0));
	class_destroy(cls);
	unregister_chrdev(major, DEVICE_NAME);

	pr_info("chardev: Модуль выгружен(\n");
}

static int device_open(struct inode *inode, struct file *file)
{
	static unsigned int counter;

	if (atomic_cmpxchg(&already_open, CDEV_NOT_USED, CDEV_EXCLUSIVE_OPEN) != CDEV_NOT_USED)
		return -EBUSY;

	mutex_lock(&msg_lock);

	if (!user_message)
		msg_len = scnprintf(msg, sizeof(msg), "I already told you %u times Hello world!\n", counter++);

	mutex_unlock(&msg_lock);
	return nonseekable_open(inode, file);
}

static int device_release(struct inode *inode, struct file *file)
{
	atomic_set(&already_open, CDEV_NOT_USED);
	return 0;
}

static ssize_t device_read(struct file *file, char __user *buffer, size_t length, loff_t *offset)
{
	ssize_t ret;
	mutex_lock(&msg_lock);
	ret = simple_read_from_buffer(buffer, length, offset, msg, msg_len);
	mutex_unlock(&msg_lock);
	return ret;
}

static ssize_t device_write(struct file *file, const char __user *buffer, size_t length, loff_t *offset)
{
	char tmp[BUF_LEN];

	if (length == 0)
		return 0;

	if (length > sizeof(msg))
		return -EMSGSIZE;

	if (copy_from_user(tmp, buffer, length))
		return -EFAULT;

	mutex_lock(&msg_lock);
	memcpy(msg, tmp, length);
	msg_len = length;
	user_message = true;
	*offset = 0;
	mutex_unlock(&msg_lock);
	return length;
}

module_init(chardev_init);
module_exit(chardev_exit);