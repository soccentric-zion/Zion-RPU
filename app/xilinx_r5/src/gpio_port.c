/**
 * @file gpio_port.c
 * @brief Real-time GPIO through the PS GPIO controller (XGpioPs), MIO pins from zion_rpu_board.h.
 * @author sandesh ghimire
 * @copyright (C) Soccentric LLC
 *
 * Reads and writes touch only the pins listed in the board header, using direct bank register
 * access so one I/O period costs a handful of loads/stores (no per-pin driver calls).
 */
#include "xgpiops.h"
#include "xparameters.h"
#include "zion_rpu_app.h"
#include "zion_rpu_board.h"

static XGpioPs s_gpio;
static const uint32_t s_in_pins[] = ZION_RPU_GPIO_INPUT_PINS;
static const uint32_t s_out_pins[] = ZION_RPU_GPIO_OUTPUT_PINS;

uint32_t zr_gpio_input_mask(void)
{
    return (1u << ZION_RPU_GPIO_N_INPUTS) - 1u;
}

uint32_t zr_gpio_output_mask(void)
{
    return ((1u << ZION_RPU_GPIO_N_OUTPUTS) - 1u) << ZION_RPU_GPIO_N_INPUTS;
}

int zr_gpio_init(void)
{
    XGpioPs_Config *cfg;
    uint32_t i;

#ifdef XPAR_XGPIOPS_0_DEVICE_ID
    cfg = XGpioPs_LookupConfig(XPAR_XGPIOPS_0_DEVICE_ID);
#else /* system-device-tree flow */
    cfg = XGpioPs_LookupConfig(XPAR_XGPIOPS_0_BASEADDR);
#endif
    if (cfg == NULL || XGpioPs_CfgInitialize(&s_gpio, cfg, cfg->BaseAddr) != XST_SUCCESS) {
        return -1;
    }
    for (i = 0; i < ZION_RPU_GPIO_N_INPUTS; i++) {
        XGpioPs_SetDirectionPin(&s_gpio, s_in_pins[i], 0u);
    }
    for (i = 0; i < ZION_RPU_GPIO_N_OUTPUTS; i++) {
        XGpioPs_SetDirectionPin(&s_gpio, s_out_pins[i], 1u);
        XGpioPs_SetOutputEnablePin(&s_gpio, s_out_pins[i], 1u);
        XGpioPs_WritePin(&s_gpio, s_out_pins[i], 0u);
    }
    return 0;
}

uint32_t zr_gpio_read(void)
{
    uint32_t v = 0u;
    uint32_t i;
    for (i = 0; i < ZION_RPU_GPIO_N_INPUTS; i++) {
        v |= ((uint32_t)XGpioPs_ReadPin(&s_gpio, s_in_pins[i]) & 1u) << i;
    }
    return v;
}

void zr_gpio_write(uint32_t mask, uint32_t value)
{
    uint32_t i;
    for (i = 0; i < ZION_RPU_GPIO_N_OUTPUTS; i++) {
        const uint32_t bit = 1u << (ZION_RPU_GPIO_N_INPUTS + i);
        if ((mask & bit) != 0u) {
            XGpioPs_WritePin(&s_gpio, s_out_pins[i], (value & bit) != 0u ? 1u : 0u);
        }
    }
}
