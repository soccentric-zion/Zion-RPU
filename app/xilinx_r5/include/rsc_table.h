/**
 * @file rsc_table.h
 * @brief Resource table accessor required by AMD's OpenAMP platform_info.c.
 * @author sandesh ghimire
 * @copyright (C) SOCCENTRIC LLC
 */
#ifndef ZION_RPU_RSC_TABLE_H
#define ZION_RPU_RSC_TABLE_H

#ifdef __cplusplus
extern "C" {
#endif

/** Return the firmware resource table and its size (matches AMD's rsc_table.h). */
void *get_resource_table(int rsc_id, int *len);

#ifdef __cplusplus
}
#endif
#endif /* ZION_RPU_RSC_TABLE_H */
