/**
 * @file lv_display_plane.h
 *
 */

#ifndef LV_DISPLAY_PLANE_H
#define LV_DISPLAY_PLANE_H

#ifdef __cplusplus
extern "C" {
#endif

/*********************
 *      INCLUDES
 *********************/
#include "../lv_types.h"
#include "../core/lv_area.h"
#include "../draw/lv_color.h"
#include "lv_display.h"

/**********************
 *      TYPEDEFS
 **********************/

/* Moves to lv_types.h next to lv_display_t */
typedef struct _lv_display_plane_t lv_display_plane_t;

/**
 * Plane requested by the application. Initialize with `lv_display_plane_config_init()`.
 */
typedef struct {
    /** Display area the plane shows. Its size is the plane's buffer size and doesn't change.
     *  May be partly outside the display. */
    lv_area_t area;

    /** Pixel format of the plane's buffer. Use a format with alpha for a plane below the
     *  primary and for content that doesn't cover the whole plane. */
    lv_color_format_t cf;

    /** Order relative to the primary plane: negative = below it, positive = above it.
     *  Planes on the same side are ordered by value. 0 is invalid. */
    int32_t zpos;

    /** Opacity of the whole plane, applied by the display controller */
    lv_opa_t opa;

    /** Spike: FULL only, the plane is redrawn whole */
    lv_display_render_mode_t render_mode;
} lv_display_plane_config_t;

/**
 * What the display controller has to show for a plane. Always within the display and the
 * plane's buffer: the core clips the plane's area to the display.
 */
typedef struct {
    /** Visible part of the plane's buffer, in buffer coordinates */
    lv_area_t src_area;

    /** Where `src_area` appears on the display, same size, in display coordinates */
    lv_area_t dest_area;

    lv_color_format_t cf;
    int32_t zpos;
    lv_opa_t opa;

    /** false: the plane is not shown (fully outside the display or nothing assigned to it) */
    bool enabled;
} lv_display_plane_window_t;

/**
 * Callbacks of a display controller with hardware planes. Each one gets the display and the
 * plane it is about; the primary plane goes through the same callbacks.
 * Changes requested by `create_cb`, `configure_cb`, `delete_cb` and `flush_cb` take effect
 * together at the next `commit_cb`.
 */
typedef struct {
    /**
     * Claim a hardware plane and check the window can be shown. Set the plane's buffers with
     * `lv_display_plane_set_draw_buffers()`.
     * @return  LV_RESULT_INVALID if no hardware plane is free or the window can't be shown:
     *          the plane isn't created.
     */
    lv_result_t (*create_cb)(lv_display_t * disp, lv_display_plane_t * plane,
                             const lv_display_plane_config_t * config,
                             const lv_display_plane_window_t * window);

    /**
     * Check and stage a new window for the plane.
     * @return  LV_RESULT_INVALID if the window can't be shown: the previous one stays.
     */
    lv_result_t (*configure_cb)(lv_display_t * disp, lv_display_plane_t * plane,
                                const lv_display_plane_window_t * window);

    /** Release the hardware plane and the plane's buffers. Not called for the primary plane. */
    void (*delete_cb)(lv_display_t * disp, lv_display_plane_t * plane);

    /**
     * Stage a newly rendered buffer of the plane. Called at most once per plane per refresh,
     * after all its areas are rendered.
     * @param area  bounding box of the changed pixels, in buffer coordinates
     * @param buf   the buffer holding the plane's new content
     */
    void (*flush_cb)(lv_display_t * disp, lv_display_plane_t * plane, const lv_area_t * area,
                     lv_draw_buf_t * buf);

    /** Apply everything staged since the previous commit, all planes at once.
     *  Called once per refresh with at least one change. */
    void (*commit_cb)(lv_display_t * disp);

    /** Return when the last commit is on screen and the buffers it replaced can be rendered
     *  into. NULL: call `lv_display_commit_ready()` instead. */
    void (*commit_wait_cb)(lv_display_t * disp);
} lv_display_plane_interface_t;

/**********************
 * GLOBAL PROTOTYPES
 **********************/

/*---------------------
 * Driver side
 *--------------------*/

/**
 * Drive the display through `ifc` instead of the flush callbacks. Creates the primary plane,
 * which covers the display and uses the display's color format and render mode.
 * @param disp  pointer to a display
 * @param ifc   the driver's callbacks; must stay valid while the display exists
 * @return      LV_RESULT_INVALID if `create_cb` rejects the primary plane
 */
lv_result_t lv_display_set_plane_interface(lv_display_t * disp, const lv_display_plane_interface_t * ifc);

/**
 * Set the buffers a plane is rendered into and shown from. Call from `create_cb`.
 * The buffers are the plane's size and color format and stay owned by the driver.
 * @param plane pointer to a plane
 * @param buf1  first buffer
 * @param buf2  second buffer @nullable
 */
void lv_display_plane_set_draw_buffers(lv_display_plane_t * plane, lv_draw_buf_t * buf1, lv_draw_buf_t * buf2);

/**
 * Attach driver data to a plane, e.g. the hardware plane it was given.
 * @param plane pointer to a plane
 * @param data  any pointer @nullable
 */
void lv_display_plane_set_driver_data(lv_display_plane_t * plane, void * data);

/**
 * @param plane pointer to a plane
 * @return      the driver data set with `lv_display_plane_set_driver_data()`
 */
void * lv_display_plane_get_driver_data(const lv_display_plane_t * plane);

/**
 * Signal that the last commit is on screen. For drivers without `commit_wait_cb`; may be
 * called from an interrupt.
 * @param disp  pointer to a display
 */
void lv_display_commit_ready(lv_display_t * disp);

/*---------------------
 * Application side
 *--------------------*/

/**
 * Initialize a plane config: no area, the display's color format, above the primary
 * (`zpos` 1), fully opaque, FULL.
 * @param disp      the display the plane will be created on
 * @param config    the config to initialize
 */
void lv_display_plane_config_init(lv_display_t * disp, lv_display_plane_config_t * config);

/**
 * Create a plane: a hardware layer composed by the display controller. Objects are assigned
 * to it with `lv_obj_set_plane()`.
 * @param disp      pointer to a display
 * @param config    the plane's settings; copied
 * @return          the new plane, or NULL if the display has no plane interface, the config is
 *                  invalid or the driver has no plane for it
 */
lv_display_plane_t * lv_display_create_plane(lv_display_t * disp, const lv_display_plane_config_t * config);

/**
 * Delete a plane. Objects assigned to it are drawn on the primary plane again.
 * @param plane pointer to a plane @nullable
 */
void lv_display_delete_plane(lv_display_plane_t * plane);

/**
 * Get the primary plane: the display's own buffers, where every object not assigned to
 * another plane is drawn.
 * @param disp  pointer to a display
 * @return      the primary plane, or NULL if the display has no plane interface
 */
lv_display_plane_t * lv_display_get_primary_plane(lv_display_t * disp);

/**
 * Change the opacity of the whole plane. Nothing is redrawn.
 * @param plane pointer to a plane
 * @param opa   the new opacity
 * @return      LV_RESULT_INVALID if the driver can't apply it: the opacity is unchanged
 */
lv_result_t lv_display_plane_set_opa(lv_display_plane_t * plane, lv_opa_t opa);

/**
 * @param plane pointer to a plane
 * @param area  receives the plane's area, in display coordinates
 */
void lv_display_plane_get_area(const lv_display_plane_t * plane, lv_area_t * area);

/**
 * Draw an object and its children on a plane. Only the part inside the plane's area is
 * shown. The plane's order (`zpos`) decides what is on top, not the object tree.
 * Does nothing (with a warning) if an ancestor is already assigned to a plane, or the plane
 * belongs to another display.
 * Moves to lv_obj.h.
 * @param obj   pointer to an object
 * @param plane the plane, or NULL to draw it on its parent's plane again
 */
void lv_obj_set_plane(lv_obj_t * obj, lv_display_plane_t * plane);

/**
 * Moves to lv_obj.h.
 * @param obj   pointer to an object
 * @return      the plane the object is drawn on, or NULL if its display has no plane
 *              interface
 */
lv_display_plane_t * lv_obj_get_plane(const lv_obj_t * obj);

#ifdef __cplusplus
} /*extern "C"*/
#endif

#endif /*LV_DISPLAY_PLANE_H*/
