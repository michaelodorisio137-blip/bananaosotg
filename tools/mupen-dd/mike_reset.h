/* Private Michael64 empty-drive / reset media gate. */
#ifndef MIKE_RESET_H
#define MIKE_RESET_H
#include <stdint.h>
enum { MIKE_RESET_FIELDS = 240, MIKE_RESET_EXIT = 86 };
#define MIKE_RESET_ADDRESS UINT32_C(0x05ff0000)
#define MIKE_RESET_MAGIC UINT32_C(0x4d363442)
#define MIKE_RESET_MESSAGE "Michael64 dummy disk requested cartridge reset"
struct mike_reset { unsigned fields, seen_empty, release, inserted, handoff; };
static inline void mike_reset_scanout(struct mike_reset* s, int visible)
{
    if (s->seen_empty && visible && s->fields < MIKE_RESET_FIELDS) ++s->fields;
}
static inline int mike_reset_start(struct mike_reset* s, int pressed)
{
    if (s->fields < MIKE_RESET_FIELDS || s->inserted) return 0;
    if (!pressed) s->release = 1;
    if (!pressed || !s->release) return 0;
    s->inserted = 1;
    return 1;
}
static inline int mike_reset_write(struct mike_reset* s, uint32_t address, uint32_t value, uint32_t mask)
{
    if (!s->inserted || s->handoff || address != MIKE_RESET_ADDRESS ||
        value != MIKE_RESET_MAGIC || mask != UINT32_MAX) return 0;
    s->handoff = 1;
    return 1;
}
#endif
