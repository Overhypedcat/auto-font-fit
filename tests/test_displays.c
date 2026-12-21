#include "../src/displays.h"

#define PANEL "(('eDP-1','LGD','x','0'),[],{'is-builtin':<true>})"
#define HDMI "(('HDMI-A-1','DEL','y','1'),[],{'is-builtin':<false>})"
#define PANEL_UNMARKED "(('eDP-1','LGD','x','0'),[],{})"
#define DP_UNMARKED "(('DP-1','DEL','y','1'),[],{})"

static gboolean external(const char *monitors) {
  g_autofree char *text = g_strdup_printf("(1,[%s],[],{})", monitors);
  g_autoptr(GError) error = NULL;
  g_autoptr(GVariant) state =
      g_variant_parse(G_VARIANT_TYPE(DISPLAY_STATE_TYPE), text, NULL, NULL, &error);
  g_assert_no_error(error);
  gboolean result;
  g_assert_true(displays_has_external(state, &result, &error));
  g_assert_no_error(error);
  return result;
}

static void test_detection(void) {
  g_assert_false(external(PANEL));
  g_assert_true(external(PANEL "," HDMI));
  g_assert_true(external(HDMI "," PANEL));
  g_assert_true(external(HDMI)); /* lid closed */
  g_assert_false(external(""));
}

static void test_unmarked(void) {
  g_assert_false(external(PANEL_UNMARKED));
  g_assert_true(external(PANEL_UNMARKED "," DP_UNMARKED));
}

static void test_unknown_format(void) {
  g_autoptr(GVariant) state = g_variant_ref_sink(g_variant_new("(u)", 1));
  g_autoptr(GError) error = NULL;
  gboolean result;
  g_assert_false(displays_has_external(state, &result, &error));
  g_assert_error(error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA);
}

int main(int argc, char **argv) {
  g_test_init(&argc, &argv, NULL);
  g_test_add_func("/displays/detection", test_detection);
  g_test_add_func("/displays/unmarked", test_unmarked);
  g_test_add_func("/displays/unknown-format", test_unknown_format);
  return g_test_run();
}
