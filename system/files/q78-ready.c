/* q78-ready : (preloaded) an app started as a waiting service stays ready instead of ending after 10 s without a window,
 * and does the work of a first window beforehand: style sheets, fonts, graphics. Nothing is shown. GTK 4 only. */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <stdlib.h>
#include <string.h>
#define F(ret, name, ...) static ret (*name)(__VA_ARGS__)
F(void *, gtk_window_new, void); F(void, gtk_window_destroy, void *); F(void *, gtk_header_bar_new, void); F(void *, gtk_entry_new, void); F(void *, gtk_label_new, const char *);
F(void *, gtk_box_new, int, int); F(void, gtk_box_append, void *, void *); F(void, gtk_window_set_child, void *, void *); F(void, gtk_window_set_titlebar, void *, void *);
F(void *, gtk_button_new_from_icon_name, const char *); F(void, gtk_widget_realize, void *); F(void, gtk_widget_measure, void *, int, int, int *, int *, int *, int *);
F(unsigned, g_timeout_add, unsigned, int (*)(void *), void *); F(void, g_application_hold, void *);
static int warm(void *d)
{
	void *w, *b; int m, n;

#define L(f) if (!(f = dlsym(RTLD_DEFAULT, #f))) return 0
	L(gtk_window_new); L(gtk_window_destroy); L(gtk_header_bar_new); L(gtk_entry_new); L(gtk_label_new); L(gtk_box_new); L(gtk_box_append); L(gtk_window_set_child);
	L(gtk_window_set_titlebar); L(gtk_button_new_from_icon_name); L(gtk_widget_realize); L(gtk_widget_measure);
	w = gtk_window_new(); gtk_window_set_titlebar(w, gtk_header_bar_new()); b = gtk_box_new(1, 0); gtk_window_set_child(w, b);
	gtk_box_append(b, gtk_label_new("Ready آماده")); gtk_box_append(b, gtk_entry_new()); gtk_box_append(b, gtk_button_new_from_icon_name("open-menu-symbolic"));
	gtk_widget_realize(w); gtk_widget_measure(w, 0, -1, &m, &n, 0, 0); gtk_window_destroy(w);
	return 0;
}
int g_application_run(void *app, int argc, char **argv)
{
	int (*run)(void *, int, char **) = dlsym(RTLD_NEXT, "g_application_run"), i;

	for (i = 1; i < argc; i++)
		if (!strcmp(argv[i], "--gapplication-service") && (g_application_hold = dlsym(RTLD_DEFAULT, "g_application_hold")) && (g_timeout_add = dlsym(RTLD_DEFAULT, "g_timeout_add")))
			g_application_hold(app), getenv("Q78_READY_PLAIN") ? 0 : g_timeout_add(2500, warm, 0);
	return run(app, argc, argv);
}
