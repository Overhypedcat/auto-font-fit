#include "displays.h"

/* Used only when GNOME does not say whether a display is built in. */
static gboolean is_laptop_panel(const char *connector) {
  return g_str_has_prefix(connector, "eDP") ||
         g_str_has_prefix(connector, "LVDS") ||
         g_str_has_prefix(connector, "DSI");
}

gboolean displays_has_external(GVariant *state, gboolean *external, GError **error) {
  if (!g_variant_is_of_type(state, G_VARIANT_TYPE(DISPLAY_STATE_TYPE))) {
    g_set_error(error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA,
                "GNOME described the displays in an unknown format (%s)",
                g_variant_get_type_string(state));
    return FALSE;
  }

  *external = FALSE;
  g_autoptr(GVariant) monitors = g_variant_get_child_value(state, 1);
  for (gsize i = 0; i < g_variant_n_children(monitors); i++) {
    g_autoptr(GVariant) monitor = g_variant_get_child_value(monitors, i);
    g_autoptr(GVariant) spec = g_variant_get_child_value(monitor, 0);
    g_autoptr(GVariant) properties = g_variant_get_child_value(monitor, 2);

    const char *connector;
    g_variant_get_child(spec, 0, "&s", &connector);
    gboolean builtin;
    if (!g_variant_lookup(properties, "is-builtin", "b", &builtin))
      builtin = is_laptop_panel(connector);
    if (!builtin)
      *external = TRUE;
  }
  return TRUE;
}
