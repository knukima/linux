// SPDX-License-Identifier: GPL-2.0-only
// Copyright (c) 2022 MediaTek Inc.
// Author: Owen Chen <owen.chen@mediatek.com>

#include <linux/clk-provider.h>
#include <linux/platform_device.h>
#include <dt-bindings/clock/mt6789-clk.h>
#include <dt-bindings/reset/mt6789-resets.h>

#include "clk-gate.h"
#include "clk-mtk.h"
#include "reset.h"

static const struct mtk_gate_regs ifrao_regs[] = {
	[0] = { .set_ofs = 0x80, .clr_ofs = 0x84, .sta_ofs = 0x90 },
	[1] = { .set_ofs = 0x88, .clr_ofs = 0x8c, .sta_ofs = 0x94 },
	[2] = { .set_ofs = 0xa4, .clr_ofs = 0xa8, .sta_ofs = 0xac },
	[3] = { .set_ofs = 0xc0, .clr_ofs = 0xc4, .sta_ofs = 0xc8 },
	[4] = { .set_ofs = 0xe0, .clr_ofs = 0xe4, .sta_ofs = 0xe8 },
	[5] = { .set_ofs = 0xd0, .clr_ofs = 0xd4, .sta_ofs = 0xd8 },
};

#define IFRAO_GATE_FLAG(_bank, _id, _name, _parent, _shift, _flags)	\
	GATE_MTK_FLAGS(_id, _name, _parent, &ifrao_regs[_bank], _shift,	\
		       &mtk_clk_gate_ops_setclr, _flags)

#define IFRAO_GATE(_bank, _id, _name, _parent, _shift)			\
	IFRAO_GATE_FLAG(_bank, _id, _name, _parent, _shift, 0)

static const struct mtk_gate mt6789_ifrao_gates[] = {
	IFRAO_GATE(0, CLK_IFRAO_PMIC_TMR, "ifrao_pmic_tmr", "top_pwrap_ulposc", 0),
	IFRAO_GATE(0, CLK_IFRAO_PMIC_AP, "ifrao_pmic_ap", "top_pwrap_ulposc", 1),
	IFRAO_GATE(0, CLK_IFRAO_GCE, "ifrao_gce", "top_axi", 8),
	IFRAO_GATE(0, CLK_IFRAO_GCE2, "ifrao_gce2", "top_axi", 9),
	IFRAO_GATE(0, CLK_IFRAO_THERM, "ifrao_therm", "top_axi", 10),
	IFRAO_GATE(0, CLK_IFRAO_I2C_PSEUDO, "ifrao_i2c_pseudo", "top_i2c", 11),
	IFRAO_GATE(0, CLK_IFRAO_APDMA_PSEUDO, "ifrao_apdma_pseudo", "top_axi", 12),
	IFRAO_GATE(0, CLK_IFRAO_PWM_HCLK, "ifrao_pwm_hclk", "top_axi", 15),
	IFRAO_GATE(0, CLK_IFRAO_PWM1, "ifrao_pwm1", "top_pwm", 16),
	IFRAO_GATE(0, CLK_IFRAO_PWM2, "ifrao_pwm2", "top_pwm", 17),
	IFRAO_GATE(0, CLK_IFRAO_PWM3, "ifrao_pwm3", "top_pwm", 18),
	IFRAO_GATE(0, CLK_IFRAO_PWM4, "ifrao_pwm4", "top_pwm", 19),
	IFRAO_GATE(0, CLK_IFRAO_PWM, "ifrao_pwm", "top_pwm", 21),
	IFRAO_GATE(0, CLK_IFRAO_UART0, "ifrao_uart0", "top_uart", 22),
	IFRAO_GATE(0, CLK_IFRAO_UART1, "ifrao_uart1", "top_uart", 23),
	IFRAO_GATE(0, CLK_IFRAO_UART2, "ifrao_uart2", "top_uart", 24),
	IFRAO_GATE(0, CLK_IFRAO_UART3, "ifrao_uart3", "top_uart", 25),
	IFRAO_GATE(0, CLK_IFRAO_GCE_26M, "ifrao_gce_26m", "top_axi", 27),
	IFRAO_GATE(0, CLK_IFRAO_BTIF, "ifrao_btif", "top_axi", 31),
	IFRAO_GATE(1, CLK_IFRAO_SPI0, "ifrao_spi0", "top_spi", 1),
	IFRAO_GATE(1, CLK_IFRAO_MSDC0, "ifrao_msdc0", "top_axi", 2),
	IFRAO_GATE(1, CLK_IFRAO_MSDC1, "ifrao_msdc1", "top_axi", 4),
	IFRAO_GATE(1, CLK_IFRAO_MSDC0_SRC, "ifrao_msdc0_clk", "top_msdc50_0", 6),
	IFRAO_GATE(1, CLK_IFRAO_AUXADC, "ifrao_auxadc", "f26m", 10),
	IFRAO_GATE_FLAG(1, CLK_IFRAO_CPUM, "ifrao_cpum", "top_axi", 11,
			     CLK_IS_CRITICAL),
	IFRAO_GATE(1, CLK_IFRAO_CCIF1_AP, "ifrao_ccif1_ap", "top_axi", 12),
	IFRAO_GATE(1, CLK_IFRAO_CCIF1_MD, "ifrao_ccif1_md", "top_axi", 13),
	IFRAO_GATE(1, CLK_IFRAO_AUXADC_MD, "ifrao_auxadc_md", "f26m", 14),
	IFRAO_GATE(1, CLK_IFRAO_MSDC1_SRC, "ifrao_msdc1_clk", "top_msdc30_1", 16),
	IFRAO_GATE(1, CLK_IFRAO_MSDC0_AES, "ifrao_msdc0_aes_clk", "top_msdc50_0", 17),
	IFRAO_GATE(1, CLK_IFRAO_CCIF_AP, "ifrao_ccif_ap", "top_axi", 23),
	IFRAO_GATE(1, CLK_IFRAO_DEBUGSYS, "ifrao_debugsys", "top_axi", 24),
	IFRAO_GATE(1, CLK_IFRAO_AUDIO, "ifrao_audio", "top_axi", 25),
	IFRAO_GATE(1, CLK_IFRAO_CCIF_MD, "ifrao_ccif_md", "top_axi", 26),
	IFRAO_GATE(2, CLK_IFRAO_SSUSB, "ifrao_ssusb", "top_usb", 1),
	IFRAO_GATE(2, CLK_IFRAO_DISP_PWM, "ifrao_disp_pwm", "top_disp_pwm", 2),
	IFRAO_GATE(2, CLK_IFRAO_CLDMA_BCLK, "ifrao_cldmabclk", "top_axi", 3),
	IFRAO_GATE(2, CLK_IFRAO_AUDIO_26M_BCLK, "ifrao_audio26m", "f26m", 4),
	IFRAO_GATE(2, CLK_IFRAO_SPI1, "ifrao_spi1", "top_spi", 6),
	IFRAO_GATE(2, CLK_IFRAO_SPI2, "ifrao_spi2", "top_spi", 9),
	IFRAO_GATE(2, CLK_IFRAO_SPI3, "ifrao_spi3", "top_spi", 10),
	IFRAO_GATE(2, CLK_IFRAO_UNIPRO_SYSCLK, "ifrao_unipro_sysclk", "top_ufs", 11),
	IFRAO_GATE(2, CLK_IFRAO_UNIPRO_TICK, "ifrao_unipro_tick", "f26m", 12),
	IFRAO_GATE(2, CLK_IFRAO_UFS_SAP_BCLK, "ifrao_u_bclk", "f26m", 13),
	IFRAO_GATE(2, CLK_IFRAO_SPI4, "ifrao_spi4", "top_spi", 25),
	IFRAO_GATE(2, CLK_IFRAO_SPI5, "ifrao_spi5", "top_spi", 26),
	IFRAO_GATE(2, CLK_IFRAO_CQ_DMA, "ifrao_cq_dma", "top_axi", 27),
	IFRAO_GATE(2, CLK_IFRAO_UFS, "ifrao_ufs", "top_ufs", 28),
	IFRAO_GATE(2, CLK_IFRAO_UFS_AES, "ifrao_u_aes", "top_aes_ufsfde", 29),
	IFRAO_GATE(3, CLK_IFRAO_AP_MSDC0, "ifrao_ap_msdc0", "top_msdc50_0", 7),
	IFRAO_GATE(3, CLK_IFRAO_MD_MSDC0, "ifrao_md_msdc0", "top_msdc50_0", 8),
	IFRAO_GATE(3, CLK_IFRAO_CCIF5_MD, "ifrao_ccif5_md", "top_axi", 10),
	IFRAO_GATE(3, CLK_IFRAO_CCIF2_AP, "ifrao_ccif2_ap", "top_axi", 16),
	IFRAO_GATE(3, CLK_IFRAO_CCIF2_MD, "ifrao_ccif2_md", "top_axi", 17),
	IFRAO_GATE(3, CLK_IFRAO_FBIST2FPC, "ifrao_fbist2fpc", "top_msdc50_0", 24),
	IFRAO_GATE(3, CLK_IFRAO_DPMAIF_MAIN, "ifrao_dpmaif_main", "top_dpmaif_main", 26),
	IFRAO_GATE(3, CLK_IFRAO_CCIF4_AP, "ifrao_ccif4_ap", "top_axi", 28),
	IFRAO_GATE(3, CLK_IFRAO_CCIF4_MD, "ifrao_ccif4_md", "top_axi", 29),
	IFRAO_GATE(3, CLK_IFRAO_SPI6_CK, "ifrao_spi6_ck", "top_spi", 30),
	IFRAO_GATE(3, CLK_IFRAO_SPI7_CK, "ifrao_spi7_ck", "top_spi", 31),
	IFRAO_GATE_FLAG(4, CLK_IFRAO_66MP_BUS_MCLK_CKP, "ifrao_66mp_mclkp", "top_axi", 2,
			     CLK_IS_CRITICAL),
	IFRAO_GATE(5, CLK_IFRAO_AP_DMA, "ifrao_ap_dma", "top_apdma", 31),
};

static u16 ifrao_rst_ofs[] = {
	INFRA_RST0_SET_OFFSET,
	INFRA_RST1_SET_OFFSET,
	INFRA_RST2_SET_OFFSET,
	INFRA_RST3_SET_OFFSET,
	INFRA_RST4_SET_OFFSET,
};

static u16 ifrao_rst_map[] = {
	[MT6789_INFRA_RST0_THERM_CTRL_SWRST]	= 0 * RST_NR_PER_BANK + 0,
	[MT6789_INFRA_RST1_UFS_SWRST]		= 1 * RST_NR_PER_BANK + 15,
	[MT6789_INFRA_RST2_UFS_UNIPRO_SWRST]	= 2 * RST_NR_PER_BANK + 7,
	[MT6789_INFRA_RST3_UFS_AES_SWRST]	= 3 * RST_NR_PER_BANK + 21,
};

static struct mtk_clk_rst_desc ifrao_rst_desc = {
	.version = MTK_RST_SET_CLR,
	.rst_bank_ofs = ifrao_rst_ofs,
	.rst_bank_nr = ARRAY_SIZE(ifrao_rst_ofs),
	.rst_idx_map = ifrao_rst_map,
	.rst_idx_map_nr = ARRAY_SIZE(ifrao_rst_map),
};

static int mt6789_infra_probe(struct platform_device *pdev)
{
	struct clk_hw_onecell_data *data;
	struct device *dev = &pdev->dev;
	int err;

	data = mtk_alloc_clk_data(CLK_IFRAO_NR_CLK);
	if (!data)
		return -ENOMEM;

	err = mtk_clk_register_gates(dev, dev->of_node, mt6789_ifrao_gates,
				     ARRAY_SIZE(mt6789_ifrao_gates), data);
	if (err)
		goto err_free;

	err = mtk_register_reset_controller_with_dev(dev, &ifrao_rst_desc);
	if (err)
		goto err_unreg;

	err = of_clk_add_hw_provider(dev->of_node, of_clk_hw_onecell_get, data);
	if (err)
		goto err_unreg;

	platform_set_drvdata(pdev, data);
	return 0;

err_unreg:
	mtk_clk_unregister_gates(mt6789_ifrao_gates,
				 ARRAY_SIZE(mt6789_ifrao_gates), data);
err_free:
	mtk_free_clk_data(data);
	return err;
}

static void mt6789_infra_remove(struct platform_device *pdev)
{
	struct clk_hw_onecell_data *data = platform_get_drvdata(pdev);

	of_clk_del_provider(pdev->dev.of_node);
	mtk_clk_unregister_gates(mt6789_ifrao_gates,
				 ARRAY_SIZE(mt6789_ifrao_gates), data);
	mtk_free_clk_data(data);
}

static const struct of_device_id mt6789_infra_match[] = {
	{ .compatible = "mediatek,mt6789-infracfg_ao" },
	{ }
};
MODULE_DEVICE_TABLE(of, mt6789_infra_match);

static struct platform_driver mt6789_infra_driver = {
	.probe = mt6789_infra_probe,
	.remove = mt6789_infra_remove,
	.driver = {
		.name = "clk-mt6789-infra-ao",
		.of_match_table = mt6789_infra_match,
	},
};
builtin_platform_driver(mt6789_infra_driver);

MODULE_DESCRIPTION("MediaTek MT6789 infracfg clock driver");
MODULE_LICENSE("GPL");
