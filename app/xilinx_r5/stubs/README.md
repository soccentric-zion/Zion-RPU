# Compile-check stubs

Minimal headers that declare just the FreeRTOS / Xilinx standalone / OpenAMP symbols the R5 port
uses, so `scripts/check-r5-syntax.sh` can run `arm-none-eabi-gcc -fsyntax-only` over the port in CI
without the AMD BSP. They check syntax, types and use of *our own* code. They do not prove the port
matches the real BSP headers: signatures were written from the AMD embeddedsw sources for the 2023.x
OpenAMP/libmetal, FreeRTOS 10.x and XGpioPs APIs and must be re-checked when the BSP release changes.
