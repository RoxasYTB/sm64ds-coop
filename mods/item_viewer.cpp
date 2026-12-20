#include "base_types.h"
#include "nitro/fx/fx_types.h"
#include "menu/core/menu_state.h"
#include "menu/gfx2d/menu_sprite.h"
#include "menu/core/touch_state.h"
#include "menu/core/menu_work.h"
#include "menu/core/settings_screen.h"
#include "menu/item/item_state.h"
#include "menu/core/menu_pad.h"
#include "nitro/fx/fx_coprocessor.h"
#include "nitro/gx/gx_3d_immediate_commands.h"
#include "engine/math/progress_fraction.h"
#include "menu/core/menu_memory.h"
#include "nitro/gx/gx_3d_immediate.h"
#include "nitro/pad/pad_input.h"
#include "menu/file_select/file_select.h"
#include "menu/core/menu_input_lock.h"
#include "menu/item/menu_item.h"
#include "menu/item/item_viewer.h"
#include "menu/util/menu_math.h"
#include "menu/core/menu.h"
#include "menu/core/menu_message_window.h"
#include "menu/doodle/doodle_stage.h"

#define ITEMVIEW_POP_FRAMES   0x18
#define ITEMVIEW_PRESS_FRAMES 8
#define ITEMVIEW_POP_FIRST_PART   (FX32_CONST(1.0) / 3)
#define ITEMVIEW_POP_SHRINK       0x4b0
#define ITEMVIEW_POP_GROW         0x640
#define ITEMVIEW_PRESS_SQUASH     0x514
#define ITEMVIEW_PRESS_SLOPE_A    0x2ec
#define ITEMVIEW_PRESS_SLOPE_B    0xa28
#define ITEMVIEW_SLIDE_PIXELS     8

#define ITEM_TEXTURE_PICKER       1
#define ITEM_TEXTURE_FILE_SELECT  2
#define ITEM_TEXTURE_TITLE        6
#define ITEM_TEXTURE_OK_LOCALIZED 7
#define ITEM_TEXTURE_SETTINGS     8

#define ITEMROW_NEVER_SELECTABLE  1
#define ITEMROW_SELECTABLE_EARLY  2

#define ITEM_VIEW_KIND_NONE          0xa
#define ITEMVIEW_STATE_WORK_LOCKED   0xff

#define ITEMVIEW_BACKLIGHT_X_MIN 8
#define ITEMVIEW_BACKLIGHT_X_MAX 0x66
#define ITEMVIEW_BACKLIGHT_Y_MIN 0x50
#define ITEMVIEW_BACKLIGHT_Y_MAX 0x60
#define ITEMVIEW_SOUND_X_MIN     8
#define ITEMVIEW_SOUND_X_MAX     0x48
#define ITEMVIEW_SOUND_Y_MIN     0x20
#define ITEMVIEW_SOUND_Y_MAX     0x30
#define ITEMVIEW_HOLD_CHOOSE_FRAMES 0x3a
#define ITEMVIEW_PICKER_DISPLAY_SHOW 5

#define ITEMVIEW_POLYGON_ID           0x1b
#define ITEMVIEW_POLYGON_ID_FILE_MENU 0x1c
#define ITEMVIEW_ALT_LANG_WIDTH       72
#define ITEMVIEW_ALT_LANG_DEPTH_SHIFT 0xc
#define ITEMVIEW_NUMBER_DEPTH         0x14
#define ITEMVIEW_NUM_DIGITS           3
#define ITEMVIEW_DIGIT_BASE           10
#define ITEMVIEW_ALPHA_FULL           FX32_CONST(31)

int g_choice_state;

void MenuItemView::update_chosen()
{
    MenuItem* item;
    u16 id;
    int t;
    int scale;
    int pops;
    int thresh;
    MenuMenuState* pv;
    MenuBootArgs* boot_args;
    int kind;
    int pos_x;
    MenuItemLayout* layout;

    item = this->item;
    id = item->id;
    layout = item->layout;
    boot_args = g_menu_work->settings->boot_args;
    t = item->state->state_ticks;
    kind = layout->kind;
    pops = (id == BUTTON_PICKER_SHOW || id == BUTTON_PICKER_DRAW);
    thresh = pops ? ITEMVIEW_POP_FRAMES : ITEMVIEW_PRESS_FRAMES;
    pv = g_menu_work->states[STATES_STEP];
    pos_x = layout->home_x << 12;
    scale = FX32_CONST(1.0);

    if (t == 0) {
        input_lock_set(0);
        if (kind == ITEM_VIEW_KIND_TITLE) {
            item_view_request_item_state(this->item->id, BUTTON_FILE_SELECT, ITEM_FADE_OUT);
            item_view_request_item_state(this->item->id, BUTTON_VS, ITEM_FADE_OUT);
            item_view_request_item_state(this->item->id, BUTTON_MINIGAMES, ITEM_FADE_OUT);
            item_view_request_item_state(this->item->id, BUTTON_SETTINGS, ITEM_FADE_OUT);
        } else if ((u32)(id - BUTTON_FILE_A) <= BUTTON_FILE_C - BUTTON_FILE_A
                   && pv->current_state == FILE_ACTION_BUTTONS) {
            item_view_request_item_state(this->item->id, BUTTON_FILE_A, ITEM_SLIDE_OUT);
            item_view_request_item_state(this->item->id, BUTTON_FILE_B, ITEM_SLIDE_OUT);
            item_view_request_item_state(this->item->id, BUTTON_FILE_C, ITEM_SLIDE_OUT);
            item_view_request_item_state(this->item->id, BUTTON_FILE_MENU, ITEM_SLIDE_OUT);
            item_view_request_item_state(this->item->id, BUTTON_BACK, ITEM_SLIDE_OUT);
        }
        {
            int flag;
            flag = 1;
            item_view_play_choose_sound(id);
            switch (item->id) {
                case BUTTON_SOUND_MODE:
                    break;
                case BUTTON_SOUND_NEXT:
                    settings_step_sound_mode(1);
                    break;
                case BUTTON_SOUND_PREVIOUS:
                    settings_step_sound_mode(-1);
                    break;
                case BUTTON_BACKLIGHT_ON:
                    if (boot_args->backlight_on == 0) {
                        g_menu_work->callback(MENU_CMD_BACKLIGHT_ON);
                    }
                    break;
                case BUTTON_BACKLIGHT_OFF:
                    if (boot_args->backlight_on != 0) {
                        g_menu_work->callback(MENU_CMD_BACKLIGHT_OFF);
                    }
                    break;
                default:
                    flag = 0;
                    break;
            }
            if (flag != 0) {
                g_menu_work->settings->boot_args->draw_sound_and_backlight_text();
            }
        }
    }

    if (t < thresh) {
        int q;
        q = progress_ratio(t, thresh);
        if (pops != 0) {
            if (q < ITEMVIEW_POP_FIRST_PART) {
                int c;
                int w;
                w = q * 3;
                w <<= 2;
                if (w <= FX32_CONST(1.0)) {
                    c = FX_MUL(w, FX32_CONST(1.0));
                } else if (w <= FX32_CONST(3.0)) {
                    c = FX_MUL(w - FX32_CONST(1.0), FX32_CONST(0.5)) + FX32_CONST(1.0);
                } else {
                    c = FX_MUL(w - FX32_CONST(3.0), -FX32_CONST(2.0)) + FX32_CONST(2.0);
                }
                scale = FX32_ONE - FX_MUL(c, ITEMVIEW_POP_SHRINK);
            } else {
                int c;
                int w;
                w = ((q * 3 - FX32_CONST(1.0)) / 2) * 4;
                if (w <= FX32_CONST(1.0)) {
                    c = FX_MUL(w, FX32_CONST(0.5));
                } else if (w <= FX32_CONST(3.0)) {
                    c = FX_MUL(w - FX32_CONST(1.0), FX32_CONST(0.25)) + FX32_CONST(0.5);
                } else {
                    c = FX_MUL(w - FX32_CONST(3.0), -FX32_CONST(1.0)) + FX32_CONST(1.0);
                }
                scale = FX_MUL(c, ITEMVIEW_POP_GROW) + FX32_CONST(1.0);
            }
        } else {
            u16 s2;
            s2 = item->id;
            if (s2 == BUTTON_SOUND_PREVIOUS || s2 == BUTTON_SOUND_NEXT) {
                int dir;
                int w;
                int d8;
                dir = (s2 == BUTTON_SOUND_PREVIOUS) ? -1 : 1;
                w = q * 2;
                if (w > FX32_CONST(1.0)) {
                    w = -(w - FX32_CONST(2.0));
                }
                d8 = dir * ITEMVIEW_SLIDE_PIXELS;
                pos_x += d8 * w;
            } else {
                int c;
                int w;
                w = q * 4;
                if (w <= FX32_CONST(1.0)) {
                    c = FX_MUL(w, FX32_CONST(1.0));
                } else if (w <= FX32_CONST(3.0)) {
                    c = FX_MUL(w - FX32_CONST(1.0), -ITEMVIEW_PRESS_SLOPE_A) + FX32_CONST(1.0);
                } else {
                    c = FX_MUL(w - FX32_CONST(3.0), -ITEMVIEW_PRESS_SLOPE_B) + ITEMVIEW_PRESS_SLOPE_B;
                }
                scale = FX32_ONE - FX_MUL(c, ITEMVIEW_PRESS_SQUASH);
            }
        }
    } else {
        MenuSprite* p;
        int next;
        u16 s;
        p = sprite;
        next = 0;
        p->scale_y = FX32_CONST(1.0);
        p->scale_x = p->scale_y;
        s = item->id;
        switch (s) {
            case BUTTON_FILE_SELECT:
                menu_choose(MENU_CHOICE_FILE_SELECT);
                break;
            case BUTTON_VS:
                menu_choose(MENU_CHOICE_VS);
                break;
            case BUTTON_MINIGAMES:
                menu_choose(MENU_CHOICE_MINIGAMES);
                break;
            case BUTTON_SETTINGS:
                pv->requested_state = TITLE_SETTINGS;
                next = ITEM_FADE_OUT;
                break;
            case BUTTON_PICKER_SHOW:
                next = ITEM_HIDDEN;
                g_menu_work->states[STATES_SCREEN]->requested_state = SCREEN_PICKER_SHOW;
                break;
            case BUTTON_PICKER_DRAW:
                next = ITEM_HIDDEN;
                g_menu_work->states[STATES_SCREEN]->requested_state = SCREEN_PICKER_DRAW;
                break;
            case BUTTON_PICKER_EXIT:
                g_menu_work->states[STATES_SCREEN]->requested_state = SCREEN_PICKER_EXIT;
                break;
            case BUTTON_SETTINGS_OK:
                pv->requested_state = next;
                break;
            case BUTTON_FILE_A:
            case BUTTON_FILE_B:
            case BUTTON_FILE_C:
                file_select_on_slot_tapped(s - BUTTON_FILE_A);
                break;
            case BUTTON_FILE_MENU:
                pv->requested_state = FILE_SLOTS;
                break;
            case BUTTON_RECORDS:
                pv->requested_state = FILE_RECORDS_PICK;
                break;
            case BUTTON_COPY:
                pv->requested_state = FILE_COPY_PICK;
                break;
            case BUTTON_ERASE:
                pv->requested_state = FILE_ERASE_PICK;
                break;
            case BUTTON_BACK:
                switch (pv->current_state) {
                    case FILE_ACTION_BUTTONS:
                        pv->requested_state = FILE_LEAVE;
                        break;
                    case FILE_SLOTS:
                        pv->requested_state = next;
                        break;
                    case FILE_RECORDS_WAIT:
                        pv->requested_state = FILE_RECORDS_HIDE;
                        break;
                    case FILE_RECORDS_PICK:
                    case FILE_ERASE_PICK:
                        pv->requested_state = FILE_SLOTS;
                        break;
                    case FILE_COPY_PICK: {
                        MenuWork* d;
                        d = g_menu_work;
                        if (d->selected_slot != -1) {
                            d->selected_slot = -1;
                        } else {
                            pv->requested_state = FILE_SLOTS;
                        }
                        break;
                    }
                    case FILE_CHOICE_READY:
                        break;
                }
                break;
            case BUTTON_YES:
            case BUTTON_NO:
                if (s == BUTTON_YES) {
                    g_choice_state = CHOICE_YES;
                    g_menu_work->item_views[BUTTON_NO]->item->state->requested_state = ITEM_SLIDE_OUT;
                } else if (s == BUTTON_NO) {
                    g_choice_state = CHOICE_NO;
                    g_menu_work->item_views[BUTTON_YES]->item->state->requested_state = ITEM_SLIDE_OUT;
                }
                message_window_close();
                next = ITEM_SLIDE_OUT;
                break;
        }
        item->state->requested_state = next;
    }

    sprite->scale_y = scale;
    sprite->scale_x = sprite->scale_y;
    this->item->pos_x = pos_x;
}

void MenuItemView::update_idle()
{
    u16 id = item->id;
    MenuPad* pad;

    if (id != BUTTON_SETTINGS_OK && id != BUTTON_BACK && id != BUTTON_NO)
        return;

    pad = g_menu_work->pad;
    if (!(pad->keys & PAD_BUTTON_B))
        return;
    if (pad->prev_keys & PAD_BUTTON_B)
        return;
    if (input_lock_is_set(0))
        return;
    try_choose();
}

MenuItemView* MenuItemView::create(int id)
{
    MenuItemView* view;
    MenuSprite* sprite;
    s32 hit_box_index;
    u8 t;

    view = (MenuItemView*)menu_mem_alloc(0, sizeof(MenuItemView));
    hit_box_index = g_item_rows[id].hit_box_index;
    view->item = MenuItem::create(
            id, (MenuItemLayout*)&g_item_layouts[id], (MenuHitBox*)&g_item_hit_boxes[hit_box_index]
    );
    view->sprite = sprite_create(g_item_rows[view->item->id].sprite_mode);
    sprite = view->sprite;
    if (id == BUTTON_FILE_MENU) {
        sprite->polygon_id = ITEMVIEW_POLYGON_ID_FILE_MENU;
    } else {
        sprite->polygon_id = ITEMVIEW_POLYGON_ID;
    }
    sprite->tex_repeat = GX_TEXREPEAT_ST;
    sprite->tex_flip = 0;
    sprite->tex_color0 = 1;
    sprite->width = g_item_sprite_sizes[g_item_rows[view->item->id].hit_box_index][0];
    sprite->height = g_item_sprite_sizes[g_item_rows[view->item->id].hit_box_index][1];
    sprite->depth = g_item_depths[g_item_rows[view->item->id].depth_index];
    view->pad_08 = 0;
    view->slide_tween = tween_create(&view->slide_t);
    view->slide_t = 0;
    view->slide_to_x = view->item->layout->home_x;
    view->slide_from_x = view->slide_to_x;
    view->slide_to_y = view->item->layout->home_y;
    view->slide_from_y = view->slide_to_y;

    if (id >= BUTTON_FILE_SELECT && id <= BUTTON_MINIGAMES) {
        sprite->frames[0] = g_menu_work->textures[ITEM_TEXTURE_TITLE];
        sprite->tex_s = g_item_tex_s_files[id];
        sprite->tex_t = g_item_tex_t_files[id];
        if (g_menu_work->settings->language == MENU_LANGUAGE_ITALIAN) {
            view->item->hit_box = (MenuHitBox*)&g_item_hit_boxes_es[hit_box_index - 1];
            view->item->layout = (MenuItemLayout*)&g_item_layouts_es[id];
            if (id != 0) {
                sprite->width = ITEMVIEW_ALT_LANG_WIDTH;
            } else {
                sprite->depth += ITEMVIEW_ALT_LANG_DEPTH_SHIFT;
            }
        }
    } else if (id >= BUTTON_PICKER_SHOW && id <= BUTTON_PICKER_EXIT) {
        sprite->frames[0] = g_menu_work->textures[ITEM_TEXTURE_PICKER];
        sprite->tex_s = g_item_tex_s_modes[id - BUTTON_PICKER_SHOW];
        sprite->tex_t = g_item_tex_t_modes[id - BUTTON_PICKER_SHOW];
    } else if (id >= BUTTON_SETTINGS && id <= BUTTON_BACKLIGHT_OFF) {
        if (id == BUTTON_SETTINGS) {
            sprite->frames[0] = g_menu_work->textures[ITEM_TEXTURE_TITLE];
        } else {
            sprite->frames[0] = g_menu_work->textures[ITEM_TEXTURE_SETTINGS];
        }
        switch (id) {
            case BUTTON_SETTINGS:
                sprite->tex_s = 0x60;
                break;
            case BUTTON_SETTINGS_OK:
                sprite->tex_s = 0xc0;
                sprite->tex_t = 0x20;
                t = g_menu_work->settings->language;
                switch (t) {
                    case MENU_LANGUAGE_GERMAN:
                        sprite->frames[0] = g_menu_work->textures[ITEM_TEXTURE_OK_LOCALIZED];
                        sprite->tex_s = 0;
                        sprite->tex_t = 0;
                        sprite->width = 80;
                        view->item->hit_box = (MenuHitBox*)&g_item8_hit_box_de;
                        break;
                    case MENU_LANGUAGE_SPANISH:
                        sprite->frames[0] = g_menu_work->textures[ITEM_TEXTURE_OK_LOCALIZED];
                        sprite->tex_s = 0x50;
                        sprite->tex_t = 0;
                        sprite->width = 96;
                        view->item->hit_box = (MenuHitBox*)&g_item8_hit_box_it;
                        break;
                }
                break;
            case BUTTON_SOUND_MODE:
                break;
            case BUTTON_SOUND_PREVIOUS:
                sprite->tex_s = 0x90;
                sprite->tex_t = 0x20;
                break;
            case BUTTON_SOUND_NEXT:
                sprite->tex_s = 0x90;
                sprite->tex_t = 0x30;
                break;
            default:
                sprite->tex_t = 0x20;
                break;
        }
    } else if (id >= BUTTON_FILE_A && id <= BUTTON_FILE_MENU) {
        sprite->frames[0] = g_menu_work->textures[ITEM_TEXTURE_FILE_SELECT];
        sprite->tex_s = g_item_tex_s_panel[id - BUTTON_FILE_A];
        sprite->tex_t = g_item_tex_t_panel[id - BUTTON_FILE_A];
    } else if (id >= BUTTON_YES && id <= BUTTON_NO) {
        sprite->frames[0] = g_menu_work->textures[ITEM_TEXTURE_FILE_SELECT];
        sprite->tex_s = (id - BUTTON_YES) * 0x48;
        sprite->tex_t = 0x80;
    }
    return view;
}

void MenuItemView::destroy()
{
    tween_free(slide_tween);
    item->destroy();
    sprite->destroy();
    menu_mem_free(this);
}

void MenuItemView::reset_sprite(MenuCamera* camera)
{
    MenuSprite* o = sprite;
    o->scale_y = FX32_CONST(1.0);
    o->scale_x = o->scale_y;
    o->size_for_camera(camera);
    o->alpha = ITEMVIEW_ALPHA_FULL;
    o->color = GX_RGB(31, 31, 31);
    o->screen_x = item->layout->home_x << 0xc;
    o->screen_y = item->layout->home_y << 0xc;
    o->place_in_world(camera);
}

static inline int elem_selectable(MenuItemView* elem)
{
    MenuItem* obj = elem->item;
    int sel = 0;
    int gate2 = 0;
    int gate1 = 0;
    if (obj->state->current_state == 0) {
        if (obj->fade >= FX32_CONST(1.0) || (g_item_rows[elem->item->id].flags & ITEMROW_SELECTABLE_EARLY))
            gate1 = 1;
    }
    if (gate1) {
        if (!(g_item_rows[elem->item->id].flags & ITEMROW_NEVER_SELECTABLE))
            gate2 = 1;
    }
    if (gate2) {
        int ok = 1;
        if (message_window_is_open()) {
            int sub = 0;
            if (message_window_is_open()) {
                u16 id2 = elem->item->id;

                int x = ok;
                if (id2 != BUTTON_YES && id2 != BUTTON_NO)
                    x = sub;
                if (x)
                    sub = 1;
            }
            if (!sub)
                ok = 0;
        }
        if (ok)
            sel = 1;
    }
    return sel;
}

static inline int is_fresh_tap(MenuTouch* tp)
{
    s32 armed = 0;
    s32 fresh = 0;
    if (tp->cur.touch != 0) {
        if (tp->prev.touch == 0)
            fresh = 1;
    }
    if (fresh) {
        if (tp->released_frames >= 1U)
            armed = 1;
    }
    return armed;
}

void MenuItemView::item_view_handle_touch(void* touch)
{
    void* self = this;
    MenuItemView* elem = (MenuItemView*)self;
    MenuTouch* tp = (MenuTouch*)touch;
    int held = 0;

    if (elem_selectable(elem) && input_lock_is_set(0) == 0 && is_fresh_tap(tp)) {
        int touching = tp->cur.touch;
        int pos_y_value = elem->sprite->screen_y >> 12;
        int pos_x_value = elem->sprite->screen_x >> 12;
        int max_y_value = elem->item->hit_box->max_y + pos_y_value;
        int min_y_value = elem->item->hit_box->min_y + pos_y_value;
        int max_x_value = elem->item->hit_box->max_x + pos_x_value;
        int min_x_value = elem->item->hit_box->min_x + pos_x_value;
        if (touching != 0 && tp->cur.x >= min_x_value && tp->cur.x <= max_x_value && tp->cur.y >= min_y_value
            && tp->cur.y <= max_y_value) {
            ((MenuItemView*)self)->choose();
        } else {
            u16 t = elem->item->id;
            if ((t == BUTTON_BACKLIGHT_ON && g_menu_work->settings->boot_args->backlight_on == 0)
                || (t == BUTTON_BACKLIGHT_OFF && g_menu_work->settings->boot_args->backlight_on != 0)) {
                if (touching != 0) {
                    s32 x = tp->cur.x;
                    if (x >= ITEMVIEW_BACKLIGHT_X_MIN && x <= ITEMVIEW_BACKLIGHT_X_MAX) {
                        s32 y = tp->cur.y;
                        if (y >= ITEMVIEW_BACKLIGHT_Y_MIN && y <= ITEMVIEW_BACKLIGHT_Y_MAX)
                            ((MenuItemView*)self)->choose();
                    }
                }
            } else if (t == BUTTON_SOUND_MODE) {
                if (touching != 0) {
                    s32 x = tp->cur.x;
                    if (x >= ITEMVIEW_SOUND_X_MIN && x <= ITEMVIEW_SOUND_X_MAX) {
                        s32 y = tp->cur.y;
                        if (y >= ITEMVIEW_SOUND_Y_MIN && y <= ITEMVIEW_SOUND_Y_MAX)
                            ((MenuItemView*)self)->choose();
                    }
                }
            }
        }
    } else if (g_menu_work->states[STATES_SCREEN]->current_state == SCREEN_PICKER_DRAW) {
        u16 t0 = ((MenuItemView*)self)->item->id;
        if (t0 == BUTTON_PICKER_SHOW || t0 == BUTTON_PICKER_EXIT) {
            if (elem_selectable(elem) && input_lock_is_set(0) == 0 && tp->cur.touch != 0
                && picker_scene_get_display_state()->current_state == ITEMVIEW_PICKER_DISPLAY_SHOW
                && picker_scene_is_awaiting_tap() == 0) {
                int pos_y_value = elem->sprite->screen_y >> 12;
                int pos_x_value = elem->sprite->screen_x >> 12;
                int max_y_value = elem->item->hit_box->max_y + pos_y_value;
                int min_y_value = elem->item->hit_box->min_y + pos_y_value;
                int max_x_value = elem->item->hit_box->max_x + pos_x_value;
                int min_x_value = elem->item->hit_box->min_x + pos_x_value;
                if (tp->cur.touch != 0 && tp->cur.x >= min_x_value && tp->cur.x <= max_x_value
                    && tp->cur.y >= min_y_value && tp->cur.y <= max_y_value) {
                    MenuMenuState* state = elem->item->state;
                    held = 1;
                    state->state_work += 1;

                    if (elem->item->state->state_work > ITEMVIEW_HOLD_CHOOSE_FRAMES)
                        ((MenuItemView*)self)->choose();
                }
            }
        }
    }

    if (held == 0)
        elem->item->state->state_work = 0;
    {
        MenuMenuState* st = elem->item->state;
        if (st->current_state != ITEM_PRESSED)
            return;
        if (st->requested_state == -1)
            return;
    }
    input_lock_clear(0);
}

void MenuItemView::try_choose()
{
    MenuItem* p = item;
    int call_it = 0;
    int t0 = 0;
    int b6 = 0;

    if (p->state->current_state == 0) {
        if (p->fade >= FX32_CONST(1.0) || (g_item_rows[item->id].flags & ITEMROW_SELECTABLE_EARLY))
            b6 = 1;
    }
    if (b6) {
        if (!(g_item_rows[item->id].flags & ITEMROW_NEVER_SELECTABLE))
            t0 = 1;
    }
    if (t0) {
        int ok = 1;
        if (message_window_is_open()) {
            int special = 0;
            if (message_window_is_open()) {
                unsigned short id2 = item->id;
                int x = ok;
                if (id2 != BUTTON_YES && id2 != BUTTON_NO)
                    x = special;
                if (x)
                    special = 1;
            }
            if (!special)
                ok = 0;
        }
        if (ok)
            call_it = 1;
    }
    if (!call_it)
        return;
    choose();
}

void MenuItemView::refresh_frame()
{
    MenuItem* o = item;
    MenuItemLayout* p24 = o->layout;
    if (p24->kind == ITEM_VIEW_KIND_NONE)
        return;
    MenuMenuState* menu = o->state;
    if (menu->state_work == ITEMVIEW_STATE_WORK_LOCKED)
        return;
    short r = (short)pick_item_state();
    menu = o->state;
    menu->requested_state = r;
    o->update_state();
    menu = o->state;
    switch (menu->current_state) {
        case ITEM_SHOWN:
            update_idle();
            break;
        case ITEM_PRESSED:
            update_chosen();
            break;
        case ITEM_HIDDEN:
        case ITEM_SLIDE_IN:
        case ITEM_SLIDE_OUT:
        case ITEM_FADE_IN:
        case ITEM_FADE_OUT:
        case ITEM_SLIDE_OUT_AND_BACK:
            break;
    }
    if (o->visible == 0)
        return;
    update_look();
}

void MenuItemView::draw_self(MenuCamera* camera)
{
    int changed;
    if (item->visible == 0) {
        return;
    }
    changed = 0;
    if (sprite->screen_x != item->pos_x || sprite->screen_y != item->pos_y) {
        changed = 1;
    }
    sprite->screen_x = item->pos_x;
    sprite->screen_y = item->pos_y;
    if (changed) {
        sprite->place_in_world(camera);
    }
    sprite->draw_self();
}

int choice_get_result(void)
{
    if (message_window_is_open())
        return 0;
    return g_choice_state;
}

void choice_open(int kind)
{
    g_choice_state = CHOICE_OPEN;
    g_menu_work->item_views[BUTTON_YES]->item->state->requested_state = ITEM_SLIDE_IN;
    g_menu_work->item_views[BUTTON_NO]->item->state->requested_state = ITEM_SLIDE_IN;
    message_window_open(kind);
}

MenuSprite* number_sprite_create(int index)
{
    MenuSprite* parent = g_menu_work->item_views[BUTTON_FILE_A]->sprite;
    MenuSprite* obj;
    g_menu_work->number_sprites[index] = sprite_create(1);
    obj = g_menu_work->number_sprites[index];
    obj->screen_x = g_number_sprite_positions[index][0] << 12;
    obj->screen_y = g_number_sprite_positions[index][1] << 12;
    obj->depth = ITEMVIEW_NUMBER_DEPTH;
    obj->width = g_number_sprite_sizes[index][0];
    obj->height = g_number_sprite_sizes[index][1];
    obj->frames[0] = g_menu_work->textures[ITEM_TEXTURE_FILE_SELECT];
    obj->tex_repeat = GX_TEXREPEAT_ST;
    obj->tex_flip = 0;
    obj->tex_color0 = 1;
    obj->tex_s = g_number_sprite_tex_s[index];
    obj->tex_t = g_number_sprite_tex_t[index];
    parent->size_relative(obj, g_menu_work->cameras[1]);
    return obj;
}

void MenuItemView::draw_number(int number)
{
    MenuSprite* lead;
    MenuSprite* digit;
    s16 base_s;
    int width;
    int i;
    int x;
    char n_digits[ITEMVIEW_NUM_DIGITS + 1];

    G3_PushMtx();
    sprite->load_transform();
    if (number >= 0) {
        char* d;
        int j;
        int lead_x;
        unsigned char* widths;
        lead = g_menu_work->number_sprites[0];
        digit = g_menu_work->number_sprites[2];
        x = lead->screen_x;
        base_s = digit->tex_s;
        width = 0;
        math_split_digits(number, ITEMVIEW_NUM_DIGITS, n_digits, ITEMVIEW_DIGIT_BASE);
        for (i = 0; i < ITEMVIEW_NUM_DIGITS; i++) {
            if (n_digits[i] >= 0)
                width += g_digit_widths[n_digits[i]];
        }

        widths = (unsigned char*)g_digit_widths;
        x = x + ((-width / 2) << 12);
        digit->screen_x = x + FX32_CONST(10);
        d = &n_digits[ITEMVIEW_NUM_DIGITS - 1];
        for (j = ITEMVIEW_NUM_DIGITS - 1; j >= 0; j--) {
            if (*d >= 0) {
                digit->screen_x += ((unsigned)widths[*d] >> 1) << 12;
                digit->tex_s = (s16)(*d * digit->width + base_s);
                sprite->draw_relative(digit, g_menu_work->cameras[1]);
                digit->screen_x += (widths[*d] - ((unsigned)widths[*d] >> 1)) << 12;
            }
            d--;
        }
        digit->tex_s = base_s;
        lead_x = lead->screen_x;
        lead->screen_x = x;
        sprite->draw_relative(lead, g_menu_work->cameras[1]);
        lead->screen_x = lead_x;
    } else {
        sprite->draw_relative(g_menu_work->number_sprites[1], g_menu_work->cameras[1]);
    }
    G3_PopMtx(1);
}

extern const u8 g_number_sprite_tex_s[4] = {
    0x0,
    0x0,
    0x10,
    0x0,
};
extern const u8 g_number_sprite_tex_t[4] = {
    0xe8,
    0xd0,
    0xb8,
    0x0,
};
extern const u16 g_item_tex_s_files[4] = {
    0x0,
    0x0,
    0x0,
    0x0,
};
extern const u8 g_number_sprite_sizes[4][2] = {
    24, 24, 72, 24, 16, 24, 0, 0,
};
/* sm64ds-coop: texT per title button. id1 (old VS) = HOST row 0x28, id2 (old Rec Room) = JOIN row 0. */
extern const u16 g_item_tex_t_files[4] = {
    0x28,
    0x28,
    0x0,
    0x0,
};
extern const u16 g_item_tex_t_modes[4] = {
    0x28,
    0x28,
    0x70,
    0x0,
};
extern const u16 g_item_tex_s_modes[4] = {
    0x28,
    0x0,
    0x0,
    0x0,
};
extern const unsigned char g_digit_widths[12] = {
    15, 10, 15, 15, 15, 15, 15, 15, 15, 15, 0, 0,
};
extern const s16 g_number_sprite_positions[3][2] = {
    0x0, 0x8, 0x0, 0x8, 0x0, 0x8,
};
extern const u16 g_item_tex_s_panel[8] = {
    0x0, 0x48, 0x90, 0x0, 0x48, 0x90, 0x80, 0x0,
};
extern const u16 g_item_tex_t_panel[8] = {
    0x0, 0x0, 0x0, 0x30, 0x30, 0x30, 0x58, 0x58,
};
extern const s32 g_item_depths[4] = {
    -0x11fe,
    -0x20ff,
    -0x21fe,
    -0x22fd,
};
extern const MenuHitBox g_item8_hit_box_de = { { 0, 0, 0, 0 }, -0x28, -0x10, 0x28, 0x10 };
extern const MenuHitBox g_item8_hit_box_it = { { 0, 0, 0, 0 }, -0x30, -0x10, 0x30, 0x10 };
extern const MenuItemLayout g_item_layouts_es[3] = {
    0x0, 0x80, 0xa8, 0x0, 0x30, 0x0, 0x26, 0xa8, -0x50, 0x0, 0x0, 0xdb, 0xa8, 0x50, 0x0,
};
extern const u8 g_item_sprite_sizes[16][2] = {
    0,  0,  128, 40, 96,  40, 40, 40, /* coop: HOST/JOIN 96x40 */ 80, 16, 40,  40, 32, 32, 64, 32,
    16, 16, 56,  32, 120, 32, 72, 48, 72, 40, 128, 40, 72, 40, 0,  0,
};
extern const MenuHitBox g_item_hit_boxes_es[2] = {
    { { 0, 0, 0, 0 }, -0x34, -0x14, 0x34, 0x14 },
    { { 0, 0, 0, 0 }, -0x24, -0x14, 0x24, 0x14 },
};
extern const MenuItemLayout g_item_layouts[24] = {
    /* coop: ADVENTURE parked off-screen; HOST centred x=0x40, JOIN x=0xc0 */
    0x0, 0x80, 0x1c0, 0x0, 0x30,  0x0, 0x40, 0xa8, -0x48, 0x0,    0x0, 0xc0, 0xa8, 0x48, 0x0,
    0x2, 0xe8, 0xa8, 0x0, 0x30,   0x2, 0xe8, 0xa8, 0x0,   0x30,   0x2, 0x80, 0xb4, 0x0,  0x30,
    0x2, 0x18, 0xa8, 0x0, 0x30,   0x6, 0xec, 0x14, 0x0,   -0x28,  0x7, 0x80, 0xa4, 0x0,  -0x100,
    0x7, 0xac, 0x29, 0x0, -0x100, 0x7, 0x66, 0x29, 0x0,   -0x100, 0x7, 0xf0, 0x29, 0x0,  -0x100,
    0x7, 0x8c, 0x59, 0x0, -0x100, 0x7, 0xcc, 0x59, 0x0,   -0x100, 0x3, 0x2c, 0x44, 0x0,  0x0,
    0x3, 0x80, 0x5c, 0x0, 0x0,    0x3, 0xd4, 0x44, 0x0,   0x0,    0x4, 0x32, 0x72, 0x0,  0x12,
    0x4, 0x80, 0x72, 0x0, 0x12,   0x4, 0xce, 0x72, 0x0,   0x12,   0x3, 0xd8, 0x9e, 0x0,  0x0,
    0x3, 0x5c, 0x9e, 0x0, -0x12,  0x8, 0x5a, 0x80, 0x0,   0x20,   0x8, 0xa6, 0x80, 0x0,  0x20,
};
extern const Ov007ItemRow g_item_rows[24] = {
    { 0x1, 0x0, 0x1, 0x1, { 0, 0 } }, { 0x2, 0x0, 0x1, 0x1, { 0, 0 } }, { 0x2, 0x0, 0x1, 0x1, { 0, 0 } },
    { 0x3, 0x0, 0x1, 0x1, { 0, 0 } }, { 0x3, 0x0, 0x1, 0x1, { 0, 0 } }, { 0x4, 0x1, 0x1, 0x1, { 0, 0 } },
    { 0x3, 0x0, 0x1, 0x1, { 0, 0 } }, { 0x6, 0x0, 0x1, 0x1, { 0, 0 } }, { 0x7, 0x0, 0x1, 0x1, { 0, 0 } },
    { 0xa, 0x0, 0x1, 0x1, { 0, 0 } }, { 0x8, 0x0, 0x1, 0x1, { 0, 0 } }, { 0x8, 0x0, 0x1, 0x1, { 0, 0 } },
    { 0x9, 0x0, 0x1, 0x1, { 0, 0 } }, { 0x9, 0x0, 0x1, 0x1, { 0, 0 } }, { 0xb, 0x2, 0x1, 0x1, { 0, 0 } },
    { 0xb, 0x2, 0x1, 0x1, { 0, 0 } }, { 0xb, 0x2, 0x1, 0x1, { 0, 0 } }, { 0xc, 0x0, 0x1, 0x0, { 0, 0 } },
    { 0xc, 0x0, 0x1, 0x0, { 0, 0 } }, { 0xc, 0x0, 0x1, 0x0, { 0, 0 } }, { 0xc, 0x0, 0x1, 0x1, { 0, 0 } },
    { 0xd, 0x0, 0x1, 0x1, { 0, 0 } }, { 0xe, 0x0, 0x1, 0x0, { 0, 0 } }, { 0xe, 0x0, 0x1, 0x0, { 0, 0 } },
};
extern const MenuHitBox g_item_hit_boxes[15] = {
    { { 0, 0, 0, 0 }, 0x0, 0x0, 0x0, 0x0 },       { { 0, 0, 0, 0 }, 0x0, 0x0, 0x0, 0x0 }, /* coop: ADVENTURE untouchable */
    { { 0, 0, 0, 0 }, -0x30, -0x14, 0x30, 0x14 }, /* coop: HOST/JOIN 96x40 */ { { 0, 0, 0, 0 }, -0x14, -0x14, 0x14, 0x14 },
    { { 0, 0, 0, 0 }, -0x28, -0x8, 0x28, 0x8 },   { { 0, 0, 0, 0 }, -0x14, -0x14, 0x14, 0x14 },
    { { 0, 0, 0, 0 }, -0x14, -0x14, 0x14, 0x14 }, { { 0, 0, 0, 0 }, -0x20, -0x10, 0x20, 0x10 },
    { { 0, 0, 0, 0 }, -0x10, -0x10, 0x10, 0x10 }, { { 0, 0, 0, 0 }, -0x1c, -0x10, 0x1c, 0x10 },
    { { 0, 0, 0, 0 }, -0x3c, -0x10, 0x3c, 0x10 }, { { 0, 0, 0, 0 }, -0x24, -0x18, 0x24, 0x18 },
    { { 0, 0, 0, 0 }, -0x24, -0x12, 0x24, 0x12 }, { { 0, 0, 0, 0 }, -0x40, -0x12, 0x40, 0x12 },
    { { 0, 0, 0, 0 }, -0x24, -0x14, 0x24, 0x14 },
};
