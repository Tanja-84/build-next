#include "bn_sim.h"
#include "core/bn_hash.h"

void bn_sim_init(bn_sim_state *s, uint64_t seed, uint32_t nplayers)
{
    s->tick         = 0;
    s->nplayers     = nplayers > BN_MAX_PLAYERS ? BN_MAX_PLAYERS : nplayers;
    s->input_digest = BN_HASH_INIT;
    s->last_roll    = 0;
    bn_rng_seed(&s->rng, seed, UINT64_C(0x42) /* поток симуляции */);
}

void bn_sim_tick(bn_sim_state *s, const bn_input inputs[BN_MAX_PLAYERS])
{
    uint64_t h = s->input_digest;
    for (uint32_t p = 0; p < s->nplayers; ++p) {
        const bn_input *in = &inputs[p];
        h = bn_hash_u32(h, (uint32_t)(uint16_t)in->fvel | ((uint32_t)(uint16_t)in->svel << 16));
        h = bn_hash_u32(h, (uint32_t)in->ang | ((uint32_t)(uint16_t)in->horiz << 16));
        h = bn_hash_u32(h, in->buttons);
    }
    s->input_digest = h;
    s->last_roll    = bn_rng_u32(&s->rng);
    s->tick++;
}

uint64_t bn_sim_hash(const bn_sim_state *s)
{
    /* Хэшируем поля явно, а не памятью структуры: паддинг и порядок байтов
     * не должны влиять на результат. */
    uint64_t h = BN_HASH_INIT;
    h = bn_hash_u32(h, s->tick);
    h = bn_hash_u32(h, s->nplayers);
    h = bn_hash_u64(h, s->rng.state);
    h = bn_hash_u64(h, s->rng.inc);
    h = bn_hash_u64(h, s->input_digest);
    h = bn_hash_u32(h, s->last_roll);
    return h;
}
