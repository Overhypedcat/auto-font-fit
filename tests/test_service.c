/* Runs the real program on a private session bus against a stand-in for GNOME's
 * display and notification services. The user's own settings are not touched. */
#include <glib/gstdio.h>
#include <math.h>
#include <signal.h>

#include "../src/displays.h"

#define WAIT_LIMIT_US (20 * G_USEC_PER_SEC)

static const char XML[] =
    "<node><interface name='org.gnome.Mutter.DisplayConfig'>"
    "<method name='GetCurrentState'><arg type='u' direction='out'/>"
    "<arg type='a((ssss)a(siiddada{sv})a{sv})' direction='out'/>"
    "<arg type='a(iiduba(ssss)a{sv})' direction='out'/>"
    "<arg type='a{sv}' direction='out'/></method>"
    "<signal name='MonitorsChanged'/></interface>"
    "<interface name='org.freedesktop.Notifications'>"
    "<method name='Notify'><arg type='s' direction='in'/><arg type='u' direction='in'/>"
    "<arg type='s' direction='in'/><arg type='s' direction='in'/>"
    "<arg type='s' direction='in'/><arg type='as' direction='in'/>"
    "<arg type='a{sv}' direction='in'/><arg type='i' direction='in'/>"
    "<arg type='u' direction='out'/></method>"
    "<method name='CloseNotification'><arg type='u' direction='in'/></method>"
    "</interface></node>";

static GDBusConnection *bus;
static char *settings_file;
static gboolean docked, failing;
static int queries, shown, closed;
static char *shown_text;

static void on_call(GDBusConnection *c, const char *sender, const char *path,
                    const char *interface, const char *method, GVariant *parameters,
                    GDBusMethodInvocation *call, gpointer data) {
  if (g_str_equal(method, "Notify")) {
    shown++;
    g_free(shown_text);
    g_variant_get_child(parameters, 4, "s", &shown_text);
    g_dbus_method_invocation_return_value(call, g_variant_new("(u)", 7));
  } else if (g_str_equal(method, "CloseNotification")) {
    closed++;
    g_dbus_method_invocation_return_value(call, NULL);
  } else {
    queries++;
    if (failing) {
      g_dbus_method_invocation_return_dbus_error(call, "test.Failed", "broken");
      return;
    }
    g_dbus_method_invocation_return_value(
        call, g_variant_new_parsed(
                  docked ? "@" DISPLAY_STATE_TYPE " "
                           "(1,[(('eDP-1','a','b','c'),[],{'is-builtin':<true>}),"
                           "(('DP-1','a','b','c'),[],{'is-builtin':<false>})],[],{})"
                         : "@" DISPLAY_STATE_TYPE " "
                           "(1,[(('eDP-1','a','b','c'),[],{'is-builtin':<true>})],[],{})"));
  }
}

static void monitors_changed(void) {
  g_dbus_connection_emit_signal(bus, NULL, "/org/gnome/Mutter/DisplayConfig",
                                "org.gnome.Mutter.DisplayConfig", "MonitorsChanged",
                                NULL, NULL);
}

static double scale(void) {
  g_autoptr(GKeyFile) file = g_key_file_new();
  if (!g_key_file_load_from_file(file, settings_file, G_KEY_FILE_NONE, NULL))
    return 0;
  return g_key_file_get_double(file, "org/gnome/desktop/interface",
                               "text-scaling-factor", NULL);
}

static void run_for(guint ms) {
  gint64 end = g_get_monotonic_time() + ms * 1000;
  while (g_get_monotonic_time() < end) {
    g_main_context_iteration(NULL, FALSE);
    g_usleep(5000);
  }
}

#define WAIT_FOR(condition)                                       \
  G_STMT_START {                                                  \
    gint64 end = g_get_monotonic_time() + WAIT_LIMIT_US;          \
    while (!(condition) && g_get_monotonic_time() < end)          \
      run_for(20);                                                \
    g_assert_true(condition);                                     \
  }                                                               \
  G_STMT_END

#define SCALE_IS(value) (fabs(scale() - (value)) < 0.001)

static void test_follows_monitor(void) {
  WAIT_FOR(SCALE_IS(1.05));

  docked = TRUE;
  monitors_changed();
  WAIT_FOR(SCALE_IS(1.0));

  docked = FALSE;
  monitors_changed();
  WAIT_FOR(SCALE_IS(1.05));
}

static void test_burst_is_one_check(void) {
  int before = queries;
  docked = TRUE;
  for (int i = 0; i < 50; i++)
    monitors_changed();
  WAIT_FOR(SCALE_IS(1.0));
  run_for(1500);
  g_assert_cmpint(queries, ==, before + 1);
}

static void test_manual_size_is_kept(void) {
  g_autoptr(GSettings) settings = g_settings_new("org.gnome.desktop.interface");
  g_settings_set_double(settings, "text-scaling-factor", 1.3);
  g_settings_sync();
  int before = queries;
  monitors_changed(); /* still docked, e.g. a resolution change */
  WAIT_FOR(queries > before);
  run_for(300);
  g_assert_true(SCALE_IS(1.3));
}

static void test_error_shows_then_clears(void) {
  failing = TRUE;
  docked = FALSE;
  int before = queries;
  monitors_changed();
  WAIT_FOR(queries >= before + 2);
  g_assert_cmpint(shown, ==, 1);
  g_assert_cmpint(closed, ==, 0);
  g_assert_cmpstr(shown_text, ==,
                  "Could not ask GNOME which displays are connected: broken");

  failing = FALSE; /* no further signal: the retry has to notice */
  WAIT_FOR(SCALE_IS(1.05) && closed == 1);
  g_assert_cmpint(shown, ==, 1);
}

int main(int argc, char **argv) {
  g_autofree char *config = g_dir_make_tmp("auto-font-fit-XXXXXX", NULL);
  g_setenv("XDG_CONFIG_HOME", config, TRUE);
  g_setenv("GSETTINGS_BACKEND", "keyfile", TRUE);
  g_test_init(&argc, &argv, NULL);
  settings_file = g_build_filename(config, "glib-2.0", "settings", "keyfile", NULL);

  GTestDBus *test_bus = g_test_dbus_new(G_TEST_DBUS_NONE);
  g_test_dbus_up(test_bus);
  g_autoptr(GError) error = NULL;
  bus = g_bus_get_sync(G_BUS_TYPE_SESSION, NULL, &error);
  g_assert_no_error(error);
  g_autoptr(GDBusNodeInfo) node = g_dbus_node_info_new_for_xml(XML, &error);
  g_assert_no_error(error);
  static const GDBusInterfaceVTable vtable = {.method_call = on_call};
  g_dbus_connection_register_object(bus, "/org/gnome/Mutter/DisplayConfig",
                                    node->interfaces[0], &vtable, NULL, NULL, &error);
  g_assert_no_error(error);
  g_dbus_connection_register_object(bus, "/org/freedesktop/Notifications",
                                    node->interfaces[1], &vtable, NULL, NULL, &error);
  g_assert_no_error(error);
  g_bus_own_name_on_connection(bus, "org.gnome.Mutter.DisplayConfig", 0, NULL, NULL, NULL, NULL);
  g_bus_own_name_on_connection(bus, "org.freedesktop.Notifications", 0, NULL, NULL, NULL, NULL);
  run_for(200);

  GPid pid;
  char *child[] = {"build/auto-font-fit", NULL};
  g_spawn_async(NULL, child, NULL, G_SPAWN_DO_NOT_REAP_CHILD, NULL, NULL, &pid, &error);
  g_assert_no_error(error);

  /* The cases run in this order and build on each other. */
  g_test_add_func("/service/follows-monitor", test_follows_monitor);
  g_test_add_func("/service/burst-is-one-check", test_burst_is_one_check);
  g_test_add_func("/service/manual-size-is-kept", test_manual_size_is_kept);
  g_test_add_func("/service/error-shows-then-clears", test_error_shows_then_clears);
  int result = g_test_run();

  kill(pid, SIGTERM);
  /* Neither g_test_dbus_down() nor an unref (which calls it): it insists that
   * nobody still holds the shared connection, and GLib's settings code does. */
  g_dbus_connection_set_exit_on_close(bus, FALSE);
  g_test_dbus_stop(test_bus);
  g_unlink(settings_file);
  g_autofree char *settings_dir = g_path_get_dirname(settings_file);
  g_autofree char *glib_dir = g_path_get_dirname(settings_dir);
  g_rmdir(settings_dir);
  g_rmdir(glib_dir);
  g_rmdir(config);
  return result;
}
