#if LV_BUILD_TEST
#include "../lvgl.h"
#include "../../lvgl_private.h"
#include "unity/unity.h"

void setUp(void)
{
}

void tearDown(void)
{
    lv_test_mouse_release();
    lv_obj_clean(lv_screen_active());
}

/*Drag a list in a scaled parent upwards, release it and tell where it stops*/
static int32_t throw_list(int32_t parent_scale_x)
{
    lv_obj_t * parent = lv_obj_create(lv_screen_active());
    lv_obj_remove_style_all(parent);
    lv_obj_set_size(parent, 400, 400);
    lv_obj_set_style_transform_scale_x(parent, parent_scale_x, 0);

    lv_obj_t * list = lv_obj_create(parent);
    lv_obj_remove_style_all(list);
    lv_obj_set_size(list, 400, 400);
    lv_obj_set_scroll_dir(list, LV_DIR_VER);
    lv_obj_set_scrollable(list, true);

    lv_obj_t * content = lv_obj_create(list);
    lv_obj_set_size(content, 400, 10000);
    lv_test_wait(50);

    lv_test_mouse_move_to(50, 350);
    lv_test_mouse_press();
    lv_test_wait(50);
    for(uint32_t i = 0; i < 10; i++) {
        lv_test_mouse_move_by(0, -20);
        lv_test_wait(16);
    }
    lv_test_mouse_release();
    lv_test_wait(3000);

    int32_t scroll_y = lv_obj_get_scroll_y(list);
    lv_obj_delete(parent);
    return scroll_y;
}

void test_scroll_throw_is_not_affected_by_the_scale_of_the_other_axis(void)
{
    int32_t not_scaled = throw_list(LV_SCALE_NONE);
    TEST_ASSERT_GREATER_THAN_INT32(200, not_scaled);

    /*The distance depends a little on when the input device is read, so allow some difference*/
    TEST_ASSERT_INT32_WITHIN(100, not_scaled, throw_list(LV_SCALE_NONE / 2));
}

void test_scroll_readjust_goes_back_to_the_start_in_rtl(void)
{
    lv_obj_t * cont = lv_obj_create(lv_screen_active());
    lv_obj_remove_style_all(cont);
    lv_obj_set_style_base_dir(cont, LV_BASE_DIR_RTL, 0);
    lv_obj_set_size(cont, 200, 100);

    lv_obj_t * content = lv_obj_create(cont);
    lv_obj_set_size(content, 600, 50);
    lv_obj_update_layout(cont);
    lv_obj_scroll_by(cont, 30, 0, LV_ANIM_OFF);
    TEST_ASSERT_EQUAL_INT32(30, lv_obj_get_scroll_right(cont));

    /*The content fits now, so it should be back on the right side*/
    lv_obj_set_width(content, 50);
    lv_obj_update_layout(cont);
    lv_obj_readjust_scroll(cont, LV_ANIM_OFF);
    TEST_ASSERT_EQUAL_INT32(0, lv_obj_get_scroll_right(cont));
    TEST_ASSERT_EQUAL_INT32(cont->coords.x2, content->coords.x2);
}

#endif
