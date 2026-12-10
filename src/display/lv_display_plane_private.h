/**
 * @file lv_display_plane_private.h
 *
 */

#ifndef LV_DISPLAY_PLANE_PRIVATE_H
#define LV_DISPLAY_PLANE_PRIVATE_H

#ifdef __cplusplus
extern "C" {
#endif

/*********************
 *      INCLUDES
 *********************/
#include "../lvgl_public.h"

/**********************
 *      TYPEDEFS
 **********************/

struct _lv_display_plane_t {
    lv_display_t * disp;
    lv_display_plane_t * next;

    /*The lv_plane widget showing it. NULL for the primary plane*/
    lv_obj_t * obj;

    lv_display_plane_config_t config;
    lv_display_plane_window_t window;

    /*Not used by the primary plane: it renders into the display's own buffers*/
    lv_draw_buf_t * buf_1;
    lv_draw_buf_t * buf_2;
    lv_draw_buf_t * buf_act;

    /*Bounding box of the invalid areas, in buffer coordinates: the content moves with the
     *plane, so a move between invalidation and rendering doesn't shift it*/
    lv_area_t inv_area;
    bool inv;

    /*The buffers match `config` and the widget is drawn on this plane*/
    bool active;

    /*Last size and format the driver rejected, not asked again*/
    int32_t rejected_w;
    int32_t rejected_h;
    lv_color_format_t rejected_cf;
    bool rejected_valid;

    void * driver_data;
    bool is_primary;
};

/**********************
 * GLOBAL PROTOTYPES
 **********************/

/**
 * Claim a hardware plane for an lv_plane widget.
 * @return  the plane, or NULL if the display has no plane interface or no free plane
 */
lv_display_plane_t * lv_display_plane_create(lv_display_t * disp, lv_obj_t * obj);

/**
 * Release a plane. Its widget is drawn as a plain container afterwards.
 */
void lv_display_plane_delete(lv_display_plane_t * plane);

/**
 * Configure a plane for its widget's current size and the given format and order.
 * On success the widget is drawn on the plane; if the size is invalid or the driver rejects
 * it, the previous config stays and the plane keeps its previous state.
 */
lv_result_t lv_display_plane_configure(lv_display_plane_t * plane, lv_color_format_t cf, int32_t zpos);

/**
 * Resolve the active plane an object is drawn on.
 * @return  the plane, or NULL if the object is drawn on the primary plane
 */
lv_display_plane_t * lv_display_plane_of_obj(const lv_obj_t * obj);

/**
 * Clip `area` to the parts of `obj` that are drawn on `plane`.
 * @return  false if nothing is left
 */
bool lv_display_plane_area_is_visible(const lv_display_plane_t * plane, const lv_obj_t * obj, lv_area_t * area);

/**
 * Add an area (display coordinates) to a plane's invalid area and request a refresh.
 */
void lv_display_plane_invalidate_area(lv_display_plane_t * plane, const lv_area_t * area);

/**
 * Whether a style property of an active plane's widget only changes its window (position,
 * opacity), so nothing needs a redraw.
 */
bool lv_display_plane_is_window_prop(const lv_obj_t * obj, lv_style_prop_t prop);

/**
 * Bring the planes in line with their widgets after the layout update: buffer size, active
 * state and window. Called at the start of every refresh.
 */
void lv_display_plane_refr_begin(lv_display_t * disp);

/**
 * Render the invalid planes, flush them and commit everything staged.
 * Called by the refresh timer after the primary plane was rendered.
 * @param primary_flushed   true if the primary plane was flushed in this refresh
 */
void lv_display_plane_refr(lv_display_t * disp, bool primary_flushed);

/**
 * Free all planes of a display.
 */
void lv_display_plane_delete_all(lv_display_t * disp);

#ifdef __cplusplus
} /*extern "C"*/
#endif

#endif /*LV_DISPLAY_PLANE_PRIVATE_H*/
