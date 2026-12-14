#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include <gtk/gtk.h>
#include "object_row.h"
#include "svg_viewer.h"
#include "cJSON.h"

int main(void) {
    // 1. Test color clustering in tag_svg_colors
    // Two close blues: #0055aa and #005fae (distance is small)
    const char *test_svg = 
        "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\">"
        "<rect fill=\"#0055aa\" width=\"50\" height=\"50\"/>"
        "<circle fill=\"#005fae\" cx=\"75\" cy=\"75\" r=\"20\"/>"
        "</svg>";

    // Merged mode (threshold 85.0)
    gchar *merged = tag_svg_colors(test_svg, strlen(test_svg), 85.0);
    assert(merged != NULL);
    printf("Merged SVG:\n%s\n", merged);
    // Both should be in group 0
    assert(strstr(merged, "data-cg-fill=\"0\" fill=\"#0055aa\"") != NULL);
    assert(strstr(merged, "data-cg-fill=\"0\" fill=\"#005fae\"") != NULL);
    g_free(merged);

    // Unmerged mode (threshold 2.0)
    gchar *unmerged = tag_svg_colors(test_svg, strlen(test_svg), 2.0);
    assert(unmerged != NULL);
    printf("Unmerged SVG:\n%s\n", unmerged);
    // One should be in group 0 and the other in group 1
    gboolean has_diff_groups = (strstr(unmerged, "data-cg-fill=\"0\"") != NULL &&
                                strstr(unmerged, "data-cg-fill=\"1\"") != NULL);
    assert(has_diff_groups);
    g_free(unmerged);

    // 1b. Test CSS rgb(...) with spaces (e.g. arvore_frutada.svg leaves & apples)
    const char *rgb_svg =
        "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\">"
        "<path style=\"fill:#782121;stroke:black;\" d=\"M0 0h10v10z\"/>"
        "<path style=\"fill: rgb(34, 178, 76); stroke: black;\" d=\"M20 0h10v10z\"/>"
        "<path style=\"fill: rgb(237, 28, 36); stroke: black;\" d=\"M40 0h10v10z\"/>"
        "</svg>";
    gchar *rgb_tagged = tag_svg_colors(rgb_svg, strlen(rgb_svg), 85.0);
    assert(rgb_tagged != NULL);
    assert(strstr(rgb_tagged, "/*cg0*/") != NULL);
    assert(strstr(rgb_tagged, "/*cg1*/") != NULL);
    assert(strstr(rgb_tagged, "/*cg2*/") != NULL);
    assert(strstr(rgb_tagged, "/*cg3*/") != NULL);
    assert(strstr(rgb_tagged, "fill:rgb(34, 178, 76)") != NULL);
    assert(strstr(rgb_tagged, "fill:rgb(237, 28, 36)") != NULL);
    g_free(rgb_tagged);

    // 2. Test JSON tag serialization & parsing
    cJSON *root = cJSON_CreateObject();
    cJSON *stem_obj = cJSON_CreateObject();
    cJSON *arr = cJSON_CreateArray();
    cJSON_AddItemToArray(arr, cJSON_CreateString("bird"));
    cJSON_AddItemToArray(arr, cJSON_CreateString("eagle"));
    cJSON_AddItemToArray(arr, cJSON_CreateString("animal"));
    cJSON_AddItemToObject(stem_obj, "tags", arr);
    cJSON_AddItemToObject(root, "my_custom_eagle", stem_obj);

    char *json_out = cJSON_Print(root);
    assert(json_out != NULL);
    printf("Generated JSON:\n%s\n", json_out);

    cJSON *parsed = cJSON_Parse(json_out);
    assert(parsed != NULL);
    cJSON *c_obj = cJSON_GetObjectItem(parsed, "my_custom_eagle");
    assert(c_obj != NULL);
    cJSON *c_arr = cJSON_GetObjectItem(c_obj, "tags");
    assert(c_arr != NULL && cJSON_GetArraySize(c_arr) == 3);
    assert(strcmp(cJSON_GetArrayItem(c_arr, 0)->valuestring, "bird") == 0);
    assert(strcmp(cJSON_GetArrayItem(c_arr, 1)->valuestring, "eagle") == 0);
    assert(strcmp(cJSON_GetArrayItem(c_arr, 2)->valuestring, "animal") == 0);

    cJSON_free(json_out);
    cJSON_Delete(parsed);
    cJSON_Delete(root);

    // 3. Test custom emblem deletion from JSON
    cJSON *del_root = cJSON_CreateObject();
    cJSON *obj1 = cJSON_CreateObject();
    cJSON *tags1 = cJSON_CreateArray();
    cJSON_AddItemToArray(tags1, cJSON_CreateString("keep_me"));
    cJSON_AddItemToObject(obj1, "tags", tags1);
    cJSON_AddItemToObject(del_root, "emblem1", obj1);

    cJSON *obj2 = cJSON_CreateObject();
    cJSON *tags2 = cJSON_CreateArray();
    cJSON_AddItemToArray(tags2, cJSON_CreateString("remove_me"));
    cJSON_AddItemToObject(obj2, "tags", tags2);
    cJSON_AddItemToObject(del_root, "emblem2", obj2);

    assert(cJSON_GetObjectItem(del_root, "emblem1") != NULL);
    assert(cJSON_GetObjectItem(del_root, "emblem2") != NULL);

    // Delete emblem2
    cJSON_DeleteItemFromObject(del_root, "emblem2");
    assert(cJSON_GetObjectItem(del_root, "emblem2") == NULL);
    assert(cJSON_GetObjectItem(del_root, "emblem1") != NULL);

    char *after_del = cJSON_Print(del_root);
    printf("JSON after emblem2 deletion:\n%s\n", after_del);
    assert(strstr(after_del, "emblem2") == NULL);
    assert(strstr(after_del, "emblem1") != NULL);
    cJSON_free(after_del);
    cJSON_Delete(del_root);

    // 4. Test SvgViewer Star Icons loading and fallback
    GdkPaintable *star_empty = svg_viewer_load_star_paintable("icons/star.png", "icons/star.svg", FALSE, 128);
    GdkPaintable *star_filled = svg_viewer_load_star_paintable("icons/star_filled.png", "icons/star_filled.svg", TRUE, 128);
    assert(star_empty != NULL);
    assert(star_filled != NULL);
    assert(GDK_IS_PAINTABLE(star_empty));
    assert(GDK_IS_PAINTABLE(star_filled));
    printf("Star paintables loaded successfully: empty=%p, filled=%p\n", (void*)star_empty, (void*)star_filled);
    g_object_unref(star_empty);
    g_object_unref(star_filled);

    // Test fallback when assets missing
    GdkPaintable *fallback_empty = svg_viewer_load_star_paintable("missing.png", "missing.svg", FALSE, 64);
    GdkPaintable *fallback_filled = svg_viewer_load_star_paintable("missing.png", "missing.svg", TRUE, 64);
    assert(fallback_empty != NULL);
    assert(fallback_filled != NULL);
    assert(GDK_IS_PAINTABLE(fallback_empty));
    assert(GDK_IS_PAINTABLE(fallback_filled));
    printf("Fallback star paintables generated successfully: empty=%p, filled=%p\n", (void*)fallback_empty, (void*)fallback_filled);
    g_object_unref(fallback_empty);
    g_object_unref(fallback_filled);

    if (gtk_init_check()) {
        SvgViewer *v = svg_viewer_new(NULL, NULL, NULL);
        if (v) {
            assert(v->star_empty != NULL);
            assert(v->star_filled != NULL);
            svg_viewer_free(v);
            printf("SvgViewer widget instance star icons verified with display.\n");
        }
    }

    printf("\n===> ALL CUSTOM EMBLEM TESTS PASSED SUCCESSFULLY! <===\n");
    return 0;
}
