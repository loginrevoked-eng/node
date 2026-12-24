#include "wizard.h"
#include "bot.h"
#include "log/log.h"
#include "utils.h"

#include <gtk/gtk.h>
#include <process.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>
#include <bcrypt.h>

typedef struct wizard_auth_task
{
    wizard_ctx_t *ctx;
    char *token;
    char *base_url;
    char code[16];
    HANDLE stop_event;
    HANDLE thread_handle;
    long long result_cid;
    bool ok;
    bool canceled;
}
wizard_auth_task_t;

struct wizard_ctx
{
    wizard_prefs_t *prefs;
    wizard_step_t step;
    bool completed;

    GtkWidget *window;
    GtkWidget *stack;

    GtkWidget *token_entry;
    GtkWidget *token_err;
    GtkWidget *base_url_entry;

    GtkWidget *cid_entry;
    GtkWidget *cid_err;
    GtkWidget *channel_entry;
    GtkWidget *cid_auto_btn;
    GtkWidget *cid_back_btn;
    GtkWidget *cid_next_btn;
    GtkWidget *cid_status_box;
    GtkWidget *cid_spinner;
    GtkWidget *cid_status_lbl;
    GtkWidget *cid_cancel_btn;

    wizard_auth_task_t *auth_task;

    GtkWidget *homedir_entry;
    GtkWidget *paths_err;

    GtkWidget *autorun_switch;
    GtkWidget *scope_dropdown;

    GtkWidget *review_label;
};

static void wizard_go(wizard_ctx_t *ctx, wizard_step_t next);

static void set_error(GtkWidget *label, const char *msg)
{
    if (!msg || msg[0] == '\0')
    {
        gtk_widget_set_visible(label, FALSE);
        return;
    }

    char *markup = strnewf("<span foreground='#f23f43' size='small'>%s</span>", msg);
    if (markup)
    {
        gtk_label_set_markup(GTK_LABEL(label), markup);
        free(markup);
    }
    gtk_widget_set_visible(label, TRUE);
}

static void replace_str(char **dst, const char *src)
{
    free(*dst);
    *dst = (src && src[0] != '\0') ? _strdup(src) : NULL;
}

static bool wizard_store_channel_id(wizard_ctx_t *ctx)
{
    const char *text = gtk_editable_get_text(GTK_EDITABLE(ctx->channel_entry));
    if (!text || text[0] == '\0')
    {
        replace_str(&ctx->prefs->channel_cid, NULL);
        return true;
    }

    char *endptr = NULL;
    long long value = strtoll(text, &endptr, 10);
    if (endptr == text || *endptr != '\0' || value == 0)
    {
        set_error(ctx->cid_err, "Announcement channel ID must be a valid non-zero integer.");
        return false;
    }

    replace_str(&ctx->prefs->channel_cid, text);
    return true;
}

static void set_cid_auth_ui_busy(wizard_ctx_t *ctx, bool busy, const char *code)
{
    gtk_widget_set_sensitive(ctx->cid_entry, !busy);
    gtk_widget_set_sensitive(ctx->cid_auto_btn, !busy);
    gtk_widget_set_sensitive(ctx->cid_back_btn, !busy);
    gtk_widget_set_sensitive(ctx->cid_next_btn, !busy);
    gtk_widget_set_visible(ctx->cid_status_box, busy);

    if (busy)
    {
        char *markup = strnewf("<span size='small'>Send code <span foreground='#5865f2' weight='bold'>%s</span> to your bot...</span>", code ? code : "");
        if (markup)
        {
            gtk_label_set_markup(GTK_LABEL(ctx->cid_status_lbl), markup);
            free(markup);
        }
        gtk_spinner_start(GTK_SPINNER(ctx->cid_spinner));
    }
    else
    {
        gtk_spinner_stop(GTK_SPINNER(ctx->cid_spinner));
    }
}

static void cancel_auth_task(wizard_ctx_t *ctx)
{
    wizard_auth_task_t *task = ctx->auth_task;
    if (!task)
    {
        return;
    }

    LOG_INFO("Stopping the authentication check because the wizard is closing.");
    task->canceled = true;
    if (task->stop_event)
    {
        SetEvent(task->stop_event);
    }
    if (task->thread_handle)
    {
        WaitForSingleObject(task->thread_handle, 5000);
        CloseHandle(task->thread_handle);
    }
    if (task->stop_event)
    {
        CloseHandle(task->stop_event);
    }

    free(task->token);
    free(task->base_url);
    free(task);
    ctx->auth_task = NULL;
}

static gboolean on_auth_thread_finished(gpointer user_data)
{
    wizard_auth_task_t *task = (wizard_auth_task_t *)user_data;
    wizard_ctx_t *ctx = task->ctx;

    if (task->thread_handle)
    {
        WaitForSingleObject(task->thread_handle, INFINITE);
        CloseHandle(task->thread_handle);
    }
    if (task->stop_event)
    {
        CloseHandle(task->stop_event);
    }

    bool canceled = task->canceled;
    bool ok = task->ok;
    long long cid = task->result_cid;
    if (ctx->auth_task == task)
    {
        ctx->auth_task = NULL;
    }

    free(task->token);
    free(task->base_url);
    free(task);

    set_cid_auth_ui_busy(ctx, FALSE, NULL);

    if (canceled)
    {
        LOG_DEBUG("The authentication check was canceled.");
        return G_SOURCE_REMOVE;
    }

    if (!ok || cid == 0)
    {
        LOG_WARN("The authentication check did not return an administrator account.");
        set_error(ctx->cid_err, "Authentication failed or timed out. Check API URL or token and retry.");
        return G_SOURCE_REMOVE;
    }

    if (!wizard_store_channel_id(ctx))
    {
        return G_SOURCE_REMOVE;
    }

    char cid_buf[32];
    snprintf(cid_buf, sizeof(cid_buf), "%lld", cid);

    set_error(ctx->cid_err, NULL);
    gtk_editable_set_text(GTK_EDITABLE(ctx->cid_entry), cid_buf);
    replace_str(&ctx->prefs->cid, cid_buf);
    LOG_INFO("Administrator authentication succeeded.");
    wizard_go(ctx, WIZARD_STEP_PATHS);

    return G_SOURCE_REMOVE;
}

static unsigned __stdcall wizard_auth_thread(void *arg)
{
    wizard_auth_task_t *task = (wizard_auth_task_t *)arg;
    LOG_DEBUG("The authentication check is running in the background.");

    tg_bot_t bot;
    memset(&bot, 0, sizeof(bot));

    if (tg_bot_init(&bot, task->token, task->base_url, task->stop_event))
    {
        long long uid = tg_bot_authenticate(&bot, task->code);
        if (uid != 0)
        {
            task->result_cid = uid;
            task->ok = true;
        }
        tg_bot_destroy(&bot);
    }

    LOG_DEBUG("The background authentication check has finished.");
    g_idle_add(on_auth_thread_finished, task);
    return 0;
}

static void start_cid_auto_auth(wizard_ctx_t *ctx)
{
    if (ctx->auth_task)
    {
        return;
    }

    if (!ctx->prefs->token || ctx->prefs->token[0] == '\0')
    {
        set_error(ctx->cid_err, "Missing bot token/API base URL from Step 1.");
        return;
    }

    LOG_INFO("Starting administrator authentication.");
    wizard_auth_task_t *task = calloc(1, sizeof(wizard_auth_task_t));
    if (!task)
    {
        set_error(ctx->cid_err, "Out of memory starting authentication.");
        return;
    }

    task->ctx = ctx;
    task->token = _strdup(ctx->prefs->token);
    task->base_url = ctx->prefs->base_url ? _strdup(ctx->prefs->base_url) : NULL;
    task->stop_event = CreateEventA(NULL, TRUE, FALSE, NULL);

    unsigned int rand_val = 0;
    if (BCryptGenRandom(NULL, (PUCHAR)&rand_val, sizeof(rand_val), BCRYPT_USE_SYSTEM_PREFERRED_RNG) != 0)
    {
        LOG_ERROR("Windows could not generate a secure authentication code.");
        if (task->stop_event)
        {
            CloseHandle(task->stop_event);
        }
        free(task->token);
        free(task->base_url);
        free(task);
        set_error(ctx->cid_err, "Could not securely generate an authentication code.");
        return;
    }
    snprintf(task->code, sizeof(task->code), "%06u", 100000 + (rand_val % 900000));

    if (!task->token || (ctx->prefs->base_url && !task->base_url) || !task->stop_event)
    {
        if (task->stop_event)
        {
            CloseHandle(task->stop_event);
        }
        free(task->token);
        free(task->base_url);
        free(task);
        set_error(ctx->cid_err, "Failed to initialize authentication task.");
        return;
    }

    set_error(ctx->cid_err, NULL);
    ctx->auth_task = task;
    set_cid_auth_ui_busy(ctx, TRUE, task->code);

    uintptr_t th = _beginthreadex(NULL, 0, wizard_auth_thread, task, 0, NULL);
    if (th == 0)
    {
        ctx->auth_task = NULL;
        set_cid_auth_ui_busy(ctx, FALSE, NULL);
        CloseHandle(task->stop_event);
        free(task->token);
        free(task->base_url);
        free(task);
        set_error(ctx->cid_err, "Failed to spawn authentication thread.");
        return;
    }

    task->thread_handle = (HANDLE)th;
    LOG_DEBUG("The authentication worker has started.");
}

static void update_review_summary(wizard_ctx_t *ctx)
{
    const char *cid_disp = (ctx->prefs->cid && ctx->prefs->cid[0] != '\0') ? ctx->prefs->cid : "(unset)";
    const char *channel_disp = (ctx->prefs->channel_cid && ctx->prefs->channel_cid[0] != '\0') ? ctx->prefs->channel_cid : "(not set)";
    const char *home_disp = ctx->prefs->homedir ? ctx->prefs->homedir : "(default)";
    const char *auto_disp = ctx->prefs->autorun ? "Enabled" : "Disabled";

    char *markup = strnewf(
        "<span alpha='80%%' size='small'>"
        "<b>Chat ID:</b> %s\n"
        "<b>Announcement channel:</b> %s\n"
        "<b>Home Dir:</b> %s\n"
        "<b>Autorun:</b> %s"
        "</span>",
        cid_disp,
        channel_disp,
        home_disp,
        auto_disp
    );

    if (markup)
    {
        gtk_label_set_markup(GTK_LABEL(ctx->review_label), markup);
        free(markup);
    }
}

static void wizard_go(wizard_ctx_t *ctx, wizard_step_t next)
{
    static const char *page_names[] = {
        "token",
        "cid",
        "paths",
        "autorun",
        "review"
    };

    GtkStackTransitionType trans = (next >= ctx->step)
        ? GTK_STACK_TRANSITION_TYPE_SLIDE_LEFT
        : GTK_STACK_TRANSITION_TYPE_SLIDE_RIGHT;

    ctx->step = next;
    LOG_DEBUG("Showing the next setup page.");

    if (next == WIZARD_STEP_REVIEW)
    {
        update_review_summary(ctx);
    }

    gtk_stack_set_visible_child_full(GTK_STACK(ctx->stack), page_names[next], trans);
}

static void on_token_next(GtkWidget *w, gpointer data)
{
    (void)w;
    wizard_ctx_t *ctx = (wizard_ctx_t *)data;
    const char *text = gtk_editable_get_text(GTK_EDITABLE(ctx->token_entry));

    if (!text || text[0] == '\0')
    {
        set_error(ctx->token_err, "Bot token is required.");
        return;
    }

    set_error(ctx->token_err, NULL);
    replace_str(&ctx->prefs->token, text);
    const char *base_url = gtk_editable_get_text(GTK_EDITABLE(ctx->base_url_entry));
    replace_str(&ctx->prefs->base_url, base_url);
    LOG_INFO("The bot token and API base URL were accepted.");
    wizard_go(ctx, WIZARD_STEP_CID);
}

static void on_cid_auto_clicked(GtkButton *btn, gpointer data)
{
    (void)btn;
    start_cid_auto_auth((wizard_ctx_t *)data);
}

static void on_cid_cancel_clicked(GtkButton *btn, gpointer data)
{
    (void)btn;
    wizard_ctx_t *ctx = (wizard_ctx_t *)data;
    if (ctx->auth_task)
    {
        ctx->auth_task->canceled = true;
        SetEvent(ctx->auth_task->stop_event);
    }
}

static void on_cid_next(GtkWidget *w, gpointer data)
{
    (void)w;
    wizard_ctx_t *ctx = (wizard_ctx_t *)data;
    const char *text = gtk_editable_get_text(GTK_EDITABLE(ctx->cid_entry));

    if (!wizard_store_channel_id(ctx))
    {
        return;
    }

    if (!text || text[0] == '\0')
    {
        start_cid_auto_auth(ctx);
        return;
    }

    char *endptr = NULL;
    long long val = strtoll(text, &endptr, 10);
    if (endptr == text || *endptr != '\0' || val == 0)
    {
        set_error(ctx->cid_err, "Chat ID must be a valid non-zero integer.");
        return;
    }

    set_error(ctx->cid_err, NULL);
    replace_str(&ctx->prefs->cid, text);
    LOG_INFO("The administrator chat ID was accepted.");
    wizard_go(ctx, WIZARD_STEP_PATHS);
}

static void on_paths_next(GtkWidget *w, gpointer data)
{
    (void)w;
    wizard_ctx_t *ctx = (wizard_ctx_t *)data;
    const char *home = gtk_editable_get_text(GTK_EDITABLE(ctx->homedir_entry));

    if (!home || home[0] == '\0')
    {
        set_error(ctx->paths_err, "Home directory is required.");
        return;
    }

    set_error(ctx->paths_err, NULL);
    replace_str(&ctx->prefs->homedir, home);
    LOG_INFO("The home directory was selected.");
    wizard_go(ctx, WIZARD_STEP_AUTORUN);
}

static void on_autorun_next(GtkWidget *w, gpointer data)
{
    (void)w;
    wizard_ctx_t *ctx = (wizard_ctx_t *)data;
    ctx->prefs->autorun = gtk_switch_get_active(GTK_SWITCH(ctx->autorun_switch));
    ctx->prefs->autorun_scope = (autorun_scope_t)gtk_drop_down_get_selected(GTK_DROP_DOWN(ctx->scope_dropdown));
    LOG_INFO("Startup preferences were selected.");
    wizard_go(ctx, WIZARD_STEP_REVIEW);
}

static void on_apply_clicked(GtkButton *btn, gpointer data)
{
    (void)btn;
    wizard_ctx_t *ctx = (wizard_ctx_t *)data;
    ctx->completed = true;
    LOG_INFO("The setup preferences were accepted.");
    gtk_window_close(GTK_WINDOW(ctx->window));
}

static void on_close_clicked(GtkButton *btn, gpointer data)
{
    (void)btn;
    wizard_ctx_t *ctx = (wizard_ctx_t *)data;
    cancel_auth_task(ctx);
    gtk_window_close(GTK_WINDOW(ctx->window));
}

static void on_back_token(GtkButton *b, gpointer d)   { (void)b; wizard_go((wizard_ctx_t *)d, WIZARD_STEP_TOKEN); }
static void on_back_cid(GtkButton *b, gpointer d)     { (void)b; wizard_go((wizard_ctx_t *)d, WIZARD_STEP_CID); }
static void on_back_paths(GtkButton *b, gpointer d)   { (void)b; wizard_go((wizard_ctx_t *)d, WIZARD_STEP_PATHS); }
static void on_back_autorun(GtkButton *b, gpointer d) { (void)b; wizard_go((wizard_ctx_t *)d, WIZARD_STEP_AUTORUN); }

static GtkWidget *make_nav_row(wizard_ctx_t *ctx, GCallback on_back, GCallback on_next, const char *next_label, GtkWidget **out_back, GtkWidget **out_next)
{
    GtkWidget *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_widget_set_margin_top(row, 6);

    GtkWidget *back = NULL;
    if (on_back)
    {
        back = gtk_button_new_with_label("Back");
        g_signal_connect(back, "clicked", on_back, ctx);
        gtk_box_append(GTK_BOX(row), back);
    }

    GtkWidget *next = gtk_button_new_with_label(next_label);
    gtk_widget_set_hexpand(next, TRUE);
    g_signal_connect(next, "clicked", on_next, ctx);
    gtk_box_append(GTK_BOX(row), next);

    if (out_back)
    {
        *out_back = back;
    }
    if (out_next)
    {
        *out_next = next;
    }

    return row;
}

static GtkWidget *build_page_header(const char *tag_text, const char *title_text)
{
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);

    GtkWidget *tag = gtk_label_new(NULL);
    gchar *escaped_tag = g_markup_escape_text(tag_text ? tag_text : "", -1);
    char *tag_markup = strnewf("<span foreground='#5865f2' weight='bold' size='x-small'>%s</span>", escaped_tag);
    if (tag_markup)
    {
        gtk_label_set_markup(GTK_LABEL(tag), tag_markup);
        free(tag_markup);
    }
    g_free(escaped_tag);
    gtk_widget_set_halign(tag, GTK_ALIGN_START);

    GtkWidget *title = gtk_label_new(NULL);
    gchar *escaped_title = g_markup_escape_text(title_text ? title_text : "", -1);
    char *title_markup = strnewf("<span size='large' weight='bold'>%s</span>", escaped_title);
    if (title_markup)
    {
        gtk_label_set_markup(GTK_LABEL(title), title_markup);
        free(title_markup);
    }
    g_free(escaped_title);
    gtk_widget_set_halign(title, GTK_ALIGN_START);

    gtk_box_append(GTK_BOX(box), tag);
    gtk_box_append(GTK_BOX(box), title);
    return box;
}

static void build_pages(wizard_ctx_t *ctx)
{
    /* 1. Bot token and API base URL */
    GtkWidget *p_token = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_box_append(GTK_BOX(p_token), build_page_header("STEP 1 OF 4", "Bot Token and API Base URL"));
    gtk_box_append(GTK_BOX(p_token), gtk_label_new("Bot token"));
    ctx->token_entry = gtk_password_entry_new();
    gtk_password_entry_set_show_peek_icon(GTK_PASSWORD_ENTRY(ctx->token_entry), TRUE);
    if (ctx->prefs->token)
    {
        gtk_editable_set_text(GTK_EDITABLE(ctx->token_entry), ctx->prefs->token);
    }
    gtk_box_append(GTK_BOX(p_token), gtk_label_new("API base URL (optional)"));
    ctx->base_url_entry = gtk_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(ctx->base_url_entry), "https://api.telegram.org or custom API server");
    if (ctx->prefs->base_url)
    {
        gtk_editable_set_text(GTK_EDITABLE(ctx->base_url_entry), ctx->prefs->base_url);
    }
    g_signal_connect(ctx->token_entry, "activate", G_CALLBACK(on_token_next), ctx);
    ctx->token_err = gtk_label_new(NULL);
    gtk_widget_set_halign(ctx->token_err, GTK_ALIGN_START);
    gtk_widget_set_visible(ctx->token_err, FALSE);
    gtk_box_append(GTK_BOX(p_token), ctx->token_entry);
    gtk_box_append(GTK_BOX(p_token), ctx->base_url_entry);
    gtk_box_append(GTK_BOX(p_token), ctx->token_err);
    gtk_box_append(GTK_BOX(p_token), make_nav_row(ctx, NULL, G_CALLBACK(on_token_next), "Continue", NULL, NULL));
    gtk_stack_add_named(GTK_STACK(ctx->stack), p_token, "token");

    /* 2. Admin CID */
    GtkWidget *p_cid = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_box_append(GTK_BOX(p_cid), build_page_header("STEP 2 OF 4", "Admin Chat ID"));

    GtkWidget *cid_input_row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    ctx->cid_entry = gtk_entry_new();
    gtk_widget_set_hexpand(ctx->cid_entry, TRUE);
    gtk_entry_set_placeholder_text(GTK_ENTRY(ctx->cid_entry), "Enter ID or leave blank to auto-detect");
    if (ctx->prefs->cid)
    {
        gtk_editable_set_text(GTK_EDITABLE(ctx->cid_entry), ctx->prefs->cid);
    }
    g_signal_connect(ctx->cid_entry, "activate", G_CALLBACK(on_cid_next), ctx);

    ctx->cid_auto_btn = gtk_button_new_with_label("Auto-Detect");
    g_signal_connect(ctx->cid_auto_btn, "clicked", G_CALLBACK(on_cid_auto_clicked), ctx);

    gtk_box_append(GTK_BOX(cid_input_row), ctx->cid_entry);
    gtk_box_append(GTK_BOX(cid_input_row), ctx->cid_auto_btn);

    ctx->cid_status_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    ctx->cid_spinner = gtk_spinner_new();
    ctx->cid_status_lbl = gtk_label_new(NULL);
    gtk_widget_set_hexpand(ctx->cid_status_lbl, TRUE);
    gtk_widget_set_halign(ctx->cid_status_lbl, GTK_ALIGN_START);
    ctx->cid_cancel_btn = gtk_button_new_with_label("Cancel");
    gtk_button_set_has_frame(GTK_BUTTON(ctx->cid_cancel_btn), FALSE);
    g_signal_connect(ctx->cid_cancel_btn, "clicked", G_CALLBACK(on_cid_cancel_clicked), ctx);
    gtk_box_append(GTK_BOX(ctx->cid_status_box), ctx->cid_spinner);
    gtk_box_append(GTK_BOX(ctx->cid_status_box), ctx->cid_status_lbl);
    gtk_box_append(GTK_BOX(ctx->cid_status_box), ctx->cid_cancel_btn);
    gtk_widget_set_visible(ctx->cid_status_box, FALSE);

    ctx->cid_err = gtk_label_new(NULL);
    gtk_widget_set_halign(ctx->cid_err, GTK_ALIGN_START);
    gtk_widget_set_visible(ctx->cid_err, FALSE);

    gtk_box_append(GTK_BOX(p_cid), cid_input_row);
    gtk_box_append(GTK_BOX(p_cid), gtk_label_new("Announcement channel chat ID (optional)"));
    ctx->channel_entry = gtk_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(ctx->channel_entry), "For example: -1001234567890");
    if (ctx->prefs->channel_cid)
    {
        gtk_editable_set_text(GTK_EDITABLE(ctx->channel_entry), ctx->prefs->channel_cid);
    }
    gtk_box_append(GTK_BOX(p_cid), ctx->channel_entry);
    gtk_box_append(GTK_BOX(p_cid), ctx->cid_status_box);
    gtk_box_append(GTK_BOX(p_cid), ctx->cid_err);
    gtk_box_append(GTK_BOX(p_cid), make_nav_row(ctx, G_CALLBACK(on_back_token), G_CALLBACK(on_cid_next), "Continue", &ctx->cid_back_btn, &ctx->cid_next_btn));
    gtk_stack_add_named(GTK_STACK(ctx->stack), p_cid, "cid");

    /* 3. Home Directory */
    GtkWidget *p_paths = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_box_append(GTK_BOX(p_paths), build_page_header("STEP 3 OF 4", "Home Directory"));
    ctx->homedir_entry = gtk_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(ctx->homedir_entry), "Home directory path");
    if (ctx->prefs->homedir)
    {
        gtk_editable_set_text(GTK_EDITABLE(ctx->homedir_entry), ctx->prefs->homedir);
    }
    g_signal_connect(ctx->homedir_entry, "activate", G_CALLBACK(on_paths_next), ctx);
    ctx->paths_err = gtk_label_new(NULL);
    gtk_widget_set_halign(ctx->paths_err, GTK_ALIGN_START);
    gtk_widget_set_visible(ctx->paths_err, FALSE);
    gtk_box_append(GTK_BOX(p_paths), ctx->homedir_entry);
    gtk_box_append(GTK_BOX(p_paths), ctx->paths_err);
    gtk_box_append(GTK_BOX(p_paths), make_nav_row(ctx, G_CALLBACK(on_back_cid), G_CALLBACK(on_paths_next), "Continue", NULL, NULL));
    gtk_stack_add_named(GTK_STACK(ctx->stack), p_paths, "paths");

    /* 4. Autorun */
    GtkWidget *p_auto = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_box_append(GTK_BOX(p_auto), build_page_header("STEP 4 OF 4", "Startup & Autorun"));

    GtkWidget *switch_row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    GtkWidget *switch_lbl = gtk_label_new("Start automatically on login");
    gtk_widget_set_hexpand(switch_lbl, TRUE);
    gtk_widget_set_halign(switch_lbl, GTK_ALIGN_START);
    ctx->autorun_switch = gtk_switch_new();
    gtk_switch_set_active(GTK_SWITCH(ctx->autorun_switch), ctx->prefs->autorun);
    gtk_box_append(GTK_BOX(switch_row), switch_lbl);
    gtk_box_append(GTK_BOX(switch_row), ctx->autorun_switch);

    const char *scopes[] = { "Current User", "All Users (System)", NULL };
    ctx->scope_dropdown = gtk_drop_down_new_from_strings(scopes);
    gtk_drop_down_set_selected(GTK_DROP_DOWN(ctx->scope_dropdown), (guint)ctx->prefs->autorun_scope);

    gtk_box_append(GTK_BOX(p_auto), switch_row);
    gtk_box_append(GTK_BOX(p_auto), ctx->scope_dropdown);
    gtk_box_append(GTK_BOX(p_auto), make_nav_row(ctx, G_CALLBACK(on_back_paths), G_CALLBACK(on_autorun_next), "Review", NULL, NULL));
    gtk_stack_add_named(GTK_STACK(ctx->stack), p_auto, "autorun");

    /* 5. Review */
    GtkWidget *p_review = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_box_append(GTK_BOX(p_review), build_page_header("READY TO APPLY", "Review Configuration"));
    ctx->review_label = gtk_label_new(NULL);
    gtk_widget_set_halign(ctx->review_label, GTK_ALIGN_START);
    gtk_box_append(GTK_BOX(p_review), ctx->review_label);
    gtk_box_append(GTK_BOX(p_review), make_nav_row(ctx, G_CALLBACK(on_back_autorun), G_CALLBACK(on_apply_clicked), "Apply & Finish", NULL, NULL));
    gtk_stack_add_named(GTK_STACK(ctx->stack), p_review, "review");
}

static void on_activate(GtkApplication *gtk_app, gpointer user_data)
{
    wizard_ctx_t *ctx = (wizard_ctx_t *)user_data;

    ctx->window = gtk_application_window_new(gtk_app);
    gtk_window_set_title(GTK_WINDOW(ctx->window), "AGENT SETUP");
    gtk_window_set_decorated(GTK_WINDOW(ctx->window), FALSE);
    gtk_window_set_resizable(GTK_WINDOW(ctx->window), FALSE);
    gtk_window_set_default_size(GTK_WINDOW(ctx->window), 380, 240);

    GtkWidget *handle = gtk_window_handle_new();
    gtk_window_set_child(GTK_WINDOW(ctx->window), handle);

    GtkWidget *card = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    gtk_widget_set_margin_top(card, 16);
    gtk_widget_set_margin_bottom(card, 16);
    gtk_widget_set_margin_start(card, 18);
    gtk_widget_set_margin_end(card, 18);
    gtk_window_handle_set_child(GTK_WINDOW_HANDLE(handle), card);

    GtkWidget *top_bar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    GtkWidget *brand = gtk_label_new(NULL);
    gtk_label_set_markup(GTK_LABEL(brand), "<span alpha='60%%' size='x-small' weight='bold'>AGENT SETUP WIZARD</span>");
    gtk_widget_set_hexpand(brand, TRUE);
    gtk_widget_set_halign(brand, GTK_ALIGN_START);

    GtkWidget *top_close = gtk_button_new_with_label("✕");
    gtk_button_set_has_frame(GTK_BUTTON(top_close), FALSE);
    g_signal_connect(top_close, "clicked", G_CALLBACK(on_close_clicked), ctx);

    gtk_box_append(GTK_BOX(top_bar), brand);
    gtk_box_append(GTK_BOX(top_bar), top_close);
    gtk_box_append(GTK_BOX(card), top_bar);

    ctx->stack = gtk_stack_new();
    gtk_stack_set_transition_duration(GTK_STACK(ctx->stack), 220);
    gtk_widget_set_vexpand(ctx->stack, TRUE);
    gtk_widget_set_valign(ctx->stack, GTK_ALIGN_CENTER);
    gtk_box_append(GTK_BOX(card), ctx->stack);

    build_pages(ctx);
    gtk_stack_set_visible_child_name(GTK_STACK(ctx->stack), "token");
    gtk_window_present(GTK_WINDOW(ctx->window));
}

bool wizard_run(wizard_prefs_t *prefs)
{
    if (!prefs)
    {
        return false;
    }

    LOG_INFO("Opening the setup wizard.");
    wizard_ctx_t ctx;
    memset(&ctx, 0, sizeof(ctx));
    ctx.prefs = prefs;

    GtkApplication *app = gtk_application_new("org.local.agentsetup", G_APPLICATION_DEFAULT_FLAGS);
    g_signal_connect(app, "activate", G_CALLBACK(on_activate), &ctx);

    g_application_run(G_APPLICATION(app), 0, NULL);
    cancel_auth_task(&ctx);
    g_object_unref(app);

    LOG_INFO(ctx.completed ? "The setup wizard finished successfully." : "The setup wizard closed without applying changes.");
    return ctx.completed;
}
