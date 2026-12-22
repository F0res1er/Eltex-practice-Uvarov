
#include <linux/init.h>
#include <linux/module.h>
#include <linux/errno.h>
#include <linux/skbuff.h>
#include <linux/string.h>
#include <net/netlink.h>
#include <net/net_namespace.h>

MODULE_LICENSE("GPL");
MODULE_AUTHOR("Uvarov Artyom");
MODULE_DESCRIPTION("A very important description");
MODULE_VERSION("1.0");

#define NETLINK_USER 31
#define NETLINK_MSG NLMSG_MIN_TYPE

static struct sock *nl_sk;

static void hello_nl_recv_msg(struct sk_buff *skb)
{
    struct nlmsghdr *nlh = nlmsg_hdr(skb);
    struct sk_buff *skb_out;
    const char reply[] = "Приветик из ядра";
    u32 portid, seq;
    int ret;

    if (!nlmsg_ok(nlh, skb->len) || nlh->nlmsg_type != NETLINK_MSG || !(nlh->nlmsg_flags & NLM_F_REQUEST)) 
	{
        pr_warn("Некорректный Netlink запрос\n");
        return;
    }

    pr_info("Получено сообщение от пользователя: %.*s\n", nlmsg_len(nlh), (char *)nlmsg_data(nlh));

    portid = NETLINK_CB(skb).portid;
    seq = nlh->nlmsg_seq;

    skb_out = nlmsg_new(sizeof(reply), GFP_KERNEL);
    
	if (!skb_out) 
	{
        pr_err("Не удалось выделить skb\n");
        return;
    }

    nlh = nlmsg_put(skb_out, 0, seq, NETLINK_MSG, sizeof(reply), 0);
    
	if (!nlh) 
	{
        pr_err("Не удалось создать сообщение\n");
        kfree_skb(skb_out);
        return;
    }

    NETLINK_CB(skb_out).dst_group = 0;
    memcpy(nlmsg_data(nlh), reply, sizeof(reply));

    ret = nlmsg_unicast(skb->sk, skb_out, portid);
    
	if (ret < 0)
        pr_err("Не удалось отправить ответ: %d\n", ret);
}

static int __init hello_init(void)
{
    struct netlink_kernel_cfg cfg = 
	{
        .input = hello_nl_recv_msg,
    };

    nl_sk = netlink_kernel_create(&init_net, NETLINK_USER, &cfg);

    if (!nl_sk) 
	{
        pr_err("Не удалось создать сокет\n");
        return -EIO;
    }

    pr_info("Модуль загружен), protocol = %d\n", NETLINK_USER);

    return 0;
}

static void __exit hello_exit(void)
{
    netlink_kernel_release(nl_sk);
    pr_info("Модуль выгружен(\n");
}

module_init(hello_init);
module_exit(hello_exit);