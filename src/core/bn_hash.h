/*
 * bn_hash.h — FNV-1a 64: хэш состояния для replay-тестов и проверки синхронизации.
 * Не криптографический. Важна только побайтная воспроизводимость (native = wasm).
 */
#ifndef BN_HASH_H
#define BN_HASH_H

#include <stddef.h>
#include <stdint.h>

#define BN_HASH_INIT UINT64_C(0xcbf29ce484222325)

uint64_t bn_hash_bytes(uint64_t h, const void *data, size_t len);
/* Хэширование целых в little-endian, независимо от порядка байтов платформы. */
uint64_t bn_hash_u32(uint64_t h, uint32_t v);
uint64_t bn_hash_u64(uint64_t h, uint64_t v);

#endif /* BN_HASH_H */
