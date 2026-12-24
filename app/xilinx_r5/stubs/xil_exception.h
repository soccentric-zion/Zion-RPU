/* stub: see README.md */
#ifndef STUB_XIL_EXCEPTION_H
#define STUB_XIL_EXCEPTION_H
#define XIL_EXCEPTION_ID_UNDEFINED_INT 1
#define XIL_EXCEPTION_ID_PREFETCH_ABORT_INT 3
#define XIL_EXCEPTION_ID_DATA_ABORT_INT 4
typedef void (*Xil_ExceptionHandler)(void *data);
void Xil_ExceptionInit(void);
void Xil_ExceptionEnable(void);
void Xil_ExceptionRegisterHandler(int id, Xil_ExceptionHandler h, void *data);
#endif
