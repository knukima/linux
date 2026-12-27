// SPDX-License-Identifier: GPL-2.0-only

#include <linux/atomic.h>
#include <linux/debugfs.h>
#include <linux/delay.h>
#include <linux/firmware.h>
#include <linux/gpio/consumer.h>
#include <linux/input.h>
#include <linux/input/mt.h>
#include <linux/interrupt.h>
#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/of.h>
#include <linux/sched.h>
#include <linux/spi/spi.h>
#include <linux/unaligned.h>
#include <linux/workqueue.h>

#include <drm/drm_panel.h>

#define ICNL_FW_NAME		"chipone_ts_fw_00.bin"
#define ICNL_SPI_HZ		6000000

#define ICNL_PROG_ADDR		0x60
#define ICNL_PROG_CHUNK		1024
#define ICNL_REG_HWID		0x70000
#define ICNL_REG_BOOT_WR	0x70010
#define ICNL_REG_BOOT_RD	0x70011
#define ICNL_BOOT_PROG		0x02
#define ICNL_BOOT_SRAM		0x03
#define ICNL_BOOT_CRC_ERR	0x05
#define ICNL_HWID_9922C		0x99c220
#define ICNL_CRC_BASE_9922C	0x2bff0
#define ICNL_CRC_BASE_9922	0x1fff0
#define ICNL_BOOT_MAGIC		0xcc33555a

#define ICNL_TCS_RD		0xf1
#define ICNL_TCS_WR		0xf0
#define ICNL_TCS_HDR		7
#define ICNL_TCS_RX_TAIL	5
#define ICNL_TCS_WR_TAIL	2

#define ICNL_CMD_FW_ID		0x4003
#define ICNL_CMD_FW_VER		0x4005
#define ICNL_CMD_TOUCHINFO	0x4103
#define ICNL_CMD_INT_TEST	0x2217
#define ICNL_CMD_INT_PIN	0x2218

#define ICNL_TOUCHINFO_LEN	117
#define ICNL_MAX_SLOTS		10

#define ICNL_EV_DOWN		1
#define ICNL_EV_MOVE		2
#define ICNL_EV_STAY		3
#define ICNL_EV_UP		4

#define ICNL_TCS_RETRIES	30
#define ICNL_INT_MAX_PULSES	5000

struct icnl_touch {
	u8 id;
	__le16 x;
	__le16 y;
	u8 pressure;
	u8 event;
} __packed;

struct icnl_dev {
	struct spi_device *spi;
	struct input_dev *input;
	struct gpio_desc *irq_gpio;
	struct gpio_desc *reset_gpio;
	struct drm_panel_follower follower;
	struct work_struct resume;
	struct mutex lock;
	struct dentry *dbgdir;
	const u8 *fw_data;
	size_t fw_size;
	u32 max_x;
	u32 max_y;
	u32 max_slots;
	u16 fw_id;
	u16 fw_ver;
	int irq;
	bool follower_ok;
	bool panel_on;
	bool online;
	bool irq_on;
	atomic_t irq_hits;
	atomic_t read_ok;
	atomic_t read_fail;
	atomic_t reloads;
	atomic_t esd_hits;
	u8 tx[ICNL_PROG_CHUNK + 32] ____cacheline_aligned;
	u8 rx[ICNL_PROG_CHUNK + 32] ____cacheline_aligned;
};

static u16 icnl_crc16(const u8 *buf, size_t len)
{
	u16 crc = 0;
	int bit;
	size_t i;

	for (i = 0; i < len; i++) {
		crc ^= (u16)buf[i] << 8;
		for (bit = 0; bit < 8; bit++)
			crc = (crc & 0x8000) ? (crc << 1) ^ 0x8005 : crc << 1;
	}
	return crc;
}

static u32 icnl_crc32(const u8 *buf, size_t len)
{
	u32 crc = 0;
	int bit;
	size_t i;

	for (i = 0; i < len; i++) {
		crc ^= (u32)buf[i] << 24;
		for (bit = 0; bit < 8; bit++)
			crc = (crc & 0x80000000U) ?
			      (crc << 1) ^ 0x04c11db7U : crc << 1;
	}
	return crc;
}

static void icnl_irq_on(struct icnl_dev *dev)
{
	if (dev->irq > 0 && !dev->irq_on) {
		enable_irq(dev->irq);
		dev->irq_on = true;
	}
}

static void icnl_irq_off(struct icnl_dev *dev)
{
	if (dev->irq > 0 && dev->irq_on) {
		disable_irq(dev->irq);
		dev->irq_on = false;
	}
}

static void icnl_drop_touches(struct icnl_dev *dev)
{
	u32 slot;

	if (!dev->input)
		return;

	for (slot = 0; slot < dev->max_slots; slot++) {
		input_mt_slot(dev->input, slot);
		input_mt_report_slot_state(dev->input, MT_TOOL_FINGER, false);
	}
	input_mt_sync_frame(dev->input);
	input_sync(dev->input);
}

static int icnl_spi_xfer(struct icnl_dev *dev, const void *tx, void *rx,
			 size_t len)
{
	struct spi_transfer xfer = {
		.tx_buf = tx,
		.rx_buf = rx,
		.len = len,
	};
	struct spi_message msg;

	spi_message_init(&msg);
	spi_message_add_tail(&xfer, &msg);
	return spi_sync(dev->spi, &msg);
}

static void icnl_prog_hdr(struct icnl_dev *dev, u32 addr, size_t len, u8 cmd)
{
	u16 crc;

	memset(dev->tx, 0, len + 18);
	dev->tx[0] = cmd;
	dev->tx[1] = addr >> 16;
	dev->tx[2] = addr >> 8;
	dev->tx[3] = addr;
	dev->tx[4] = len >> 16;
	dev->tx[5] = len >> 8;
	dev->tx[6] = len;
	crc = ~icnl_crc16(dev->tx, 7);
	put_unaligned_be16(crc, &dev->tx[7]);
}

static int icnl_prog_write(struct icnl_dev *dev, u32 addr, const void *data,
			   size_t len)
{
	int try, ret = -EIO;
	u16 crc;

	if (len > ICNL_PROG_CHUNK)
		return -EINVAL;

	for (try = 0; try < 12; try++) {
		icnl_prog_hdr(dev, addr, len, ICNL_PROG_ADDR);
		memcpy(dev->tx + 13, data, len);
		crc = ~icnl_crc16(data, len);
		put_unaligned_be16(crc, dev->tx + 13 + len);

		ret = icnl_spi_xfer(dev, dev->tx, dev->rx, len + 18);
		udelay(200);
		if (ret)
			continue;
		if (dev->rx[16 + len] == 0x0a)
			return 0;

		dev_dbg(&dev->spi->dev, "prog write %05x/%zu try %d nack: %*ph\n",
			addr, len, try, 3, dev->rx + 15 + len);
		ret = -EIO;
		usleep_range(1000, 1500);
	}
	return ret;
}

static int icnl_prog_read(struct icnl_dev *dev, u32 addr, void *dst, size_t len)
{
	u16 crc, calc;
	int try, ret = -EIO;

	if (len > ICNL_PROG_CHUNK)
		return -EINVAL;

	for (try = 0; try < 12; try++) {
		icnl_prog_hdr(dev, addr, len, ICNL_PROG_ADDR | 1);
		ret = icnl_spi_xfer(dev, dev->tx, dev->rx, len + 18);
		udelay(200);
		if (ret)
			continue;

		crc = get_unaligned_be16(dev->rx + 13 + len);
		calc = ~icnl_crc16(dev->rx + 13, len);
		if (crc == calc) {
			memcpy(dst, dev->rx + 13, len);
			return 0;
		}

		dev_dbg(&dev->spi->dev,
			"prog read %05x try %d crc %04x!=%04x: %*ph\n",
			addr, try, crc, calc, (int)min_t(size_t, len + 18, 24),
			dev->rx);
		usleep_range(1000, 1500);
	}
	return ret ? ret : -EIO;
}

static int icnl_prog_write_checked(struct icnl_dev *dev, u32 addr,
				   const void *data, size_t len)
{
	int try, ret = -EIO;
	u8 *verify;

	verify = kmalloc(len, GFP_KERNEL);
	if (!verify)
		return -ENOMEM;

	for (try = 0; try < 12; try++) {
		ret = icnl_prog_write(dev, addr, data, len);
		if (ret)
			continue;
		ret = icnl_prog_read(dev, addr, verify, len);
		if (!ret && !memcmp(verify, data, len)) {
			kfree(verify);
			return 0;
		}
		usleep_range(500, 1000);
	}
	kfree(verify);
	return ret ? ret : -EIO;
}

static int icnl_enter_prog(struct icnl_dev *dev)
{
	static const u8 magic[4] = { 0xcc, 0x33, 0x55, 0x5a };
	u8 mode = 0;
	int try, ret = -EIO;

	for (try = 0; try < 4; try++) {
		memcpy(dev->tx, magic, sizeof(magic));
		ret = icnl_spi_xfer(dev, dev->tx, NULL, sizeof(magic));
		if (ret)
			return ret;
		usleep_range(5000, 6000);

		ret = icnl_prog_read(dev, ICNL_REG_BOOT_RD, &mode, 1);
		if (!ret && (mode == ICNL_BOOT_PROG ||
			     mode == ICNL_BOOT_CRC_ERR)) {
			dev_info(&dev->spi->dev, "program mode entered, boot=0x%02x\n",
				 mode);
			return 0;
		}
		dev_dbg(&dev->spi->dev, "program mode try %d: err=%d boot=0x%02x\n",
			try, ret, mode);
	}
	return ret ? ret : -EIO;
}

static void icnl_tcs_hdr(u8 *tx, u8 addr, u16 cmd, u16 len)
{
	u16 crc;

	tx[0] = addr;
	put_unaligned_le16(cmd, tx + 1);
	put_unaligned_le16(len, tx + 3);
	crc = icnl_crc16(tx, 5);
	put_unaligned_le16(crc, tx + 5);
}

static int icnl_tcs_read2(struct icnl_dev *dev, u16 cmd, void *buf, u16 len)
{
	size_t rx_len = len + ICNL_TCS_RX_TAIL;
	u16 echo, crc, calc;
	int ret;

	if (rx_len > sizeof(dev->rx))
		return -EINVAL;

	icnl_tcs_hdr(dev->tx, ICNL_TCS_RD, cmd, len);
	ret = icnl_spi_xfer(dev, dev->tx, NULL, ICNL_TCS_HDR);
	if (ret)
		return ret;
	udelay(100);

	ret = icnl_spi_xfer(dev, NULL, dev->rx, rx_len);
	udelay(100);
	if (ret)
		return ret;

	echo = get_unaligned_le16(dev->rx + rx_len - 4);
	crc = get_unaligned_le16(dev->rx + rx_len - 2);
	calc = icnl_crc16(dev->rx, rx_len - 2);
	if (echo != cmd || crc != calc) {
		dev_dbg(&dev->spi->dev,
			"tcs2 read %04x/%u failed: echo %04x crc %04x/%04x %*ph\n",
			cmd, len, echo, crc, calc,
			(int)min_t(size_t, rx_len, 24), dev->rx);
		return -EIO;
	}
	memcpy(buf, dev->rx, len);
	return 0;
}

static int icnl_tcs_read2_retry(struct icnl_dev *dev, u16 cmd, void *buf,
				u16 len, int tries, bool stop_on_rom)
{
	int ret = -EIO;
	int left = tries;

	while (left--) {
		ret = icnl_tcs_read2(dev, cmd, buf, len);
		if (!ret)
			return 0;
		if (stop_on_rom && dev->rx[0] == 0x55 && dev->rx[1] == 0x55)
			return -EIO;
		usleep_range(1500, 2000);
	}
	return ret;
}

static int icnl_tcs_write2(struct icnl_dev *dev, u16 cmd, const void *data,
			   u16 len)
{
	u16 tx_len = ICNL_TCS_HDR + len + ICNL_TCS_WR_TAIL;
	u16 echo, crc, calc;
	int ret;

	if (tx_len > sizeof(dev->tx))
		return -EINVAL;

	icnl_tcs_hdr(dev->tx, ICNL_TCS_WR, cmd, len);
	memcpy(dev->tx + ICNL_TCS_HDR, data, len);
	put_unaligned_le16(icnl_crc16(data, len),
			   dev->tx + ICNL_TCS_HDR + len);

	ret = icnl_spi_xfer(dev, dev->tx, NULL, tx_len);
	if (ret)
		return ret;
	udelay(100);

	ret = icnl_spi_xfer(dev, NULL, dev->rx, ICNL_TCS_RX_TAIL);
	udelay(100);
	if (ret)
		return ret;

	echo = get_unaligned_le16(dev->rx + 1);
	crc = get_unaligned_le16(dev->rx + 3);
	calc = icnl_crc16(dev->rx, 3);
	return (echo == cmd && crc == calc) ? 0 : -EIO;
}

static int icnl_tcs_write2_retry(struct icnl_dev *dev, u16 cmd,
				 const void *data, u16 len, int tries)
{
	int ret = -EIO;
	int left = tries;

	while (left--) {
		ret = icnl_tcs_write2(dev, cmd, data, len);
		if (!ret)
			return 0;
		usleep_range(1500, 2000);
	}
	return ret;
}

static int icnl_tcs_read1(struct icnl_dev *dev, u16 cmd, void *buf, u16 len)
{
	u16 xfer_len = max_t(u16, len, ICNL_TCS_HDR);
	u16 echo, crc, calc;
	int ret;

	if (xfer_len > sizeof(dev->tx))
		return -EINVAL;

	memset(dev->tx, 0, xfer_len);
	icnl_tcs_hdr(dev->tx, ICNL_TCS_RD, cmd, len);
	ret = icnl_spi_xfer(dev, dev->tx, dev->rx, xfer_len);
	if (ret)
		return ret;

	echo = get_unaligned_le16(dev->rx + len - 4);
	crc = get_unaligned_le16(dev->rx + len - 2);
	calc = icnl_crc16(dev->rx, len - 2);
	if (crc != calc || echo == 0x0000 || echo == 0x5555 ||
	    echo == 0x7f7f || echo == 0xffff) {
		dev_dbg(&dev->spi->dev,
			"tcs1 read %04x/%u failed: echo %04x crc %04x/%04x head %*ph tail %*ph\n",
			cmd, len, echo, crc, calc, 16, dev->rx, 16,
			dev->rx + len - 16);
		return -EIO;
	}
	memcpy(buf, dev->rx, len);
	return 0;
}

static int icnl_sram_load(struct icnl_dev *dev)
{
	struct device *devp = &dev->spi->dev;
	u8 hwid_raw[4] = {};
	u8 mode_sram = ICNL_BOOT_SRAM;
	__le32 magic, crc_le, size_le;
	u32 hwid = 0, crc_base, fw_crc;
	size_t off;
	int ret, try;

	if (!dev->fw_data || !dev->fw_size)
		return -ENOENT;

	ret = icnl_enter_prog(dev);
	if (ret) {
		dev_err(devp, "enter program mode failed: %d\n", ret);
		return ret;
	}

	if (!icnl_prog_read(dev, ICNL_REG_HWID, hwid_raw, 3)) {
		hwid = hwid_raw[0] | (hwid_raw[1] << 8) |
		       ((u32)hwid_raw[2] << 16);
		dev_info(devp, "program mode hwid %06x %*ph\n",
			 hwid, 3, hwid_raw);
	}

	for (off = 0; off < dev->fw_size; off += ICNL_PROG_CHUNK) {
		size_t chunk = min_t(size_t, ICNL_PROG_CHUNK,
				     dev->fw_size - off);

		ret = icnl_prog_write_checked(dev, off, dev->fw_data + off,
					      chunk);
		if (ret) {
			dev_err(devp, "SRAM verify failed at %zx: %d\n", off, ret);
			return ret;
		}
	}

	fw_crc = icnl_crc32(dev->fw_data, dev->fw_size);
	crc_base = (!hwid || (hwid & 0xfffff0U) == ICNL_HWID_9922C) ?
		   ICNL_CRC_BASE_9922C : ICNL_CRC_BASE_9922;
	magic = cpu_to_le32(ICNL_BOOT_MAGIC);
	crc_le = cpu_to_le32(fw_crc);
	size_le = cpu_to_le32((u32)dev->fw_size);

	ret = icnl_prog_write_checked(dev, crc_base, &magic, 4);
	if (!ret)
		ret = icnl_prog_write_checked(dev, crc_base + 8, &crc_le, 4);
	if (!ret)
		ret = icnl_prog_write_checked(dev, crc_base + 12, &size_le, 4);
	if (ret) {
		dev_err(devp, "SRAM CRC block write failed: %d\n", ret);
		return ret;
	}

	for (try = 0; try < 10; try++) {
		u8 mode = 0;
		int rd_err;

		ret = icnl_prog_write(dev, ICNL_REG_BOOT_WR, &mode_sram, 1);
		if (ret) {
			usleep_range(1500, 2000);
			continue;
		}
		usleep_range(3000, 4000);
		rd_err = icnl_prog_read(dev, ICNL_REG_BOOT_RD, &mode, 1);
		if (rd_err || mode == ICNL_BOOT_SRAM) {
			ret = 0;
			break;
		}
		if (mode == ICNL_BOOT_CRC_ERR) {
			dev_err(devp, "ROM SRAM CRC check failed (%02x)\n", mode);
			return -EIO;
		}
		dev_dbg(devp, "boot write try %d left mode %02x\n",
			try + 1, mode);
		ret = -EIO;
		usleep_range(2000, 3000);
	}
	if (ret) {
		dev_err(devp, "SRAM boot mode switch failed: %d\n", ret);
		return ret;
	}

	msleep(50);
	atomic_inc(&dev->reloads);
	dev_info(devp, "SRAM loaded: %zu bytes, crc32 %08x, base %05x\n",
		 dev->fw_size, fw_crc, crc_base);
	return 0;
}

static int icnl_bringup(struct icnl_dev *dev, bool force)
{
	struct device *devp = &dev->spi->dev;
	u8 id_buf[4] = {};
	u8 ver_buf[4] = {};
	u8 last_rx[9] = {};
	int dl_try, ret = -EIO;

	if (!force) {
		ret = icnl_tcs_read2_retry(dev, ICNL_CMD_FW_ID, id_buf,
					   sizeof(id_buf), ICNL_TCS_RETRIES,
					   true);
		memcpy(last_rx, dev->rx, sizeof(last_rx));
	}

	for (dl_try = 0; dl_try < 3 && ret; dl_try++) {
		if (dev->follower_ok && !READ_ONCE(dev->panel_on))
			return -ECANCELED;

		dev_info(devp, "loading SRAM firmware, try %d, rx %*ph\n",
			 dl_try + 1, 9, last_rx);
		ret = icnl_sram_load(dev);
		if (!ret) {
			ret = icnl_tcs_read2_retry(dev, ICNL_CMD_FW_ID,
						   id_buf, sizeof(id_buf),
						   ICNL_TCS_RETRIES, false);
			memcpy(last_rx, dev->rx, sizeof(last_rx));
			if (ret) {
				u8 mode = 0;

				if (!icnl_prog_read(dev, ICNL_REG_BOOT_RD,
						    &mode, 1))
					dev_warn(devp, "FW_ID failed after SRAM, boot=%02x\n",
						 mode);
			}
		}
		if (ret && dl_try < 2)
			msleep(100);
	}

	if (ret) {
		dev->online = false;
		dev_err(devp, "FW_ID unavailable after SRAM load: %d, rx %*ph\n",
			ret, 9, last_rx);
		return ret;
	}

	dev->fw_id = get_unaligned_le16(id_buf);
	dev->fw_ver = 0;
	if (!icnl_tcs_read2_retry(dev, ICNL_CMD_FW_VER, ver_buf,
				  sizeof(ver_buf), ICNL_TCS_RETRIES, false))
		dev->fw_ver = get_unaligned_le16(ver_buf);

	dev->online = true;
	icnl_irq_on(dev);
	dev_info(devp, "online: fw %04x/%04x, %ux%u, %u slots, irq %d\n",
		 dev->fw_id, dev->fw_ver, dev->max_x, dev->max_y,
		 dev->max_slots, dev->irq);
	return 0;
}

static void icnl_resume_work(struct work_struct *work)
{
	struct icnl_dev *dev = container_of(work, struct icnl_dev, resume);

	if (dev->follower_ok && !READ_ONCE(dev->panel_on))
		return;

	mutex_lock(&dev->lock);
	if (!dev->follower_ok || READ_ONCE(dev->panel_on))
		icnl_bringup(dev, false);
	mutex_unlock(&dev->lock);
}

static irqreturn_t icnl_irq(int irq, void *data)
{
	struct icnl_dev *dev = data;
	u8 info[ICNL_TOUCHINFO_LEN];
	bool saw_rom = false;
	u8 count, i;
	int try, ret = -EIO;

	mutex_lock(&dev->lock);
	if (!dev->online) {
		mutex_unlock(&dev->lock);
		return IRQ_HANDLED;
	}
	atomic_inc(&dev->irq_hits);

	for (try = 0; try < 5; try++) {
		ret = icnl_tcs_read1(dev, ICNL_CMD_TOUCHINFO, info,
				     sizeof(info));
		if (!ret)
			break;
		if (dev->rx[0] == 0x55 && dev->rx[1] == 0x55) {
			saw_rom = true;
			break;
		}
		usleep_range(300, 500);
	}

	if (ret && !saw_rom) {
		ret = icnl_tcs_read2(dev, ICNL_CMD_TOUCHINFO, info,
				     ICNL_TOUCHINFO_LEN - ICNL_TCS_RX_TAIL);
		if (ret && dev->rx[0] == 0x55 && dev->rx[1] == 0x55)
			saw_rom = true;
	}

	if (ret) {
		atomic_inc(&dev->read_fail);
		if (saw_rom) {
			atomic_inc(&dev->esd_hits);
			dev->online = false;
			dev_warn(&dev->spi->dev, "ROM bootloader detected, reloading SRAM\n");
			schedule_work(&dev->resume);
		} else {
			dev_dbg(&dev->spi->dev, "touchinfo read failed: %d\n",
				ret);
		}
		mutex_unlock(&dev->lock);
		return IRQ_HANDLED;
	}

	atomic_inc(&dev->read_ok);
	mutex_unlock(&dev->lock);

	count = info[1];
	if (count > dev->max_slots)
		return IRQ_HANDLED;

	for (i = 0; i < count; i++) {
		const struct icnl_touch *t =
			(const struct icnl_touch *)(info + 2 + i * sizeof(*t));
		bool down = t->event == ICNL_EV_DOWN ||
			    t->event == ICNL_EV_MOVE ||
			    t->event == ICNL_EV_STAY;

		if (t->id >= dev->max_slots)
			continue;

		input_mt_slot(dev->input, t->id);
		input_mt_report_slot_state(dev->input, MT_TOOL_FINGER, down);
		if (!down)
			continue;
		input_report_abs(dev->input, ABS_MT_POSITION_X,
				 get_unaligned_le16(&t->x) / 10);
		input_report_abs(dev->input, ABS_MT_POSITION_Y,
				 get_unaligned_le16(&t->y) / 10);
		input_report_abs(dev->input, ABS_MT_TOUCH_MAJOR, t->pressure);
		input_report_abs(dev->input, ABS_MT_PRESSURE, t->pressure);
	}

	input_mt_sync_frame(dev->input);
	input_sync(dev->input);
	return IRQ_HANDLED;
}

static int icnl_panel_on(struct drm_panel_follower *follower)
{
	struct icnl_dev *dev = container_of(follower, struct icnl_dev, follower);

	WRITE_ONCE(dev->panel_on, true);
	schedule_work(&dev->resume);
	return 0;
}

static int icnl_panel_off(struct drm_panel_follower *follower)
{
	struct icnl_dev *dev = container_of(follower, struct icnl_dev, follower);

	WRITE_ONCE(dev->panel_on, false);
	cancel_work_sync(&dev->resume);

	mutex_lock(&dev->lock);
	dev->online = false;
	icnl_irq_off(dev);
	icnl_drop_touches(dev);
	mutex_unlock(&dev->lock);
	return 0;
}

static const struct drm_panel_follower_funcs icnl_panel_callbacks = {
	.panel_prepared = icnl_panel_on,
	.panel_unpreparing = icnl_panel_off,
};

static ssize_t icnl_status_show(struct file *file, char __user *ubuf,
				size_t len, loff_t *ppos)
{
	struct icnl_dev *dev = file->private_data;
	char buf[384];
	int n;

	n = scnprintf(buf, sizeof(buf),
		      "online=%d follower=%d panel_on=%d irq=%d irq_on=%d\n"
		      "fw_id=%04x fw_ver=%04x spi_hz=%u\n"
		      "irq_hits=%d read_ok=%d read_fail=%d reloads=%d esd=%d\n",
		      dev->online, dev->follower_ok, READ_ONCE(dev->panel_on),
		      dev->irq, dev->irq_on, dev->fw_id, dev->fw_ver,
		      dev->spi->max_speed_hz, atomic_read(&dev->irq_hits),
		      atomic_read(&dev->read_ok), atomic_read(&dev->read_fail),
		      atomic_read(&dev->reloads), atomic_read(&dev->esd_hits));
	return simple_read_from_buffer(ubuf, len, ppos, buf, n);
}

static const struct file_operations icnl_status_fops = {
	.owner = THIS_MODULE,
	.open = simple_open,
	.read = icnl_status_show,
	.llseek = default_llseek,
};

static ssize_t icnl_int_test(struct file *file, const char __user *ubuf,
			     size_t len, loff_t *ppos)
{
	struct icnl_dev *dev = file->private_data;
	u32 pulses = 0, i, ok = 0, missed = 0;
	u8 one = 1, zero = 0;
	int ret, wait;

	ret = kstrtou32_from_user(ubuf, len, 0, &pulses);
	if (ret)
		return ret;
	if (!pulses || pulses > ICNL_INT_MAX_PULSES)
		return -EINVAL;

	mutex_lock(&dev->lock);
	if (!dev->online || !dev->irq_on) {
		mutex_unlock(&dev->lock);
		return -ENODEV;
	}
	ret = icnl_tcs_write2_retry(dev, ICNL_CMD_INT_TEST, &one, 1,
				    ICNL_TCS_RETRIES);
	mutex_unlock(&dev->lock);
	if (ret)
		return ret;

	for (i = 0; i < pulses; i++) {
		int before;

		if (dev->follower_ok && !READ_ONCE(dev->panel_on)) {
			ret = -ECANCELED;
			break;
		}
		before = atomic_read(&dev->irq_hits);

		mutex_lock(&dev->lock);
		if (!dev->online) {
			mutex_unlock(&dev->lock);
			ret = -ENODEV;
			break;
		}
		ret = icnl_tcs_write2_retry(dev, ICNL_CMD_INT_PIN, &zero, 1,
					    ICNL_TCS_RETRIES);
		mutex_unlock(&dev->lock);
		if (ret)
			break;

		for (wait = 0; wait < 80; wait++) {
			if (atomic_read(&dev->irq_hits) != before)
				break;
			usleep_range(200, 300);
		}
		if (atomic_read(&dev->irq_hits) != before)
			ok++;
		else
			missed++;

		mutex_lock(&dev->lock);
		if (!dev->online) {
			mutex_unlock(&dev->lock);
			ret = -ENODEV;
			break;
		}
		ret = icnl_tcs_write2_retry(dev, ICNL_CMD_INT_PIN, &one, 1,
					    ICNL_TCS_RETRIES);
		mutex_unlock(&dev->lock);
		if (ret)
			break;
		usleep_range(100, 150);
		cond_resched();
	}

	mutex_lock(&dev->lock);
	if (dev->online) {
		icnl_tcs_write2_retry(dev, ICNL_CMD_INT_PIN, &one, 1,
				      ICNL_TCS_RETRIES);
		icnl_tcs_write2_retry(dev, ICNL_CMD_INT_TEST, &zero, 1,
				      ICNL_TCS_RETRIES);
	}
	mutex_unlock(&dev->lock);

	dev_info(&dev->spi->dev,
		 "int test: pulses=%u fired=%u missed=%u ok=%d fail=%d err=%d\n",
		 pulses, ok, missed, atomic_read(&dev->read_ok),
		 atomic_read(&dev->read_fail), ret);
	return ret ? ret : len;
}

static const struct file_operations icnl_int_test_fops = {
	.owner = THIS_MODULE,
	.open = simple_open,
	.write = icnl_int_test,
	.llseek = noop_llseek,
};

static void icnl_dbgfs_cleanup(void *data)
{
	debugfs_remove_recursive(data);
}

static void icnl_resume_cleanup(void *data)
{
	struct icnl_dev *dev = data;

	cancel_work_sync(&dev->resume);
}

static int icnl_add_follower(struct icnl_dev *dev)
{
	struct device *devp = &dev->spi->dev;
	int ret;

	dev->follower.funcs = &icnl_panel_callbacks;
	if (!drm_is_panel_follower(devp))
		return 0;

	dev->follower_ok = true;
	ret = devm_drm_panel_add_follower(devp, &dev->follower);
	if (ret) {
		dev->follower_ok = false;
		return ret;
	}
	dev_info(devp, "DRM panel follower registered\n");
	return 0;
}

static int icnl_probe(struct spi_device *spi)
{
	struct device *devp = &spi->dev;
	const struct firmware *fw;
	struct icnl_dev *dev;
	int ret;

	dev = devm_kzalloc(devp, sizeof(*dev), GFP_KERNEL);
	if (!dev)
		return -ENOMEM;

	dev->spi = spi;
	mutex_init(&dev->lock);
	INIT_WORK(&dev->resume, icnl_resume_work);
	spi_set_drvdata(spi, dev);

	spi->mode = SPI_MODE_0;
	spi->bits_per_word = 8;
	if (!spi->max_speed_hz || spi->max_speed_hz > ICNL_SPI_HZ)
		spi->max_speed_hz = ICNL_SPI_HZ;
	ret = spi_setup(spi);
	if (ret)
		return dev_err_probe(devp, ret, "spi_setup failed\n");

	dev->max_x = 1080;
	dev->max_y = 2400;
	dev->max_slots = ICNL_MAX_SLOTS;
	of_property_read_u32(devp->of_node, "touch,x-res", &dev->max_x);
	of_property_read_u32(devp->of_node, "touch,y-res", &dev->max_y);
	of_property_read_u32(devp->of_node, "touch,max-touch-number",
			     &dev->max_slots);
	if (!dev->max_slots || dev->max_slots > ICNL_MAX_SLOTS)
		dev->max_slots = ICNL_MAX_SLOTS;

	dev->irq_gpio = devm_gpiod_get_optional(devp, "touch,irq", GPIOD_IN);
	if (IS_ERR(dev->irq_gpio))
		return dev_err_probe(devp, PTR_ERR(dev->irq_gpio), "touch irq gpio\n");
	if (!dev->irq_gpio) {
		dev->irq_gpio = devm_gpiod_get_optional(devp, "irq", GPIOD_IN);
		if (IS_ERR(dev->irq_gpio))
			return dev_err_probe(devp, PTR_ERR(dev->irq_gpio),
					     "irq gpio\n");
	}

	dev->reset_gpio = devm_gpiod_get_optional(devp, "touch,reset",
						  GPIOD_OUT_HIGH);
	if (IS_ERR(dev->reset_gpio))
		dev->reset_gpio = NULL;

	ret = request_firmware(&fw, ICNL_FW_NAME, devp);
	if (ret)
		return dev_err_probe(devp, ret, "firmware %s missing\n", ICNL_FW_NAME);

	dev->fw_data = devm_kmemdup(devp, fw->data, fw->size, GFP_KERNEL);
	dev->fw_size = fw->size;
	release_firmware(fw);
	if (!dev->fw_data)
		return -ENOMEM;

	dev->input = devm_input_allocate_device(devp);
	if (!dev->input)
		return -ENOMEM;

	dev->input->name = "Chipone ICNL9922C Touchscreen";
	dev->input->id.bustype = BUS_SPI;
	dev->input->dev.parent = devp;
	input_set_abs_params(dev->input, ABS_MT_POSITION_X, 0,
			     dev->max_x - 1, 0, 0);
	input_set_abs_params(dev->input, ABS_MT_POSITION_Y, 0,
			     dev->max_y - 1, 0, 0);
	input_set_abs_params(dev->input, ABS_MT_TOUCH_MAJOR, 0, 255, 0, 0);
	input_set_abs_params(dev->input, ABS_MT_PRESSURE, 0, 255, 0, 0);

	ret = input_mt_init_slots(dev->input, dev->max_slots,
				  INPUT_MT_DIRECT | INPUT_MT_DROP_UNUSED);
	if (ret)
		return ret;
	ret = input_register_device(dev->input);
	if (ret)
		return ret;

	ret = devm_add_action_or_reset(devp, icnl_resume_cleanup, dev);
	if (ret)
		return ret;

	dev->irq = spi->irq;
	if (dev->irq <= 0 && dev->irq_gpio)
		dev->irq = gpiod_to_irq(dev->irq_gpio);
	if (dev->irq > 0) {
		ret = devm_request_threaded_irq(devp, dev->irq, NULL, icnl_irq,
						IRQF_TRIGGER_FALLING |
						IRQF_ONESHOT | IRQF_NO_AUTOEN,
						dev_name(devp), dev);
		if (ret)
			return dev_err_probe(devp, ret, "request irq %d failed\n",
					     dev->irq);
	} else {
		dev_warn(devp, "no valid IRQ\n");
	}

	ret = icnl_add_follower(dev);
	if (ret)
		return dev_err_probe(devp, ret, "panel follower registration failed\n");

	if (dev->follower_ok) {
		flush_work(&dev->resume);
	} else {
		mutex_lock(&dev->lock);
		ret = icnl_bringup(dev, false);
		mutex_unlock(&dev->lock);
		if (ret)
			return ret;
	}

	dev->dbgdir = debugfs_create_dir("icnl9922c_ts", NULL);
	if (!IS_ERR_OR_NULL(dev->dbgdir)) {
		debugfs_create_file("status", 0444, dev->dbgdir, dev,
				    &icnl_status_fops);
		debugfs_create_file("int_pin_test", 0200, dev->dbgdir, dev,
				    &icnl_int_test_fops);
		devm_add_action_or_reset(devp, icnl_dbgfs_cleanup, dev->dbgdir);
	}
	return 0;
}

static const struct of_device_id icnl_of_match[] = {
	{ .compatible = "chipone,icnl9922c" },
	{ .compatible = "touch,spi" },
	{ }
};
MODULE_DEVICE_TABLE(of, icnl_of_match);

static const struct spi_device_id icnl_spi_ids[] = {
	{ "icnl9922c" },
	{ "touch" },
	{ "spi" },
	{ }
};
MODULE_DEVICE_TABLE(spi, icnl_spi_ids);

static struct spi_driver icnl_driver = {
	.probe = icnl_probe,
	.id_table = icnl_spi_ids,
	.driver = {
		.name = "chipone-icnl9922c",
		.of_match_table = icnl_of_match,
	},
};
module_spi_driver(icnl_driver);

MODULE_DESCRIPTION("Chipone ICNL9922C TDDI SPI touchscreen driver");
MODULE_LICENSE("GPL");
