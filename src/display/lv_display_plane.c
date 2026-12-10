/**
 * @file lv_display_plane.c
 *
 * Spike: hardware planes. A plane is redrawn whole when anything on it changes (FULL).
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

/**********************
 *  STATIC PROTOTYPES
 **********************/
static void compute_window(const lv_display_plane_t * plane, lv_display_plane_window_t * window);
static void update_window(lv_display_plane_t * plane);
static void request_refr(lv_display_t * disp);
static void invalidate_obj_area(lv_obj_t * obj, lv_display_plane_t * plane);
static bool has_assigned_descendant(const lv_obj_t * obj);
static void roots_add(lv_display_plane_t * plane, lv_obj_t * obj);
static void roots_remove(lv_display_plane_t * plane, lv_obj_t * obj);
static void render_plane(lv_display_t * disp, lv_display_plane_t * plane);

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
    lv_area_set(&primary->config.area, 0, 0, lv_display_get_horizontal_resolution(disp) - 1,
                lv_display_get_vertical_resolution(disp) - 1);
    primary->config.cf = lv_display_get_color_format(disp);
    primary->config.zpos = 0;
    primary->config.opa = LV_OPA_COVER;
    primary->config.render_mode = lv_display_get_render_mode(disp);
    compute_window(primary, &primary->window);

    if(ifc->create_cb(disp, primary, &primary->config, &primary->window) != LV_RESULT_OK) {
        lv_free(primary);
        return LV_RESULT_INVALID;
    }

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

void lv_display_plane_config_init(lv_display_t * disp, lv_display_plane_config_t * config)
{
    LV_CHECK_ARG(config != NULL, return);
    lv_memzero(config, sizeof(*config));
    config->cf = disp ? lv_display_get_color_format(disp) : LV_COLOR_FORMAT_UNKNOWN;
    config->zpos = 1;
    config->opa = LV_OPA_COVER;
    config->render_mode = LV_DISPLAY_RENDER_MODE_FULL;
}

lv_display_plane_t * lv_display_create_plane(lv_display_t * disp, const lv_display_plane_config_t * config)
{
    LV_CHECK_ARG(disp != NULL, return NULL);
    LV_CHECK_ARG(config != NULL, return NULL);

    if(disp->plane_ifc == NULL) {
        LV_LOG_WARN("the display has no plane interface");
        return NULL;
    }
    if(config->zpos == 0 || lv_area_get_width(&config->area) <= 0 || lv_area_get_height(&config->area) <= 0) {
        LV_LOG_WARN("invalid plane config");
        return NULL;
    }
    if(config->render_mode != LV_DISPLAY_RENDER_MODE_FULL) {
        LV_LOG_WARN("spike: planes support FULL only, using FULL");
    }

    lv_display_plane_t * plane = lv_malloc_zeroed(sizeof(lv_display_plane_t));
    LV_ASSERT_MALLOC(plane);
    if(plane == NULL) return NULL;

    plane->disp = disp;
    plane->config = *config;
    plane->config.render_mode = LV_DISPLAY_RENDER_MODE_FULL;
    compute_window(plane, &plane->window);

    if(disp->plane_ifc->create_cb(disp, plane, &plane->config, &plane->window) != LV_RESULT_OK) {
        lv_free(plane);
        return NULL;
    }

    if(plane->buf_1 == NULL) {
        LV_LOG_WARN("the driver didn't set the plane's buffers");
        if(disp->plane_ifc->delete_cb) disp->plane_ifc->delete_cb(disp, plane);
        lv_free(plane);
        return NULL;
    }

    /*Append: planes are rendered in creation order*/
    lv_display_plane_t ** tail = &disp->plane_head;
    while(*tail) tail = &(*tail)->next;
    *tail = plane;

    return plane;
}

void lv_display_delete_plane(lv_display_plane_t * plane)
{
    if(plane == NULL || plane->is_primary) return;

    lv_display_t * disp = plane->disp;

    /*Its objects go back to the primary plane*/
    while(plane->root_count) {
        lv_obj_t * obj = plane->roots[plane->root_count - 1];
        plane->root_count--;
        obj->spec_attr->plane = NULL;
        invalidate_obj_area(obj, NULL);
    }
    lv_free(plane->roots);

    if(disp->plane_ifc->delete_cb) disp->plane_ifc->delete_cb(disp, plane);

    lv_display_plane_t ** p = &disp->plane_head;
    while(*p && *p != plane) p = &(*p)->next;
    if(*p) *p = plane->next;

    lv_free(plane);

    disp->plane_commit_pending = true;
    request_refr(disp);
}

lv_display_plane_t * lv_display_get_primary_plane(lv_display_t * disp)
{
    LV_CHECK_ARG(disp != NULL, return NULL);
    return disp->plane_primary;
}

lv_result_t lv_display_plane_set_opa(lv_display_plane_t * plane, lv_opa_t opa)
{
    LV_CHECK_ARG(plane != NULL, return LV_RESULT_INVALID);
    if(plane->config.opa == opa) return LV_RESULT_OK;

    lv_display_t * disp = plane->disp;
    lv_display_plane_window_t window = plane->window;
    window.opa = opa;
    if(disp->plane_ifc->configure_cb(disp, plane, &window) != LV_RESULT_OK) return LV_RESULT_INVALID;

    plane->config.opa = opa;
    plane->window = window;
    disp->plane_commit_pending = true;
    request_refr(disp);
    return LV_RESULT_OK;
}

void lv_display_plane_get_area(const lv_display_plane_t * plane, lv_area_t * area)
{
    LV_CHECK_ARG(plane != NULL, return);
    LV_CHECK_ARG(area != NULL, return);
    *area = plane->config.area;
}

void lv_obj_set_plane(lv_obj_t * obj, lv_display_plane_t * plane)
{
    LV_CHECK_ARG(obj != NULL, return);

    lv_display_t * disp = lv_obj_get_display(obj);
    if(plane && plane->disp != disp) {
        LV_LOG_WARN("the plane belongs to another display");
        return;
    }
    if(plane && plane->is_primary) plane = NULL;

    lv_obj_t * parent;
    for(parent = lv_obj_get_parent(obj); parent; parent = lv_obj_get_parent(parent)) {
        if(parent->spec_attr && parent->spec_attr->plane) {
            LV_LOG_WARN("an ancestor is already assigned to a plane");
            return;
        }
    }
    if(plane && has_assigned_descendant(obj)) {
        LV_LOG_WARN("a descendant is already assigned to a plane");
        return;
    }

    lv_display_plane_t * old = obj->spec_attr ? obj->spec_attr->plane : NULL;
    if(old == plane) return;

    /*Clear it where it was drawn*/
    invalidate_obj_area(obj, old);

    if(old) {
        roots_remove(old, obj);
        update_window(old);
    }

    if(plane) lv_obj_allocate_spec_attr(obj);
    if(obj->spec_attr) obj->spec_attr->plane = plane;

    if(plane) {
        roots_add(plane, obj);
        update_window(plane);
    }

    invalidate_obj_area(obj, plane);
}

lv_display_plane_t * lv_obj_get_plane(const lv_obj_t * obj)
{
    LV_CHECK_ARG(obj != NULL, return NULL);
    lv_display_t * disp = lv_obj_get_display(obj);
    if(disp == NULL || disp->plane_ifc == NULL) return NULL;
    lv_display_plane_t * plane = lv_display_plane_of_obj(obj);
    return plane ? plane : disp->plane_primary;
}

/*---------------------
 * Private
 *--------------------*/

lv_display_plane_t * lv_display_plane_of_obj(const lv_obj_t * obj)
{
    while(obj) {
        if(obj->spec_attr && obj->spec_attr->plane) return obj->spec_attr->plane;
        obj = obj->parent;
    }
    return NULL;
}

void lv_display_plane_invalidate_area(lv_display_plane_t * plane, const lv_area_t * area)
{
    lv_area_t clipped = *area;
    if(!lv_area_intersect(&clipped, &clipped, &plane->config.area)) return;

    if(plane->inv) lv_area_join(&clipped, &clipped, &plane->inv_area);
    plane->inv_area = clipped;
    plane->inv = true;

    request_refr(plane->disp);
}

void lv_display_plane_remove_obj(lv_obj_t * obj)
{
    lv_display_plane_t * plane = obj->spec_attr->plane;
    obj->spec_attr->plane = NULL;
    roots_remove(plane, obj);
    update_window(plane);
}

void lv_display_plane_refr(lv_display_t * disp, bool primary_flushed)
{
    const lv_display_plane_interface_t * ifc = disp->plane_ifc;
    bool staged = primary_flushed;

    lv_display_plane_t * plane;
    for(plane = disp->plane_head; plane; plane = plane->next) {
        if(!plane->inv) continue;
        plane->inv = false;
        if(!plane->window.enabled) continue;

        /*The buffer about to be rendered may still be on screen until the last commit is done*/
        lv_display_wait_flush(disp);

        /*Same events as the primary's rendering, so monitors (sysmon) count the planes too*/
        lv_display_send_event(disp, LV_EVENT_RENDER_START, NULL);
        render_plane(disp, plane);

        lv_area_t buf_area;
        lv_area_set(&buf_area, 0, 0, lv_area_get_width(&plane->config.area) - 1,
                    lv_area_get_height(&plane->config.area) - 1);
        lv_display_send_event(disp, LV_EVENT_FLUSH_START, &buf_area);
        ifc->flush_cb(disp, plane, &buf_area, plane->buf_act);
        lv_display_send_event(disp, LV_EVENT_FLUSH_FINISH, &buf_area);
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
        uint32_t i;
        for(i = 0; i < plane->root_count; i++) plane->roots[i]->spec_attr->plane = NULL;
        lv_free(plane->roots);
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

static void compute_window(const lv_display_plane_t * plane, lv_display_plane_window_t * window)
{
    lv_display_t * disp = plane->disp;
    lv_area_t disp_area;
    lv_area_set(&disp_area, 0, 0, lv_display_get_horizontal_resolution(disp) - 1,
                lv_display_get_vertical_resolution(disp) - 1);

    lv_memzero(window, sizeof(*window));
    window->cf = plane->config.cf;
    window->zpos = plane->config.zpos;
    window->opa = plane->config.opa;

    /*Hardware can't show a window outside the display: show only the visible part*/
    if(lv_area_intersect(&window->dest_area, &plane->config.area, &disp_area)) {
        window->src_area = window->dest_area;
        lv_area_move(&window->src_area, -plane->config.area.x1, -plane->config.area.y1);
        window->enabled = plane->is_primary || plane->root_count > 0;
    }
}

static void update_window(lv_display_plane_t * plane)
{
    lv_display_t * disp = plane->disp;
    lv_display_plane_window_t window;
    compute_window(plane, &window);
    if(lv_memcmp(&window, &plane->window, sizeof(window)) == 0) return;

    if(disp->plane_ifc->configure_cb(disp, plane, &window) != LV_RESULT_OK) {
        LV_LOG_WARN("the driver rejected the plane's new window");
        return;
    }
    plane->window = window;
    disp->plane_commit_pending = true;
    request_refr(disp);
}

static void request_refr(lv_display_t * disp)
{
    lv_display_send_event(disp, LV_EVENT_REFR_REQUEST, NULL);
}

static void invalidate_obj_area(lv_obj_t * obj, lv_display_plane_t * plane)
{
    lv_area_t area;
    lv_obj_get_coords(obj, &area);
    int32_t ext = lv_obj_get_ext_draw_size(obj);
    lv_area_increase(&area, ext, ext);

    if(plane) lv_display_plane_invalidate_area(plane, &area);
    else lv_inv_area(lv_obj_get_display(obj), &area);
}

static bool has_assigned_descendant(const lv_obj_t * obj)
{
    uint32_t i;
    uint32_t child_count = lv_obj_get_child_count(obj);
    for(i = 0; i < child_count; i++) {
        lv_obj_t * child = obj->spec_attr->children[i];
        if(child->spec_attr && child->spec_attr->plane) return true;
        if(has_assigned_descendant(child)) return true;
    }
    return false;
}

static void roots_add(lv_display_plane_t * plane, lv_obj_t * obj)
{
    lv_obj_t ** roots = lv_realloc(plane->roots, (plane->root_count + 1) * sizeof(lv_obj_t *));
    LV_ASSERT_MALLOC(roots);
    if(roots == NULL) return;
    plane->roots = roots;
    plane->roots[plane->root_count] = obj;
    plane->root_count++;
}

static void roots_remove(lv_display_plane_t * plane, lv_obj_t * obj)
{
    uint32_t i;
    for(i = 0; i < plane->root_count; i++) {
        if(plane->roots[i] != obj) continue;
        lv_memmove(&plane->roots[i], &plane->roots[i + 1], (plane->root_count - i - 1) * sizeof(lv_obj_t *));
        plane->root_count--;
        return;
    }
}

static void render_plane(lv_display_t * disp, lv_display_plane_t * plane)
{
    lv_layer_t * layer = disp->layer_head;
    const lv_color_format_t layer_cf = layer->color_format;

    /*Draw in display coordinates into a buffer that starts at the plane's corner*/
    layer->draw_buf = plane->buf_act;
    layer->color_format = plane->config.cf;
    layer->buf_area = plane->config.area;
    layer->_clip_area = plane->config.area;
    layer->phy_clip_area = plane->config.area;
    layer->partial_y_offset = 0;
    lv_layer_reset(layer);

    lv_draw_buf_clear(plane->buf_act, NULL);

    disp->plane_refr = plane;
    disp->rendering_in_progress = true;

    uint32_t i;
    for(i = 0; i < plane->root_count; i++) {
        lv_obj_refr(layer, plane->roots[i]);
    }
    lv_draw_wait_for_finish();

    disp->rendering_in_progress = false;
    disp->plane_refr = NULL;
    layer->color_format = layer_cf;
}
