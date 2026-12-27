// SPDX-License-Identifier: GPL-2.0-only
// Copyright (c) 2022 MediaTek Inc.
// Author: Owen Chen <owen.chen@mediatek.com>

#include <linux/clk.h>
#include <linux/clk-provider.h>
#include <linux/delay.h>
#include <linux/io.h>
#include <linux/platform_device.h>
#include <dt-bindings/clock/mt6789-clk.h>

#include "clk-mtk.h"
#include "clk-mux.h"

#define TOP_FACTOR(_id, _name, _parent, _div)				\
	FACTOR(_id, _name, _parent, 1, _div)

#define TOP_MUX(_id, _name, _parent, _reg, _shift, _width, _upd, _ub)	\
	MUX_CLR_SET_UPD(_id, _name, _parent, _reg, (_reg) + 4,		\
			(_reg) + 8, _shift, _width, _upd, _ub)

#define TOP_MUX_GATE(_id, _name, _parent, _reg, _shift, _width, _gate,	\
		     _upd, _ub)						\
	MUX_GATE_CLR_SET_UPD(_id, _name, _parent, _reg, (_reg) + 4,	\
			     (_reg) + 8, _shift, _width, _gate, _upd, _ub)

#define TOP_MUX_GATE_F(_id, _name, _parent, _reg, _shift, _width, _gate, \
		       _upd, _ub, _flags)				\
	MUX_GATE_CLR_SET_UPD_FLAGS(_id, _name, _parent, _reg,		\
				   (_reg) + 4, (_reg) + 8, _shift,	\
				   _width, _gate, _upd, _ub, _flags)

#define TOP_MUX_BARE(_id, _name, _parent, _reg, _shift, _width)		\
	MUX_CLR_SET(_id, _name, _parent, _reg, (_reg) + 4, (_reg) + 8,	\
		    _shift, _width)

static DEFINE_SPINLOCK(top_clk_lock);

static const struct mtk_fixed_factor top_factors[] = {
	TOP_FACTOR(CLK_TOP_MFGPLL, "mfgpll_ck", "mfgpll", 1),
	TOP_FACTOR(CLK_TOP_MAINPLL_D4, "mainpll_d4", "mainpll", 4),
	TOP_FACTOR(CLK_TOP_MAINPLL_D4_D2, "mainpll_d4_d2", "mainpll", 8),
	TOP_FACTOR(CLK_TOP_MAINPLL_D4_D4, "mainpll_d4_d4", "mainpll", 16),
	TOP_FACTOR(CLK_TOP_MAINPLL_D4_D8, "mainpll_d4_d8", "mainpll", 32),
	TOP_FACTOR(CLK_TOP_MAINPLL_D4_D16, "mainpll_d4_d16", "mainpll", 64),
	TOP_FACTOR(CLK_TOP_MAINPLL_D5, "mainpll_d5", "mainpll", 5),
	TOP_FACTOR(CLK_TOP_MAINPLL_D5_D2, "mainpll_d5_d2", "mainpll", 10),
	TOP_FACTOR(CLK_TOP_MAINPLL_D5_D4, "mainpll_d5_d4", "mainpll", 20),
	TOP_FACTOR(CLK_TOP_MAINPLL_D5_D8, "mainpll_d5_d8", "mainpll", 40),
	TOP_FACTOR(CLK_TOP_MAINPLL_D6, "mainpll_d6", "mainpll", 6),
	TOP_FACTOR(CLK_TOP_MAINPLL_D6_D2, "mainpll_d6_d2", "mainpll", 12),
	TOP_FACTOR(CLK_TOP_MAINPLL_D6_D4, "mainpll_d6_d4", "mainpll", 24),
	TOP_FACTOR(CLK_TOP_MAINPLL_D7, "mainpll_d7", "mainpll", 7),
	TOP_FACTOR(CLK_TOP_MAINPLL_D7_D2, "mainpll_d7_d2", "mainpll", 14),
	TOP_FACTOR(CLK_TOP_MAINPLL_D7_D4, "mainpll_d7_d4", "mainpll", 28),
	TOP_FACTOR(CLK_TOP_MAINPLL_D7_D8, "mainpll_d7_d8", "mainpll", 56),
	TOP_FACTOR(CLK_TOP_MAINPLL_D9, "mainpll_d9", "mainpll", 9),
	TOP_FACTOR(CLK_TOP_UNIVPLL_D4, "univpll_d4", "univpll", 4),
	TOP_FACTOR(CLK_TOP_UNIVPLL_D4_D2, "univpll_d4_d2", "univpll", 8),
	TOP_FACTOR(CLK_TOP_UNIVPLL_D4_D4, "univpll_d4_d4", "univpll", 16),
	TOP_FACTOR(CLK_TOP_UNIVPLL_D4_D8, "univpll_d4_d8", "univpll", 32),
	TOP_FACTOR(CLK_TOP_UNIVPLL_D5, "univpll_d5", "univpll", 5),
	TOP_FACTOR(CLK_TOP_UNIVPLL_D5_D2, "univpll_d5_d2", "univpll", 10),
	TOP_FACTOR(CLK_TOP_UNIVPLL_D5_D4, "univpll_d5_d4", "univpll", 20),
	TOP_FACTOR(CLK_TOP_UNIVPLL_D6, "univpll_d6", "univpll", 6),
	TOP_FACTOR(CLK_TOP_UNIVPLL_D6_D2, "univpll_d6_d2", "univpll", 12),
	TOP_FACTOR(CLK_TOP_UNIVPLL_D6_D4, "univpll_d6_d4", "univpll", 24),
	TOP_FACTOR(CLK_TOP_UNIVPLL_D6_D8, "univpll_d6_d8", "univpll", 48),
	TOP_FACTOR(CLK_TOP_UNIVPLL_D6_D16, "univpll_d6_d16", "univpll", 96),
	TOP_FACTOR(CLK_TOP_UNIVPLL_D7, "univpll_d7", "univpll", 7),
	TOP_FACTOR(CLK_TOP_UNIVPLL_192M_D2, "univpll_192m_d2", "univpll", 26),
	TOP_FACTOR(CLK_TOP_UNIVPLL_192M_D4, "univpll_192m_d4", "univpll", 52),
	TOP_FACTOR(CLK_TOP_UNIVPLL_192M_D8, "univpll_192m_d8", "univpll", 104),
	TOP_FACTOR(CLK_TOP_UNIVPLL_192M_D16, "univpll_192m_d16", "univpll", 208),
	TOP_FACTOR(CLK_TOP_UNIVPLL_192M_D32, "univpll_192m_d32", "univpll", 416),
	TOP_FACTOR(CLK_TOP_APLL1, "apll1_ck", "apll1", 1),
	TOP_FACTOR(CLK_TOP_APLL1_D2, "apll1_d2", "apll1", 2),
	TOP_FACTOR(CLK_TOP_APLL1_D4, "apll1_d4", "apll1", 4),
	TOP_FACTOR(CLK_TOP_APLL1_D8, "apll1_d8", "apll1", 8),
	TOP_FACTOR(CLK_TOP_APLL2, "apll2_ck", "apll2", 1),
	TOP_FACTOR(CLK_TOP_APLL2_D2, "apll2_d2", "apll2", 2),
	TOP_FACTOR(CLK_TOP_APLL2_D4, "apll2_d4", "apll2", 4),
	TOP_FACTOR(CLK_TOP_APLL2_D8, "apll2_d8", "apll2", 8),
	TOP_FACTOR(CLK_TOP_MMPLL_D4_D2, "mmpll_d4_d2", "mmpll", 8),
	TOP_FACTOR(CLK_TOP_MMPLL_D5_D2, "mmpll_d5_d2", "mmpll", 12),
	TOP_FACTOR(CLK_TOP_MMPLL_D6, "mmpll_d6", "mmpll", 6),
	TOP_FACTOR(CLK_TOP_MMPLL_D6_D2, "mmpll_d6_d2", "mmpll", 12),
	TOP_FACTOR(CLK_TOP_MMPLL_D7, "mmpll_d7", "mmpll", 7),
	TOP_FACTOR(CLK_TOP_MMPLL_D9, "mmpll_d9", "mmpll", 9),
	TOP_FACTOR(CLK_TOP_NPUPLL, "npupll_ck", "npupll", 1),
	TOP_FACTOR(CLK_TOP_TVDPLL, "tvdpll_ck", "tvdpll", 1),
	TOP_FACTOR(CLK_TOP_MSDCPLL, "msdcpll_ck", "msdcpll", 1),
	TOP_FACTOR(CLK_TOP_MSDCPLL_D2, "msdcpll_d2", "msdcpll", 2),
	TOP_FACTOR(CLK_TOP_MSDCPLL_D4, "msdcpll_d4", "msdcpll", 4),
	TOP_FACTOR(CLK_TOP_CLKRTC, "clkrtc", "clk32k", 1),
	TOP_FACTOR(CLK_TOP_TCK_26M_MX9, "tck_26m_mx9", "clk26m", 1),
	TOP_FACTOR(CLK_TOP_F26M_CK_D2, "f26m_d2", "clk26m", 2),
	TOP_FACTOR(CLK_TOP_OSC_D2, "osc_d2", "ulposc", 2),
	TOP_FACTOR(CLK_TOP_OSC_D4, "osc_d4", "ulposc", 4),
	TOP_FACTOR(CLK_TOP_OSC_D8, "osc_d8", "ulposc", 8),
	TOP_FACTOR(CLK_TOP_OSC_D16, "osc_d16", "ulposc", 16),
	TOP_FACTOR(CLK_TOP_OSC_D10, "osc_d10", "ulposc", 10),
	TOP_FACTOR(CLK_TOP_OSC_D20, "osc_d20", "ulposc", 20),
	TOP_FACTOR(CLK_TOP_F26M, "f26m", "clk26m", 1),
	TOP_FACTOR(CLK_TOP_AXI, "top_axi", "axi_sel", 1),
	TOP_FACTOR(CLK_TOP_DISP, "top_disp", "disp_sel", 1),
	TOP_FACTOR(CLK_TOP_MDP, "top_mdp", "mdp_sel", 1),
	TOP_FACTOR(CLK_TOP_IMG1, "top_img1", "img1_sel", 1),
	TOP_FACTOR(CLK_TOP_IPE, "top_ipe", "ipe_sel", 1),
	TOP_FACTOR(CLK_TOP_CAM, "top_cam", "cam_sel", 1),
	TOP_FACTOR(CLK_TOP_MFG_REF, "top_mfg_ref", "mfg_ref_sel", 1),
	TOP_FACTOR(CLK_TOP_MFG_PLL, "top_mfg_pll", "mfg_pll_sel", 1),
	TOP_FACTOR(CLK_TOP_UART, "top_uart", "uart_sel", 1),
	TOP_FACTOR(CLK_TOP_SPI, "top_spi", "spi_sel", 1),
	TOP_FACTOR(CLK_TOP_MSDC50_0, "top_msdc50_0", "msdc50_0_sel", 1),
	TOP_FACTOR(CLK_TOP_MSDC30_1, "top_msdc30_1", "msdc30_1_sel", 1),
	TOP_FACTOR(CLK_TOP_AUDIO, "top_audio", "audio_sel", 1),
	TOP_FACTOR(CLK_TOP_PWRAP_ULPOSC, "top_pwrap_ulposc", "pwrap_ulposc_sel", 1),
	TOP_FACTOR(CLK_TOP_DISP_PWM, "top_disp_pwm", "disp_pwm_sel", 1),
	TOP_FACTOR(CLK_TOP_USB_TOP, "top_usb", "usb_sel", 1),
	TOP_FACTOR(CLK_TOP_I2C, "top_i2c", "i2c_sel", 1),
	TOP_FACTOR(CLK_TOP_AUD_ENGEN1, "top_aud_engen1", "aud_engen1_sel", 1),
	TOP_FACTOR(CLK_TOP_AUD_ENGEN2, "top_aud_engen2", "aud_engen2_sel", 1),
	TOP_FACTOR(CLK_TOP_AES_UFSFDE, "top_aes_ufsfde", "aes_ufsfde_sel", 1),
	TOP_FACTOR(CLK_TOP_UFS, "top_ufs", "ufs_sel", 1),
	TOP_FACTOR(CLK_TOP_DPMAIF_MAIN, "top_dpmaif_main", "dpmaif_main_sel", 1),
	TOP_FACTOR(CLK_TOP_VENC, "top_venc", "venc_sel", 1),
	TOP_FACTOR(CLK_TOP_VDEC, "top_vdec", "vdec_sel", 1),
	TOP_FACTOR(CLK_TOP_CAMTM, "top_camtm", "camtm_sel", 1),
	TOP_FACTOR(CLK_TOP_PWM, "top_pwm", "pwm_sel", 1),
	TOP_FACTOR(CLK_TOP_AUDIO_H, "top_audio_h", "audio_h_sel", 1),
	TOP_FACTOR(CLK_TOP_DSI_OCC, "top_dsi_occ", "dsi_occ_sel", 1),
	TOP_FACTOR(CLK_TOP_I2C_PSEUDO, "top_i2c_pseudo", "ifrao_i2c_pseudo", 1),
	TOP_FACTOR(CLK_TOP_APDMA, "top_apdma", "ifrao_apdma_pseudo", 1),
};

static const char * const par_axi[] = {
	"tck_26m_mx9",
	"mainpll_d4_d4",
	"mainpll_d7_d2",
	"mainpll_d4_d2",
	"mainpll_d5_d2",
	"mainpll_d6_d2",
	"osc_d4"
};

static const char * const par_spm[] = {
	"tck_26m_mx9",
	"osc_d10",
	"mainpll_d7_d4",
	"clkrtc"
};

static const char * const par_scp[] = {
	"tck_26m_mx9",
	"univpll_d4",
	"npupll_ck",
	"mainpll_d6",
	"univpll_d6",
	"mainpll_d4_d2",
	"mainpll_d4",
	"mainpll_d7"
};

static const char * const par_bus_aximem[] = {
	"tck_26m_mx9",
	"mainpll_d7_d2",
	"mainpll_d4_d2",
	"mainpll_d5_d2",
	"mainpll_d6"
};

static const char * const par_disp[] = {
	"tck_26m_mx9",
	"univpll_d6_d2",
	"mainpll_d5_d2",
	"mmpll_d6_d2",
	"univpll_d5_d2",
	"univpll_d4_d2",
	"mmpll_d7",
	"univpll_d6",
	"mainpll_d4",
	"mmpll_d5_d2"
};

static const char * const par_mdp[] = {
	"tck_26m_mx9",
	"mainpll_d5_d2",
	"mmpll_d6_d2",
	"mainpll_d4_d2",
	"mmpll_d4_d2",
	"mainpll_d6",
	"mainpll_d5",
	"mainpll_d4",
	"tvdpll_ck",
	"univpll_d4",
	"mmpll_d5_d2"
};

static const char * const par_img1[] = {
	"tck_26m_mx9",
	"univpll_d4",
	"tvdpll_ck",
	"mainpll_d4",
	"univpll_d5",
	"mmpll_d6",
	"univpll_d6",
	"mainpll_d6",
	"mmpll_d4_d2",
	"mainpll_d4_d2",
	"mmpll_d6_d2",
	"mmpll_d5_d2"
};

static const char * const par_ipe[] = {
	"tck_26m_mx9",
	"mainpll_d4",
	"mmpll_d6",
	"univpll_d6",
	"mainpll_d6",
	"univpll_d4_d2",
	"mainpll_d4_d2",
	"mmpll_d6_d2",
	"mmpll_d5_d2"
};

static const char * const par_cam[] = {
	"tck_26m_mx9",
	"mainpll_d4",
	"mmpll_d6",
	"univpll_d4",
	"univpll_d5",
	"univpll_d6",
	"mmpll_d7",
	"univpll_d4_d2",
	"mainpll_d4_d2",
	"npupll_ck"
};

static const char * const par_mfg_ref[] = {
	"tck_26m_mx9",
	"mainpll_d6_d2",
	"mainpll_d6",
	"mainpll_d5_d2"
};

static const char * const par_mfg_pll[] = {
	"top_mfg_ref",
	"mfgpll_ck"
};

static const char * const par_camtg[] = {
	"tck_26m_mx9",
	"univpll_192m_d8",
	"univpll_d6_d8",
	"univpll_192m_d4",
	"univpll_d6_d16",
	"f26m_d2",
	"univpll_192m_d16",
	"univpll_192m_d32"
};

static const char * const par_uart[] = {
	"tck_26m_mx9",
	"univpll_d6_d8"
};

static const char * const par_spi[] = {
	"tck_26m_mx9",
	"mainpll_d5_d4",
	"mainpll_d6_d4",
	"msdcpll_d4",
	"msdcpll_d2",
	"mainpll_d6_d2",
	"mainpll_d4_d4",
	"univpll_d5_d4"
};

static const char * const par_msdc5hclk[] = {
	"tck_26m_mx9",
	"mainpll_d4_d2",
	"mainpll_d6_d2"
};

static const char * const par_msdc50_0[] = {
	"tck_26m_mx9",
	"msdcpll_ck",
	"msdcpll_d2",
	"univpll_d4_d4",
	"mainpll_d6_d2",
	"univpll_d4_d2"
};

static const char * const par_msdc30_1[] = {
	"tck_26m_mx9",
	"univpll_d6_d2",
	"mainpll_d6_d2",
	"mainpll_d7_d2",
	"msdcpll_d2"
};

static const char * const par_audio[] = {
	"tck_26m_mx9",
	"mainpll_d5_d8",
	"mainpll_d7_d8",
	"mainpll_d4_d16"
};

static const char * const par_aud_intbus[] = {
	"tck_26m_mx9",
	"mainpll_d4_d4",
	"mainpll_d7_d4"
};

static const char * const par_pwrap_ulposc[] = {
	"osc_d10",
	"tck_26m_mx9",
	"osc_d4",
	"osc_d8",
	"osc_d16"
};

static const char * const par_atb[] = {
	"tck_26m_mx9",
	"mainpll_d4_d2",
	"mainpll_d5_d2"
};

static const char * const par_sspm[] = {
	"tck_26m_mx9",
	"mainpll_d7_d2",
	"mainpll_d6_d2",
	"mainpll_d5_d2",
	"mainpll_d9",
	"mainpll_d4_d2"
};

static const char * const par_scam[] = {
	"tck_26m_mx9",
	"mainpll_d5_d4"
};

static const char * const par_disp_pwm[] = {
	"tck_26m_mx9",
	"univpll_d6_d4",
	"osc_d2",
	"osc_d4",
	"osc_d16"
};

static const char * const par_usb[] = {
	"tck_26m_mx9",
	"univpll_d5_d4",
	"univpll_d6_d4",
	"univpll_d5_d2"
};

static const char * const par_i2c[] = {
	"tck_26m_mx9",
	"mainpll_d4_d8",
	"univpll_d5_d4"
};

static const char * const par_seninf[] = {
	"tck_26m_mx9",
	"univpll_d4_d4",
	"univpll_d6_d2",
	"univpll_d4_d2",
	"npupll_ck",
	"mmpll_d7",
	"mmpll_d6",
	"univpll_d5"
};

static const char * const par_dxcc[] = {
	"tck_26m_mx9",
	"mainpll_d4_d2",
	"mainpll_d4_d4",
	"mainpll_d4_d8"
};

static const char * const par_aud_engen1[] = {
	"tck_26m_mx9",
	"apll1_d2",
	"apll1_d4",
	"apll1_d8"
};

static const char * const par_aud_engen2[] = {
	"tck_26m_mx9",
	"apll2_d2",
	"apll2_d4",
	"apll2_d8"
};

static const char * const par_aes_ufsfde[] = {
	"tck_26m_mx9",
	"mainpll_d4",
	"mainpll_d4_d2",
	"mainpll_d6",
	"mainpll_d4_d4",
	"univpll_d4_d2",
	"univpll_d6"
};

static const char * const par_ufs[] = {
	"tck_26m_mx9",
	"mainpll_d4_d4",
	"mainpll_d4_d8",
	"univpll_d4_d4",
	"mainpll_d6_d2",
	"mainpll_d5_d2",
	"msdcpll_d2"
};

static const char * const par_aud_1[] = {
	"tck_26m_mx9",
	"apll1_ck"
};

static const char * const par_aud_2[] = {
	"tck_26m_mx9",
	"apll2_ck"
};

static const char * const par_dpmaif_main[] = {
	"tck_26m_mx9",
	"univpll_d4_d4",
	"mainpll_d6",
	"mainpll_d4_d2",
	"univpll_d4_d2"
};

static const char * const par_venc[] = {
	"tck_26m_mx9",
	"mmpll_d7",
	"mainpll_d6",
	"univpll_d4_d2",
	"mainpll_d4_d2",
	"univpll_d6",
	"mmpll_d6",
	"mainpll_d5_d2",
	"mainpll_d6_d2",
	"mmpll_d9",
	"univpll_d4_d4",
	"mainpll_d4",
	"univpll_d4",
	"univpll_d5",
	"univpll_d5_d2",
	"mainpll_d5"
};

static const char * const par_vdec[] = {
	"tck_26m_mx9",
	"univpll_192m_d2",
	"univpll_d5_d4",
	"mainpll_d5",
	"mainpll_d5_d2",
	"mmpll_d6_d2",
	"univpll_d5_d2",
	"mainpll_d4_d2",
	"univpll_d4_d2",
	"univpll_d7",
	"mmpll_d7",
	"mmpll_d6",
	"univpll_d5",
	"mainpll_d4",
	"univpll_d4",
	"univpll_d6"
};

static const char * const par_camtm[] = {
	"tck_26m_mx9",
	"univpll_d7",
	"univpll_d6_d2",
	"univpll_d4_d2"
};

static const char * const par_pwm[] = {
	"tck_26m_mx9",
	"univpll_d4_d8"
};

static const char * const par_audio_h[] = {
	"tck_26m_mx9",
	"univpll_d7",
	"apll1_ck",
	"apll2_ck"
};

static const char * const par_spmi_mst[] = {
	"tck_26m_mx9",
	"f26m_d2",
	"osc_d8",
	"osc_d10",
	"osc_d16",
	"osc_d20",
	"clkrtc"
};

static const char * const par_dvfsrc[] = {
	"tck_26m_mx9",
	"osc_d10"
};

static const char * const par_aes_msdcfde[] = {
	"tck_26m_mx9",
	"mainpll_d4_d2",
	"mainpll_d6",
	"mainpll_d4_d4",
	"univpll_d4_d2",
	"univpll_d6"
};

static const char * const par_mcupm[] = {
	"tck_26m_mx9",
	"mainpll_d6_d4",
	"mainpll_d6_d2"
};

static const char * const par_dsi_occ[] = {
	"tck_26m_mx9",
	"mainpll_d6_d2",
	"univpll_d5_d2",
	"univpll_d4_d2"
};

static const char * const par_apll_i2s_mck[] = {
	"aud_1_sel",
	"aud_2_sel"
};

static const struct mtk_mux top_muxes_list[] = {
	TOP_MUX(CLK_TOP_AXI_SEL, "axi_sel", par_axi, 0x0010, 0, 3, 0x0004, 0),
	TOP_MUX(CLK_TOP_SPM_SEL, "spm_sel", par_spm, 0x0010, 8, 2, 0x0004, 1),
	TOP_MUX_GATE_F(CLK_TOP_SCP_SEL, "scp_sel", par_scp, 0x0010, 16, 3, 23, 0x0004, 2, CLK_IS_CRITICAL | CLK_SET_RATE_PARENT),
	TOP_MUX(CLK_TOP_BUS_AXIMEM_SEL, "bus_aximem_sel", par_bus_aximem, 0x0010, 24, 3, 0x0004, 3),
	TOP_MUX_GATE(CLK_TOP_DISP_SEL, "disp_sel", par_disp, 0x0020, 0, 4, 7, 0x0004, 4),
	TOP_MUX_GATE(CLK_TOP_MDP_SEL, "mdp_sel", par_mdp, 0x0020, 8, 4, 15, 0x0004, 5),
	TOP_MUX_GATE(CLK_TOP_IMG1_SEL, "img1_sel", par_img1, 0x0020, 16, 4, 23, 0x0004, 6),
	TOP_MUX_GATE(CLK_TOP_IPE_SEL, "ipe_sel", par_ipe, 0x0030, 0, 4, 7, 0x0004, 8),
	TOP_MUX_GATE(CLK_TOP_CAM_SEL, "cam_sel", par_cam, 0x0030, 16, 4, 23, 0x0004, 10),
	TOP_MUX_GATE(CLK_TOP_MFG_REF_SEL, "mfg_ref_sel", par_mfg_ref, 0x0050, 16, 2, 23, 0x0004, 18),
	TOP_MUX_BARE(CLK_TOP_MFG_PLL_SEL, "mfg_pll_sel", par_mfg_pll, 0x0050, 18, 1),
	TOP_MUX_GATE(CLK_TOP_CAMTG_SEL, "camtg_sel", par_camtg, 0x0050, 24, 3, 31, 0x0004, 19),
	TOP_MUX_GATE(CLK_TOP_CAMTG2_SEL, "camtg2_sel", par_camtg, 0x0060, 0, 3, 7, 0x0004, 20),
	TOP_MUX_GATE(CLK_TOP_CAMTG3_SEL, "camtg3_sel", par_camtg, 0x0060, 8, 3, 15, 0x0004, 21),
	TOP_MUX_GATE(CLK_TOP_CAMTG4_SEL, "camtg4_sel", par_camtg, 0x0060, 16, 3, 23, 0x0004, 22),
	TOP_MUX_GATE(CLK_TOP_CAMTG5_SEL, "camtg5_sel", par_camtg, 0x0060, 24, 3, 31, 0x0004, 23),
	TOP_MUX_GATE(CLK_TOP_CAMTG6_SEL, "camtg6_sel", par_camtg, 0x0070, 0, 3, 7, 0x0004, 24),
	TOP_MUX_GATE(CLK_TOP_UART_SEL, "uart_sel", par_uart, 0x0070, 8, 1, 15, 0x0004, 25),
	TOP_MUX_GATE(CLK_TOP_SPI_SEL, "spi_sel", par_spi, 0x0070, 16, 3, 23, 0x0004, 26),
	TOP_MUX_GATE(CLK_TOP_MSDC50_0_HCLK_SEL, "msdc5hclk_sel", par_msdc5hclk, 0x0070, 24, 2, 31, 0x0004, 27),
	TOP_MUX_GATE(CLK_TOP_MSDC50_0_SEL, "msdc50_0_sel", par_msdc50_0, 0x0080, 0, 3, 7, 0x0004, 28),
	TOP_MUX_GATE(CLK_TOP_MSDC30_1_SEL, "msdc30_1_sel", par_msdc30_1, 0x0080, 8, 3, 15, 0x0004, 29),
	TOP_MUX_GATE(CLK_TOP_AUDIO_SEL, "audio_sel", par_audio, 0x0080, 24, 2, 31, 0x0008, 0),
	TOP_MUX_GATE(CLK_TOP_AUD_INTBUS_SEL, "aud_intbus_sel", par_aud_intbus, 0x0090, 0, 2, 7, 0x0008, 1),
	TOP_MUX_GATE(CLK_TOP_PWRAP_ULPOSC_SEL, "pwrap_ulposc_sel", par_pwrap_ulposc, 0x0090, 8, 3, 15, 0x0008, 2),
	TOP_MUX_GATE(CLK_TOP_ATB_SEL, "atb_sel", par_atb, 0x0090, 16, 2, 23, 0x0008, 3),
	TOP_MUX(CLK_TOP_SSPM_SEL, "sspm_sel", par_sspm, 0x0090, 24, 3, 0x0008, 4),
	TOP_MUX_GATE(CLK_TOP_SCAM_SEL, "scam_sel", par_scam, 0x00a0, 8, 1, 15, 0x0008, 6),
	TOP_MUX_GATE(CLK_TOP_DISP_PWM_SEL, "disp_pwm_sel", par_disp_pwm, 0x00a0, 16, 3, 23, 0x0008, 7),
	TOP_MUX_GATE(CLK_TOP_USB_TOP_SEL, "usb_sel", par_usb, 0x00a0, 24, 2, 31, 0x0008, 8),
	TOP_MUX_GATE(CLK_TOP_I2C_SEL, "i2c_sel", par_i2c, 0x00b0, 8, 2, 15, 0x0008, 10),
	TOP_MUX_GATE(CLK_TOP_SENINF_SEL, "seninf_sel", par_seninf, 0x00b0, 16, 3, 23, 0x0008, 11),
	TOP_MUX_GATE(CLK_TOP_SENINF1_SEL, "seninf1_sel", par_seninf, 0x00b0, 24, 3, 31, 0x0008, 12),
	TOP_MUX_GATE(CLK_TOP_SENINF2_SEL, "seninf2_sel", par_seninf, 0x00c0, 0, 3, 7, 0x0008, 13),
	TOP_MUX_GATE(CLK_TOP_SENINF3_SEL, "seninf3_sel", par_seninf, 0x00c0, 8, 3, 15, 0x0008, 14),
	TOP_MUX(CLK_TOP_DXCC_SEL, "dxcc_sel", par_dxcc, 0x00c0, 24, 2, 0x0008, 16),
	TOP_MUX_GATE(CLK_TOP_AUD_ENGEN1_SEL, "aud_engen1_sel", par_aud_engen1, 0x00d0, 0, 2, 7, 0x0008, 17),
	TOP_MUX_GATE(CLK_TOP_AUD_ENGEN2_SEL, "aud_engen2_sel", par_aud_engen2, 0x00d0, 8, 2, 15, 0x0008, 18),
	TOP_MUX_GATE(CLK_TOP_AES_UFSFDE_SEL, "aes_ufsfde_sel", par_aes_ufsfde, 0x00d0, 16, 3, 23, 0x0008, 19),
	TOP_MUX_GATE(CLK_TOP_UFS_SEL, "ufs_sel", par_ufs, 0x00d0, 24, 3, 31, 0x0008, 20),
	TOP_MUX_GATE(CLK_TOP_AUD_1_SEL, "aud_1_sel", par_aud_1, 0x00e0, 0, 1, 7, 0x0008, 21),
	TOP_MUX_GATE(CLK_TOP_AUD_2_SEL, "aud_2_sel", par_aud_2, 0x00e0, 8, 1, 15, 0x0008, 22),
	TOP_MUX_GATE(CLK_TOP_DPMAIF_MAIN_SEL, "dpmaif_main_sel", par_dpmaif_main, 0x00e0, 24, 3, 31, 0x0008, 24),
	TOP_MUX_GATE(CLK_TOP_VENC_SEL, "venc_sel", par_venc, 0x00f0, 0, 4, 7, 0x0008, 25),
	TOP_MUX_GATE(CLK_TOP_VDEC_SEL, "vdec_sel", par_vdec, 0x00f0, 8, 4, 15, 0x0008, 26),
	TOP_MUX_GATE(CLK_TOP_CAMTM_SEL, "camtm_sel", par_camtm, 0x00f0, 16, 2, 23, 0x0008, 27),
	TOP_MUX_GATE(CLK_TOP_PWM_SEL, "pwm_sel", par_pwm, 0x00f0, 24, 1, 31, 0x0008, 28),
	TOP_MUX_GATE(CLK_TOP_AUDIO_H_SEL, "audio_h_sel", par_audio_h, 0x0100, 0, 2, 7, 0x0008, 29),
	TOP_MUX(CLK_TOP_SPMI_MST_SEL, "spmi_mst_sel", par_spmi_mst, 0x0100, 8, 3, 0x0008, 30),
	TOP_MUX(CLK_TOP_DVFSRC_SEL, "dvfsrc_sel", par_dvfsrc, 0x0100, 16, 1, 0x000c, 0),
	TOP_MUX_GATE(CLK_TOP_AES_MSDCFDE_SEL, "aes_msdcfde_sel", par_aes_msdcfde, 0x0100, 24, 3, 31, 0x000c, 1),
	TOP_MUX(CLK_TOP_MCUPM_SEL, "mcupm_sel", par_mcupm, 0x0110, 0, 2, 0x000c, 2),
	TOP_MUX_GATE(CLK_TOP_DSI_OCC_SEL, "dsi_occ_sel", par_dsi_occ, 0x0110, 16, 2, 23, 0x000c, 4),
};

static const struct mtk_composite top_comp_list[] = {
	MUX(CLK_TOP_APLL_I2S0_MCK_SEL, "apll_i2s0_mck_sel",
		par_apll_i2s_mck, 0x0320, 16, 1),
	MUX(CLK_TOP_APLL_I2S1_MCK_SEL, "apll_i2s1_mck_sel",
		par_apll_i2s_mck, 0x0320, 17, 1),
	MUX(CLK_TOP_APLL_I2S2_MCK_SEL, "apll_i2s2_mck_sel",
		par_apll_i2s_mck, 0x0320, 18, 1),
	MUX(CLK_TOP_APLL_I2S3_MCK_SEL, "apll_i2s3_mck_sel",
		par_apll_i2s_mck, 0x0320, 19, 1),
	MUX(CLK_TOP_APLL_I2S4_MCK_SEL, "apll_i2s4_mck_sel",
		par_apll_i2s_mck, 0x0320, 20, 1),
	MUX(CLK_TOP_APLL_I2S5_MCK_SEL, "apll_i2s5_mck_sel",
		par_apll_i2s_mck, 0x0320, 21, 1),
	MUX(CLK_TOP_APLL_I2S6_MCK_SEL, "apll_i2s6_mck_sel",
		par_apll_i2s_mck, 0x0320, 22, 1),
	MUX(CLK_TOP_APLL_I2S7_MCK_SEL, "apll_i2s7_mck_sel",
		par_apll_i2s_mck, 0x0320, 23, 1),
	MUX(CLK_TOP_APLL_I2S8_MCK_SEL, "apll_i2s8_mck_sel",
		par_apll_i2s_mck, 0x0320, 24, 1),
	MUX(CLK_TOP_APLL_I2S9_MCK_SEL, "apll_i2s9_mck_sel",
		par_apll_i2s_mck, 0x0320, 25, 1),
	DIV_GATE(CLK_TOP_APLL12_CK_DIV0, "apll12_div0", "apll_i2s0_mck_sel",
		0x0320, 0, 0x0328, 8, 0),
	DIV_GATE(CLK_TOP_APLL12_CK_DIV1, "apll12_div1", "apll_i2s1_mck_sel",
		0x0320, 1, 0x0328, 8, 8),
	DIV_GATE(CLK_TOP_APLL12_CK_DIV2, "apll12_div2", "apll_i2s2_mck_sel",
		0x0320, 2, 0x0328, 8, 16),
	DIV_GATE(CLK_TOP_APLL12_CK_DIV3, "apll12_div3", "apll_i2s3_mck_sel",
		0x0320, 3, 0x0328, 8, 24),
	DIV_GATE(CLK_TOP_APLL12_CK_DIV4, "apll12_div4", "apll_i2s4_mck_sel",
		0x0320, 4, 0x0334, 8, 0),
	DIV_GATE(CLK_TOP_APLL12_CK_DIVB, "apll12_divb", "apll12_div4",
		0x0320, 5, 0x0334, 8, 8),
	DIV_GATE(CLK_TOP_APLL12_CK_DIV5, "apll12_div5", "apll_i2s5_mck_sel",
		0x0320, 6, 0x0334, 8, 16),
	DIV_GATE(CLK_TOP_APLL12_CK_DIV6, "apll12_div6", "apll_i2s6_mck_sel",
		0x0320, 7, 0x0334, 8, 24),
	DIV_GATE(CLK_TOP_APLL12_CK_DIV7, "apll12_div7", "apll_i2s7_mck_sel",
		0x0320, 8, 0x0338, 8, 0),
	DIV_GATE(CLK_TOP_APLL12_CK_DIV8, "apll12_div8", "apll_i2s8_mck_sel",
		0x0320, 9, 0x0338, 8, 8),
	DIV_GATE(CLK_TOP_APLL12_CK_DIV9, "apll12_div9", "apll_i2s9_mck_sel",
		0x0320, 10, 0x0338, 8, 16),
};

#define TOP_CFG4_REG		0x0050
#define TOP_CFG4_SET_REG	0x0054
#define TOP_CFG4_CLR_REG	0x0058
#define TOP_MFG_PLL_SEL		BIT(18)
#define MFG_UNPARK_RETRIES	6

struct mfg_park_ctx {
	struct notifier_block nb;
	void __iomem *base;
	bool parked;
};

// Keep mfg_pll_sel parked on top_mfg_ref while mfgpll changes rate.
// The notifier sits on CLK_TOP_MFGPLL so mux parent switches do not fire it.
static void mfg_park_pll_sel(struct mfg_park_ctx *ctx)
{
	unsigned long flags;
	u32 val;

	spin_lock_irqsave(&top_clk_lock, flags);
	val = readl(ctx->base + TOP_CFG4_REG);
	if (val & TOP_MFG_PLL_SEL)
		writel(TOP_MFG_PLL_SEL, ctx->base + TOP_CFG4_CLR_REG);
	ctx->parked = val & TOP_MFG_PLL_SEL;
	spin_unlock_irqrestore(&top_clk_lock, flags);
}

static void mfg_unpark_pll_sel(struct mfg_park_ctx *ctx)
{
	unsigned long flags;
	u32 val;
	int try;

	for (try = 0; try < MFG_UNPARK_RETRIES; try++) {
		spin_lock_irqsave(&top_clk_lock, flags);
		writel(TOP_MFG_PLL_SEL, ctx->base + TOP_CFG4_SET_REG);
		val = readl(ctx->base + TOP_CFG4_REG);
		spin_unlock_irqrestore(&top_clk_lock, flags);
		if (val & TOP_MFG_PLL_SEL)
			break;
		udelay(10);
	}
	ctx->parked = false;
}

static int mfg_park_notify(struct notifier_block *nb, unsigned long event,
			   void *data)
{
	struct mfg_park_ctx *ctx = container_of(nb, struct mfg_park_ctx, nb);

	if (event == PRE_RATE_CHANGE) {
		mfg_park_pll_sel(ctx);
	} else if (event == POST_RATE_CHANGE || event == ABORT_RATE_CHANGE) {
		if (ctx->parked)
			mfg_unpark_pll_sel(ctx);
	}
	return NOTIFY_OK;
}

static int top_add_mfg_notifier(struct platform_device *pdev,
				struct clk_hw_onecell_data *data,
				void __iomem *base)
{
	struct mfg_park_ctx *ctx;

	ctx = devm_kzalloc(&pdev->dev, sizeof(*ctx), GFP_KERNEL);
	if (!ctx)
		return -ENOMEM;

	ctx->base = base;
	ctx->nb.notifier_call = mfg_park_notify;
	return devm_clk_notifier_register(&pdev->dev,
					  data->hws[CLK_TOP_MFGPLL]->clk,
					  &ctx->nb);
}

static int top_probe(struct platform_device *pdev)
{
	struct clk_hw_onecell_data *data;
	struct device *dev = &pdev->dev;
	void __iomem *base;
	int err;

	data = mtk_alloc_clk_data(CLK_TOP_NR_CLK);
	if (!data)
		return -ENOMEM;

	base = devm_platform_ioremap_resource(pdev, 0);
	if (IS_ERR(base)) {
		err = PTR_ERR(base);
		goto err_free;
	}

	err = mtk_clk_register_factors(top_factors, ARRAY_SIZE(top_factors),
				       data);
	if (err)
		goto err_free;

	err = mtk_clk_register_muxes(dev, top_muxes_list,
				     ARRAY_SIZE(top_muxes_list), dev->of_node,
				     &top_clk_lock, data);
	if (err)
		goto err_factors;

	err = mtk_clk_register_composites(dev, top_comp_list,
					  ARRAY_SIZE(top_comp_list), base,
					  &top_clk_lock, data);
	if (err)
		goto err_muxes;

	err = top_add_mfg_notifier(pdev, data, base);
	if (err)
		goto err_comp;

	err = of_clk_add_hw_provider(dev->of_node, of_clk_hw_onecell_get, data);
	if (err)
		goto err_comp;

	platform_set_drvdata(pdev, data);
	return 0;

err_comp:
	mtk_clk_unregister_composites(top_comp_list, ARRAY_SIZE(top_comp_list),
				      data);
err_muxes:
	mtk_clk_unregister_muxes(top_muxes_list, ARRAY_SIZE(top_muxes_list),
				 data);
err_factors:
	mtk_clk_unregister_factors(top_factors, ARRAY_SIZE(top_factors), data);
err_free:
	mtk_free_clk_data(data);
	return err;
}

static void top_remove(struct platform_device *pdev)
{
	struct clk_hw_onecell_data *data = platform_get_drvdata(pdev);

	of_clk_del_provider(pdev->dev.of_node);
	mtk_clk_unregister_composites(top_comp_list, ARRAY_SIZE(top_comp_list),
				      data);
	mtk_clk_unregister_muxes(top_muxes_list, ARRAY_SIZE(top_muxes_list),
				 data);
	mtk_clk_unregister_factors(top_factors, ARRAY_SIZE(top_factors), data);
	mtk_free_clk_data(data);
}

static const struct of_device_id top_match[] = {
	{ .compatible = "mediatek,mt6789-topckgen" },
	{ }
};
MODULE_DEVICE_TABLE(of, top_match);

static struct platform_driver top_driver = {
	.probe = top_probe,
	.remove = top_remove,
	.driver = {
		.name = "clk-mt6789-topck",
		.of_match_table = top_match,
	},
};
builtin_platform_driver(top_driver);

MODULE_DESCRIPTION("MediaTek MT6789 top clock generators driver");
MODULE_LICENSE("GPL");
