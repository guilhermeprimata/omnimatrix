/* OMNIMATRIX - Atomic A/B NOR Flash persistence with CRC32 + Foreign Magic Guard + SysEx */
#ifndef OMX_STORAGE_H
#define OMX_STORAGE_H

#include "omx/types.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef enum {
    OMX_STORE_OK = 0,
    OMX_STORE_ERR_IO,
    OMX_STORE_ERR_FOREIGN
} omx_storage_result_t;

typedef struct {
    bool   (*read)(uint32_t slot, uint32_t offset, void *dst, size_t len);
    bool   (*erase_slot)(uint32_t slot);
    bool   (*write)(uint32_t slot, uint32_t offset, const void *src, size_t len);
    uint32_t slot_count;
} omx_storage_io_t;

uint32_t             omx_crc32(const void *data, size_t len);
bool                 omx_storage_load(const omx_storage_io_t *io, omx_save_t *out_save, uint32_t *out_seq_gen);
omx_storage_result_t omx_storage_save(const omx_storage_io_t *io, const omx_save_t *save, bool force_overwrite_foreign);

#endif
