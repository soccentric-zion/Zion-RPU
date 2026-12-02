/**
 * @file zl_codec.h
 * @brief FlatBuffers encode/decode for zion-link (flatcc backed).
 * @author sandesh ghimire
 * @copyright (C) Soccentric LLC
 *
 * Decoding always runs the FlatBuffers verifier (bounds, offsets, identifier,
 * union type) before any field is read, then copies into a zl_msg_t. Strings are
 * truncated to the fixed field sizes in zl_msg.h and always NUL terminated.
 *
 * The encoder reuses one flatcc builder. The builder allocates while it warms up
 * (first few messages); call zl_codec_warmup() once at start-up so steady-state
 * encoding does not allocate.
 */
#ifndef ZION_RPU_ZL_CODEC_H
#define ZION_RPU_ZL_CODEC_H

#include "zion/rpu/zl_msg.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    ZL_OK = 0,
    ZL_ERR_ARG = -1,        /**< NULL / zero-length argument */
    ZL_ERR_TOO_BIG = -2,    /**< encoded message exceeds the buffer or ZL_MAX_WIRE_BYTES */
    ZL_ERR_VERIFY = -3,     /**< buffer failed FlatBuffers verification */
    ZL_ERR_NO_PAYLOAD = -4, /**< envelope has no (or an unknown) payload */
    ZL_ERR_ENCODE = -5,     /**< builder failure (allocation) */
    ZL_ERR_RANGE = -6       /**< field value outside the representable range */
} zl_err_t;

typedef struct zl_codec zl_codec_t;

/** Create a codec. Returns NULL on allocation failure. */
zl_codec_t *zl_codec_create(void);
void zl_codec_destroy(zl_codec_t *c);

/** Encode a worst-case Status once so the builder reaches steady-state size. */
void zl_codec_warmup(zl_codec_t *c);

/**
 * Encode @p m into @p buf.
 * @return number of bytes written (> 0), or a negative zl_err_t.
 */
int zl_encode(zl_codec_t *c, const zl_msg_t *m, uint8_t *buf, size_t cap);

/**
 * Verify and decode @p buf.
 * @return ZL_OK or a negative zl_err_t. @p out is zeroed first and only valid on ZL_OK.
 */
int zl_decode(const uint8_t *buf, size_t len, zl_msg_t *out);

/** Human-readable name of a zl_err_t, never NULL. */
const char *zl_err_name(int err);

#ifdef __cplusplus
}
#endif
#endif /* ZION_RPU_ZL_CODEC_H */
