#include <linux/module.h>
#include <linux/init.h>

#include <linux/slab.h>
#include <linux/usb.h>
#include <linux/mutex.h>
#include <linux/ioctl.h>
#include <linux/uaccess.h>


#define F310_VENDOR_ID 		0x046d
#define F310_PRODUCT_ID 	0xc21d

#define F310_BUFFER_SIZE	4

#ifdef CONFIG_USB_DYNAMIC_MINORS
#define F310_MINOR_BASE 0
#else
#define F310_MINOR_BASE 96
#endif

struct usb_f310
{
	struct usb_device		*udev;
	struct usb_interface		*interface;
	unsigned char			minor;
	char				serial_number[8];

	int				open_count;
	struct semaphore		sem;
	spinlock_t			state_spinlock;

	char				*int_in_buffer;
	struct usb_endpoint_descriptor	*int_in_endpoint;
	struct urb			*int_in_urb;
	int				int_in_running;

	__u32 				state;
};


static struct usb_device_id f310_table[] = { {USB_DEVICE(F310_VENDOR_ID, F310_PRODUCT_ID)}, {} };
MODULE_DEVICE_TABLE(usb, f310_table);

static DEFINE_MUTEX(disconnect_mutex);
static struct usb_driver f310_driver;


static void f310_int_in_callback(struct urb *urb)
{
	struct usb_f310 *dev = urb->context;
	int retval;

	if(urb->status)
	{
		switch(urb->status)
		{
			case -ENOENT:
			case -ECONNRESET:
			case -ESHUTDOWN:
				return;
			default:
				goto resubmit;
		}
	}

	if(urb->actual_length > 0)
	{
		//spin_lock(&dev->state_spinlock);

		memcpy(&dev->state, dev->int_in_buffer, 32);

		//spin_unlock(&dev->state_spinlock);
	}

resubmit:
	if(dev->int_in_running && dev->udev)
	{
		retval = usb_submit_urb(dev->int_in_urb, GFP_ATOMIC);
		if(retval)
		{
			printk(KERN_ALERT "resubmit failed");
			dev->int_in_running = 0;
		}
	}
}

static int f310_open(struct inode *inode, struct file *file)
{
	struct usb_f310 *dev = NULL;
	struct usb_interface *interface;
	int subminor;
	int retval = 0;

	printk(KERN_ALERT "Device Opened");

	subminor = iminor(inode);

	mutex_lock(&disconnect_mutex);

	interface = usb_find_interface(&f310_driver, subminor);
	if(interface == NULL)
	{
		retval = -ENODEV;
		goto exit;
	}


	dev = usb_get_intfdata(interface);
	if(dev == NULL)
	{
		retval = -ENODEV;
		goto exit;
	}

	if(down_interruptible(&dev->sem))
	{
		printk(KERN_ALERT "sem down failed");
		retval = -ERESTARTSYS;
		goto exit;
	}

	++dev->open_count;

	usb_fill_int_urb(dev->int_in_urb, dev->udev,
			 usb_rcvintpipe(dev->udev,
				        dev->int_in_endpoint->bEndpointAddress),
			 dev->int_in_buffer,
			 le16_to_cpu(dev->int_in_endpoint->wMaxPacketSize),
			 f310_int_in_callback,
			 dev,
			 dev->int_in_endpoint->bInterval);

	dev->int_in_running = 1;
	mb();

	retval = usb_submit_urb(dev->int_in_urb, GFP_KERNEL);
	if(retval)
	{
		printk(KERN_ALERT "submitting int urb failed");
		dev->int_in_running = 0;
		--dev->open_count;
		goto unlock_exit;
	}

	file->private_data = dev;

unlock_exit:
	up(&dev->sem);

exit:
	mutex_unlock(&disconnect_mutex);
	return retval;
}

static void f310_abort_transfers(struct usb_f310 *dev)
{
	if(dev == NULL)
	{
		return;
	}

	if(dev->udev == NULL)
	{
		return;
	}

	if(dev->udev->state == USB_STATE_NOTATTACHED)
	{
		printk("udev not attached");
		return;
	}

	if(dev->int_in_running)
	{
		dev->int_in_running = 0;
		mb();
		if(dev->int_in_urb) usb_kill_urb(dev->int_in_urb);
	}
}

static inline void f310_delete(struct usb_f310 *dev)
{
	f310_abort_transfers(dev);

	if(dev->int_in_urb)
		usb_free_urb(dev->int_in_urb);

	kfree(dev->int_in_buffer);
	kfree(dev);
}

static int f310_release(struct inode *inode, struct file *file)
{
	struct usb_f310 *dev = NULL;
	int retval = 0;

	printk(KERN_ALERT "Release driver");
	dev = file->private_data;

	if(dev == NULL)
	{
		printk("dev is NULL");
		retval = -ENODEV;
		goto exit;
	}

	if(down_interruptible(&dev->sem))
	{
		retval = -ERESTARTSYS;
		goto exit;
	}

	if(dev->open_count <= 0)
	{
		printk(KERN_ALERT "device not opened");
		retval = -ENODEV;
		goto unlock_exit;
	}

	if(dev->udev == NULL)
	{
		printk(KERN_ALERT "device unplugged before the file was released");
		up(&dev->sem);
		f310_delete(dev);
		goto exit;
	}

	f310_abort_transfers(dev);
	--dev->open_count;
	

unlock_exit:
	up(&dev->sem);

exit:
	return retval;
}

static ssize_t f310_read(struct file *file, char __user *user_buffer, size_t count, loff_t *ppos)
{
	struct usb_f310 *dev;
	int retval = 0;
	int ctu;

	dev = file->private_data;

	if(down_interruptible(&dev->sem))
	{
		retval = -ERESTARTSYS;
		goto exit;
	}

	if(!dev->udev)
	{
		retval = -ENODEV;
		printk(KERN_ALERT "No device or device unplugged");
		goto unlock_exit;
	}

	if(count == 0) goto unlock_exit;

	count = 32;

	//spin_lock(&dev->state_spinlock);
	ctu = copy_to_user(user_buffer, &dev->state, count);
	if(ctu)
	{
		printk(KERN_ALERT "ctu = %d", ctu);
		retval = -EFAULT;
		spin_unlock(&dev->state_spinlock);
		goto unlock_exit;
	}
	//spin_unlock(&dev->state_spinlock);


	retval = count;

unlock_exit:
	up(&dev->sem);

exit:
	return retval;
}

static struct file_operations f310_fops =
{
	.owner	=	THIS_MODULE,
	.read = 	f310_read,
	.open	=	f310_open,
	.release = 	f310_release,
};

static struct usb_class_driver f310_class =
{
	.name = "f310_%d",
	.fops = &f310_fops,
	.minor_base = F310_MINOR_BASE,
};

static int f310_probe(struct usb_interface *interface, const struct usb_device_id *id)
{
	struct usb_device *udev = interface_to_usbdev(interface);
	struct usb_f310 *dev = NULL;
	struct usb_host_interface *iface_desc;
	struct usb_endpoint_descriptor *endpoint;
	int i, int_end_size;
	int retval = -ENODEV;
	printk(KERN_ALERT "probing");

	if(interface == NULL)
	{
		printk(KERN_ALERT "interface is NULL");
		goto exit;
	}

	if(udev == NULL)
	{
		printk(KERN_ALERT "udev is NULL");
		goto exit;
	}

	dev = kzalloc(sizeof(struct usb_f310), GFP_KERNEL);
	if(dev == NULL)
	{
		printk(KERN_ALERT "dev is NULL");
		retval = -ENOMEM;
		goto exit;
	}

	sema_init(&dev->sem, 1);
	spin_lock_init(&dev->state_spinlock);

	dev->udev = udev;
	dev->interface = interface;
	iface_desc = interface->cur_altsetting;

	for(i = 0; i < iface_desc->desc.bNumEndpoints; i++)
	{
		endpoint = &iface_desc->endpoint[i].desc;

		if(endpoint == NULL)
		{
			printk(KERN_ALERT "endpoint is NULL");
			goto error;
		}

		if((endpoint->bEndpointAddress & USB_ENDPOINT_DIR_MASK) == USB_DIR_IN
		   && (endpoint->bmAttributes & USB_ENDPOINT_XFERTYPE_MASK) == USB_ENDPOINT_XFER_INT)
		{
			dev->int_in_endpoint = endpoint;
			printk(KERN_ALERT "found endpoint at %x", endpoint->bEndpointAddress);
		}
	}

	printk(KERN_ALERT "out of da loop");

	if(dev->int_in_endpoint == NULL) goto error;

	int_end_size = le16_to_cpu(dev->int_in_endpoint->wMaxPacketSize);

	printk(KERN_ALERT "int_end_size = %d", int_end_size);

	dev->int_in_buffer = kmalloc(int_end_size, GFP_KERNEL);
	if(dev->int_in_buffer == NULL)
	{
		printk(KERN_ALERT "could not allocate int_in_buffer");
		retval = -ENOMEM;
		goto error;
	}

	dev->int_in_urb = usb_alloc_urb(0, GFP_KERNEL);
	if(dev->int_in_urb == NULL)
	{
		printk(KERN_ALERT "could not allocate int_in_urb");
		retval = -ENOMEM;
		goto error;
	}

	if(!usb_string(udev, udev->descriptor.iSerialNumber, dev->serial_number, sizeof(dev->serial_number)))
	{
		printk("could not receive serial number");
		goto error;
	}

	usb_set_intfdata(interface, dev);

	retval = usb_register_dev(interface, &f310_class);
	if(retval)
	{
		printk(KERN_ALERT "not able to get a minor for this device");
		usb_set_intfdata(interface, NULL);
		goto error;
	}

	dev->minor = interface->minor;

	printk("LogiTech F310 now attached to /dev/f310_%d", interface->minor - F310_MINOR_BASE);

exit:
	return retval;

error:
	f310_delete(dev);
	return retval;
}

static void f310_disconnect(struct usb_interface *interface)
{
	struct usb_f310 *dev;
	int minor;

	mutex_lock(&disconnect_mutex);

	dev = usb_get_intfdata(interface);
	usb_set_intfdata(interface, NULL);

	down(&dev->sem);

	minor = dev->minor;

	usb_deregister_dev(interface, &f310_class);

	if(!dev->open_count)
	{
		up(&dev->sem);
		f310_delete(dev);
	}
	else
	{
		dev->udev = NULL;
		up(&dev->sem);
	}

	mutex_unlock(&disconnect_mutex);

	printk(KERN_ALERT "Logitech F310 /dev/f310_%d now disconnected", minor - F310_MINOR_BASE);
}

static struct usb_driver f310_driver =
{
	.name = "Logitech F310",
	.id_table = f310_table,
	.probe = f310_probe,
	.disconnect = f310_disconnect,
};

static int __init usb_f310_init(void)
{
	int result;

	printk(KERN_ALERT "Register driver");
	result = usb_register(&f310_driver);
	if(result)
	{
		printk(KERN_ALERT "registering driver failed");
	}
	else
	{
		printk(KERN_ALERT "driver registered successfully");
	}

	return result;
}

static void __exit usb_f310_exit(void)
{
	usb_deregister(&f310_driver);
	printk("module deregistered");
}

module_init(usb_f310_init);
module_exit(usb_f310_exit);

MODULE_AUTHOR("Dan the Man");
MODULE_LICENSE("GPL");


