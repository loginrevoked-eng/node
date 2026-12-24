#include "wizard.h"
#include "wizardintro.hpp"

#include <QApplication>
#include <QCheckBox>
#include <QDialog>
#include <QDir>
#include <QEvent>
#include <QFileDialog>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMouseEvent>
#include <QPainter>
#include <QPen>
#include <QPushButton>
#include <QRadioButton>
#include <QStackedWidget>
#include <QStyle>
#include <QVBoxLayout>

#include <cstdlib>
#include <cstring>

static void replace_heap_str(char **target, const QString &val)
{
    std::free(*target);
    *target = nullptr;
    QByteArray utf8 = val.trimmed().toUtf8();
    if (!utf8.isEmpty())
    {
        size_t len = static_cast<size_t>(utf8.size()) + 1;
        *target = static_cast<char *>(std::malloc(len));
        if (*target)
        {
            std::memcpy(*target, utf8.constData(), len);
        }
    }
}

class CloseXButton : public QPushButton
{
public:
    explicit CloseXButton(QWidget *parent = nullptr)
        : QPushButton(parent), hovered(false), pressed(false)
    {
        setFixedSize(36, 32);
        setCursor(Qt::PointingHandCursor);
        setFocusPolicy(Qt::NoFocus);
        setToolTip("Close");
    }

protected:
    void enterEvent(QEnterEvent *e) override
    {
        hovered = true;
        update();
        QPushButton::enterEvent(e);
    }

    void leaveEvent(QEvent *e) override
    {
        hovered = false;
        pressed = false;
        update();
        QPushButton::leaveEvent(e);
    }

    void mousePressEvent(QMouseEvent *e) override
    {
        if (e->button() == Qt::LeftButton)
        {
            pressed = true;
            update();
        }
        QPushButton::mousePressEvent(e);
    }

    void mouseReleaseEvent(QMouseEvent *e) override
    {
        pressed = false;
        update();
        QPushButton::mouseReleaseEvent(e);
    }

    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);

        if (pressed)
        {
            p.fillRect(rect(), QColor(220, 38, 38, 220));
        }
        else if (hovered)
        {
            p.fillRect(rect(), QColor(239, 68, 68, 190));
        }

        QColor stroke = (hovered || pressed) ? QColor(255, 255, 255) : QColor(148, 158, 176);
        QPen pen(stroke, 1.5, Qt::SolidLine, Qt::SquareCap);
        p.setPen(pen);

        int cx = width() / 2;
        int cy = height() / 2;
        int r = 5;
        p.drawLine(cx - r, cy - r, cx + r, cy + r);
        p.drawLine(cx + r, cy - r, cx - r, cy + r);
    }

private:
    bool hovered;
    bool pressed;
};

class FramelessWizardDialog : public QDialog
{
public:
    explicit FramelessWizardDialog(QWidget *parent = nullptr)
        : QDialog(parent), dragging(false)
    {
        setWindowFlags(Qt::Dialog | Qt::FramelessWindowHint);
    }

protected:
    void mousePressEvent(QMouseEvent *e) override
    {
        if (e->button() == Qt::LeftButton && e->position().y() <= 48)
        {
            dragging = true;
            drag_offset = e->globalPosition().toPoint() - frameGeometry().topLeft();
            e->accept();
            return;
        }
        QDialog::mousePressEvent(e);
    }

    void mouseMoveEvent(QMouseEvent *e) override
    {
        if (dragging && (e->buttons() & Qt::LeftButton))
        {
            move(e->globalPosition().toPoint() - drag_offset);
            e->accept();
            return;
        }
        QDialog::mouseMoveEvent(e);
    }

    void mouseReleaseEvent(QMouseEvent *e) override
    {
        dragging = false;
        QDialog::mouseReleaseEvent(e);
    }

private:
    bool dragging;
    QPoint drag_offset;
};

static const char *kSharpWizardQss = R"(
QDialog#WizardRoot {
    background-color: #0d0f13;
    border: 1px solid #242936;
    color: #e6eaf2;
    font-family: "Segoe UI", "Inter", sans-serif;
    font-size: 13px;
}
QFrame#Sidebar {
    background-color: #12151b;
    border-right: 1px solid #202530;
}
QLabel#BrandTitle {
    color: #f3f6fc;
    font-size: 14px;
    font-weight: 600;
    letter-spacing: 0.3px;
}
QLabel#BrandSub {
    color: #697282;
    font-size: 11px;
}
QLabel.StepPill {
    padding: 9px 12px;
    border-radius: 0px;
    border-left: 2px solid transparent;
    color: #7c8698;
    font-size: 13px;
    font-weight: 500;
}
QLabel.StepPill[state="active"] {
    background-color: #1a202c;
    border-left: 2px solid #3b82f6;
    color: #ffffff;
    font-weight: 600;
}
QLabel.StepPill[state="done"] {
    color: #5cc98b;
}
QLabel#PageTitle {
    color: #f5f7fa;
    font-size: 17px;
    font-weight: 600;
}
QLabel#PageSub {
    color: #7e8899;
    font-size: 12px;
}
QLabel.FieldLabel {
    color: #939db0;
    font-size: 11px;
    font-weight: 600;
    letter-spacing: 0.4px;
}
QLineEdit {
    background-color: #151820;
    border: 1px solid #262c3a;
    border-radius: 0px;
    padding: 8px 10px;
    color: #f0f4fc;
    selection-background-color: #2563eb;
}
QLineEdit:focus {
    border: 1px solid #3b82f6;
    background-color: #181c25;
}
QCheckBox, QRadioButton {
    color: #d4dbe8;
    spacing: 8px;
}
QCheckBox::indicator {
    width: 15px;
    height: 15px;
    border-radius: 0px;
    border: 1px solid #323a4c;
    background-color: #151820;
}
QCheckBox::indicator:checked {
    background-color: #2563eb;
    border-color: #3b82f6;
}
QFrame#ReviewCard {
    background-color: #13161d;
    border: 1px solid #222734;
    border-radius: 0px;
}
QLabel.ReviewKey {
    color: #7c8596;
    font-size: 12px;
}
QLabel.ReviewVal {
    color: #eef2fa;
    font-size: 13px;
    font-weight: 500;
}
QLabel#ErrorBanner {
    background-color: rgba(239, 68, 68, 0.14);
    border: 1px solid rgba(239, 68, 68, 0.45);
    border-radius: 0px;
    color: #fca5a5;
    padding: 7px 10px;
    font-size: 12px;
}
QFrame#FooterBar {
    background-color: #0d0f13;
    border-top: 1px solid #1c212c;
}
QPushButton {
    background-color: #181c25;
    border: 1px solid #2a3140;
    border-radius: 0px;
    padding: 7px 16px;
    color: #dbe2ef;
    font-weight: 500;
}
QPushButton:hover {
    background-color: #202633;
    border-color: #3a4459;
}
QPushButton:disabled {
    color: #4a5161;
    border-color: #1a1f29;
    background-color: #11141a;
}
QPushButton#PrimaryBtn {
    background-color: #2563eb;
    border: 1px solid #3b82f6;
    color: #ffffff;
    font-weight: 600;
}
QPushButton#PrimaryBtn:hover {
    background-color: #1d4ed8;
}
QPushButton#GhostBtn {
    background-color: transparent;
    border: 1px solid transparent;
    color: #7a8394;
}
QPushButton#GhostBtn:hover {
    color: #d0d7e5;
    background-color: #161a22;
}
)";

extern "C" bool wizard_run(wizard_prefs_t *prefs)
{
    if (!prefs)
    {
        return false;
    }

    int argc = 1;
    char arg0[] = "agent";
    char *argv[] = { arg0, nullptr };
    QApplication app(argc, argv);

    FramelessWizardDialog dlg;
    dlg.setObjectName("WizardRoot");
    dlg.setWindowTitle("Agent Setup");
    dlg.setStyleSheet(kSharpWizardQss);
    dlg.resize(690, 445);

    auto *root_lay = new QVBoxLayout(&dlg);
    root_lay->setContentsMargins(1, 1, 1, 1);
    root_lay->setSpacing(0);

    auto *root_stack = new QStackedWidget(&dlg);
    root_lay->addWidget(root_stack);

    // --- Screen 0: Cinematic Intro ---
    auto *intro = new WizardIntroWidget(root_stack);
    root_stack->addWidget(intro);

    // --- Screen 1: Main Wizard Surface ---
    auto *wizard_page = new QWidget(root_stack);
    auto *outer = new QHBoxLayout(wizard_page);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(0);

    // --- Left Rail ---
    auto *sidebar = new QFrame(wizard_page);
    sidebar->setObjectName("Sidebar");
    sidebar->setFixedWidth(190);
    auto *side_lay = new QVBoxLayout(sidebar);
    side_lay->setContentsMargins(0, 20, 0, 20);
    side_lay->setSpacing(2);

    auto *brand_box = new QWidget(sidebar);
    auto *brand_lay = new QVBoxLayout(brand_box);
    brand_lay->setContentsMargins(16, 0, 16, 16);
    brand_lay->setSpacing(2);

    auto *brand = new QLabel("AGENT SETUP", brand_box);
    brand->setObjectName("BrandTitle");
    auto *brand_sub = new QLabel("Initial Configuration", brand_box);
    brand_sub->setObjectName("BrandSub");
    brand_lay->addWidget(brand);
    brand_lay->addWidget(brand_sub);
    side_lay->addWidget(brand_box);

    const char *step_names[5] = {
        "1.  Bot Credentials",
        "2.  Chat & Access",
        "3.  Storage Path",
        "4.  Startup",
        "5.  Review"
    };
    QLabel *pills[5];
    for (int i = 0; i < 5; i++)
    {
        pills[i] = new QLabel(step_names[i], sidebar);
        pills[i]->setProperty("class", "StepPill");
        side_lay->addWidget(pills[i]);
    }
    side_lay->addStretch();
    outer->addWidget(sidebar);

    // --- Right Surface ---
    auto *right_panel = new QWidget(wizard_page);
    auto *right_lay = new QVBoxLayout(right_panel);
    right_lay->setContentsMargins(0, 0, 0, 0);
    right_lay->setSpacing(0);

    // Top-right self-drawn X bar
    auto *top_bar = new QHBoxLayout();
    top_bar->setContentsMargins(26, 0, 0, 0);
    top_bar->addStretch();
    auto *btn_close_x = new CloseXButton(right_panel);
    top_bar->addWidget(btn_close_x);
    right_lay->addLayout(top_bar);

    auto *body = new QWidget(right_panel);
    auto *body_lay = new QVBoxLayout(body);
    body_lay->setContentsMargins(26, 0, 26, 16);
    body_lay->setSpacing(14);

    auto *page_title = new QLabel(body);
    page_title->setObjectName("PageTitle");
    auto *page_sub = new QLabel(body);
    page_sub->setObjectName("PageSub");
    page_sub->setWordWrap(true);

    auto *hdr = new QVBoxLayout();
    hdr->setSpacing(3);
    hdr->addWidget(page_title);
    hdr->addWidget(page_sub);
    body_lay->addLayout(hdr);

    auto *stack = new QStackedWidget(body);
    body_lay->addWidget(stack, 1);

    auto *err_banner = new QLabel(body);
    err_banner->setObjectName("ErrorBanner");
    err_banner->setVisible(false);
    body_lay->addWidget(err_banner);

    right_lay->addWidget(body, 1);

    auto make_field_label = [](const QString &text, QWidget *parent) {
        auto *lbl = new QLabel(text, parent);
        lbl->setProperty("class", "FieldLabel");
        return lbl;
    };

    // --- Page 0: WIZARD_STEP_TOKEN ---
    auto *p_token = new QWidget();
    auto *l_token = new QVBoxLayout(p_token);
    l_token->setContentsMargins(0, 6, 0, 0);
    l_token->setSpacing(7);

    auto *edit_token = new QLineEdit(p_token);
    edit_token->setPlaceholderText("123456789:ABCdefGHIjklMNOpqrsTUVwxyz");
    if (prefs->token) edit_token->setText(QString::fromUtf8(prefs->token));

    auto *edit_url = new QLineEdit(p_token);
    edit_url->setPlaceholderText("https://telegram.org");
    edit_url->setText(prefs->base_url && prefs->base_url[0]
                          ? QString::fromUtf8(prefs->base_url)
                          : QStringLiteral("https://telegram.org"));

    l_token->addWidget(make_field_label("BOT TOKEN", p_token));
    l_token->addWidget(edit_token);
    l_token->addSpacing(8);
    l_token->addWidget(make_field_label("API BASE URL", p_token));
    l_token->addWidget(edit_url);
    l_token->addStretch();
    stack->addWidget(p_token);

    // --- Page 1: WIZARD_STEP_CID ---
    auto *p_cid = new QWidget();
    auto *l_cid = new QVBoxLayout(p_cid);
    l_cid->setContentsMargins(0, 6, 0, 0);
    l_cid->setSpacing(7);

    auto *edit_cid = new QLineEdit(p_cid);
    edit_cid->setPlaceholderText("e.g. 987654321");
    if (prefs->cid) edit_cid->setText(QString::fromUtf8(prefs->cid));

    auto *edit_channel = new QLineEdit(p_cid);
    edit_channel->setPlaceholderText("e.g. -1001234567890 (optional)");
    if (prefs->channel_cid) edit_channel->setText(QString::fromUtf8(prefs->channel_cid));

    l_cid->addWidget(make_field_label("ADMIN USER / CHAT ID", p_cid));
    l_cid->addWidget(edit_cid);
    l_cid->addSpacing(8);
    l_cid->addWidget(make_field_label("ANNOUNCEMENT CHANNEL ID (OPTIONAL)", p_cid));
    l_cid->addWidget(edit_channel);
    l_cid->addStretch();
    stack->addWidget(p_cid);

    // --- Page 2: WIZARD_STEP_PATHS ---
    auto *p_paths = new QWidget();
    auto *l_paths = new QVBoxLayout(p_paths);
    l_paths->setContentsMargins(0, 6, 0, 0);
    l_paths->setSpacing(7);

    auto *edit_homedir = new QLineEdit(p_paths);
    edit_homedir->setPlaceholderText("C:\\ProgramData\\NodeAgent");
    if (prefs->homedir) edit_homedir->setText(QString::fromUtf8(prefs->homedir));

    auto *btn_browse = new QPushButton("Browse...", p_paths);
    QObject::connect(btn_browse, &QPushButton::clicked, [&]() {
        QString dir = QFileDialog::getExistingDirectory(&dlg, "Select Agent Home Directory", edit_homedir->text());
        if (!dir.isEmpty())
        {
            edit_homedir->setText(QDir::toNativeSeparators(dir));
        }
    });

    auto *path_row = new QHBoxLayout();
    path_row->setSpacing(6);
    path_row->addWidget(edit_homedir, 1);
    path_row->addWidget(btn_browse);

    l_paths->addWidget(make_field_label("AGENT HOME DIRECTORY", p_paths));
    l_paths->addLayout(path_row);
    l_paths->addStretch();
    stack->addWidget(p_paths);

    // --- Page 3: WIZARD_STEP_AUTORUN ---
    auto *p_auto = new QWidget();
    auto *l_auto = new QVBoxLayout(p_auto);
    l_auto->setContentsMargins(0, 6, 0, 0);
    l_auto->setSpacing(10);

    auto *chk_autorun = new QCheckBox("Launch agent automatically at Windows startup", p_auto);
    chk_autorun->setChecked(prefs->autorun);

    auto *rad_user = new QRadioButton("Current User (HKCU — no administrator elevation required)", p_auto);
    auto *rad_machine = new QRadioButton("All Users / Machine (HKLM — requires administrator privileges)", p_auto);
    rad_user->setChecked(prefs->autorun_scope != AUTORUN_MACHINE);
    rad_machine->setChecked(prefs->autorun_scope == AUTORUN_MACHINE);
    rad_user->setEnabled(prefs->autorun);
    rad_machine->setEnabled(prefs->autorun);

    QObject::connect(chk_autorun, &QCheckBox::toggled, [&](bool checked) {
        rad_user->setEnabled(checked);
        rad_machine->setEnabled(checked);
    });

    l_auto->addWidget(chk_autorun);
    l_auto->addSpacing(6);
    l_auto->addWidget(make_field_label("STARTUP SCOPE", p_auto));
    l_auto->addWidget(rad_user);
    l_auto->addWidget(rad_machine);
    l_auto->addStretch();
    stack->addWidget(p_auto);

    // --- Page 4: WIZARD_STEP_REVIEW ---
    auto *p_rev = new QWidget();
    auto *l_rev = new QVBoxLayout(p_rev);
    l_rev->setContentsMargins(0, 4, 0, 0);

    auto *card = new QFrame(p_rev);
    card->setObjectName("ReviewCard");
    auto *card_lay = new QVBoxLayout(card);
    card_lay->setContentsMargins(16, 14, 16, 14);
    card_lay->setSpacing(9);

    QLabel *rev_vals[6];
    const char *rev_keys[6] = {
        "API Endpoint", "Bot Token", "Admin Chat ID", "Channel ID", "Home Directory", "Startup"
    };
    for (int i = 0; i < 6; i++)
    {
        auto *r = new QHBoxLayout();
        auto *k = new QLabel(rev_keys[i], card);
        k->setProperty("class", "ReviewKey");
        k->setFixedWidth(120);
        rev_vals[i] = new QLabel(card);
        rev_vals[i]->setProperty("class", "ReviewVal");
        rev_vals[i]->setWordWrap(true);
        r->addWidget(k);
        r->addWidget(rev_vals[i], 1);
        card_lay->addLayout(r);
    }
    l_rev->addWidget(card);
    l_rev->addStretch();
    stack->addWidget(p_rev);

    // --- Footer ---
    auto *footer = new QFrame(right_panel);
    footer->setObjectName("FooterBar");
    auto *foot_lay = new QHBoxLayout(footer);
    foot_lay->setContentsMargins(26, 12, 26, 14);
    foot_lay->setSpacing(8);

    auto *btn_cancel = new QPushButton("Cancel", footer);
    btn_cancel->setObjectName("GhostBtn");
    auto *btn_back = new QPushButton("Back", footer);
    auto *btn_next = new QPushButton("Continue", footer);
    btn_next->setObjectName("PrimaryBtn");
    btn_next->setDefault(true);

    foot_lay->addWidget(btn_cancel);
    foot_lay->addStretch();
    foot_lay->addWidget(btn_back);
    foot_lay->addWidget(btn_next);
    right_lay->addWidget(footer);

    outer->addWidget(right_panel, 1);
    root_stack->addWidget(wizard_page);

    const char *titles[5] = {
        "Telegram Bot Credentials",
        "Authorization & Channels",
        "Storage Directory",
        "Startup & Persistence",
        "Review & Install"
    };
    const char *subtitles[5] = {
        "Connect your agent to the Telegram Bot API.",
        "Restrict control to your admin ID and configure optional broadcasts.",
        "Choose where local state, configs, and runtime files live.",
        "Configure automatic launch behavior on Windows.",
        "Confirm your configuration before applying."
    };

    auto sync_step = [&](int idx) {
        err_banner->setVisible(false);
        stack->setCurrentIndex(idx);
        page_title->setText(titles[idx]);
        page_sub->setText(subtitles[idx]);

        for (int i = 0; i < 5; i++)
        {
            const char *st = (i == idx) ? "active" : (i < idx ? "done" : "idle");
            pills[i]->setProperty("state", st);
            pills[i]->style()->unpolish(pills[i]);
            pills[i]->style()->polish(pills[i]);
        }

        btn_back->setEnabled(idx > WIZARD_STEP_TOKEN);
        btn_next->setText(idx == WIZARD_STEP_REVIEW ? "Finish & Install" : "Continue");

        if (idx == WIZARD_STEP_REVIEW)
        {
            QString tok = edit_token->text().trimmed();
            QString masked_tok = tok.length() > 12
                                     ? tok.left(6) + "••••••••" + tok.right(4)
                                     : tok;
            rev_vals[0]->setText(edit_url->text().trimmed());
            rev_vals[1]->setText(masked_tok);
            rev_vals[2]->setText(edit_cid->text().trimmed());
            rev_vals[3]->setText(edit_channel->text().trimmed().isEmpty() ? "Disabled" : edit_channel->text().trimmed());
            rev_vals[4]->setText(edit_homedir->text().trimmed());
            rev_vals[5]->setText(!chk_autorun->isChecked()
                                     ? "Disabled"
                                     : (rad_machine->isChecked() ? "All Users (HKLM)" : "Current User (HKCU)"));
        }
    };

    auto validate_current = [&](int idx) -> bool {
        auto fail = [&](const QString &msg, QWidget *focus_w) {
            err_banner->setText(msg);
            err_banner->setVisible(true);
            if (focus_w) focus_w->setFocus();
            return false;
        };

        if (idx == WIZARD_STEP_TOKEN)
        {
            if (edit_token->text().trimmed().isEmpty())
                return fail("Bot token is required.", edit_token);
            if (edit_url->text().trimmed().isEmpty())
                return fail("API base URL is required.", edit_url);
        }
        else if (idx == WIZARD_STEP_CID)
        {
            if (edit_cid->text().trimmed().isEmpty())
                return fail("Admin User / Chat ID is required.", edit_cid);
        }
        else if (idx == WIZARD_STEP_PATHS)
        {
            if (edit_homedir->text().trimmed().isEmpty())
                return fail("Agent home directory cannot be empty.", edit_homedir);
        }
        return true;
    };

    QObject::connect(btn_close_x, &QPushButton::clicked, &dlg, &QDialog::reject);
    QObject::connect(btn_cancel, &QPushButton::clicked, &dlg, &QDialog::reject);
    QObject::connect(btn_back, &QPushButton::clicked, [&]() {
        int cur = stack->currentIndex();
        if (cur > WIZARD_STEP_TOKEN)
        {
            sync_step(cur - 1);
        }
    });
    QObject::connect(btn_next, &QPushButton::clicked, [&]() {
        int cur = stack->currentIndex();
        if (!validate_current(cur))
        {
            return;
        }
        if (cur < WIZARD_STEP_REVIEW)
        {
            sync_step(cur + 1);
        }
        else
        {
            dlg.accept();
        }
    });

    sync_step(WIZARD_STEP_TOKEN);

    intro->setOnFinished([&]() {
        root_stack->setCurrentWidget(wizard_page);
        edit_token->setFocus();
    });
    root_stack->setCurrentWidget(intro);
    intro->start();

    if (dlg.exec() != QDialog::Accepted)
    {
        return false;
    }

    replace_heap_str(&prefs->token, edit_token->text());
    replace_heap_str(&prefs->base_url, edit_url->text());
    replace_heap_str(&prefs->cid, edit_cid->text());
    replace_heap_str(&prefs->channel_cid, edit_channel->text());
    replace_heap_str(&prefs->homedir, edit_homedir->text());
    prefs->autorun = chk_autorun->isChecked();
    prefs->autorun_scope = rad_machine->isChecked() ? AUTORUN_MACHINE : AUTORUN_USER;

    return true;
}
