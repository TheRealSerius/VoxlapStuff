#pragma once
// Underground generation is intentionally disabled for milestone 5.
// Simon will provide replacement assets and a new implementation later.
// These no-op hooks keep the road/VXL writer independent of that future work.

static bool ug_writer_needed(int i) {
    (void)i;
    return false;
}
static void ug_apply_solid(int i, int z, bool *solid) {
    (void)i; (void)z; (void)solid;
}
static bool ug_color_xy(int i, int z, unsigned *color) {
    (void)i; (void)z; (void)color;
    return false;
}
static void underground_report(FILE *f) {
    fprintf(f, "undergrounds: disabled, replacement assets pending from Simon\n");
}
