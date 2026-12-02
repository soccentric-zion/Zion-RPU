/* stub: see README.md */
#ifndef STUB_XGPIOPS_H
#define STUB_XGPIOPS_H
#include <stdint.h>
#define XST_SUCCESS 0
typedef struct { uint32_t DeviceId; uintptr_t BaseAddr; } XGpioPs_Config;
typedef struct { uintptr_t BaseAddr; } XGpioPs;
XGpioPs_Config *XGpioPs_LookupConfig(uint16_t id);
int XGpioPs_CfgInitialize(XGpioPs *g, XGpioPs_Config *c, uintptr_t base);
void XGpioPs_SetDirectionPin(XGpioPs *g, uint32_t pin, uint32_t dir);
void XGpioPs_SetOutputEnablePin(XGpioPs *g, uint32_t pin, uint32_t en);
void XGpioPs_WritePin(XGpioPs *g, uint32_t pin, uint32_t v);
uint32_t XGpioPs_ReadPin(XGpioPs *g, uint32_t pin);
#endif
