// SPDX-License-Identifier: GPL-2.0-only
// Copyright (c) 2022 MediaTek Inc.
// Copyright (c) 2026 sysretq0

#include <linux/cleanup.h>
#include <linux/clk-provider.h>
#include <linux/io.h>
#include <linux/module.h>
#include <linux/platform_device.h>
#include <linux/spinlock.h>

#include <dt-bindings/clock/mt6789-clk.h>

#define MFG_CG_CON			0x00
#define MFG_CG_SET			0x04
#define MFG_CG_CLR			0x08
#define MFG_CG_BG3D			BIT(0)

#define MFG_ASYNC_CON			0x20
#define MFG_ASYNC_CON_CG_MASK		GENMASK(25, 22)
#define MFG_ASYNC_CON1			0x24
#define MFG_ASYNC_CON1_FAXI		BIT(0)
#define MFG_GLOBAL_CON			0xb0
#define MFG_GLOBAL_CON_CLR_MASK		(BIT(8) | BIT(9) | BIT(10))
#define MFG_GLOBAL_CON_NO_CLR_GATE	BIT(19)
#define MFG_QCHANNEL_CON		0xb4
#define MFG_QCHANNEL_CON_EN		BIT(4)
#define MFG_I2M_PROT_CFG		0xf60
#define MFG_I2M_PROT_GPM_EN		BIT(0)

struct mfg_gate {
	struct clk_hw hw;
	void __iomem *base;
	spinlock_t lock;
	bool on;
};

static inline struct mfg_gate *hw_to_mfg_gate(struct clk_hw *hw)
{
	return container_of(hw, struct mfg_gate, hw);
}

// Re-apply external CG/AXI settings lost when the MFG domain cycles:
// MFG1 power-off clears MFG_TOP_CONFIG, so do this after enabling BG3D.
static void mfg_setup_external(struct mfg_gate *mfg)
{
	void __iomem *base = mfg->base;
	u32 val;

	val = readl(base + MFG_ASYNC_CON) | MFG_ASYNC_CON_CG_MASK;
	writel(val, base + MFG_ASYNC_CON);

	val = readl(base + MFG_GLOBAL_CON);
	val = (val & ~MFG_GLOBAL_CON_CLR_MASK) | MFG_GLOBAL_CON_NO_CLR_GATE;
	writel(val, base + MFG_GLOBAL_CON);

	val = readl(base + MFG_QCHANNEL_CON) | MFG_QCHANNEL_CON_EN;
	writel(val, base + MFG_QCHANNEL_CON);

	val = readl(base + MFG_ASYNC_CON1) | MFG_ASYNC_CON1_FAXI;
	writel(val, base + MFG_ASYNC_CON1);

	val = readl(base + MFG_I2M_PROT_CFG) | MFG_I2M_PROT_GPM_EN;
	writel(val, base + MFG_I2M_PROT_CFG);
}

static int mfg_gate_enable(struct clk_hw *hw)
{
	struct mfg_gate *mfg = hw_to_mfg_gate(hw);

	guard(spinlock_irqsave)(&mfg->lock);
	writel(MFG_CG_BG3D, mfg->base + MFG_CG_CLR);
	mfg_setup_external(mfg);
	mfg->on = true;
	return 0;
}

static void mfg_gate_disable(struct clk_hw *hw)
{
	struct mfg_gate *mfg = hw_to_mfg_gate(hw);

	guard(spinlock_irqsave)(&mfg->lock);
	mfg->on = false;
	writel(MFG_CG_BG3D, mfg->base + MFG_CG_SET);
}

static int mfg_gate_is_on(struct clk_hw *hw)
{
	struct mfg_gate *mfg = hw_to_mfg_gate(hw);

	guard(spinlock_irqsave)(&mfg->lock);
	if (!mfg->on)
		return 0;
	return !(readl(mfg->base + MFG_CG_CON) & MFG_CG_BG3D);
}

static const struct clk_ops mfg_gate_ops = {
	.enable = mfg_gate_enable,
	.disable = mfg_gate_disable,
	.is_enabled = mfg_gate_is_on,
};

static const struct clk_parent_data mfg_gate_parent = {
	.name = "mfg_pll_sel",
};

static int mfg_gate_probe(struct platform_device *pdev)
{
	struct device *dev = &pdev->dev;
	struct clk_hw_onecell_data *data;
	struct mfg_gate *mfg;
	struct clk_init_data init = {
		.name = "mfgcfg_bg3d",
		.ops = &mfg_gate_ops,
		.parent_data = &mfg_gate_parent,
		.num_parents = 1,
		.flags = CLK_SET_RATE_PARENT,
	};
	int err;

	mfg = devm_kzalloc_obj(dev, *mfg);
	if (!mfg)
		return -ENOMEM;

	mfg->base = devm_platform_ioremap_resource(pdev, 0);
	if (IS_ERR(mfg->base))
		return PTR_ERR(mfg->base);

	spin_lock_init(&mfg->lock);
	mfg->hw.init = &init;
	err = devm_clk_hw_register(dev, &mfg->hw);
	if (err)
		return err;

	data = devm_kzalloc_flex(dev, *data, hws, CLK_MFGCFG_NR_CLK);
	if (!data)
		return -ENOMEM;

	data->num = CLK_MFGCFG_NR_CLK;
	data->hws[CLK_MFGCFG_BG3D] = &mfg->hw;
	return devm_of_clk_add_hw_provider(dev, of_clk_hw_onecell_get, data);
}

static const struct of_device_id mfg_gate_match[] = {
	{ .compatible = "mediatek,mt6789-mfgcfg" },
	{ }
};
MODULE_DEVICE_TABLE(of, mfg_gate_match);

static struct platform_driver mfg_gate_driver = {
	.probe = mfg_gate_probe,
	.driver = {
		.name = "clk-mt6789-mfgcfg",
		.of_match_table = mfg_gate_match,
	},
};
module_platform_driver(mfg_gate_driver);

MODULE_DESCRIPTION("MediaTek MT6789 GPU MFGCFG clock driver");
MODULE_LICENSE("GPL");
