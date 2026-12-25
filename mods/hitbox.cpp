//cpp
/* The cylinder-collision root: dCc_c, the
 * intrusive-list node that dCcPos_c, dCcAc_c and dCcAcPos_c derive from.
 * Process() walks the global list whose head is s_list_head, finds pairs
 * whose flags interlock, and writes per-node pushback; the two file-static
 * helpers resolve a flag-8 hit's owner to the player actor and hand it the
 * collider through daPly_c::start_climb.
 * mwccarm emits .text in reverse source order, so the definitions below run
 * ROM-descending.
 *
 * ~dCc_c() is the key function: mwcc emits D2, D0 and D1 from the one
 * definition and the cartridge keeps all three. The complete-object ctor variant C1 is the homeless copy --
 * the ROM keeps only C2, which every derived constructor
 * enters through the base chain. The vtable/RTTI records land in .data as
 * compiler-emitted output externalized to the canonical bytes
 * (_ZTS5dCc_c, _ZTI5dCc_c, _ZTV5dCc_c).
 */
#include "engine/collision/hitbox.h"
#include "game/actor/game_actor.h"
#include "nitro/fx/fx_types.h"
#include "engine/math/calc.h"
#include "game/player/player_actor.h"
#include "nitro/fx/fx_coprocessor.h"
#include "coop.h"

#define DCC_NO_VERTICAL_PUSHBACK 0x10000000

/* C2, the base-subobject constructor. The vptr store is the compiler's; the
 * body is only what the ROM's constructor actually writes -- both intrusive
 * list links zeroed, an unlinked node. */
dCc_c::dCc_c() {
    prev = 0;
    next = 0;
}

/* One definition emits D2, D0 and D1: the destructor body's only obligation
   is the intrusive-list unlink, and D0 follows it with operator delete. */
dCc_c::~dCc_c() {
    unlink();
}

void dCc_c::init(fx32 radius_, fx32 height_, u32 flags_, u32 vuln_flags_) {
    radius = radius_;
    height = height_;
    flags = flags_;
    vuln_flags = vuln_flags_;
}

void dCc_c::clear() {
    pushback.x = 0;
    pushback.y = 0;
    pushback.z = 0;
    other_owner = 0;
    hit_flags = 0;
}

/* Link this node in at the head of the active list. The mirror of the unlink
   that the destructors run; see include/dCc_c.h. */
void dCc_c::refresh_frame() {
    if (flags & 1)
        return;
    next = s_list_head;
    if (s_list_head)
        s_list_head->prev = this;
    s_list_head = this;
}

/* Removes this collision node from the global intrusive list. The member role
 * is proven by the prev/next rewiring; the original spelling `Unlink` is an
 * evidence-bounded reconstruction. */
void dCc_c::unlink() {
    if (prev)
        prev->next = next;
    else if (s_list_head == this)
        s_list_head = next;

    if (next)
        next->prev = prev;

    prev = 0;
    next = 0;
}

/* Resolve a collider hit owner and, only when it is the player, offer it the
 * collider to climb. IsPlayer returns int: the ROM materialises the 0/1 before
 * testing it, and a bool predicate or a direct compare folds that away. */
#define PLAYER_ACTOR_ID 191
static inline int IsPlayer(dActor_c *actor) {
    return actor->actor_id_value == PLAYER_ACTOR_ID;
}

void dCc_c::start_player_climb(u32 id) {
    dActor_c *actor = dActor_c::find_with_id(id);
    if (actor && IsPlayer(actor))
        static_cast<daPly_c *>(actor)->start_climb(this);
}

void d_cc_c_start_player_climb(u32 id, dCc_c *self) {
    self->start_player_climb(id);
}

extern "C" int coop_collision_skip(u32 a, u32 b);
#if COOP_NOLS /* sm64ds-coop: no lockstep: who may mark whom (mods/extra/coop_world/cc.inc) */
extern "C" void coop_cc_process(void);
asm void dCc_c::process() {
    b coop_cc_process
}
#else
void dCc_c::process() {
    u32 ownerID;
    fx32 vertical_overlap;
    FxVec3 *position;
    dCc_c *other;
    fx32 horizontal_distance;
    fx32 overlap;
    u32 shared_flags;
    u32 oid;
    FxVec3 separation;

    if (s_list_head == 0)
        return;

    do {
        position = &s_list_head->get_pos();
        ownerID = s_list_head->get_owner_id();

        for (other = s_list_head->next; other != 0; other = other->next) {
            shared_flags =
                (s_list_head->flags & other->vuln_flags) | (s_list_head->vuln_flags & other->flags);
            if (shared_flags == 0)
                continue;
            oid = other->get_owner_id();
            if ((ownerID != 0 && ownerID == oid) || coop_collision_skip(ownerID, oid))
                continue; /* sm64ds-coop: a puppet only touches the local player */

            FxVec3 &other_position = other->get_pos();
            separation.y = other_position.y - position->y;
            if (separation.y < 0)
                vertical_overlap = other->height + separation.y;
            else
                vertical_overlap = s_list_head->height - separation.y;
            if (vertical_overlap <= 0)
                continue;

            separation.x = other_position.x - position->x;
            separation.z = other_position.z - position->z;
            horizontal_distance = vec3_horz_len(&separation);
            // Coincident centers need a nonzero separation for division.
            if (horizontal_distance == 0) {
                horizontal_distance = FX32_ONE;
                separation.x = FX32_ONE;
            }

            overlap = s_list_head->radius + other->radius - horizontal_distance;
            if (overlap <= 0)
                continue;

            s_list_head->hit_flags = other->flags;
            other->hit_flags = s_list_head->flags;
            s_list_head->other_owner = oid;
            other->other_owner = ownerID;

            if (shared_flags & DCC_TOUCH) {
                s_list_head->hit_flags |= DCC_TOUCHED;
                overlap -= FX32_CONST(80);
                other->hit_flags |= DCC_TOUCHED;
                if (overlap < 0)
                    continue;
            }

            {
                u32 flags = s_list_head->flags;
                if (flags & 2)
                    continue;
                u32 other_flags = other->flags;
                if (other_flags & 2)
                    continue;

                if (flags & 4) {
                    if (other_flags & 4) {
                        if (separation.y < 0) {
                            fx32 half_vertical_overlap = vertical_overlap >> 1;
                            s_list_head->pushback.y = half_vertical_overlap;
                            other->pushback.y = -half_vertical_overlap;
                        } else {
                            fx32 half_vertical_overlap = vertical_overlap >> 1;
                            s_list_head->pushback.y = -half_vertical_overlap;
                            other->pushback.y = half_vertical_overlap;
                        }
                        other->pushback.x = 0;
                        other->pushback.z = 0;
                    } else {
                        if (separation.y < 0)
                            other->pushback.y = -vertical_overlap;
                        else
                            other->pushback.y = vertical_overlap;
                        if (s_list_head->flags & 8) {
                            fx32 radius = s_list_head->radius;
                            fx32 adjusted_overlap =
                                overlap - (radius - (((radius << 1) + radius) >> 3));
                            if (adjusted_overlap < 0)
                                overlap = 0;
                            else
                                overlap = FX_Div(adjusted_overlap, horizontal_distance);
                            d_cc_c_start_player_climb(s_list_head->other_owner, s_list_head);
                        } else
                            overlap = FX_Div(overlap, horizontal_distance);
                        other->pushback.x = FX_MUL(separation.x, overlap);
                        other->pushback.z = FX_MUL(separation.z, overlap);
                    }
                    s_list_head->pushback.x = 0;
                    s_list_head->pushback.z = 0;
                } else if (other_flags & 4) {
                    if (separation.y < 0)
                        s_list_head->pushback.y = vertical_overlap;
                    else
                        s_list_head->pushback.y = -vertical_overlap;
                    if (other->flags & 8) {
                        fx32 radius = s_list_head->radius;
                        fx32 adjusted_overlap = overlap - (radius - (((radius << 1) + radius) >> 3));
                        if (adjusted_overlap < 0)
                            overlap = 0;
                        else
                            overlap = FX_Div(adjusted_overlap, horizontal_distance);
                        d_cc_c_start_player_climb(other->other_owner, other);
                    } else
                        overlap = FX_Div(overlap, horizontal_distance);
                    s_list_head->pushback.x = -FX_MUL(separation.x, overlap);
                    s_list_head->pushback.z = -FX_MUL(separation.z, overlap);
                    other->pushback.x = 0;
                    other->pushback.z = 0;
                } else if (!(flags & DCC_NO_VERTICAL_PUSHBACK) && !(other_flags & DCC_NO_VERTICAL_PUSHBACK)) {
                    if (separation.y < 0) {
                        fx32 half_vertical_overlap = vertical_overlap >> 1;
                        s_list_head->pushback.y = half_vertical_overlap;
                        other->pushback.y = -half_vertical_overlap;
                    } else {
                        fx32 half_vertical_overlap = vertical_overlap >> 1;
                        s_list_head->pushback.y = -half_vertical_overlap;
                        other->pushback.y = half_vertical_overlap;
                    }
                    fx32 ratio = FX_Div(overlap, horizontal_distance) >> 1;
                    s_list_head->pushback.x = -FX_MUL(separation.x, ratio);
                    s_list_head->pushback.z = -FX_MUL(separation.z, ratio);
                    other->pushback.x = FX_MUL(separation.x, ratio);
                    other->pushback.z = FX_MUL(separation.z, ratio);
                }
            }
        }

        {
            dCc_c *next_collider = s_list_head->next;
            s_list_head->prev = 0;
            s_list_head->next = 0;
            s_list_head = next_collider;
        }
    } while (s_list_head != 0);
}
#endif
