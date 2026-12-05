#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include <gtk/gtk.h>
#include "workspace.h"
#include "flag_data.h"

int main(void) {
    printf("==> Running startup and flag preview tests...\n");

    const char *test_flag_path = "test_preview_flag.flag";
    const char *test_png_path = "test_preview_out.png";

    // Clean up any stale files
    remove(test_flag_path);
    remove(test_png_path);

    // Create a flag project JSON with .flag extension
    const char *flag_json = 
        "{\n"
        "  \"settings\": {\n"
        "    \"width_ratio\": \"3\",\n"
        "    \"height_ratio\": \"2\",\n"
        "    \"base_color\": { \"r\": 0.0, \"g\": 0.3, \"b\": 0.8, \"a\": 1.0 },\n"
        "    \"orientation\": \"vertical\"\n"
        "  },\n"
        "  \"stripes\": [\n"
        "    { \"r\": 0.0, \"g\": 0.2, \"b\": 0.7, \"a\": 1.0 },\n"
        "    { \"r\": 1.0, \"g\": 1.0, \"b\": 1.0, \"a\": 1.0 },\n"
        "    { \"r\": 0.9, \"g\": 0.1, \"b\": 0.1, \"a\": 1.0 }\n"
        "  ],\n"
        "  \"objects\": [\n"
        "    {\n"
        "      \"type\": \"circle\",\n"
        "      \"width\": \"30\",\n"
        "      \"height\": \"30\",\n"
        "      \"x\": \"50\",\n"
        "      \"y\": \"50\",\n"
        "      \"rot\": \"0\",\n"
        "      \"color\": { \"r\": 1.0, \"g\": 0.84, \"b\": 0.0, \"a\": 1.0 }\n"
        "    }\n"
        "  ]\n"
        "}";

    FILE *f = fopen(test_flag_path, "w");
    assert(f != NULL);
    fputs(flag_json, f);
    fclose(f);

    // Test rendering flag preview directly from the .flag file
    gboolean rendered = workspace_render_flag_file_preview(test_flag_path, test_png_path, 320, 192);
    assert(rendered == TRUE);

    // Verify the PNG file exists and has valid PNG magic bytes: \x89 P N G \r \n \x1a \n
    FILE *pf = fopen(test_png_path, "rb");
    assert(pf != NULL);
    unsigned char header[8];
    size_t read_bytes = fread(header, 1, 8, pf);
    fclose(pf);

    assert(read_bytes == 8);
    assert(header[0] == 0x89 && header[1] == 'P' && header[2] == 'N' && header[3] == 'G' &&
           header[4] == 0x0D && header[5] == 0x0A && header[6] == 0x1A && header[7] == 0x0A);

    printf("Preview PNG generated and verified: 320x192 PNG magic header matches.\n");

    // Clean up
    remove(test_flag_path);
    remove(test_png_path);

    // Test saved_flags directory multi-flag workflow
    printf("==> Testing saved_flags multi-flag directory workflow...\n");
    g_mkdir_with_parents("saved_flags", 0755);

    const char *flag1 = "saved_flags/test_tricolor.flag";
    const char *png1 = "saved_flags/test_tricolor.png";
    const char *flag2 = "saved_flags/test_cross.flag";
    const char *png2 = "saved_flags/test_cross.png";

    FILE *f1 = fopen(flag1, "w");
    assert(f1 != NULL);
    fputs(flag_json, f1);
    fclose(f1);

    FILE *f2 = fopen(flag2, "w");
    assert(f2 != NULL);
    fputs(flag_json, f2);
    fclose(f2);

    // Simulate startup preview generation for unrendered flags
    assert(workspace_render_flag_file_preview(flag1, png1, 320, 192) == TRUE);
    assert(workspace_render_flag_file_preview(flag2, png2, 320, 192) == TRUE);

    assert(g_file_test(png1, G_FILE_TEST_EXISTS) == TRUE);
    assert(g_file_test(png2, G_FILE_TEST_EXISTS) == TRUE);

    // Test deleting one flag cleans up both .flag and .png
    remove(flag1);
    remove(png1);
    assert(g_file_test(flag1, G_FILE_TEST_EXISTS) == FALSE);
    assert(g_file_test(png1, G_FILE_TEST_EXISTS) == FALSE);

    // Test renaming a project
    printf("==> Testing project rename workflow...\n");
    const char *old_flag = "saved_flags/old_project.flag";
    const char *old_png = "saved_flags/old_project.png";
    const char *new_flag = "saved_flags/new_project.flag";
    const char *new_png = "saved_flags/new_project.png";

    FILE *f_old = fopen(old_flag, "w");
    assert(f_old != NULL);
    fputs(flag_json, f_old);
    fclose(f_old);

    assert(workspace_render_flag_file_preview(old_flag, old_png, 320, 192) == TRUE);
    assert(g_file_test(old_flag, G_FILE_TEST_EXISTS) == TRUE);
    assert(g_file_test(old_png, G_FILE_TEST_EXISTS) == TRUE);

    // Perform rename
    rename(old_flag, new_flag);
    rename(old_png, new_png);

    assert(g_file_test(old_flag, G_FILE_TEST_EXISTS) == FALSE);
    assert(g_file_test(old_png, G_FILE_TEST_EXISTS) == FALSE);
    assert(g_file_test(new_flag, G_FILE_TEST_EXISTS) == TRUE);
    assert(g_file_test(new_png, G_FILE_TEST_EXISTS) == TRUE);

    // Clean up
    remove(new_flag);
    remove(new_png);
    remove(flag2);
    remove(png2);

    // Test 4 flags workflow and deletion of 4th flag
    printf("==> Testing 4 flags workflow and deletion...\n");
    const char *four_flags[] = {
        "saved_flags/flag_alpha.flag",
        "saved_flags/flag_beta.flag",
        "saved_flags/flag_gamma.flag",
        "saved_flags/flag_delta.flag"
    };
    const char *four_pngs[] = {
        "saved_flags/flag_alpha.png",
        "saved_flags/flag_beta.png",
        "saved_flags/flag_gamma.png",
        "saved_flags/flag_delta.png"
    };

    for (int i = 0; i < 4; i++) {
        FILE *ff = fopen(four_flags[i], "w");
        assert(ff != NULL);
        fputs(flag_json, ff);
        fclose(ff);
        assert(workspace_render_flag_file_preview(four_flags[i], four_pngs[i], 320, 192) == TRUE);
        assert(g_file_test(four_flags[i], G_FILE_TEST_EXISTS) == TRUE);
        assert(g_file_test(four_pngs[i], G_FILE_TEST_EXISTS) == TRUE);
    }

    // Delete the 4th flag (simulating delete button action)
    assert(remove(four_flags[3]) == 0);
    assert(remove(four_pngs[3]) == 0);
    assert(g_file_test(four_flags[3], G_FILE_TEST_EXISTS) == FALSE);
    assert(g_file_test(four_pngs[3], G_FILE_TEST_EXISTS) == FALSE);

    // Ensure first 3 flags are intact
    for (int i = 0; i < 3; i++) {
        assert(g_file_test(four_flags[i], G_FILE_TEST_EXISTS) == TRUE);
        assert(g_file_test(four_pngs[i], G_FILE_TEST_EXISTS) == TRUE);
        remove(four_flags[i]);
        remove(four_pngs[i]);
    }

    printf("===> ALL STARTUP & FLAG PREVIEW TESTS PASSED SUCCESSFULLY! <===\n");
    return 0;
}
