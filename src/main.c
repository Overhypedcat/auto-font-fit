/* Sets GNOME's text scaling factor according to whether an external monitor
 * is connected. Runs for as long as the graphical session does. */
#include <math.h>

#include "displays.h"

/* The laptop's own screen is smaller, so it gets the larger text. */
#define SCALE_LAPTOP_ONLY 1.05
#define SCALE_WITH_EXTERNAL 1.0

/* Plugging in a monitor makes GNOME emit several changes in quick succession. */
#define SETTLE_MS 1000
/* How long GNOME's display service may be absent before that is an error. */
#define ABSENT_GRACE_MS 10000
#define RETRY_MIN_MS 2000
#define RETRY_MAX_MS 60000
#define CALL_TIMEOUT_MS 5000

#define DISPLAY_NAME "org.gnome.Mutter.DisplayConfig"
#define DISPLAY_PATH "/org/gnome/Mutter/DisplayConfig"
#define NOTIFY_NAME "org.freedesktop.Notifications"
#define NOTIFY_PATH "/org/freedesktop/Notifications"
#define SETTINGS_SCHEMA "org.gnome.desktop.interface"
#define SETTINGS_KEY "text-scaling-factor"

typedef enum { DOCK_UNKNOWN, DOCK_LAPTOP_ONLY, DOCK_WITH_EXTERNAL } DockState;

typedef struct {
  GDBusConnection *bus;
  DockState applied;
  guint timer;
  gboolean settling; /* the pending timer is a settle delay, not a retry */
  guint retry_ms;
  guint32 notification;
  char *notified_error;
} App;

static gboolean on_timer(gpointer data);

static void schedule(App *app, guint delay_ms, gboolean settling) {
  if (app->timer)
    g_source_remove(app->timer);
  app->timer = g_timeout_add(delay_ms, on_timer, app);
  app->settling = settling;
}

/* A pending settle delay is not extended, so repeated changes cannot hold it open. */
static void schedule_settle(App *app) {
  if (!app->timer || !app->settling)
    schedule(app, SETTLE_MS, TRUE);
}

static void show_error(App *app, const char *message) {
  g_warning("%s", message);
  if (app->notification && g_strcmp0(app->notified_error, message) == 0)
    return;

  GVariantBuilder hints;
  g_variant_builder_init(&hints, G_VARIANT_TYPE("a{sv}"));
  g_variant_builder_add(&hints, "{sv}", "urgency", g_variant_new_byte(2));
  g_autofree char *body = g_markup_escape_text(message, -1);
  g_autoptr(GError) error = NULL;
  g_autoptr(GVariant) reply = g_dbus_connection_call_sync(
      app->bus, NOTIFY_NAME, NOTIFY_PATH, NOTIFY_NAME, "Notify",
      g_variant_new("(susssasa{sv}i)", "Auto Font Fit", app->notification,
                    "video-display", "Text size was not adjusted", body, NULL,
                    &hints, 0),
      G_VARIANT_TYPE("(u)"), G_DBUS_CALL_FLAGS_NONE, CALL_TIMEOUT_MS, NULL, &error);
  if (!reply) {
    g_warning("Could not show the error on the desktop: %s", error->message);
    return;
  }
  g_variant_get(reply, "(u)", &app->notification);
  g_set_str(&app->notified_error, message);
}

static void clear_error(App *app) {
  app->retry_ms = RETRY_MIN_MS;
  if (!app->notification)
    return;
  g_autoptr(GError) error = NULL;
  g_autoptr(GVariant) reply = g_dbus_connection_call_sync(
      app->bus, NOTIFY_NAME, NOTIFY_PATH, NOTIFY_NAME, "CloseNotification",
      g_variant_new("(u)", app->notification), NULL, G_DBUS_CALL_FLAGS_NONE,
      CALL_TIMEOUT_MS, NULL, &error);
  /* Closing one the user has already dismissed is reported as an error. */
  if (!reply)
    g_info("Error notification was already gone: %s", error->message);
  app->notification = 0;
}

static gboolean read_dock_state(App *app, DockState *dock, GError **error) {
  g_autoptr(GVariant) state = g_dbus_connection_call_sync(
      app->bus, DISPLAY_NAME, DISPLAY_PATH, DISPLAY_NAME, "GetCurrentState", NULL,
      NULL, G_DBUS_CALL_FLAGS_NO_AUTO_START, CALL_TIMEOUT_MS, NULL, error);
  if (!state) {
    g_dbus_error_strip_remote_error(*error);
    g_prefix_error(error, "Could not ask GNOME which displays are connected: ");
    return FALSE;
  }
  gboolean external;
  if (!displays_has_external(state, &external, error))
    return FALSE;
  *dock = external ? DOCK_WITH_EXTERNAL : DOCK_LAPTOP_ONLY;
  return TRUE;
}

static gboolean set_scale(double scale, GError **error) {
  /* GSettings aborts the process on a missing schema or key, so look first. */
  g_autoptr(GSettingsSchema) schema = g_settings_schema_source_lookup(
      g_settings_schema_source_get_default(), SETTINGS_SCHEMA, TRUE);
  if (!schema || !g_settings_schema_has_key(schema, SETTINGS_KEY)) {
    g_set_error(error, G_IO_ERROR, G_IO_ERROR_NOT_FOUND,
                "GNOME's text size setting (%s %s) does not exist on this system",
                SETTINGS_SCHEMA, SETTINGS_KEY);
    return FALSE;
  }
  g_autoptr(GSettings) settings = g_settings_new(SETTINGS_SCHEMA);
  if (!g_settings_set_double(settings, SETTINGS_KEY, scale)) {
    g_set_error(error, G_IO_ERROR, G_IO_ERROR_PERMISSION_DENIED,
                "GNOME's text size setting is locked and cannot be changed");
    return FALSE;
  }
  /* The write is asynchronous: only reading it back shows that it was kept. */
  g_settings_sync();
  double stored = g_settings_get_double(settings, SETTINGS_KEY);
  if (fabs(stored - scale) > 0.001) {
    g_set_error(error, G_IO_ERROR, G_IO_ERROR_FAILED,
                "GNOME did not keep the new text size: wanted %.2f, still %.2f",
                scale, stored);
    return FALSE;
  }
  return TRUE;
}

/* The scale is written only when a monitor comes or goes, so a size the user
 * picks by hand in between is left alone. */
static gboolean update(App *app, GError **error) {
  DockState dock;
  if (!read_dock_state(app, &dock, error))
    return FALSE;
  if (dock == app->applied)
    return TRUE;
  double scale = dock == DOCK_WITH_EXTERNAL ? SCALE_WITH_EXTERNAL : SCALE_LAPTOP_ONLY;
  if (!set_scale(scale, error))
    return FALSE;
  app->applied = dock;
  g_message("%s: text scale set to %.2f",
            dock == DOCK_WITH_EXTERNAL ? "External monitor connected"
                                       : "No external monitor",
            scale);
  return TRUE;
}

static gboolean on_timer(gpointer data) {
  App *app = data;
  app->timer = 0;
  g_autoptr(GError) error = NULL;
  if (update(app, &error)) {
    clear_error(app);
  } else {
    show_error(app, error->message);
    schedule(app, app->retry_ms, FALSE);
    app->retry_ms = MIN(app->retry_ms * 2, RETRY_MAX_MS);
  }
  return G_SOURCE_REMOVE;
}

static void on_monitors_changed(GDBusConnection *bus, const char *sender,
                                const char *path, const char *interface,
                                const char *signal, GVariant *parameters,
                                gpointer data) {
  schedule_settle(data);
}

static void on_displays_appeared(GDBusConnection *bus, const char *name,
                                 const char *owner, gpointer data) {
  schedule_settle(data);
}

static void on_displays_vanished(GDBusConnection *bus, const char *name, gpointer data) {
  schedule(data, ABSENT_GRACE_MS, FALSE);
}

int main(void) {
  g_autoptr(GError) error = NULL;
  App app = {.applied = DOCK_UNKNOWN, .retry_ms = RETRY_MIN_MS};
  app.bus = g_bus_get_sync(G_BUS_TYPE_SESSION, NULL, &error);
  if (!app.bus) {
    g_printerr("auto-font-fit: no session bus: %s\n", error->message);
    return 1;
  }

  g_dbus_connection_signal_subscribe(app.bus, DISPLAY_NAME, DISPLAY_NAME,
                                     "MonitorsChanged", DISPLAY_PATH, NULL,
                                     G_DBUS_SIGNAL_FLAGS_NONE, on_monitors_changed,
                                     &app, NULL);
  g_bus_watch_name_on_connection(app.bus, DISPLAY_NAME, G_BUS_NAME_WATCHER_FLAGS_NONE,
                                 on_displays_appeared, on_displays_vanished, &app, NULL);

  g_autoptr(GMainLoop) loop = g_main_loop_new(NULL, FALSE);
  g_main_loop_run(loop);
  return 0;
}
