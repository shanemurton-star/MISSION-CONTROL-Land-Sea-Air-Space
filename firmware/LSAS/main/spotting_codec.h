#pragma once
#include "spotting_model.h"
#define SP_RULE_BYTES 6144
#define SP_HISTORY_BYTES 45000
/* Explicit little-endian encoding + CRC; no raw struct/padding on disk. */
size_t sp_rules_encode(uint8_t *, size_t, const sp_config_t *,
                       const sp_model_t *, uint32_t generation);
bool sp_rules_decode(const uint8_t *, size_t, sp_config_t *, sp_model_t *,
                     uint32_t *generation);
size_t sp_history_encode(uint8_t *, size_t, const sp_model_t *,
                         uint32_t generation);
bool sp_history_decode(const uint8_t *, size_t, sp_model_t *,
                       uint32_t *generation);
