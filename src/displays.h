#pragma once
#include <gio/gio.h>

/* The reply type of org.gnome.Mutter.DisplayConfig.GetCurrentState. */
#define DISPLAY_STATE_TYPE \
  "(ua((ssss)a(siiddada{sv})a{sv})a(iiduba(ssss)a{sv})a{sv})"

/* Sets *external to whether a display that is not built in is connected.
 * Returns FALSE with error set if the reply has an unexpected shape. */
gboolean displays_has_external(GVariant *state, gboolean *external, GError **error);
