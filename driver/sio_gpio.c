/*
 * GPIO interface for the TL-Z39 IT8786 Super I/O.
 *
 * Based on the vendor driver in "TL25-Z39-8786 Linux-GPIO 240829".
 * The vendor driver only configured eight entries, which exposes four
 * outputs and four inputs. Z39 has eight of each, so this version maps:
 *
 *   ioctl index 0..7  -> GPIO70..GPIO77 (DO)
 *   ioctl index 8..15 -> GPIO80..GPIO87 (DI)
 *
 * Copyright (C) 2017 ITE
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */

#include <linux/errno.h>
#include <linux/fs.h>
#include <linux/init.h>
#include <linux/io.h>
#include <linux/ioport.h>
#include <linux/kernel.h>
#include <linux/miscdevice.h>
#include <linux/module.h>
#include <linux/moduleparam.h>
#include <linux/spinlock.h>
#include <linux/types.h>
#include <linux/uaccess.h>

#include "sio_gpio.h"

#define IO_INDEX                    0x2E

#define GPIO_NAME                   "xc_gpio"
#define SIO_REG_LDSEL               0x07
#define SIO_GPIO_LDN                0x07
#define GPIO_BA_HIGH_BYTE           0x62
#define GPIO_IOSIZE                 0x08

#define SIO_UNLOCK_KEY1             0x87
#define SIO_UNLOCK_KEY2             0x01
#define SIO_UNLOCK_KEY3             0x55
#define SIO_UNLOCK_KEY4             0x55
#define SIO_LOCK_KEY1               0x02
#define SIO_LOCK_KEY2               0x02

#define DSIO_UNLOCK_KEY1            0x22
#define DSIO_UNLOCK_KEY2            0x80
#define DSIO_UNLOCK_KEY3            0x07
#define DSIO_UNLOCK_KEY4            0x07

#define SIO_DID_REG                 0x20
#define SIO_DID                     0x8786

#define SIO_GPIO_SEL_REG            0x25
#define SIO_GPIO_SIMPLE_REG         0xC0
#define SIO_GPIO_INOUT_REG          0xC8

#define Z39_OUTPUT_COUNT            8
#define Z39_INPUT_COUNT             8
#define Z39_GPIO_COUNT              (Z39_OUTPUT_COUNT + Z39_INPUT_COUNT)

#define MAX_PCH_GPIO_INDEX          PCH_GP_LED4
#define DEFAULT_DUALIO              0

static DEFINE_SPINLOCK(sio_lock);
static unsigned int chip_type;
static int dualio = DEFAULT_DUALIO;

module_param(dualio, int, 0444);
MODULE_PARM_DESC(dualio, "Set to 1 when the board has a second Super I/O");

static u16 base_addr;
static u16 gpio_base_addr[Z39_GPIO_COUNT];
static const u8 gpio_pin[Z39_GPIO_COUNT] = {
    70, 71, 72, 73, 74, 75, 76, 77,
    80, 81, 82, 83, 84, 85, 86, 87
};

/* PCH_GPIO12, PCH_GPIO24, PCH_GPIO44, LED1..LED4 */
static const u16 led_base_addr[] = {
    0x1D60, 0x1DC0, 0x1E60, 0x1E08, 0x1E30, 0x1E38, 0x1E70
};

static inline int superio_inb(int base, int reg)
{
    outb(reg, base);
    return inb(base + 1);
}

static int superio_inw(int base, int reg)
{
    int value = superio_inb(base, reg) << 8;
    value |= superio_inb(base, reg + 1);
    return value;
}

static inline void superio_outb(int base, int reg, u8 value)
{
    outb(reg, base);
    outb(value, base + 1);
}

static inline int superio_enter(int base)
{
    if (!request_muxed_region(base, 2, GPIO_NAME)) {
        return -EBUSY;
    }
    outb(SIO_UNLOCK_KEY1, base);
    outb(SIO_UNLOCK_KEY2, base);
    outb(SIO_UNLOCK_KEY3, base);
    outb(SIO_UNLOCK_KEY4, base);
    if (dualio) {
        outb(DSIO_UNLOCK_KEY1, base);
        outb(DSIO_UNLOCK_KEY2, base + 1);
    }
    return 0;
}

static inline void superio_select(int base, int logicalDevice)
{
    outb(SIO_REG_LDSEL, base);
    outb(logicalDevice, base + 1);
}

static inline void superio_exit(int base)
{
    if (dualio) {
        outb(DSIO_UNLOCK_KEY3, base);
        outb(DSIO_UNLOCK_KEY4, base + 1);
    } else {
        outb(SIO_LOCK_KEY1, base);
        outb(SIO_LOCK_KEY2, base + 1);
    }
    release_region(base, 2);
}

static inline void superio_set_bit(int base, int reg, int bit)
{
    unsigned long value;

    if (superio_enter(base)) {
        return;
    }
    value = superio_inb(base, reg);
    __set_bit(bit, &value);
    superio_outb(base, reg, value);
    superio_exit(base);
}

static inline void superio_clear_bit(int base, int reg, int bit)
{
    unsigned long value;

    if (superio_enter(base)) {
        return;
    }
    value = superio_inb(base, reg);
    __clear_bit(bit, &value);
    superio_outb(base, reg, value);
    superio_exit(base);
}

static inline void gpio_set_bit(int base, int bit)
{
    unsigned long value = inb(base);

    __set_bit(bit, &value);
    outb(value, base);
}

static inline void gpio_clear_bit(int base, int bit)
{
    unsigned long value = inb(base);

    __clear_bit(bit, &value);
    outb(value, base);
}

static void pch_gpio_set_bit(int base, int bit)
{
    unsigned long value;

    if (!request_muxed_region(base, 4, GPIO_NAME)) {
        return;
    }
    value = inl(base);
    __set_bit(bit, &value);
    outl(value, base);
    release_region(base, 4);
}

static void pch_gpio_clear_bit(int base, int bit)
{
    unsigned long value;

    if (!request_muxed_region(base, 4, GPIO_NAME)) {
        return;
    }
    value = inl(base);
    __clear_bit(bit, &value);
    outl(value, base);
    release_region(base, 4);
}

static int conf_gpio_sel(int base, u8 pin)
{
    u8 group = pin / 10;
    u8 reg = SIO_GPIO_SEL_REG + group - 1;
    u8 bit = pin % 10;

    if (group < 6) {
        superio_set_bit(base, reg, bit);
    }
    return 0;
}

static int conf_gpio_simple(int base, u8 pin)
{
    u8 group = pin / 10;
    u8 reg = SIO_GPIO_SIMPLE_REG + group - 1;
    u8 bit = pin % 10;

    if (group < 6) {
        superio_set_bit(base, reg, bit);
    }
    return 0;
}

static int conf_gpio_inout(int base, u8 pin, int index)
{
    u8 group = pin / 10;
    u8 reg = SIO_GPIO_INOUT_REG + group - 1;
    u8 bit = pin % 10;

    /*
     * A cleared direction bit selects output for this IT87xx GPIO block.
     * Entries 0..7 are DO and entries 8..15 are DI.
     */
    if (index < Z39_OUTPUT_COUNT) {
        superio_clear_bit(base, reg, bit);
    } else {
        superio_set_bit(base, reg, bit);
    }
    return 0;
}

static void gpio_conf(int base)
{
    int index;

    for (index = 0; index < Z39_GPIO_COUNT; ++index) {
        conf_gpio_sel(base, gpio_pin[index]);
        conf_gpio_simple(base, gpio_pin[index]);
        conf_gpio_inout(base, gpio_pin[index], index);
    }
}

static void gpio_base_addr_conf(u16 base)
{
    int index;

    for (index = 0; index < Z39_GPIO_COUNT; ++index) {
        gpio_base_addr[index] = base + (gpio_pin[index] / 10) - 1;
    }
}

static long gpio_ioctl(struct file *file, unsigned int cmd, unsigned long arg)
{
    u8 pin_index;
    u8 iospace;
    unsigned long value;

    if (_IOC_TYPE(cmd) != TAIO_IOCTL_BASE) {
        return -ENOTTY;
    }
    if (_IOC_NR(cmd) > TAIO_MAX_NR) {
        return -ENOTTY;
    }

    switch (cmd) {
    case SET_GPIO_LOWLEVEL:
    case SET_GPIO_HIGHLEVEL:
        if (get_user(pin_index, (u8 __user *)arg)) {
            return -EFAULT;
        }
        if (pin_index >= Z39_OUTPUT_COUNT) {
            return -EINVAL;
        }
        spin_lock(&sio_lock);
        if (cmd == SET_GPIO_LOWLEVEL) {
            gpio_clear_bit(gpio_base_addr[pin_index], gpio_pin[pin_index] % 10);
        } else {
            gpio_set_bit(gpio_base_addr[pin_index], gpio_pin[pin_index] % 10);
        }
        spin_unlock(&sio_lock);
        return 0;

    case GET_GPIO_LEVEL:
        if (get_user(pin_index, (u8 __user *)arg)) {
            return -EFAULT;
        }
        if (pin_index >= Z39_GPIO_COUNT) {
            return -EINVAL;
        }
        spin_lock(&sio_lock);
        value = inb(gpio_base_addr[pin_index]);
        iospace = !!(value & (1 << (gpio_pin[pin_index] % 10)));
        spin_unlock(&sio_lock);
        if (put_user(iospace, (u8 __user *)arg)) {
            return -EFAULT;
        }
        return 0;

    case SET_LED_HIGHLEVEL:
    case SET_LED_LOWLEVEL:
        if (get_user(pin_index, (u8 __user *)arg)) {
            return -EFAULT;
        }
        if (pin_index > MAX_PCH_GPIO_INDEX) {
            return -EINVAL;
        }
        spin_lock(&sio_lock);
        if (cmd == SET_LED_HIGHLEVEL) {
            pch_gpio_set_bit(led_base_addr[pin_index], 31);
        } else {
            pch_gpio_clear_bit(led_base_addr[pin_index], 31);
        }
        spin_unlock(&sio_lock);
        return 0;

    default:
        return -ENOTTY;
    }
}

static int gpio_open(struct inode *inode, struct file *file)
{
    return nonseekable_open(inode, file);
}

static const struct file_operations gpio_fileops = {
    .owner = THIS_MODULE,
    .open = gpio_open,
    .unlocked_ioctl = gpio_ioctl,
    .llseek = no_llseek,
};

static struct miscdevice gpio_miscdev = {
    .minor = MISC_DYNAMIC_MINOR,
    .name = GPIO_NAME,
    .fops = &gpio_fileops,
};

static int __init gpio_init(void)
{
    int ret;

    ret = superio_enter(IO_INDEX);
    if (ret) {
        pr_err("xc_gpio: cannot enter Super I/O configuration mode\n");
        return ret;
    }

    chip_type = superio_inw(IO_INDEX, SIO_DID_REG);
    if (chip_type != SIO_DID) {
        superio_exit(IO_INDEX);
        pr_err("xc_gpio: unsupported chip ID 0x%04x, expected 0x%04x\n",
               chip_type, SIO_DID);
        return -ENODEV;
    }

    superio_select(IO_INDEX, SIO_GPIO_LDN);
    base_addr = superio_inw(IO_INDEX, GPIO_BA_HIGH_BYTE);
    superio_exit(IO_INDEX);

    if (!request_region(base_addr, GPIO_IOSIZE, GPIO_NAME)) {
        pr_err("xc_gpio: GPIO I/O region 0x%04x is busy\n", base_addr);
        return -EBUSY;
    }

    gpio_conf(IO_INDEX);
    gpio_base_addr_conf(base_addr);

    ret = misc_register(&gpio_miscdev);
    if (ret) {
        pr_err("xc_gpio: cannot register misc device: %d\n", ret);
        release_region(base_addr, GPIO_IOSIZE);
        return ret;
    }

    pr_info("xc_gpio: Z39 8 DO + 8 DI loaded, I/O base 0x%04x\n", base_addr);
    return 0;
}

static void __exit gpio_exit(void)
{
    misc_deregister(&gpio_miscdev);
    release_region(base_addr, GPIO_IOSIZE);
}

module_init(gpio_init);
module_exit(gpio_exit);

MODULE_AUTHOR("ITE; Z39 adaptation");
MODULE_DESCRIPTION("TL-Z39 IT8786 GPIO interface");
MODULE_LICENSE("GPL");
