// SPDX-License-Identifier: GPL-2.0-only
// Copyright (c) 2022 MediaTek Inc.
// Author: Owen Chen <owen.chen@mediatek.com>

#include <linux/clk-provider.h>
#include <linux/platform_device.h>
#include <dt-bindings/clock/mt6789-clk.h>

#include "clk-mtk.h"
#include "clk-pll.h"

#define MT6789_PLL_MAX		(3800UL * MHZ)
#define MT6789_PLL_MIN		(1500UL * MHZ)
#define MT6789_INT_BITS		8

#define PLL_ENTRY(_id, _name, _reg, _pwr, _mask, _flags, _rst,	\
		  _pcwbits, _pd_reg, _pd_shift, _tun_reg,		\
		  _tun_en_reg, _tun_en_bit, _pcw_reg) {			\
		.id = _id,						\
		.name = _name,						\
		.reg = _reg,						\
		.pwr_reg = _pwr,					\
		.en_mask = _mask,					\
		.flags = _flags,					\
		.rst_bar_mask = _rst,					\
		.fmax = MT6789_PLL_MAX,					\
		.fmin = MT6789_PLL_MIN,					\
		.pcwbits = _pcwbits,					\
		.pcwibits = MT6789_INT_BITS,				\
		.pd_reg = _pd_reg,					\
		.pd_shift = _pd_shift,					\
		.tuner_reg = _tun_reg,					\
		.tuner_en_reg = _tun_en_reg,				\
		.tuner_en_bit = _tun_en_bit,				\
		.pcw_reg = _pcw_reg,					\
	}

#define PLL_SIMPLE(_id, _name, _reg, _mask, _flags, _rst)		\
	PLL_ENTRY(_id, _name, _reg, (_reg) + 0x0c, _mask, _flags, _rst,	\
		  22, (_reg) + 4, 24, 0, 0, 0, (_reg) + 4)

static const struct mtk_pll_data mt6789_plls[] = {
	PLL_SIMPLE(CLK_APMIXED_ARMPLL_LL, "armpll_ll", 0x0208, 0, PLL_AO, BIT(0)),
	PLL_SIMPLE(CLK_APMIXED_ARMPLL_BL0, "armpll_bl0", 0x0218, 0, PLL_AO, BIT(0)),
	PLL_SIMPLE(CLK_APMIXED_CCIPLL, "ccipll", 0x0258, 0, PLL_AO, BIT(0)),
	PLL_SIMPLE(CLK_APMIXED_MPLL, "mpll", 0x0390, 0, PLL_AO, BIT(0)),
	PLL_SIMPLE(CLK_APMIXED_MAINPLL, "mainpll", 0x0340, 0xff000000,
		   HAVE_RST_BAR | PLL_AO, BIT(23)),
	PLL_SIMPLE(CLK_APMIXED_UNIVPLL, "univpll", 0x0308, 0xff000000,
		   HAVE_RST_BAR, BIT(23)),
	PLL_SIMPLE(CLK_APMIXED_MSDCPLL, "msdcpll", 0x0350, 0, 0, BIT(0)),
	PLL_SIMPLE(CLK_APMIXED_MMPLL, "mmpll", 0x0360, 0xff000000,
		   HAVE_RST_BAR, BIT(23)),
	PLL_SIMPLE(CLK_APMIXED_NPUPLL, "npupll", 0x03b4, 0xff000000, 0, BIT(0)),
	PLL_SIMPLE(CLK_APMIXED_MFGPLL, "mfgpll", 0x0268, 0, 0, BIT(0)),
	PLL_SIMPLE(CLK_APMIXED_TVDPLL, "tvdpll", 0x0380, 0, 0, BIT(0)),
	PLL_ENTRY(CLK_APMIXED_APLL1, "apll1", 0x0318, 0x0328, 0, 0, BIT(0),
		  32, 0x031c, 24, 0x0040, 0x000c, 0, 0x0320),
	PLL_ENTRY(CLK_APMIXED_APLL2, "apll2", 0x032c, 0x033c, 0, 0, BIT(0),
		  32, 0x0330, 24, 0x0044, 0x000c, 5, 0x0334),
	{
		.id = CLK_APMIXED_USBPLL,
		.name = "usbpll",
		.reg = 0x03c4,
		.pwr_reg = 0x03cc,
		.en_reg = 0x03cc,
		.pll_en_bit = 2,
		.flags = HAVE_RST_BAR,
		.rst_bar_mask = BIT(23),
		.fmax = MT6789_PLL_MAX,
		.fmin = MT6789_PLL_MIN,
		.pcwbits = 22,
		.pcwibits = MT6789_INT_BITS,
		.pd_reg = 0x03c4,
		.pd_shift = 24,
		.pcw_reg = 0x03c4,
	},
};

static int mt6789_apmixed_probe(struct platform_device *pdev)
{
	struct clk_hw_onecell_data *data;
	int err;

	data = mtk_alloc_clk_data(CLK_APMIXED_NR_CLK);
	if (!data)
		return -ENOMEM;

	err = mtk_clk_register_plls(&pdev->dev, mt6789_plls,
				    ARRAY_SIZE(mt6789_plls), data);
	if (err)
		goto err_free;

	err = of_clk_add_hw_provider(pdev->dev.of_node, of_clk_hw_onecell_get, data);
	if (err) {
		mtk_clk_unregister_plls(mt6789_plls, ARRAY_SIZE(mt6789_plls), data);
		goto err_free;
	}

	platform_set_drvdata(pdev, data);
	return 0;

err_free:
	mtk_free_clk_data(data);
	return err;
}

static void mt6789_apmixed_remove(struct platform_device *pdev)
{
	struct clk_hw_onecell_data *data = platform_get_drvdata(pdev);

	of_clk_del_provider(pdev->dev.of_node);
	mtk_clk_unregister_plls(mt6789_plls, ARRAY_SIZE(mt6789_plls), data);
	mtk_free_clk_data(data);
}

static const struct of_device_id mt6789_apmixed_match[] = {
	{ .compatible = "mediatek,mt6789-apmixedsys" },
	{ }
};
MODULE_DEVICE_TABLE(of, mt6789_apmixed_match);

static struct platform_driver mt6789_apmixed_driver = {
	.probe = mt6789_apmixed_probe,
	.remove = mt6789_apmixed_remove,
	.driver = {
		.name = "clk-mt6789-apmixed",
		.of_match_table = mt6789_apmixed_match,
	},
};
builtin_platform_driver(mt6789_apmixed_driver);

MODULE_DESCRIPTION("MediaTek MT6789 apmixedsys clock driver");
MODULE_LICENSE("GPL");
