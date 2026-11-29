/*
 * Quiet - a small, quiet browser for Linux (GTK4 + WebKitGTK 6).
 * Fork of "Search" by Office Commun (MIT). See NOTICE.md and LICENSE.
 *
 * Version 0.1: tabs down the left, one address field, back/forward/reload.
 * Pages are created lazily, one WebKit view per tab.
 */
#include <gtk/gtk.h>
#include <webkit/webkit.h>
#include <string.h>
#include <unistd.h>

typedef struct {
  int id;
  GtkWidget *row;
  GtkWidget *label;
  WebKitWebView *web;
  char *stack_name;
} Tab;

typedef struct {
  GtkWidget *window;
  GtkWidget *entry;
  GtkWidget *list;
  GtkWidget *stack;
  GPtrArray *tabs;
  Tab *current;
  int next_id;
} App;

static const char *HOME_PAGE = "about:blank";
static const char *SEARCH_PREFIX = "https://duckduckgo.com/?q=";

static void select_tab(App *app, Tab *tab);

/* Turn what was typed into a URL, or a search if it isn't one. */
static char *address_to_uri(const char *text) {
  while (*text == ' ') text++;
  if (*text == '\0') return NULL;

  if (strstr(text, "://") || g_str_has_prefix(text, "about:")) {
    return g_strdup(text);
  }
  if (!strchr(text, ' ') && strchr(text, '.')) {
    return g_strconcat("https://", text, NULL);
  }
  char *escaped = g_uri_escape_string(text, NULL, TRUE);
  char *uri = g_strconcat(SEARCH_PREFIX, escaped, NULL);
  g_free(escaped);
  return uri;
}

static void on_title_changed(GObject *obj, GParamSpec *pspec, gpointer data) {
  (void)pspec;
  Tab *tab = data;
  const char *title = webkit_web_view_get_title(WEBKIT_WEB_VIEW(obj));
  gtk_label_set_text(GTK_LABEL(tab->label),
                     (title && *title) ? title : "New tab");
}

static void on_uri_changed(GObject *obj, GParamSpec *pspec, gpointer data) {
  (void)pspec;
  App *app = data;
  if (app->current && app->current->web == WEBKIT_WEB_VIEW(obj)) {
    const char *uri = webkit_web_view_get_uri(WEBKIT_WEB_VIEW(obj));
    gtk_editable_set_text(GTK_EDITABLE(app->entry), uri ? uri : "");
  }
}

static Tab *tab_new(App *app, const char *uri) {
  Tab *tab = g_new0(Tab, 1);
  tab->id = app->next_id++;
  tab->stack_name = g_strdup_printf("tab-%d", tab->id);

  tab->web = WEBKIT_WEB_VIEW(webkit_web_view_new());
  gtk_stack_add_named(GTK_STACK(app->stack), GTK_WIDGET(tab->web),
                      tab->stack_name);

  tab->label = gtk_label_new("New tab");
  gtk_label_set_xalign(GTK_LABEL(tab->label), 0.0);
  gtk_label_set_ellipsize(GTK_LABEL(tab->label), PANGO_ELLIPSIZE_END);
  gtk_widget_set_margin_start(tab->label, 8);
  gtk_widget_set_margin_end(tab->label, 8);
  gtk_widget_set_margin_top(tab->label, 6);
  gtk_widget_set_margin_bottom(tab->label, 6);

  tab->row = gtk_list_box_row_new();
  gtk_list_box_row_set_child(GTK_LIST_BOX_ROW(tab->row), tab->label);
  gtk_list_box_append(GTK_LIST_BOX(app->list), tab->row);

  g_signal_connect(tab->web, "notify::title", G_CALLBACK(on_title_changed), tab);
  g_signal_connect(tab->web, "notify::uri", G_CALLBACK(on_uri_changed), app);

  g_ptr_array_add(app->tabs, tab);
  select_tab(app, tab);

  webkit_web_view_load_uri(tab->web, uri ? uri : HOME_PAGE);
  return tab;
}

static void select_tab(App *app, Tab *tab) {
  app->current = tab;
  gtk_stack_set_visible_child_name(GTK_STACK(app->stack), tab->stack_name);
  gtk_list_box_select_row(GTK_LIST_BOX(app->list), GTK_LIST_BOX_ROW(tab->row));

  const char *uri = webkit_web_view_get_uri(tab->web);
  gtk_editable_set_text(GTK_EDITABLE(app->entry), uri ? uri : "");
}

static void tab_close(App *app, Tab *tab) {
  if (app->tabs->len <= 1) return; /* always keep one tab open */

  guint index;
  if (!g_ptr_array_find(app->tabs, tab, &index)) return;

  gtk_list_box_remove(GTK_LIST_BOX(app->list), tab->row);
  gtk_stack_remove(GTK_STACK(app->stack), GTK_WIDGET(tab->web));
  g_ptr_array_remove_index(app->tabs, index);

  Tab *next = g_ptr_array_index(app->tabs,
                                index < app->tabs->len ? index : index - 1);
  select_tab(app, next);

  g_free(tab->stack_name);
  g_free(tab);
}

static void on_row_selected(GtkListBox *box, GtkListBoxRow *row, gpointer data) {
  (void)box;
  App *app = data;
  if (!row) return;
  for (guint i = 0; i < app->tabs->len; i++) {
    Tab *tab = g_ptr_array_index(app->tabs, i);
    if (tab->row == GTK_WIDGET(row) && tab != app->current) {
      select_tab(app, tab);
      return;
    }
  }
}

static void on_entry_activate(GtkEntry *entry, gpointer data) {
  App *app = data;
  char *uri = address_to_uri(gtk_editable_get_text(GTK_EDITABLE(entry)));
  if (uri && app->current) {
    webkit_web_view_load_uri(app->current->web, uri);
  }
  g_free(uri);
}

static void on_back(GtkButton *b, gpointer data) {
  (void)b;
  App *app = data;
  if (app->current) webkit_web_view_go_back(app->current->web);
}

static void on_forward(GtkButton *b, gpointer data) {
  (void)b;
  App *app = data;
  if (app->current) webkit_web_view_go_forward(app->current->web);
}

static void on_reload(GtkButton *b, gpointer data) {
  (void)b;
  App *app = data;
  if (app->current) webkit_web_view_reload(app->current->web);
}

static void action_new_tab(GSimpleAction *a, GVariant *v, gpointer data) {
  (void)a; (void)v;
  App *app = data;
  tab_new(app, NULL);
  gtk_widget_grab_focus(app->entry);
}

static void action_close_tab(GSimpleAction *a, GVariant *v, gpointer data) {
  (void)a; (void)v;
  App *app = data;
  if (app->current) tab_close(app, app->current);
}

static void action_focus_address(GSimpleAction *a, GVariant *v, gpointer data) {
  (void)a; (void)v;
  App *app = data;
  gtk_widget_grab_focus(app->entry);
}

static void on_activate(GtkApplication *gapp, gpointer data) {
  (void)data;
  App *app = g_new0(App, 1);
  app->tabs = g_ptr_array_new();
  app->window = gtk_application_window_new(gapp);
  gtk_window_set_title(GTK_WINDOW(app->window), "Quiet");
  gtk_window_set_default_size(GTK_WINDOW(app->window), 1100, 720);

  GtkWidget *header = gtk_header_bar_new();
  GtkWidget *back = gtk_button_new_from_icon_name("go-previous-symbolic");
  GtkWidget *fwd = gtk_button_new_from_icon_name("go-next-symbolic");
  GtkWidget *reload = gtk_button_new_from_icon_name("view-refresh-symbolic");
  gtk_header_bar_pack_start(GTK_HEADER_BAR(header), back);
  gtk_header_bar_pack_start(GTK_HEADER_BAR(header), fwd);
  gtk_header_bar_pack_start(GTK_HEADER_BAR(header), reload);

  app->entry = gtk_entry_new();
  gtk_widget_set_hexpand(app->entry, TRUE);
  gtk_entry_set_placeholder_text(GTK_ENTRY(app->entry),
                                 "Type an address or search");
  gtk_header_bar_set_title_widget(GTK_HEADER_BAR(header), app->entry);
  gtk_window_set_titlebar(GTK_WINDOW(app->window), header);

  app->list = gtk_list_box_new();
  gtk_list_box_set_selection_mode(GTK_LIST_BOX(app->list),
                                  GTK_SELECTION_SINGLE);
  GtkWidget *scroll = gtk_scrolled_window_new();
  gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroll), app->list);
  gtk_widget_set_size_request(scroll, 200, -1);

  app->stack = gtk_stack_new();
  gtk_widget_set_hexpand(app->stack, TRUE);

  GtkWidget *paned = gtk_paned_new(GTK_ORIENTATION_HORIZONTAL);
  gtk_paned_set_start_child(GTK_PANED(paned), scroll);
  gtk_paned_set_end_child(GTK_PANED(paned), app->stack);
  gtk_paned_set_position(GTK_PANED(paned), 200);
  gtk_window_set_child(GTK_WINDOW(app->window), paned);

  g_signal_connect(app->list, "row-selected", G_CALLBACK(on_row_selected), app);
  g_signal_connect(app->entry, "activate", G_CALLBACK(on_entry_activate), app);
  g_signal_connect(back, "clicked", G_CALLBACK(on_back), app);
  g_signal_connect(fwd, "clicked", G_CALLBACK(on_forward), app);
  g_signal_connect(reload, "clicked", G_CALLBACK(on_reload), app);

  /* Keyboard: Ctrl+T new tab, Ctrl+W close tab, Ctrl+L address field. */
  GSimpleAction *new_tab = g_simple_action_new("new-tab", NULL);
  GSimpleAction *close_tab = g_simple_action_new("close-tab", NULL);
  GSimpleAction *focus = g_simple_action_new("focus-address", NULL);
  g_signal_connect(new_tab, "activate", G_CALLBACK(action_new_tab), app);
  g_signal_connect(close_tab, "activate", G_CALLBACK(action_close_tab), app);
  g_signal_connect(focus, "activate", G_CALLBACK(action_focus_address), app);
  g_action_map_add_action(G_ACTION_MAP(app->window), G_ACTION(new_tab));
  g_action_map_add_action(G_ACTION_MAP(app->window), G_ACTION(close_tab));
  g_action_map_add_action(G_ACTION_MAP(app->window), G_ACTION(focus));
  gtk_application_set_accels_for_action(gapp, "win.new-tab", (const char *[]){"<Control>t", NULL});
  gtk_application_set_accels_for_action(gapp, "win.close-tab", (const char *[]){"<Control>w", NULL});
  gtk_application_set_accels_for_action(gapp, "win.focus-address", (const char *[]){"<Control>l", NULL});

  tab_new(app, NULL);
  gtk_window_present(GTK_WINDOW(app->window));
}

int main(int argc, char **argv) {
  /* WebKit's sandbox needs /proc/sys, which proot/containers may hide. */
  if (!g_getenv("WEBKIT_DISABLE_SANDBOX_THIS_IS_DANGEROUS") &&
      access("/proc/sys/kernel/overflowuid", R_OK) != 0) {
    g_setenv("WEBKIT_DISABLE_SANDBOX_THIS_IS_DANGEROUS", "1", TRUE);
  }
  GtkApplication *app = gtk_application_new("org.szco.Quiet", G_APPLICATION_DEFAULT_FLAGS);
  g_signal_connect(app, "activate", G_CALLBACK(on_activate), NULL);
  int status = g_application_run(G_APPLICATION(app), argc, argv);
  g_object_unref(app);
  return status;
}
