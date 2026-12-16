/* sm64ds-coop: the retail WBT public API, never used by the co-op link
   (only the retail WFS code called it): stubbed, its space hosts the
   particle sync. */
#include "daPly_c.h"
#include "dActor_c.h"
#include "coop.h"
#include "Particle__System.h"
extern "C" char _ZN3OAM12MM_CAP_ICONSE[], _ZN3OAM15MM_VS_CAP_ICONSE[];
#define Coop_MmCapIcons _ZN3OAM12MM_CAP_ICONSE
#define Coop_MmVsCapIcons _ZN3OAM15MM_VS_CAP_ICONSE
extern "C" {
int data_0209a070 = -1;
int data_0209a074 = -1;
/* The retail range's bss: +0..+0x86c was the WBT work (now only the Yoshi life icon's
   row, +0 and +0x20); +0x86c.. holds live retail labels the full build places inside this
   object (CTRDGi_Work, the C runtime's __cs / atexit / signal_funcs, the destructor chain):
   it keeps its 0xf60 */
u8 data_020a94c0[0xf60] __attribute__((aligned(4)));
}

extern "C" daPly_c *gPlayers[];
extern "C" unsigned char gGameMode;
#if COOP_NATIVE /* Coop_Native() whenever active: the old state streaming never runs */
static inline int Coop_On(void) { return 0; }
#else
static inline int Coop_On(void) { return Coop_IsActive() && gGameMode != 1 && !Coop_Native(); }
#endif

/* sm64ds-coop: the particles our player's code starts go to the other
   console too (d_a_ply_methods calls these instead of Particle::System's). */
static CoopPlayerState *Coop_LocalSt(void) {
    CoopFx *fx = Coop_LocalFx();
    return fx ? (CoopPlayerState *)((u8 *)fx - 0x1c) : 0;
}

static void Coop_PtclNote(u32 uid, u32 pid, fx32 x, fx32 y, fx32 z, const Vector3_16f *d, int kind = 0) {
    CoopSync *sy;
    CoopPlayerState *st;
    CoopPtcl *c;
    daPly_c *me = gPlayers[0];
    int k;
    if (!Coop_On() || me == 0 || (st = Coop_LocalSt()) == 0)
        return;
    sy = Coop_GetSync();
    if (sy->cur != (dActor_c *)me)
        return; /* not our player's own update (the puppet's, or another actor) */
    pid &= 0x3fff;
    if (uid == 0xffffffff) { /* NewSimple */
        uid = 0;
        pid |= 0x4000;
    }
    if (d != 0)
        pid |= 0x8000;
    if (uid != 0) { /* a kept emitter: state, every frame */
        for (k = 0; k < 3 && ((st->em[k].pid & 0x3fff) != (pid & 0x3fff) || st->em[k].kind != kind); k++)
            ;
        if (k == 3)
            for (k = 0; k < 3 && st->em[k].pid != 0; k++)
                ;
        if (k == 3)
            k = 0;
        c = &st->em[k];
        sy->emF[k] = sy->logFrame;
    } else {
        c = &st->one[st->ptSeq % 3];
        st->ptSeq++;
    }
    c->pid = (u16)pid;
    c->kind = (u16)kind;
    c->o[0] = (s16)((x - me->mPos.x) >> 12);
    c->o[1] = (s16)((y - me->mPos.y) >> 12);
    c->o[2] = (s16)((z - me->mPos.z) >> 12);
    c->d[0] = d ? d->x : 0;
    c->d[1] = d ? d->y : 0;
    c->d[2] = d ? d->z : 0;
}

/* the running/sliding/landing dust: its own helpers, ids 0x3ffe / 0x3ffd */
extern "C++" void Coop_DustAt(fx32 x, fx32 y, fx32 z) {
    Coop_PtclNote(0, 0x3ffe, x, y, z, 0);
    Particle::RunningSlidingDustAt(x, y, z);
}

extern "C++" void Coop_MegaDustAt(fx32 x, fx32 y, fx32 z) {
    Coop_PtclNote(0, 0x3ffd, x, y, z, 0);
    Particle::MegaRunningSlidingDustAt(x, y, z);
}

#define COOP_WATER(N, K) \
extern "C++" u32 Coop_##N(u32 uid, u32 pid, fx32 x, fx32 y, fx32 z, const Vector3_16f *d) { \
    Coop_PtclNote(uid ? uid : 0, pid, x, y, z, d, K); \
    return Particle::System::N(uid, pid, x, y, z, d); \
}
COOP_WATER(NewFitWater, 1)
COOP_WATER(NewCheckWaterRipple, 2)
COOP_WATER(NewFitWaterRaised, 3)
COOP_WATER(NewCheckWater, 4)
extern "C++" u32 Coop_NewSplash(fx32 x, fx32 y, fx32 z) {
    Coop_PtclNote(0, 1, x, y, z, 0, 5);
    return Particle::System::NewSplash(x, y, z);
}
extern "C++" void Coop_NewBigSplash(fx32 x, fx32 y, fx32 z) {
    Coop_PtclNote(0, 1, x, y, z, 0, 6);
    Particle::System::NewBigSplash(x, y, z);
}

extern "C++" u32 Coop_NewBubble(const Vector3 &v) {
    Coop_PtclNote(1, 1, v.x, v.y, v.z, 0, 7); /* kept: the ring stays free for the splashes */
    return Particle::System::NewBubble(v.x, v.y, v.z);
}

static u32 Coop_PtclStart(int kind, u32 uid, u32 pid, fx32 x, fx32 y, fx32 z, const Vector3_16f *d) {
    switch (kind) {
    case 1: return Particle::System::NewFitWater(uid, pid, x, y, z, d);
    case 2: return Particle::System::NewCheckWaterRipple(uid, pid, x, y, z, d);
    case 3: return Particle::System::NewFitWaterRaised(uid, pid, x, y, z, d);
    case 4: return Particle::System::NewCheckWater(uid, pid, x, y, z, d);
    case 5: return Particle::System::NewSplash(x, y, z);
    case 6: Particle::System::NewBigSplash(x, y, z); return 0;
    case 7: return Particle::System::NewBubble(x, y, z);
    }
    return (u32)Particle::System::New(uid, pid, x, y, z, d, 0);
}

extern "C++" void *Coop_PtclSimple(u32 pid, fx32 x, fx32 y, fx32 z) {
    Coop_PtclNote(0xffffffff, pid, x, y, z, 0);
    return Particle::System::NewSimple(pid, x, y, z);
}

extern "C++" int Coop_PtclNew(u32 uid, u32 pid, fx32 x, fx32 y, fx32 z, const Vector3_16f *d,
                              dPa_c::level_c::callback_c *cb) {
    Coop_PtclNote(uid, pid, x, y, z, d);
    return Particle::System::New(uid, pid, x, y, z, d, cb);
}

/* each frame: drop the emitters our player no longer keeps */
void Coop_PtclOut(void) {
    CoopSync *sy = Coop_GetSync();
    CoopPlayerState *st = Coop_LocalSt();
    int k;
    if (st == 0)
        return;
    for (k = 0; k < 3; k++)
        if ((u16)(sy->logFrame - sy->emF[k]) > 1)
            st->em[k].pid = 0;
}

/* on the puppet's console: the same effects, at the puppet */
void Coop_PtclIn(daPly_c *p, const CoopFx *fx) {
    const CoopPlayerState *st = (const CoopPlayerState *)((const u8 *)fx - 0x1c);
    CoopSync *sy = Coop_GetSync();
    int k, n;
    for (k = 0; k < 3; k++) {
        const CoopPtcl *c = &st->em[k];
        Vector3_16f d;
        u32 pid = c->pid & 0x3fff;
        if (c->pid == 0) {
            sy->emPid[k] = 0;
            continue;
        }
        if (sy->emPid[k] != (u16)(pid | c->kind << 12))
            sy->emUid[k] = 0;
        sy->emPid[k] = (u16)(pid | c->kind << 12);
        d.x = c->d[0], d.y = c->d[1], d.z = c->d[2];
        sy->emUid[k] = Coop_PtclStart(c->kind, sy->emUid[k], pid, p->mPos.x + ((s32)c->o[0] << 12),
            p->mPos.y + ((s32)c->o[1] << 12), p->mPos.z + ((s32)c->o[2] << 12), (c->pid & 0x8000) ? &d : 0);
    }
    n = (u8)(st->ptSeq - sy->ptSeen);
    if (n > 3)
        n = 3;
    sy->ptSeen = st->ptSeq;
    for (; n > 0; n--) {
        const CoopPtcl *c = &st->one[(u8)(st->ptSeq - n) % 3];
        fx32 x = p->mPos.x + ((s32)c->o[0] << 12), y = p->mPos.y + ((s32)c->o[1] << 12), z = p->mPos.z + ((s32)c->o[2] << 12);
        Vector3_16f d;
        d.x = c->d[0], d.y = c->d[1], d.z = c->d[2];
        if (c->pid == 0x3ffe)
            Particle::RunningSlidingDustAt(x, y, z);
        else if (c->pid == 0x3ffd)
            Particle::MegaRunningSlidingDustAt(x, y, z);
        else if (c->pid & 0x4000)
            Particle::System::NewSimple(c->pid & 0x3fff, x, y, z);
        else
            Coop_PtclStart(c->kind, 0, c->pid & 0x3fff, x, y, z, (c->pid & 0x8000) ? &d : 0);
    }
}



#pragma thumb on
extern "C" void *LoadFile(int handle);
extern "C" void Deallocate(void *handle);
/* sm64ds-coop: the life icon and minimap caps in the co-op (VS) colours */
extern "C" u16 data_ov001_020ab958[];
void Coop_FixLifeIcon(void) {
    volatile u16 *obj = (volatile u16 *)0x05000600;
    int i, p;
    for (p = 10; p <= 13; p++) {
        obj[p * 16 + 14] = p == 10 ? 0x1a9f : 0x053f;
        obj[p * 16 + 15] = p == 10 ? 0x3b5f : 0x323f;
    }
    p = Coop_GetLocalAid() & 3;
    p = p == 0 ? 13 : 9 + p;
    for (i = 0; i < 2; i++)
        data_ov001_020ab958[i * 4 + 2] = (u16)((data_ov001_020ab958[i * 4 + 2] & 0x0fff) | (p << 12));
    /* co-op loads the VS minimap sheet: its caps need the VS cap icons (palettes) */
    for (i = 0; i < 3; i++)
        ((void **)Coop_MmCapIcons)[i] = ((void **)Coop_MmVsCapIcons)[i];
    /* the same row on the main engine: the icon is drawn there when the HUD is on the top screen */
    for (i = 0; i < 16; i++)
        ((volatile u16 *)0x05000200)[p * 16 + i] = ((u16 *)(data_020a94c0 + 0))[i] = obj[p * 16 + i];
    data_020a94c0[0x20] = (u8)p;
    {   /* Mario, Luigi and Wario's own rows (the story palette, rows 10..12):
           kept to show their icons in row 11 (a VS row two players leave free) */
        u16 *h = (u16 *)LoadFile(0x022a); /* d_2d_btm_icon_ncl.bin (rows 9..15) */
        CoopSync *sy = Coop_GetSync();
        if (h != 0) {
            for (i = 0; i < 48; i++)
                sy->storyPal[i] = h[16 + i];
            sy->storyPalOk = 1;
            Deallocate(h);
        }
    }
}
#pragma thumb off
