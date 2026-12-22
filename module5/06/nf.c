#include <linux/init.h>
#include <linux/module.h>
#include <linux/netfilter.h>
#include <linux/netfilter_ipv4.h>
#include <linux/skbuff.h>
#include <linux/ip.h>
#include <linux/inet.h>
#include <linux/proc_fs.h>
#include <linux/seq_file.h>
#include <linux/uaccess.h>
#include <linux/spinlock.h>
#include <linux/string.h>
#include <linux/ratelimit.h>
#include <net/net_namespace.h>

#define PROC_NAME "nf_blacklist"
#define MAX_IPS 64

MODULE_LICENSE("GPL");
MODULE_AUTHOR("Uvarov Artyom");
MODULE_DESCRIPTION("A very important description");
MODULE_VERSION("1.0");

static __be32 blacklist[MAX_IPS];
static unsigned int blacklist_count;

static DEFINE_SPINLOCK(blacklist_lock);
static struct proc_dir_entry *blacklist_entry;

static unsigned int find_ip(__be32 ip)
{
    unsigned int i;

    for (i = 0; i < blacklist_count; i++) 
	{
        if (blacklist[i] == ip)
            break;
    }

    return i;
}

static unsigned int hook_func_out(void *priv, struct sk_buff *skb, const struct nf_hook_state *state)
{
    struct iphdr header;
    const struct iphdr *ip_header;
    bool blocked;

    ip_header = skb_header_pointer(skb, skb_network_offset(skb), sizeof(header), &header);
    
	if (!ip_header)
        return NF_ACCEPT;

    spin_lock_bh(&blacklist_lock);
    blocked = find_ip(ip_header->daddr) < blacklist_count;
    spin_unlock_bh(&blacklist_lock);

    if (blocked) 
	{
        pr_info_ratelimited("nf: Забанено. Пермачом и навсегда. %pI4\n", &ip_header->daddr);
        return NF_DROP;
    }

    return NF_ACCEPT;
}

static const struct nf_hook_ops nfout = {
    .hook = hook_func_out,
    .hooknum = NF_INET_LOCAL_OUT,
    .pf = NFPROTO_IPV4,
    .priority = NF_IP_PRI_FIRST,
};

static int blacklist_show(struct seq_file *m, void *v)
{
    unsigned int i;

    spin_lock_bh(&blacklist_lock);

    for (i = 0; i < blacklist_count; i++)
        seq_printf(m, "%pI4\n", &blacklist[i]);

    spin_unlock_bh(&blacklist_lock);

    return 0;
}

static int blacklist_open(struct inode *inode, struct file *file)
{
    return single_open(file, blacklist_show, NULL);
}

static ssize_t blacklist_write(struct file *file, const char __user *user_buf, size_t count, loff_t *ppos)
{
    char buf[sizeof("add 255.255.255.255\n")];
    const char *end;
    size_t len = count;
    __be32 ip;
    unsigned int index;
    bool add;
    ssize_t ret;

    if (!count)
        return 0;

    if (count >= sizeof(buf))
        return -EMSGSIZE;

    if (copy_from_user(buf, user_buf, count))
        return -EFAULT;

    if (buf[len - 1] == '\n')
        len--;

    buf[len] = '\0';

    if (!strncmp(buf, "add ", 4))
        add = true;

    else if (!strncmp(buf, "del ", 4))
        add = false;

    else
        return -EINVAL;

    if (!in4_pton(buf + 4, -1, (u8 *)&ip, -1, &end) || end != buf + len)
        return -EINVAL;

    ret = count;

    spin_lock_bh(&blacklist_lock);

    index = find_ip(ip);

    if (add) 
	{
        if (index < blacklist_count)
            ret = -EEXIST;

        else if (blacklist_count == MAX_IPS)
            ret = -ENOSPC;

        else
            blacklist[blacklist_count++] = ip;
    } 
	else 
	{
        if (index == blacklist_count)
            ret = -ENOENT;

        else
            blacklist[index] = blacklist[--blacklist_count];
    }

    spin_unlock_bh(&blacklist_lock);
    return ret;
}

static const struct proc_ops blacklist_ops = {
    .proc_open = blacklist_open,
    .proc_read = seq_read,
    .proc_write = blacklist_write,
    .proc_lseek = seq_lseek,
    .proc_release = single_release,
};

static int __init init_main(void)
{
    int ret;

    blacklist_entry = proc_create(PROC_NAME, 0644, NULL, &blacklist_ops);
    
	if (!blacklist_entry) 
	{
        pr_err("nf: failed to create proc entry\n");
        return -ENOMEM;
    }

    ret = nf_register_net_hook(&init_net, &nfout);
    
	if (ret) 
	{
        proc_remove(blacklist_entry);
        pr_err("nf: failed to register hook: %d\n", ret);
        return ret;
    }

    pr_info("nf: Модуль загружен)\n");

    return 0;
}

static void __exit cleanup_main(void)
{
    proc_remove(blacklist_entry);
    nf_unregister_net_hook(&init_net, &nfout);

    pr_info("nf: Модуль выгружен(\n");
}

module_init(init_main);
module_exit(cleanup_main);