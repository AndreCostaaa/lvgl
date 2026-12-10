/**
 * @file lv_display_plane.h
 *
 * Driver side of hardware planes. Applications use the `lv_plane` widget.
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
 * What a plane's buffers are and where the plane sits in the hardware order.
 */
typedef struct {
    /** Size of the plane's buffers */
    int32_t width;
    int32_t height;

    /** Pixel format of the plane's buffers */
    lv_color_format_t cf;

    /** Order relative to the primary plane (0): negative = below it, positive = above it.
     *  Planes on the same side are ordered by value. */
    int32_t zpos;
} lv_display_plane_config_t;

/**
 * Where the display controller shows a plane. Always within the display and the plane's
 * buffer: the core clips the plane to the display.
 */
typedef struct {
    /** Visible part of the plane's buffer, in buffer coordinates */
    lv_area_t src_area;

    /** Where `src_area` appears on the display, same size, in display coordinates */
    lv_area_t dest_area;

    /** Opacity of the whole plane */
    lv_opa_t opa;

    /** false: the plane is not shown */
    bool enabled;
} lv_display_plane_window_t;

/**
 * Callbacks of a display controller with hardware planes. Each one gets the display and the
 * plane it is about; the primary plane goes through the same callbacks.
 * Changes requested by `configure_cb`, `window_cb`, `delete_cb` and `flush_cb` take effect
 * together at the next `commit_cb`. The core waits for the last commit before calling
 * `create_cb` and `configure_cb`.
 */
typedef struct {
    /**
     * Claim a hardware plane. Its buffers come with `configure_cb`.
     * @return  LV_RESULT_INVALID if no hardware plane is free
     */
    lv_result_t (*create_cb)(lv_display_t * disp, lv_display_plane_t * plane);

    /**
     * Set the plane's buffers for a new size or color format (with
     * `lv_display_plane_set_draw_buffers()`) and its order. Buffers replaced here may still be
     * on screen until the next commit.
     * @return  LV_RESULT_INVALID if the plane can't have this config: the previous one stays
     */
    lv_result_t (*configure_cb)(lv_display_t * disp, lv_display_plane_t * plane,
                                const lv_display_plane_config_t * config);

    /** Stage a new window for the plane. */
    void (*window_cb)(lv_display_t * disp, lv_display_plane_t * plane, const lv_display_plane_window_t * window);

    /** Release the hardware plane and its buffers. Not called for the primary plane. */
    void (*delete_cb)(lv_display_t * disp, lv_display_plane_t * plane);

    /**
     * Stage a newly rendered buffer of the plane. Called at most once per plane per refresh,
     * after all its areas are rendered. With one draw buffer the last commit may still be in
     * progress: call `lv_display_wait_flush()` before writing to anything it shows.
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

/**
 * Drive the display through `ifc` instead of the flush callbacks. Creates the primary plane,
 * which covers the display and uses the display's color format and render mode.
 * @param disp  pointer to a display
 * @param ifc   the driver's callbacks; must stay valid while the display exists
 * @return      LV_RESULT_INVALID if the driver rejects the primary plane
 */
lv_result_t lv_display_set_plane_interface(lv_display_t * disp, const lv_display_plane_interface_t * ifc);

/**
 * Set the buffers a plane is rendered into. Call from `configure_cb`.
 * The buffers have the plane's size and color format and stay owned by the driver.
 * One buffer: only the changed areas are redrawn, and rendering doesn't wait for the last
 * commit. Two: the plane is redrawn whole, after the last commit is on screen.
 * @param plane pointer to a plane
 * @param buf1  first buffer
 * @param buf2  second buffer @nullable
 */
void lv_display_plane_set_draw_buffers(lv_display_plane_t * plane, lv_draw_buf_t * buf1, lv_draw_buf_t * buf2);

/**
 * @param plane pointer to a plane
 * @return      true for the display's primary plane
 */
bool lv_display_plane_is_primary(const lv_display_plane_t * plane);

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

#ifdef __cplusplus
} /*extern "C"*/
#endif

#endif /*LV_DISPLAY_PLANE_H*/
