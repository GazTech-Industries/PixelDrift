// The ESP32-S3's RMT registers that led_rmt.cpp uses: the same bit positions as ESP-IDF's
// soc/rmt_struct.h, but reading and writing them goes to the simulated hardware.
#pragma once
#include <cstdint>

typedef union {
    struct {
        uint32_t tx_start_chn : 1, mem_rd_rst_chn : 1, apb_mem_rst_chn : 1, tx_conti_mode_chn : 1,
                 mem_tx_wrap_en_chn : 1, idle_out_lv_chn : 1, idle_out_en_chn : 1, tx_stop_chn : 1,
                 div_cnt_chn : 8, mem_size_chn : 4, carrier_eff_en_chn : 1, carrier_en_chn : 1,
                 carrier_out_lv_chn : 1, afifo_rst_chn : 1, conf_update_chn : 1, dma_access_en_chn : 1,
                 reserved_26 : 6;
    };
    uint32_t val;
} rmt_chnconf0_reg_t;

typedef union {
    struct {
        uint32_t tx_lim_chn : 9, tx_loop_num_chn : 10, tx_loop_cnt_en_chn : 1, loop_count_reset_chn : 1,
                 loop_stop_en_chn : 1, reserved_22 : 10;
    };
    uint32_t val;
} rmt_chn_tx_lim_reg_t;

typedef union {
    struct {
        uint32_t apb_fifo_mask : 1, mem_clk_force_on : 1, mem_force_pd : 1, mem_force_pu : 1,
                 sclk_div_num : 8, sclk_div_a : 6, sclk_div_b : 6, sclk_sel : 2, sclk_active : 1,
                 reserved_27 : 4, clk_en : 1;
    };
    uint32_t val;
} rmt_sys_conf_reg_t;

enum SimRegister : int { SIM_CONF0 = 0, SIM_TX_LIM = 4, SIM_STATUS = 8, SIM_INT_ST = 12, SIM_INT_ENA, SIM_INT_CLR, SIM_OTHER };
struct SimReg {
    int id;
    operator uint32_t() const;
    const SimReg& operator=(uint32_t v) const;
};
struct SimRegVal { SimReg val; };
struct SimRmt { SimRegVal chnconf0[4], chn_tx_lim[4], chnstatus[4], int_st, int_ena, int_clr, sys_conf, ref_cnt_rst; };
extern SimRmt RMT;
