#include "wizardintro.hpp"

#include <QConicalGradient>
#include <QFont>
#include <QFontMetrics>
#include <QKeyEvent>
#include <QLinearGradient>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPen>
#include <QRadialGradient>
#include <QtMath>
#include <algorithm>
#include <cmath>

#ifndef WIZARD_INTRO_DURATION_MS
#define WIZARD_INTRO_DURATION_MS 3500
#endif

namespace {

inline float clamp01(float v)
{
    return std::max(0.0f, std::min(1.0f, v));
}

inline float smoothstep(float edge0, float edge1, float x)
{
    float t = clamp01((x - edge0) / (edge1 - edge0));
    return t * t * (3.0f - 2.0f * t);
}

inline float easeOutCubic(float t)
{
    t = clamp01(t);
    float f = 1.0f - t;
    return 1.0f - f * f * f;
}

inline float easeOutQuint(float t)
{
    t = clamp01(t);
    float f = 1.0f - t;
    return 1.0f - f * f * f * f * f;
}

inline float easeInOutCubic(float t)
{
    t = clamp01(t);
    return t < 0.5f ? 4.0f * t * t * t : 1.0f - std::pow(-2.0f * t + 2.0f, 3.0f) / 2.0f;
}

} // namespace

WizardIntroWidget::WizardIntroWidget(QWidget *parent)
    : QWidget(parent)
{
    setFocusPolicy(Qt::StrongFocus);
    setAttribute(Qt::WA_OpaquePaintEvent);
    setCursor(Qt::PointingHandCursor);

    timer_.setTimerType(Qt::PreciseTimer);
    timer_.setInterval(16);
    connect(&timer_, &QTimer::timeout, this, [this]() {
        if (elapsed_.elapsed() >= WIZARD_INTRO_DURATION_MS)
        {
            finish();
            return;
        }
        update();
    });
}

void WizardIntroWidget::setOnFinished(std::function<void()> cb)
{
    on_finished_ = std::move(cb);
}

void WizardIntroWidget::start()
{
    finished_ = false;
    elapsed_.start();
    setFocus();
    timer_.start();
    update();
}

void WizardIntroWidget::finish()
{
    if (finished_)
    {
        return;
    }
    finished_ = true;
    timer_.stop();
    unsetCursor();
    if (on_finished_)
    {
        on_finished_();
    }
}

void WizardIntroWidget::mousePressEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton)
    {
        finish();
        event->accept();
        return;
    }
    QWidget::mousePressEvent(event);
}

void WizardIntroWidget::keyPressEvent(QKeyEvent *event)
{
    if (event->key() == Qt::Key_Space || event->key() == Qt::Key_Return ||
        event->key() == Qt::Key_Enter || event->key() == Qt::Key_Escape)
    {
        finish();
        event->accept();
        return;
    }
    QWidget::keyPressEvent(event);
}

void WizardIntroWidget::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::TextAntialiasing, true);

    const float w = static_cast<float>(width());
    const float h = static_cast<float>(height());
    const float cx = w * 0.5f;
    const float cy = h * 0.5f;

    const float dur = static_cast<float>(WIZARD_INTRO_DURATION_MS);
    const float t = clamp01(static_cast<float>(elapsed_.elapsed()) / (dur > 0.0f ? dur : 3500.0f));

    // Master envelope
    const float fade_in = smoothstep(0.00f, 0.12f, t);
    const float fade_out = 1.0f - smoothstep(0.88f, 1.00f, t);
    const float master_alpha = fade_in * fade_out;

    // Enterprise Palette (#0d0f13 Obsidian / #3b82f6 Royal Cobalt / #f8fafc Pure White)
    const QColor bg_deep(13, 15, 19);          // #0d0f13
    const QColor bg_card(20, 24, 32);          // #141820
    const QColor cobalt_primary(59, 130, 246); // #3b82f6
    const QColor cobalt_soft(96, 165, 250);    // #60a5fa
    const QColor silver_ice(226, 232, 240);    // #e2e8f0
    const QColor pure_white(248, 250, 252);    // #f8fafc
    const QColor slate_text(148, 163, 184);    // #94a3b8
    const QColor hairline_col(30, 41, 59);     // #1e293b

    p.fillRect(rect(), bg_deep);

    // 1. Soft Studio Spotlight
    const float glow_expand = easeOutCubic(smoothstep(0.0f, 0.6f, t));
    QRadialGradient spotlight(cx, cy - 30.0f, std::max(w, h) * (0.42f + 0.12f * glow_expand));
    QColor spot_center = cobalt_primary;
    spot_center.setAlphaF(0.13f * master_alpha);
    spotlight.setColorAt(0.0, spot_center);
    spotlight.setColorAt(0.55, QColor(15, 19, 26, static_cast<int>(180 * master_alpha)));
    spotlight.setColorAt(1.0, bg_deep);
    p.fillRect(rect(), spotlight);

    // 2. Subtle Architectural Dot Matrix (fades smoothly toward edges)
    const float dot_reveal = smoothstep(0.05f, 0.35f, t);
    if (dot_reveal > 0.01f)
    {
        const int spacing = 32;
        const float max_dist = std::min(w, h) * 0.48f;
        p.setPen(Qt::NoPen);
        for (int x = static_cast<int>(cx) % spacing; x < width(); x += spacing)
        {
            for (int y = static_cast<int>(cy) % spacing; y < height(); y += spacing)
            {
                const float dist = std::hypot(static_cast<float>(x) - cx, static_cast<float>(y) - cy);
                const float falloff = clamp01(1.0f - dist / max_dist);
                if (falloff > 0.01f)
                {
                    QColor dot_col = slate_text;
                    dot_col.setAlphaF(0.14f * falloff * dot_reveal * master_alpha);
                    p.setBrush(dot_col);
                    p.drawEllipse(QPointF(x, y), 1.0f, 1.0f);
                }
            }
        }
    }

    // 3. Minimalist Outer Border Hairline
    const float inset = 18.0f;
    QColor frame_border = hairline_col;
    frame_border.setAlphaF(0.85f * master_alpha);
    p.setPen(QPen(frame_border, 1.0f));
    p.setBrush(Qt::NoBrush);
    p.drawRect(QRectF(inset, inset, w - inset * 2.0f, h - inset * 2.0f));

    // 4. Centerpiece: Architectural "N" Nodecontrol Emblem & Orbital Ring
    const float mark_y = cy - 42.0f;
    const float mark_build = easeOutQuint(smoothstep(0.06f, 0.46f, t));
    const float ring_r = 56.0f;

    p.save();
    p.translate(cx, mark_y);

    // Outer thin orbit ring
    QColor orbit_base = hairline_col;
    orbit_base.setAlphaF(0.95f * mark_build * master_alpha);
    p.setPen(QPen(orbit_base, 1.2f));
    p.drawEllipse(QPointF(0.0f, 0.0f), ring_r, ring_r);

    // Sweeping cobalt progress arc
    const float arc_span = easeInOutCubic(smoothstep(0.08f, 0.85f, t)) * 360.0f;
    QConicalGradient arc_grad(QPointF(0.0f, 0.0f), 90.0f - t * 120.0f);
    QColor c_start = cobalt_primary;
    QColor c_end = cobalt_soft;
    c_start.setAlphaF(0.15f * master_alpha);
    c_end.setAlphaF(0.95f * master_alpha);
    arc_grad.setColorAt(0.0, c_end);
    arc_grad.setColorAt(0.7, c_start);
    arc_grad.setColorAt(1.0, c_end);

    p.setPen(QPen(QBrush(arc_grad), 1.8f, Qt::SolidLine, Qt::RoundCap));
    const QRectF arc_rect(-ring_r, -ring_r, ring_r * 2.0f, ring_r * 2.0f);
    p.drawArc(arc_rect, 90 * 16, static_cast<int>(-arc_span * 16.0f));

    // Orbiting telemetry node dot
    if (arc_span > 2.0f)
    {
        const float rad = (90.0f - arc_span) * static_cast<float>(M_PI) / 180.0f;
        const QPointF node_pos(std::cos(rad) * ring_r, -std::sin(rad) * ring_r);
        QColor halo = cobalt_soft;
        halo.setAlphaF(0.35f * master_alpha);
        p.setPen(Qt::NoPen);
        p.setBrush(halo);
        p.drawEllipse(node_pos, 4.8f, 4.8f);

        QColor core_dot = pure_white;
        core_dot.setAlphaF(master_alpha);
        p.setBrush(core_dot);
        p.drawEllipse(node_pos, 2.0f, 2.0f);
    }

    // Inner glass emblem badge
    const float inner_r = 43.0f * (0.85f + 0.15f * mark_build);
    QLinearGradient badge_grad(0.0f, -inner_r, 0.0f, inner_r);
    badge_grad.setColorAt(0.0, QColor(26, 32, 44, static_cast<int>(230 * mark_build * master_alpha)));
    badge_grad.setColorAt(1.0, QColor(15, 18, 25, static_cast<int>(240 * mark_build * master_alpha)));
    p.setBrush(badge_grad);
    QColor badge_stroke = cobalt_primary;
    badge_stroke.setAlphaF(0.35f * mark_build * master_alpha);
    p.setPen(QPen(badge_stroke, 1.0f));
    p.drawEllipse(QPointF(0.0f, 0.0f), inner_r, inner_r);

    // Architectural Geometric "N" Monogram
    if (mark_build > 0.05f)
    {
        const float s = 17.5f * mark_build;
        QPainterPath n_path;
        // Left vertical stem
        n_path.moveTo(-s * 0.85f, s * 0.82f);
        n_path.lineTo(-s * 0.85f, -s * 0.82f);
        n_path.lineTo(-s * 0.44f, -s * 0.82f);
        // Diagonal bridge
        n_path.lineTo(s * 0.48f, s * 0.28f);
        // Right vertical stem
        n_path.lineTo(s * 0.48f, -s * 0.82f);
        n_path.lineTo(s * 0.85f, -s * 0.82f);
        n_path.lineTo(s * 0.85f, s * 0.82f);
        n_path.lineTo(s * 0.44f, s * 0.82f);
        n_path.lineTo(-s * 0.48f, -s * 0.28f);
        n_path.lineTo(-s * 0.48f, s * 0.82f);
        n_path.closeSubpath();

        QLinearGradient n_fill(-s, -s, s, s);
        QColor top_silver = pure_white;
        QColor bot_cobalt = cobalt_soft;
        top_silver.setAlphaF(mark_build * master_alpha);
        bot_cobalt.setAlphaF(mark_build * master_alpha);
        n_fill.setColorAt(0.0, top_silver);
        n_fill.setColorAt(1.0, bot_cobalt);

        p.setPen(Qt::NoPen);
        p.setBrush(n_fill);
        p.drawPath(n_path);

        // Specular light sheen passing across the monogram
        const float sheen_t = smoothstep(0.42f, 0.74f, t);
        if (sheen_t > 0.01f && sheen_t < 0.99f)
        {
            p.save();
            p.setClipPath(n_path);
            const float sheen_x = -s * 2.2f + sheen_t * (s * 4.4f);
            QLinearGradient sheen_grad(sheen_x - 12.0f, -s, sheen_x + 12.0f, s);
            sheen_grad.setColorAt(0.0, QColor(255, 255, 255, 0));
            sheen_grad.setColorAt(0.5, QColor(255, 255, 255, static_cast<int>(165 * master_alpha)));
            sheen_grad.setColorAt(1.0, QColor(255, 255, 255, 0));
            p.fillRect(QRectF(-s * 1.5f, -s * 1.5f, s * 3.0f, s * 3.0f), sheen_grad);
            p.restore();
        }
    }
    p.restore();

    // 5. Executive Brand Wordmark ("NODECONTROL") & Divider Rule
    const float brand_in = easeOutQuint(smoothstep(0.22f, 0.54f, t));
    if (brand_in > 0.01f)
    {
        const float slide_offset = (1.0f - brand_in) * 12.0f;
        const float title_y = mark_y + ring_r + 38.0f + slide_offset;

        QFont wordmark_font("Segoe UI", 21, QFont::DemiBold);
        wordmark_font.setLetterSpacing(QFont::AbsoluteSpacing, 7.5);
        p.setFont(wordmark_font);

        const QString brand_name = QStringLiteral("NODECONTROL");
        const QFontMetrics wfm(wordmark_font);
        const float text_w = static_cast<float>(wfm.horizontalAdvance(brand_name)) - 7.5f;

        QColor brand_col = pure_white;
        brand_col.setAlphaF(brand_in * master_alpha);
        p.setPen(brand_col);
        p.drawText(QPointF(cx - text_w * 0.5f, title_y), brand_name);

        // Expanding precision divider rule
        const float line_in = easeOutCubic(smoothstep(0.32f, 0.62f, t));
        const float half_line_w = 115.0f * line_in;
        const float line_y = title_y + 13.0f;

        QLinearGradient rule_grad(cx - half_line_w, line_y, cx + half_line_w, line_y);
        rule_grad.setColorAt(0.0, QColor(59, 130, 246, 0));
        rule_grad.setColorAt(0.5, QColor(59, 130, 246, static_cast<int>(210 * master_alpha)));
        rule_grad.setColorAt(1.0, QColor(59, 130, 246, 0));
        p.setPen(QPen(QBrush(rule_grad), 1.2f));
        p.drawLine(QPointF(cx - half_line_w, line_y), QPointF(cx + half_line_w, line_y));

        // Product Suite Subtitle
        const float sub_in = easeOutCubic(smoothstep(0.38f, 0.68f, t));
        if (sub_in > 0.01f)
        {
            QFont sub_font("Segoe UI", 9, QFont::Medium);
            sub_font.setLetterSpacing(QFont::AbsoluteSpacing, 3.2);
            p.setFont(sub_font);

            const QString subtitle = QStringLiteral("AGENT PROVISIONING  ·  SETUP WIZARD");
            const QFontMetrics sfm(sub_font);
            const float sub_w = static_cast<float>(sfm.horizontalAdvance(subtitle)) - 3.2f;

            QColor sub_col = slate_text;
            sub_col.setAlphaF(0.92f * sub_in * master_alpha);
            p.setPen(sub_col);
            p.drawText(QPointF(cx - sub_w * 0.5f, line_y + 21.0f), subtitle);
        }
    }

    // 6. Clean Minimalist Footer Status & 2px Hairline Progress Bar
    const float footer_in = smoothstep(0.15f, 0.40f, t);
    if (footer_in > 0.01f)
    {
        const float bar_w = std::min(260.0f, w - 100.0f);
        const float bar_x = cx - bar_w * 0.5f;
        const float bar_y = h - 44.0f;

        QFont status_font("Segoe UI", 8, QFont::Normal);
        status_font.setLetterSpacing(QFont::AbsoluteSpacing, 1.3);
        p.setFont(status_font);

        QString status_text;
        if (t < 0.35f)
        {
            status_text = QStringLiteral("Preparing agent environment");
        }
        else if (t < 0.72f)
        {
            status_text = QStringLiteral("Loading configuration workspace");
        }
        else
        {
            status_text = QStringLiteral("Ready");
        }

        const QFontMetrics st_fm(status_font);
        QColor st_col = slate_text;
        st_col.setAlphaF(0.75f * footer_in * master_alpha);
        p.setPen(st_col);
        p.drawText(QPointF(cx - static_cast<float>(st_fm.horizontalAdvance(status_text)) * 0.5f, bar_y - 9.0f), status_text);

        // Progress track
        QColor track_col = bg_card;
        track_col.setAlphaF(footer_in * master_alpha);
        p.fillRect(QRectF(bar_x, bar_y, bar_w, 2.0f), track_col);

        // Smooth cobalt-to-silver fill
        const float fill_w = bar_w * easeInOutCubic(t);
        if (fill_w > 0.5f)
        {
            QLinearGradient fill_grad(bar_x, bar_y, bar_x + fill_w, bar_y);
            QColor c1 = cobalt_primary;
            QColor c2 = silver_ice;
            c1.setAlphaF(footer_in * master_alpha);
            c2.setAlphaF(footer_in * master_alpha);
            fill_grad.setColorAt(0.0, c1);
            fill_grad.setColorAt(1.0, c2);
            p.fillRect(QRectF(bar_x, bar_y, fill_w, 2.0f), fill_grad);
        }
    }

    // 7. Subtle Corner Skip Hint
    QFont hint_font("Segoe UI", 8);
    hint_font.setLetterSpacing(QFont::AbsoluteSpacing, 1.0);
    p.setFont(hint_font);
    QColor hint_col = slate_text;
    hint_col.setAlphaF(0.45f * master_alpha);
    p.setPen(hint_col);
    const QString hint = QStringLiteral("Click or press Space to skip");
    const QFontMetrics hfm(hint_font);
    p.drawText(QPointF(w - inset - static_cast<float>(hfm.horizontalAdvance(hint)) - 12.0f, inset + 19.0f), hint);
}
