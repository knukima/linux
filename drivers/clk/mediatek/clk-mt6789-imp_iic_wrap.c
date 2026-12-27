// SPDX-License-Identifier: GPL-2.0-only
// Copyright (c) 2026 sysretq0 <sysretq0@proton.me>

#include <linux/clk-provider.h>
#include <linux/platform_device.h>
#include <dt-bindings/clock/mt6789-clk.h>

#include "clk-mtk.h"
#include "clk-gate.h"

static const struct mtk_gate_regs wrap_cg_regs = {
	.sta_ofs = 0xe00,
	.clr_ofs = 0xe04,
	.set_ofs = 0xe08,
};

#define WRAP_CLK(_id, _name, _shift)					\
	GATE_MTK_FLAGS(_id, _name, "ifrao_i2c_pseudo", &wrap_cg_regs,	\
		       _shift, &mtk_clk_gate_ops_setclr, CLK_OPS_PARENT_ENABLE)

static const struct mtk_gate wrap_c_gates[] = {
	WRAP_CLK(CLK_IMPC_AP_CLOCK_I2C3, "imp_iic_wrap_c_i2c3", 0),
	WRAP_CLK(CLK_IMPC_AP_CLOCK_I2C5, "imp_iic_wrap_c_i2c5", 1),
	WRAP_CLK(CLK_IMPC_AP_CLOCK_I2C6, "imp_iic_wrap_c_i2c6", 2),
};

static const struct mtk_gate wrap_w_gates[] = {
	WRAP_CLK(CLK_IMPW_AP_CLOCK_I2C0, "imp_iic_wrap_w_i2c0", 0),
	WRAP_CLK(CLK_IMPW_AP_CLOCK_I2C1, "imp_iic_wrap_w_i2c1", 1),
};

static const struct mtk_gate wrap_en_gates[] = {
	WRAP_CLK(CLK_IMPEN_AP_CLOCK_I2C2, "imp_iic_wrap_en_i2c2", 0),
	WRAP_CLK(CLK_IMPEN_AP_CLOCK_I2C4, "imp_iic_wrap_en_i2c4", 1),
	WRAP_CLK(CLK_IMPEN_AP_CLOCK_I2C8, "imp_iic_wrap_en_i2c8", 2),
	WRAP_CLK(CLK_IMPEN_AP_CLOCK_I2C9, "imp_iic_wrap_en_i2c9", 3),
};

static const struct mtk_gate wrap_n_gates[] = {
	WRAP_CLK(CLK_IMPN_AP_CLOCK_I2C7, "imp_iic_wrap_n_i2c7", 0),
};

#define WRAP_DESC(_gates) {						\
		.clks = _gates,						\
		.num_clks = ARRAY_SIZE(_gates),				\
	}

static const struct mtk_clk_desc wrap_c_desc = WRAP_DESC(wrap_c_gates);
static const struct mtk_clk_desc wrap_w_desc = WRAP_DESC(wrap_w_gates);
static const struct mtk_clk_desc wrap_en_desc = WRAP_DESC(wrap_en_gates);
static const struct mtk_clk_desc wrap_n_desc = WRAP_DESC(wrap_n_gates);

#define WRAP_MATCH(_kind, _desc)					\
	{ .compatible = "mediatek,mt6789-imp_iic_wrap_" _kind,		\
	  .data = &_desc }

static const struct of_device_id wrap_match[] = {
	WRAP_MATCH("c", wrap_c_desc),
	WRAP_MATCH("w", wrap_w_desc),
	WRAP_MATCH("en", wrap_en_desc),
	WRAP_MATCH("n", wrap_n_desc),
	{ }
};
MODULE_DEVICE_TABLE(of, wrap_match);

static struct platform_driver wrap_driver = {
	.probe = mtk_clk_simple_probe,
	.remove = mtk_clk_simple_remove,
	.driver = {
		.name = "clk-mt6789-imp_iic_wrap",
		.of_match_table = wrap_match,
	},
};
builtin_platform_driver(wrap_driver);

MODULE_DESCRIPTION("MediaTek MT6789 I2C wrapper clock driver");
MODULE_LICENSE("GPL");
