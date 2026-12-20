#include <linux/module.h>
#include <linux/init.h>
#include <linux/fs.h>
#include <linux/proc_fs.h>
#include <linux/uaccess.h>
#include <linux/mutex.h>
#include <linux/string.h>
#include <linux/errno.h>

MODULE_LICENSE("GPL");
MODULE_AUTHOR("Uvarov Artyom ");
MODULE_DESCRIPTION("A very important description");
MODULE_VERSION("1.0");

#define PROC_NAME "proc"
#define PROC_MODE 0644
#define BUFFER_SIZE 256

static char message[BUFFER_SIZE];
static size_t message_len;
static struct proc_dir_entry *proc_entry;
static DEFINE_MUTEX(message_lock);

static ssize_t read_proc(struct file *file, char __user *buf, size_t count, loff_t *ppos)
{
    ssize_t ret;

    mutex_lock(&message_lock);

    ret = simple_read_from_buffer(buf, count, ppos, message, message_len);

    mutex_unlock(&message_lock);

    return ret;
}

static ssize_t write_proc(struct file *file, const char __user *buf, size_t count, loff_t *ppos)
{
    char tmp[BUFFER_SIZE];

    if (count == 0)
        return 0;

    if (count > sizeof(message))
        return -EMSGSIZE;

    if (copy_from_user(tmp, buf, count))
        return -EFAULT;

    mutex_lock(&message_lock);

    memcpy(message, tmp, count);
    message_len = count;

    mutex_unlock(&message_lock);

    return count;
}

static const struct proc_ops proc_fops = {
    .proc_open = nonseekable_open,
    .proc_read = read_proc,
    .proc_write = write_proc,
};

static int __init proc_init(void)
{
    proc_entry = proc_create(PROC_NAME, PROC_MODE, NULL, &proc_fops);

    if (!proc_entry)
        return -ENOMEM;

    pr_info(PROC_NAME ": Модуль загружен)\n");

    return 0;
}

static void __exit proc_exit(void)
{
    proc_remove(proc_entry);

    pr_info(PROC_NAME ": Модуль выгружен(\n");
}

module_init(proc_init);
module_exit(proc_exit);