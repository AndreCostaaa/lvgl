/**
 * @file lv_display_plane.c
 *
 * Spike: hardware planes, shown by lv_plane widgets.
 */

/*********************
 *      INCLUDES
 *********************/
#include "lv_display_plane_private.h"
#include "lv_display_private.h"
#include "../core/lv_obj_private.h"
#include "../core/lv_refr_private.h"
#include "../draw/lv_draw_private.h"
#include "../misc/lv_area_private.h"
#include "../core/lv_obj_draw_private.h"
#include "../widgets/plane/lv_plane_private.h"

/**********************
 *  STATIC PROTOTYPES
 **********************/
static void set_active(lv_display_plane_t * plane, bool active);
static bool obj_is_shown(const lv_obj_t * obj);
static void compute_window(const lv_display_plane_t * plane, lv_display_plane_window_t * window);
static void update_window(lv_display_plane_t * plane);
static void sync_plane(lv_display_plane_t * plane);
static void request_refr(lv_display_t * disp);
static void inv_whole(lv_display_plane_t * plane);
static void render_plane(lv_display_t * disp, lv_display_plane_t * plane, const lv_area_t * buf_clip);

/**********************
 *   GLOBAL FUNCTIONS
 **********************/

lv_result_t lv_display_set_plane_interface(lv_display_t * disp, const lv_display_plane_interface_t * ifc)
{
    LV_CHECK_ARG(disp != NULL, return LV_RESULT_INVALID);
    LV_CHECK_ARG(ifc != NULL, return LV_RESULT_INVALID);
    LV_CHECK_ARG(disp->plane_ifc == NULL, return LV_RESULT_INVALID);

    lv_display_plane_t * primary = lv_malloc_zeroed(sizeof(lv_display_plane_t));
    LV_ASSERT_MALLOC(primary);
    if(primary == NULL) return LV_RESULT_INVALID;

    primary->disp = disp;
    primary->is_primary = true;
    primary->active = true;
    primary->config.width = lv_display_get_horizontal_resolution(disp);
    primary->config.height = lv_display_get_vertical_resolution(disp);
    primary->config.cf = lv_display_get_color_format(disp);
    primary->config.zpos = 0;

    if(ifc->create_cb(disp, primary) != LV_RESULT_OK) {
        lv_free(primary);
        return LV_RESULT_INVALID;
    }
    if(ifc->configure_cb(disp, primary, &primary->config) != LV_RESULT_OK) {
        lv_free(primary);
        return LV_RESULT_INVALID;
    }

    lv_area_set(&primary->window.dest_area, 0, 0, primary->config.width - 1, primary->config.height - 1);
    primary->window.src_area = primary->window.dest_area;
    primary->window.opa = LV_OPA_COVER;
    primary->window.enabled = true;
    ifc->window_cb(disp, primary, &primary->window);

    disp->plane_ifc = ifc;
    disp->plane_primary = primary;
    /*Waiting for the commit replaces waiting for the flush*/
    disp->flush_wait_cb = ifc->commit_wait_cb;
    return LV_RESULT_OK;
}

void lv_display_plane_set_draw_buffers(lv_display_plane_t * plane, lv_draw_buf_t * buf1, lv_draw_buf_t * buf2)
{
    LV_CHECK_ARG(plane != NULL, return);

    if(plane->is_primary) {
        lv_display_set_draw_buffers(plane->disp, buf1, buf2);
        return;
    }

    plane->buf_1 = buf1;
    plane->buf_2 = buf2;
    plane->buf_act = buf1;
}

bool lv_display_plane_is_primary(const lv_display_plane_t * plane)
{
    LV_CHECK_ARG(plane != NULL, return false);
    return plane->is_primary;
}

void lv_display_plane_set_driver_data(lv_display_plane_t * plane, void * data)
{
    LV_CHECK_ARG(plane != NULL, return);
    plane->driver_data = data;
}

void * lv_display_plane_get_driver_data(const lv_display_plane_t * plane)
{
    LV_CHECK_ARG(plane != NULL, return NULL);
    return plane->driver_data;
}

void lv_display_commit_ready(lv_display_t * disp)
{
    LV_CHECK_ARG(disp != NULL, return);
    disp->flushing = 0;
    disp->flushing_last = 0;
}

/*---------------------
 * Private
 *--------------------*/

lv_display_plane_t * lv_display_plane_create(lv_display_t * disp, lv_obj_t * obj)
{
    if(disp == NULL || disp->plane_ifc == NULL) return NULL;

    lv_display_plane_t * plane = lv_malloc_zeroed(sizeof(lv_display_plane_t));
    LV_ASSERT_MALLOC(plane);
    if(plane == NULL) return NULL;

    plane->disp = disp;
    plane->obj = obj;

    /*A released hardware plane may still be on screen until the last commit is done*/
    lv_display_wait_flush(disp);
    if(disp->plane_ifc->create_cb(disp, plane) != LV_RESULT_OK) {
        lv_free(plane);
        return NULL;
    }

    /*Append: planes are rendered in creation order*/
    lv_display_plane_t ** tail = &disp->plane_head;
    while(*tail) tail = &(*tail)->next;
    *tail = plane;

    return plane;
}

void lv_display_plane_delete(lv_display_plane_t * plane)
{
    if(plane == NULL || plane->is_primary) return;

    lv_display_t * disp = plane->disp;

    if(plane->obj && plane->obj->spec_attr) plane->obj->spec_attr->plane = NULL;

    if(disp->plane_ifc->delete_cb) disp->plane_ifc->delete_cb(disp, plane);

    lv_display_plane_t ** p = &disp->plane_head;
    while(*p && *p != plane) p = &(*p)->next;
    if(*p) *p = plane->next;

    lv_free(plane);

    disp->plane_commit_pending = true;
    request_refr(disp);
}

lv_result_t lv_display_plane_configure(lv_display_plane_t * plane, lv_color_format_t cf, int32_t zpos)
{
    lv_display_t * disp = plane->disp;

    lv_display_plane_config_t config;
    config.width = lv_obj_get_width(plane->obj);
    config.height = lv_obj_get_height(plane->obj);
    config.cf = cf;
    config.zpos = zpos;

    if(config.width <= 0 || config.height <= 0 || zpos == 0) return LV_RESULT_INVALID;
    if(plane->active && lv_memcmp(&config, &plane->config, sizeof(config)) == 0) return LV_RESULT_OK;

    lv_display_wait_flush(disp);
    if(disp->plane_ifc->configure_cb(disp, plane, &config) != LV_RESULT_OK) return LV_RESULT_INVALID;

    bool new_buffers = !plane->active || config.width != plane->config.width ||
                       config.height != plane->config.height || config.cf != plane->config.cf;
    plane->config = config;
    if(!plane->active) set_active(plane, true);
    if(new_buffers) inv_whole(plane);

    disp->plane_commit_pending = true;
    request_refr(disp);
    return LV_RESULT_OK;
}

lv_display_plane_t * lv_display_plane_of_obj(const lv_obj_t * obj)
{
    while(obj) {
        if(obj->spec_attr && obj->spec_attr->plane) return obj->spec_attr->plane;
        obj = obj->parent;
    }
    return NULL;
}

bool lv_display_plane_area_is_visible(const lv_display_plane_t * plane, const lv_obj_t * obj, lv_area_t * area)
{
    /*Truncate to the object and its parents up to the plane's widget, not further: the parts
     *outside the display are drawn too, as moving the plane shows them without a redraw*/
    const lv_obj_t * o;
    for(o = obj; o; o = o->parent) {
        if(lv_obj_is_hidden(o)) return false;

        lv_area_t coords = o->coords;
        if(o != plane->obj && (o == obj || lv_obj_is_overflow_visible(o))) {
            int32_t ext = lv_obj_get_ext_draw_size(o);
            lv_area_increase(&coords, ext, ext);
        }
        if(!lv_area_intersect(area, area, &coords)) return false;

        if(o == plane->obj) return true;
    }
    return false;
}

void lv_display_plane_invalidate_area(lv_display_plane_t * plane, const lv_area_t * area)
{
    lv_area_t rel = *area;
    lv_area_move(&rel, -plane->obj->coords.x1, -plane->obj->coords.y1);

    lv_area_t buf_area;
    lv_area_set(&buf_area, 0, 0, plane->config.width - 1, plane->config.height - 1);
    if(!lv_area_intersect(&rel, &rel, &buf_area)) return;

    if(plane->inv) lv_area_join(&rel, &rel, &plane->inv_area);
    plane->inv_area = rel;
    plane->inv = true;

    request_refr(plane->disp);
}

bool lv_display_plane_is_window_prop(const lv_obj_t * obj, lv_style_prop_t prop)
{
    if(obj->spec_attr == NULL || obj->spec_attr->plane == NULL) return false;

    switch(prop) {
        case LV_STYLE_X:
        case LV_STYLE_Y:
        case LV_STYLE_ALIGN:
        case LV_STYLE_TRANSLATE_X:
        case LV_STYLE_TRANSLATE_Y:
        case LV_STYLE_OPA:
        case LV_STYLE_OPA_LAYERED:
            return true;
        default:
            return false;
    }
}

void lv_display_plane_refr_begin(lv_display_t * disp)
{
    lv_display_plane_t * plane;
    for(plane = disp->plane_head; plane; plane = plane->next) {
        sync_plane(plane);
    }
}

void lv_display_plane_refr(lv_display_t * disp, bool primary_flushed)
{
    const lv_display_plane_interface_t * ifc = disp->plane_ifc;
    bool staged = primary_flushed;

    lv_display_plane_t * plane;
    for(plane = disp->plane_head; plane; plane = plane->next) {
        /*A hidden plane keeps its invalid areas until it's shown again*/
        if(!plane->active || !plane->inv || !plane->window.enabled) continue;
        plane->inv = false;

        /*One buffer keeps its content: redraw only what changed. Two: redraw it whole*/
        lv_area_t area;
        if(plane->buf_2) lv_area_set(&area, 0, 0, plane->config.width - 1, plane->config.height - 1);
        else area = plane->inv_area;

        /*Two buffers are shown directly: the one about to be rendered may still be on screen.
         *One buffer is copied by flush_cb, which waits for the last commit itself*/
        if(plane->buf_2) lv_display_wait_flush(disp);

        /*Same events as the primary's rendering, so monitors (sysmon) count the planes too*/
        lv_display_send_event(disp, LV_EVENT_RENDER_START, NULL);
        render_plane(disp, plane, &area);

        lv_display_send_event(disp, LV_EVENT_FLUSH_START, &area);
        ifc->flush_cb(disp, plane, &area, plane->buf_act);
        lv_display_send_event(disp, LV_EVENT_FLUSH_FINISH, &area);
        lv_display_send_event(disp, LV_EVENT_RENDER_READY, NULL);
        if(plane->buf_2) plane->buf_act = plane->buf_act == plane->buf_1 ? plane->buf_2 : plane->buf_1;
        staged = true;
    }

    if(staged || disp->plane_commit_pending) {
        /*The previous commit has to be on screen before a new one is queued*/
        lv_display_wait_flush(disp);
        disp->flushing = 1;
        ifc->commit_cb(disp);
        disp->plane_commit_pending = false;
    }
}

void lv_display_plane_delete_all(lv_display_t * disp)
{
    lv_display_plane_t * plane = disp->plane_head;
    while(plane) {
        lv_display_plane_t * next = plane->next;
        /*Its widget is deleted with the screens later: it's a plain container from now on*/
        if(plane->obj) {
            ((lv_plane_t *)plane->obj)->plane = NULL;
            if(plane->obj->spec_attr) plane->obj->spec_attr->plane = NULL;
        }
        if(disp->plane_ifc->delete_cb) disp->plane_ifc->delete_cb(disp, plane);
        lv_free(plane);
        plane = next;
    }
    disp->plane_head = NULL;

    lv_free(disp->plane_primary);
    disp->plane_primary = NULL;
    disp->plane_ifc = NULL;
}

/**********************
 *   STATIC FUNCTIONS
 **********************/

static void set_active(lv_display_plane_t * plane, bool active)
{
    lv_obj_t * obj = plane->obj;
    plane->active = active;
    if(active) {
        if(!lv_obj_allocate_spec_attr(obj)) return;
        obj->spec_attr->plane = plane;
    }
    else if(obj->spec_attr) {
        obj->spec_attr->plane = NULL;
    }

    /*The primary plane drew the widget as a plain container before, or does from now on*/
    lv_area_t area = obj->coords;
    int32_t ext = lv_obj_get_ext_draw_size(obj);
    lv_area_increase(&area, ext, ext);
    lv_inv_area(plane->disp, &area);
}

static bool obj_is_shown(const lv_obj_t * obj)
{
    lv_obj_t * scr = lv_obj_get_screen(obj);
    lv_display_t * disp = lv_obj_get_display(obj);
    if(scr != lv_display_get_screen_active(disp) &&
       scr != lv_display_get_screen_prev(disp) &&
       scr != lv_display_get_layer_bottom(disp) &&
       scr != lv_display_get_layer_top(disp) &&
       scr != lv_display_get_layer_sys(disp)) {
        return false;
    }

    const lv_obj_t * o;
    for(o = obj; o; o = o->parent) {
        if(lv_obj_is_hidden(o)) return false;
    }
    return true;
}

static void compute_window(const lv_display_plane_t * plane, lv_display_plane_window_t * window)
{
    lv_memzero(window, sizeof(*window));
    if(!plane->active || !obj_is_shown(plane->obj)) return;

    const lv_obj_t * obj = plane->obj;
    lv_display_t * disp = plane->disp;
    lv_area_t disp_area;
    lv_area_set(&disp_area, 0, 0, lv_display_get_horizontal_resolution(disp) - 1,
                lv_display_get_vertical_resolution(disp) - 1);

    /*Hardware can't show a window outside the display: show only the visible part*/
    if(!lv_area_intersect(&window->dest_area, &obj->coords, &disp_area)) return;
    window->src_area = window->dest_area;
    lv_area_move(&window->src_area, -obj->coords.x1, -obj->coords.y1);

    /*The widget is the window: its opacity is the window's, together with its parents'*/
    lv_opa_t opa = LV_OPA_MIX2(lv_obj_get_style_opa(obj, LV_PART_MAIN),
                               lv_obj_get_style_opa_layered(obj, LV_PART_MAIN));
    lv_obj_t * parent = lv_obj_get_parent(obj);
    if(parent) opa = LV_OPA_MIX2(opa, lv_obj_get_style_opa_recursive(parent, LV_PART_MAIN));
    window->opa = opa;
    window->enabled = true;
}

static void update_window(lv_display_plane_t * plane)
{
    lv_display_t * disp = plane->disp;
    lv_display_plane_window_t window;
    compute_window(plane, &window);
    if(lv_memcmp(&window, &plane->window, sizeof(window)) == 0) return;

    disp->plane_ifc->window_cb(disp, plane, &window);
    plane->window = window;
    disp->plane_commit_pending = true;
}

static void sync_plane(lv_display_plane_t * plane)
{
    lv_plane_t * widget = (lv_plane_t *)plane->obj;
    int32_t w = lv_obj_get_width(plane->obj);
    int32_t h = lv_obj_get_height(plane->obj);
    bool size_changed = w != plane->config.width || h != plane->config.height;

    /*Don't ask the driver again for a size it already rejected*/
    bool rejected = plane->rejected_valid && plane->rejected_w == w && plane->rejected_h == h &&
                    plane->rejected_cf == widget->cf;

    if((!plane->active || size_changed) && !rejected) {
        if(lv_display_plane_configure(plane, widget->cf, widget->zpos) == LV_RESULT_OK) {
            plane->rejected_valid = false;
        }
        else {
            if(w > 0 && h > 0) LV_LOG_WARN("no plane of %" LV_PRId32 "x%" LV_PRId32 ", drawn as a plain container", w, h);
            plane->rejected_valid = true;
            plane->rejected_w = w;
            plane->rejected_h = h;
            plane->rejected_cf = widget->cf;
            /*Its buffers don't fit anymore*/
            if(plane->active) set_active(plane, false);
        }
    }
    else if(plane->active && size_changed) {
        set_active(plane, false);
    }

    update_window(plane);
}

static void request_refr(lv_display_t * disp)
{
    lv_display_send_event(disp, LV_EVENT_REFR_REQUEST, NULL);
}

static void inv_whole(lv_display_plane_t * plane)
{
    lv_area_set(&plane->inv_area, 0, 0, plane->config.width - 1, plane->config.height - 1);
    plane->inv = true;
}

static void render_plane(lv_display_t * disp, lv_display_plane_t * plane, const lv_area_t * buf_clip)
{
    lv_layer_t * layer = disp->layer_head;
    const lv_color_format_t layer_cf = layer->color_format;
    lv_obj_t * obj = plane->obj;

    /*Draw in display coordinates into a buffer that starts at the widget's corner*/
    lv_area_t clip = *buf_clip;
    lv_area_move(&clip, obj->coords.x1, obj->coords.y1);

    layer->draw_buf = plane->buf_act;
    layer->color_format = plane->config.cf;
    layer->buf_area = obj->coords;
    layer->_clip_area = clip;
    layer->phy_clip_area = clip;
    layer->partial_y_offset = 0;
    lv_layer_reset(layer);

    lv_draw_buf_clear(plane->buf_act, buf_clip);

    disp->plane_refr = plane;
    disp->rendering_in_progress = true;

    lv_obj_refr(layer, obj);
    lv_draw_wait_for_finish();

    disp->rendering_in_progress = false;
    disp->plane_refr = NULL;
    layer->color_format = layer_cf;
}
