/* sm64ds-coop: the retail WBT (wireless block transfer) context, never used
   by the co-op link: stubbed, its space hosts part of the world sync. */
#include "daPly_c.h"
#include "dActor_c.h"
#include "coop.h"
#include "daShl_c.h"
extern "C" {
int data_0209a064 = -1;
int data_0209a068 = -1;
int data_0209a06c = -1;
}
extern "C" daPly_c *gPlayers[];
extern "C" unsigned char gGameMode;
static inline int IsVsMode(void) { return gGameMode == 1; }
extern "C" void Coop_NoteDeath(int id);
/* ---- object hits (BgChEvt) ----
   A ground pound, punch, kick or bump from below the local player deals to a
   level object (sign posts, stakes, blocks, switches...) is delivered as
   usual and noted in our enemy block; the other consoles deal it again with
   our puppet (Coop_SyncEnemies, d_a_ply_methods). */
#include "daKrb_c.h"
#include "daBmb_c.h"
#include "SharedFilePtr.h"
#include "OamAttr.h"
#include "nitro/pad/pad.h"
#include "dExtAnmModel_c.h"
extern "C" char _ZTV10dBgW_KcMbg[], _ZTV14dExtAnmModel_c[], _ZTV15dExtAnm2Model_c[], _ZTV17dExtSimpleModel_c[];
extern "C" char OV075_TEXT_START[], OV075_BSS_END[];
#include "dExtAnm2Model_c.h"
#include "math/CalcLib.h"
#include "daObjHatenaSwitch_c.h"
#include "daStar_c.h"
extern "C" signed char gNumStageStars[];
#include "SaveBlock.h"
extern "C" u8 data_020a94c0[];

static inline int Coop_IsEnemyKind(const dActor_c *a) {
    u16 id = a->actorID;
    return (id >= 200 && id <= 202) /* Goombas */ || id == 206 /* Bob-omb */;
}
#if COOP_NATIVE /* Coop_Native() whenever active: the old state streaming never runs */
static inline int Coop_On(void) { return 0; }
#else
static inline int Coop_On(void) { return Coop_IsActive() && !IsVsMode() && !Coop_Native(); }
#endif

/* A platform-like object (dBgActor_c: a model and a moving mesh collider,
   whose vtable sits at +0x124): the other console's copy keeps running its
   own update -- players stand on it -- and is only put where the owner's is. */
int Coop_IsBg(const dActor_c *a) {
    return *(const u32 *)((const u8 *)a + 0x124) == (u32)_ZTV10dBgW_KcMbg;
}

/* ---- loaded files: an animation is sent as its FAT file id (each console
   has the file at its own heap address) ---- */
#pragma thumb on
void Coop_NoteFile(SharedFilePtr *f) {
    CoopSync *sy;
    int i, j = -1;
    if (!Coop_IsActive() || (u32)f - (u32)OV075_TEXT_START < (u32)OV075_BSS_END - (u32)OV075_TEXT_START)
        return; /* the lobby's handles (ov075) are gone with it */
    sy = Coop_GetSync();
    for (i = 0; i < 128; i++) {
        SharedFilePtr *e = sy->files[i];
        if (e == f)
            return;
        if (j < 0 && (e == 0 || e->numRefs == 0 || e->filePtr == 0))
            j = i;
    }
    if (j >= 0)
        sy->files[j] = f;
}
int Coop_FileId(const void *ptr) {
    CoopSync *sy = Coop_GetSync();
    int i;
    if (ptr != 0)
        for (i = 0; i < 128; i++) {
            SharedFilePtr *e = sy->files[i];
            if (e != 0 && e->filePtr == ptr && e->numRefs != 0)
                return e->fileID;
        }
    return 0;
}
void *Coop_FilePtr(int id) {
    CoopSync *sy = Coop_GetSync();
    int i;
    for (i = 0; i < 128; i++) {
        SharedFilePtr *e = sy->files[i];
        if (e != 0 && e->fileID == id && e->numRefs != 0 && e->filePtr != 0)
            return e->filePtr;
    }
    return 0;
}
#pragma thumb off

/* The models inside an actor, found by their vtables (any class): up to 2. */
int Coop_Models(dActor_c *a, dExtSimpleModel_c **out) {
    int n = 0;
    u32 o;
    for (o = 0xd4; o < 0x380 && n < 2; o += 4) {
        u32 v = *(u32 *)((u8 *)a + o);
        if (v == (u32)_ZTV14dExtAnmModel_c || v == (u32)_ZTV15dExtAnm2Model_c ||
            v == (u32)_ZTV17dExtSimpleModel_c) {
            out[n++] = (dExtSimpleModel_c *)((u8 *)a + o);
            o += 0x4c;
        }
    }
    return n;
}
dExtAnmModel_c *Coop_AnmModel(dActor_c *a) {
    dExtSimpleModel_c *m[2];
    int i, n = Coop_Models(a, m);
    for (i = 0; i < n; i++)
        if (*(u32 *)m[i] != (u32)_ZTV17dExtSimpleModel_c)
            return (dExtAnmModel_c *)m[i];
    return 0;
}

/* ---- shared ids for what actors spawn ----
   A level object has its death-table id on every console. What an actor
   spawns while it runs gets one derived from its spawner's and its count of
   children: the same on every console. When the spawner is run by this
   console (the others only show it), the spawn is sent so they create it. */
dActor_c *Coop_FindObj(int id);
extern "C" int Coop_NewId(int id, dActor_c *a) {
    CoopSync *sy;
    dActor_c *p;
    int n, h;
    a->pad_0cd[0] = 0; /* frames the host has not listed it (Coop_SkipActor) */
    if (id != -1 || !Coop_On())
        return id;
    switch (a->actorID) { /* sounds, score popups, cameras: each console's own */
    case 177: case 330: case 331: case 332: case 333: case 334: case 335:
    case 350: case 351: case 352: case 359:
        return -1;
    }
    sy = Coop_GetSync();
    p = sy->cur;
    if (p == 0 || p->shouldBeKilled ||
        ((p->mDeathTableID == -1 || p->actorID == 0xbf) &&
         !(a->actorID == 0xb3 && p == (dActor_c *)gPlayers[0]))) /* a silver star our player drops: shared */
        return -1;
    for (h = 0; h < 4; h++)
        if (sy->repT[h] != 0 && sy->rep[h] == p && a->actorID != 0xb2) { /* the other console's copy comes
               (not a star: ours runs the "a star appears" pause, which waits for it) */
            a->pad_0cd[0] = 0xfe; /* removed on its first update */
            return -1;
        }
    /* same spawner, same kind, same spot (64-unit grid) -> same id on every
       console; n tells apart several from one update (a coin spray) */
    if (sy->burstParent != p || sy->burstFrame != sy->logFrame)
        sy->burstN = 0;
    sy->burstParent = p;
    sy->burstFrame = sy->logFrame;
    n = sy->burstN++;
    h = (a->mPos.x >> 18) * 7 + (a->actorID == 0xb2 ? 0 : (a->mPos.y >> 18) * 13) + (a->mPos.z >> 18) * 29; /* a star's height: the hitter's */
    id = -0x400 - ((p->mDeathTableID * 37 + a->actorID * 11 + h * 3 + n * 101 + 1) & 0x3fff);
    if (a->actorID == 0xb2) { /* a star: keep ours (its pause waits for it), drop theirs */
        dActor_c *o = Coop_FindObj(id);
        if (o != 0) {
            o->mDeathTableID = -1;
            o->MarkForDestruction();
        }
    } else if (Coop_FindObj(id) != 0) { /* the other console's copy came first: drop ours */
        a->pad_0cd[0] = 0xfe;
        return -1;
    }
    Coop_Log(5, n, id, a->actorID);
    {
        CoopSpawn *q = &sy->spq[sy->spqNext++ & (COOP_SPQ - 1)];
        q->id = (s16)id;
        q->parent = p->mDeathTableID;
        q->actorID = a->actorID;
        q->n = (u8)n;
        q->age = 0;
        q->param = a->param1;
        q->x = (s16)(a->mPos.x >> 12);
        q->y = (s16)(a->mPos.y >> 12);
        q->z = (s16)(a->mPos.z >> 12);
        q->ry = a->mAngle.y;
    }
    return id;
}

/* The other console spawned this: create ours, with its id. */
#pragma thumb on
void Coop_ApplySpawn(const CoopSpawn *q) {
    CoopSync *sy = Coop_GetSync();
    int i, h;
    Vector3 pos;
    Vector3_16 rot;
    dActor_c *o;
    if (q->id == 0 || q->age >= 30)
        return;
    if ((o = Coop_FindObj(q->id)) != 0) {
        o->pad_0cd[0] = 0; /* still there on the host */
        return;
    }
    for (i = 0; i < 8; i++)
        if (sy->gone[i] == q->id && (u16)(sy->logFrame - sy->goneF[i]) < 60)
            return;
    h = q->parent & 127;
    pos.x = (s32)q->x << 12;
    pos.y = (s32)q->y << 12;
    pos.z = (s32)q->z << 12;
    rot.x = 0;
    rot.y = q->ry;
    rot.z = 0;
    Coop_Log(6, q->parent == -1, q->id, q->actorID);
    o = dActor_c::Spawn(q->actorID, q->param, pos, &rot, -1, q->id);
    if (o != 0 && q->actorID == 0xb3 && q->param == 0x10 && gPlayers[1] != 0) {
        /* a silver star the other player dropped: one less here too, and it heads home */
        if (gNumStageStars[0] > 0)
            gNumStageStars[0]--;
        ((daStar_c *)o)->SeekNewMarker(gPlayers[1], 0);
    }
}
#pragma thumb off

#pragma thumb on
void Coop_DoObjEv(dActor_c *o, dActor_c *by, int kind) {
    CoopSync *sy = 0;
    dActor_c *was = 0;
    if (Coop_On()) {
        sy = Coop_GetSync();
        was = sy->cur;
        sy->cur = o; /* what pops out of it is its child, on every console */
    }
    switch (kind) {
    case COOP_OBJ_POUND: o->OnGroundPounded(*by); break;
    case COOP_OBJ_ATK1: o->OnAttacked1(*by); break;
    case COOP_OBJ_ATK2: o->OnAttacked2(*by); break;
    case COOP_OBJ_KICK: o->OnKicked(*by); break;
    case COOP_OBJ_CANNON: o->OnHitByCannonBlastedChar(*by); break;
    case COOP_OBJ_MEGA: o->OnHitByMegaChar(*(daPly_c *)by); break;
    default: o->OnHitFromUnderneath(*by); break;
    }
    if (sy != 0)
        sy->cur = was;
}
#pragma thumb off

#pragma thumb on
extern "C" void Coop_ObjEv(dActor_c *owner, dActor_c *other, int kind) {
    Coop_DoObjEv(owner, other, kind);
    if (other == (dActor_c *)gPlayers[0] && owner->mDeathTableID >= 0 && Coop_On()) {
        CoopEnemyBlock *b = Coop_TxEnemies();
        CoopSync *sy = Coop_GetSync();
        s16 ev = (s16)((kind << 12) | (owner->mDeathTableID & 0xfff));
        /* the same hit held on (Mega Mario leaning on it): once per 30 frames */
        if (ev == sy->lastEv && (u16)(sy->logFrame - sy->lastEvF) < 30)
            return;
        sy->lastEv = ev;
        sy->lastEvF = sy->logFrame;
        b->objEv[b->objCnt & 3] = (s16)((kind << 12) | (owner->mDeathTableID & 0xfff));
        Coop_Log(1, kind, owner->mDeathTableID, owner->actorID);
        Coop_GetSync()->dlast[0] = b->objEv[b->objCnt & 3];
        b->objCnt++;
    }
}
#pragma thumb off

/* The live object with this shared id (not a player). */
dActor_c *Coop_FindObj(int id) {
    dActor_c *a;
    for (a = dActor_c::Next(0); a != 0; a = dActor_c::Next(a))
        if (a->mDeathTableID == id && a->actorID != 0xbf && !a->shouldBeKilled)
            return a;
    return 0;
}

/* sm64ds-coop: a puppet's trailing egg. The egg's model comes from the
   player's mEggParams (0 picks the square variant), which only the owner's
   swallow sets: give it the plain egg. */
void Coop_SpawnPuppetEgg(daPly_c *p) {
    p->mEggParams = 1;
    p->SpawnEgg();
}

int Coop_IsHeldHidden(const dActor_c *a);
void Coop_PoseIn(dActor_c *a, const CoopSnap *sn);
int Coop_OwnsEnemy(const dActor_c *a);
/* dActor_c::BeforeBehavior: 1 = skip the update. What the other console
   runs (a fresh state of it came in) shows that state and runs nothing of its
   own here; a platform still runs (Coop_IsBg). */
static int Coop_SkipActorBody(dActor_c *a, CoopSync *sy);
extern "C" u16 OS_GetTickLo(void);
extern "C" int Coop_SkipActor(dActor_c *a) {
    CoopSync *sy;
    u16 t0;
    int r;
    if (!Coop_On())
        return 0;
    sy = Coop_GetSync();
#if COOP_PROF
    t0 = OS_GetTickLo();
    r = Coop_SkipActorBody(a, sy);
    sy->prof[2] += (u16)(OS_GetTickLo() - t0);
    return r;
#else
    (void)t0; (void)r;
    return Coop_SkipActorBody(a, sy);
#endif
}
static int Coop_SkipActorBody(dActor_c *a, CoopSync *sy) {
    int i;
    if (a->mDeathTableID == -1 && a->pad_0cd[0] == 0xfe) { /* a second copy of something shared */
        a->pad_0cd[0] = 0;
        a->MarkForDestruction();
        return 1;
    }
    sy->cur = a;
    if (a->mDeathTableID == -1 || a->actorID == 0xbf)
        return 0;
    if (a->mDeathTableID <= -0x400 && !Coop_IsHost() && Coop_PeerLinked()) {
        /* the host keeps the list of what exists: gone there, gone here */
        if (a->pad_0cd[0] < 255)
            a->pad_0cd[0]++;
        if (a->pad_0cd[0] > 200) {
            Coop_Log(7, 0, a->mDeathTableID, a->actorID);
            a->mDeathTableID = -1; /* gone on the host already: no echo */
            a->MarkForDestruction();
            return 1;
        }
    }
    if (Coop_IsEnemyKind(a) && Coop_IsHeldHidden(a)) {
        a->mFlags |= 0x20; /* not drawn (BeforeRender); BeforeBehavior clears it later */
        return 1;
    }
    for (i = 0; i < COOP_SNAPS; i++) {
        const CoopSnap *sn = &sy->snap[i];
        if (sn->e.id == a->mDeathTableID && sn->age < 30) {
            if (Coop_OwnsEnemy(a))
                return 0;
            Coop_PoseIn(a, sn);
            if (a->mDeathTableID <= -0x400) { /* where it stops, it stays */
                int k;
                for (k = 0; k < 4 && sy->pin[k][0] != a->mDeathTableID; k++)
                    ;
                if (k == 4)
                    k = sy->pinNext++ & 3;
                sy->pin[k][0] = a->mDeathTableID;
                sy->pin[k][1] = sn->e.x;
                sy->pin[k][2] = sn->e.y;
                sy->pin[k][3] = sn->e.z;
            }
            /* spawned items keep their own update (rise out of the box, get
               drawn); only their place comes from the owner */
            return a->mDeathTableID > -0x400 && !Coop_IsBg(a);
        }
    }
    if (a->mDeathTableID <= -0x400 && !Coop_OwnsEnemy(a))
        for (i = 0; i < 4; i++)
            if (sy->pin[i][0] == a->mDeathTableID) { /* the owner stopped sending: hold its last place */
                a->mPos.x = (s32)sy->pin[i][1] << 12;
                a->mPos.y = (s32)sy->pin[i][2] << 12;
                a->mPos.z = (s32)sy->pin[i][3] << 12;
                break;
            }
    return 0;
}

#pragma thumb on
extern "C" void Coop_NoteGone(dActor_c *a) {
    CoopSync *sy;
    int i;
    if (!Coop_On())
        return;
    sy = Coop_GetSync();
    if (sy->cur == a)
        sy->cur = 0;
    for (i = 0; i < 4; i++) {
        if (sy->dupe[i] == a)
            sy->dupe[i] = 0;
        if (sy->rep[i] == a)
            sy->repT[i] = 0;
    }
    /* not while the whole stage is being torn down (our player goes too) */
    if (gPlayers[0] == 0 || gPlayers[0]->shouldBeKilled)
        return;
    if (a->mDeathTableID <= -0x400) {
        sy->goneF[sy->goneNext & 7] = sy->logFrame, sy->gone[sy->goneNext++ & 7] = a->mDeathTableID;
        Coop_NoteDeath(a->mDeathTableID);
        Coop_Log(3, 1, a->mDeathTableID, a->actorID);
    } else if (a->mDeathTableID >= 0 && a->mDeathTableID < 512 && a->actorID != 0xbf && !Coop_IsHeldHidden(a)) {
        sy->goneBits[a->mDeathTableID >> 5] |= 1u << (a->mDeathTableID & 31);
        Coop_Log(3, 0, a->mDeathTableID, a->actorID);
    }
}
#pragma thumb off

#pragma thumb on
extern "C" int Coop_CcSkip(u32 a, u32 b) {
    int i;
    u32 me;
    if (gPlayers[0] == 0 || !Coop_On())
        return 0;
#if COOP_PROF
    Coop_GetSync()->prof[3]++;
#endif
    me = gPlayers[0]->uniqueID;
    if (a == me || b == me)
        return 0;
    for (i = 1; i < COOP_MAX_PLAYERS; i++) {
        daPly_c *p = gPlayers[i];
        if (p != 0 && (p->uniqueID == a || p->uniqueID == b))
            return 1;
    }
    return 0;
}
#pragma thumb off

/* Is this enemy held hidden by the other console (in its player's mouth)? */
int Coop_IsHeldHidden(const dActor_c *a) {
    CoopSync *sy;
    int i;
    if (!Coop_IsActive() || a->mDeathTableID < 0)
        return 0;
    sy = Coop_GetSync();
    for (i = 0; i < 6; i++)
        if (sy->hidden[i] == a->mDeathTableID)
            return 1;
    return 0;
}

void DeathTable_SetBit(int id);
extern "C" void Coop_TrackDeath(int id) {
    DeathTable_SetBit(id); /* sent by the paged death table: no event */
    if (id < 0)
        Coop_NoteDeath(id);
}

extern "C" void *Coop_LoadFile(SharedFilePtr *f) {
    void *p = f->Load();
    if (p != 0)
        Coop_NoteFile(f);
    return p;
}

extern "C" void DC_FlushRange(const void *p, u32 n);
#if COOP_LOG
/* Debug journal, read live by tools/coopmon.py. */
extern "C" void Coop_Log(int t, int a, int b, int c) {
    CoopSync *sy;
    if (!Coop_IsActive())
        return;
    sy = Coop_GetSync();
    {   /* and push it out: the emulator's debug-print port (no$gba style,
           melonDS prints it to its log); a real DS ignores the write */
        char *buf = sy->dbuf;
        int k = 0, j, v;
        int vals[5];
        vals[0] = Coop_IsHost();
        vals[1] = sy->logFrame;
        vals[2] = t;
        vals[3] = a;
        vals[4] = b;
        buf[k++] = 'C'; buf[k++] = 'O'; buf[k++] = 'O'; buf[k++] = 'P';
        for (j = 0; j < 6; j++) {
            v = j < 5 ? vals[j] : c;
            buf[k++] = ' ';
            if (v < 0) {
                buf[k++] = '-';
                v = -v;
            }
            {
                char d[6];
                int m = 0;
                do {
                    d[m++] = (char)('0' + v % 10);
                    v /= 10;
                } while (v != 0 && m < 6);
                while (m > 0)
                    buf[k++] = d[--m];
            }
        }
        buf[k++] = '\n';
        buf[k] = 0;
        DC_FlushRange(buf, 40);
        *(volatile u32 *)0x04fffa10 = (u32)buf;
    }
}
#endif

/* We are about to play the other console's action on this object: what it
   spawns in the next 2 s is the other console's to send. */
void Coop_MarkReplay(dActor_c *o) {
    CoopSync *sy = Coop_GetSync();
    int i = sy->repNext++ & 3;
    sy->rep[i] = o;
    sy->repT[i] = 120;
}

extern SharedFilePtr *const data_ov002_020ff480[196];
void Coop_PtclOut(void);
void Coop_PtclIn(daPly_c *p, const CoopFx *fx);
/* sm64ds-coop: the power-ups and the ridden shell, on the puppet */
/* A "!" or star switch our player pressed: the others press theirs (their
   red/blue boxes turn solid too). Its byte at 0x31e keeps the last state. */
static void Coop_SwitchesOut(daPly_c *p) {
    int k;
    for (k = 0xb; k <= 0xc; k++) {
        dActor_c *a = 0;
        while ((a = dActor_c::FindWithActorID(k, a)) != 0) {
            u8 *was = (u8 *)a + 0x31e;
            s32 st = *(s32 *)((u8 *)a + 0x340);
            if (*was == 0 && st != 0 && a->mDeathTableID >= 0 && Vec3_Dist(&a->mPos, &p->mPos) < 0xc0000)
                Coop_ObjEv(a, p, COOP_OBJ_POUND);
            *was = st != 0;
        }
    }
    /* the "?" switch (26): its save flag (the red boxes read it) comes from
       the other console too (enemy block flags bit 1) */
    {
        const CoopEnemyBlock *r = Coop_RxEnemies();
        dActor_c *a = 0;
        if ((r->flags & 2) && Coop_GetSync()->objLevel == r->level)
            gSaveBlock.file.flags1 |= 0x80000000;
        if (!(gSaveBlock.file.flags1 & 0x80000000))
            return;
        /* pressed (here or there): every switch shows it, as when the course loads with it */
        while ((a = dActor_c::FindWithActorID(26, a)) != 0) {
            daObjHatenaSwitch_c *w = (daObjHatenaSwitch_c *)a;
            if (w->mActiveMeshCollider != &w->mStaticMeshCollider)
                continue;
            if (w->mActiveMeshCollider->IsEnabled())
                w->mActiveMeshCollider->Disable();
            w->mActiveMeshCollider = &w->mMovingMeshCollider;
            w->mAnmModel.currFrame = w->mAnmModel.GetFrameCount() << 12;
            w->mAnmModel.Advance();
        }
    }
}

extern "C++" void Coop_PowersOut(daPly_c *p, CoopFx *fx) {
    Coop_PtclOut();
    Coop_SwitchesOut(p);
    fx->powers = (u8)((p->mDrawnIsMetal ? 1 : 0) | (p->mPlayerTexFrame ? 2 : 0) | (p->mDrawnHasWings ? 4 : 0) |
                      (p->mDrawnIsBalloon ? 8 : 0) | (p->mIsFire ? 0x10 : 0) | (p->mIsMetal ? 0x20 : 0));
    fx->shellId = p->mRidingShell ? ((dActor_c *)(void *)p->mRidingShell)->mDeathTableID : 0;
}

extern "C++" void Coop_PowersIn(daPly_c *p, const CoopFx *fx) {
    Coop_PtclIn(p, fx);
    p->mOpacity = fx->opacity;
    if (fx->scaleY != 0) { /* the stomp squash and other scale anims */
        p->mScale.x = p->mScale.z = (fx32)fx->scaleXZ << 4;
        p->mScale.y = (fx32)fx->scaleY << 4;
    }
    {   /* its power-ups, as its console draws them (blink included) */
        u8 w = fx->powers;
        {   /* metal on/off (0x20, live): hand the animation between the two
               models as InitMetalWario/EndMetal do; 1 = drawn (blinks) */
            u32 v = p->param1 & 0xff;
            int on = (w >> 5) & 1;
            if (v >= 4 || p->mModels.mBodyModels[4] == 0 || p->mModels.mBodyModels[v] == 0)
                on = 0, w &= ~1;
            else if (on && !p->mIsMetal)
                p->mModels.mBodyModels[4]->Copy(*p->mModels.mBodyModels[v],
                    (char *)data_ov002_020ff480[p->mCharFileBase + v]->filePtr, 0);
            else if (!on && p->mIsMetal)
                p->mModels.mBodyModels[v]->Copy(*p->mModels.mBodyModels[4],
                    (char *)data_ov002_020ff480[p->mCharFileBase + v]->filePtr, 0);
            p->mIsMetal = (u8)on;
            p->mDrawnIsMetal = (u8)(on & w);
        }
        p->mIsVanish = p->mPlayerTexFrame = (w >> 1) & 1;
        p->mHasWings = p->mDrawnHasWings = (w >> 2) & 1;
        {   /* balloon: its model, its float anim and height, as St_Balloon_Init */
            extern int gBMarioStartAnimationFile[];
            int on = (w >> 3) & 1;
            if (on && !p->mIsBalloon) {
                p->mModels.mAnmModel1.SetAnim((BCA_File *)((void *)gBMarioStartAnimationFile[1]), 0x40000000, 0x1000, 0);
                p->mModels.mAnmModel1.currFrame = 0;
            }
            if (on) {
                p->mModels.mAnmModel1.Advance();
                p->mModelOffsetY = 0x64000;
                p->mBalloonTimer = 0x100; /* no local blink: its console's comes */
            } else if (p->mIsBalloon)
                p->mModelOffsetY = 0;
            p->mIsBalloon = p->mDrawnIsBalloon = (u8)on;
        }
        p->mIsFire = (w >> 4) & 1;
        p->mPowerupTimer = (w & 0x2f) ? 0x100 : 0; /* no local end, no local blink */
        {   /* the shell it rides: same ride here, through the game's own calls */
            dActor_c *sh = (fx->shellId != 0 && fx->shellId != -1) ? Coop_FindObj(fx->shellId) : 0;
            if (sh != 0 && p->mRidingShell == 0) {
                if (p->StartShellRide((daShl_c *)(void *)sh))
                    ((daShl_c *)(void *)sh)->mCarrier = p;
            } else if (sh == 0 && p->mRidingShell != 0)
                p->LeaveShellRide();
            if (sh != 0 && p->mRidingShell != 0)
                p->mModelOffsetY = 0x46000; /* on top, as St_Shell_Main draws it */
        }
    }
}

extern "C" u8 data_020a94c0[];

/* the star select reloads the story palettes: its life icon (the co-op
   Yoshi entry) gets this player's VS row back, every frame (arm9: runs in menus) */
extern void *gCurrentScene;
extern "C" OamAttr data_ov001_020ab968[], data_ov001_020ab988[], data_ov001_020ab9a8[];
#pragma thumb on

/* Every frame: the shown character's icon colours. Yoshi: this player's VS row
   (the star select reloads the story palettes: its row p back); Mario, Luigi,
   Wario: their story row, in row 11 on both engines, which their icons use. */
extern "C" void Coop_FixStarSelIcon(void) {
    int i, p = data_020a94c0[0xf20], ch, star;
    CoopSync *sy = Coop_GetSync();
    star = gCurrentScene != 0 && *(u16 *)((u8 *)gCurrentScene + 0xc) == 4;
    if (!star && gPlayers[0] == 0)
        return; /* (menus: not our palettes) */
    ch = gPlayers[0] != 0 && !star ? gPlayers[0]->mCharacter & 3 : gSaveBlock.file.mCharacter & 3;
    if (ch == 3) {
        if (p >= 10 && star)
            for (i = 0; i < 8; i++)
                ((volatile u32 *)(0x05000200 + p * 32))[i] = ((u32 *)(data_020a94c0 + 0xf00))[i];
        return;
    }
    if (!sy->storyPalOk)
        return;
    for (i = 0; i < 16; i++)
        ((volatile u16 *)0x05000760)[i] = ((volatile u16 *)0x05000360)[i] = sy->storyPal[ch * 16 + i];
    {
        OamAttr *l = ch == 0 ? data_ov001_020ab988 : ch == 1 ? data_ov001_020ab9a8 : data_ov001_020ab968;
        for (i = 0; i < 4; i++) /* (no table: a mod's .rodata does not survive the link) */
            l[i].attr2 = (u16)((l[i].attr2 & 0x0fff) | (11 << 12));
    }
}
#pragma thumb off


#include "SaveData.h"


/* sm64ds-coop PROOF OF CONCEPT: the co-op lobby (scene ENTRY, 6) shows
   player 2 as Mario instead of the red Yoshi -- his body model with the
   lobby's own Mario wait (M_ENTRY_WAIT), the Yoshi head hidden. Run from
   Coop_Tick, every lobby frame. */
#include "dEntObj_c.h"
#include "SharedFilePtr.h"
#pragma thumb on
extern void *data_020a0f7c;
/* The co-op lobby shows each player as the character saved in the host's file
   (arc0 body + cap head, and the unused per-character lobby waits). Files: per character M, L, W: body, head, wait, wait_end;
   then Luigi's head BTP. (code, not a table: a mod's .rodata does not survive the link) */
static u16 Coop_LobbyFile(u32 i) {
    switch (i) {
    case 0: return 0x8083; case 1: return 0x8081; case 2: return 0x503; case 3: return 0x504;
    case 4: return 0x8080; case 5: return 0x807e; case 6: return 0x4ec; case 7: return 0x4ed;
    case 8: return 0x80ba; case 9: return 0x80b8; case 10: return 0x553; case 11: return 0x554;
    default: return 0x8025; /* L_tx_headtrans.btp: Luigi's head shows its frame 0 */
    }
}
extern "C" int Coop_LobbyChar(int slot);
extern "C" void Coop_LobbyMario(void) {
    SharedFilePtr *m;
    CoopSync *sy;
    CoopLobby *l;
    u8 *sc = (u8 *)gCurrentScene;
    dEntObj_c *e;
    UnknownVsPlayer *f;
    u32 i, k;
    int p, c;
    if (sc == 0 || *(u16 *)(sc + 0xc) != 6 || (e = *(dEntObj_c **)(sc + 0x50)) == 0) {
        if (data_020a0f7c != 0)
            Coop_GetSync()->lobby = 0; /* the lobby heap is gone */
        return;
    }
    if (data_020a0f7c == 0)
        return;
    sy = Coop_GetSync();
    if (sy->lobby == 0) {
        l = (CoopLobby *)::operator new[](sizeof(CoopLobby));
        if (l == 0)
            return;
        for (i = 0; i < sizeof(CoopLobby) / 4; i++)
            ((u32 *)l)[i] = 0;
        l->btp[0] = 0xffff; /* the empty eye sequence: any frame the counter reaches */
        sy->lobby = l;
        m = (SharedFilePtr *)l->fp;
        for (i = 0; i < 13; i++) {
            m[i].func_02017e0c(Coop_LobbyFile(i));
            if (i == 12)
                dExtAnmTexPat_c::LoadFile(m[i]);
            else if ((i & 3) >= 2)
                dExtFrameCtrl_c::LoadFile(m[i]);
            else
                dExtSimpleModel_c::LoadFile(m[i]);
        }
        for (i = 0; i < 13; i++)
            if (m[i].filePtr == 0) {
                l->done[0] = l->done[1] = l->done[2] = l->done[3] = 1; /* (missing: the Yoshis stay) */
                return;
            }
        dExtAnmTexPat_c::Prepare(*(BMD_File *)m[5].filePtr, *(BTP_File *)m[12].filePtr);
        for (i = 0; i < 12; i++)
            l->nmat[i] = ((BMD_File *)m[i].filePtr)->numMaterials;
    }
    l = sy->lobby;
    m = (SharedFilePtr *)l->fp;
    for (p = 0; p < 4; p++) {
        f = &e->mPlayers[p];
        if (l->done[p] || f->mModel.data.modelFile == 0 || f->mAnimation.data.modelFile == 0)
            continue;
        c = Coop_LobbyChar(p);
        if (c < 0)
            continue; /* not known yet */
        l->done[p] = 1;
        if (c == 3)
            continue; /* Yoshi: the lobby's own */
        k = (u32)c * 4;
        ((BMD_File *)m[k].filePtr)->numMaterials = (u16)l->nmat[k]; /* real counts while */
        ((BMD_File *)m[k + 1].filePtr)->numMaterials = (u16)l->nmat[k + 1]; /* SetFile builds */
        f->mAnimation.SetFile((BMD_File *)m[k + 1].filePtr, 1, 1); /* the head, where the Yoshi's was */
        if (c == 1)
            f->mTextureSequence.SetFile(*(BTP_File *)m[12].filePtr, 0, 0, 0); /* Luigi: held on frame 0 */
        else {
            f->mTextureSequence.file = (BTP_File *)l->btp; /* no Yoshi eyes */
            f->mTextureSequence.currFrame = 0;
        }
        f->mModel.SetFile((BMD_File *)m[k].filePtr, 1, 1);
        f->mModel.SetAnim(*(BCA_File *)m[k + 2].filePtr, 0, 0, 0x1000, 0);
        f->mModel.data.modelFile->numMaterials = 0; /* the lobby paints its Yoshi colour into */
        f->mAnimation.data.modelFile->numMaterials = 0; /* every material it counts: none */
    }
}
#pragma thumb off
