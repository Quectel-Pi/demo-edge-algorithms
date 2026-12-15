#include "main_window.h"

#include <QCloseEvent>
#include <QDateTime>
#include <QFont>
#include <QFontMetrics>
#include <QFrame>
#include <QGuiApplication>
#include <QIcon>
#include <QLabel>
#include <QLinearGradient>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QRadialGradient>
#include <QResizeEvent>
#include <QScreen>
#include <QStringList>
#include <QTime>
#include <QTimer>
#include <QToolButton>

#include <algorithm>
#include <functional>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "camera_worker.h"

namespace {

constexpr int kStates = 8;

const char* const kStateNames[kStates] = {"OCCLUSION", "SEAT AWAY", "PHONE USE", "SMOKING",
                                          "FACE MASK", "DISTRACTION", "EYES CLOSED", "YAWNING"};

/* 1 = LOW, 2 = MEDIUM, 3 = HIGH */
const int kStateLevel[kStates] = {3, 3, 3, 1, 1, 2, 3, 1};

/* short tags printed inside the alert history bars */
const char* const kStateAbbr[kStates] = {"OCC", "AWAY", "CALL", "SMK",
                                         "MASK", "DIST", "EYES", "YAWN"};

const char* const kInk = "#3b4b57";
const char* const kInkSoft = "#8b9aa6";
const char* const kInkTiny = "#9aa8b4";
const char* const kTeal = "#2f8f8a";
const char* const kOrange = "#e08a3c";
const char* const kRed = "#d9544f";

/* level 0 = attentive / idle */
const char* const kLevelColor[4] = {kTeal, kTeal, kOrange, kRed};
const char* const kLevelRing[4] = {"rgba(47,143,138,0.28)", "rgba(47,143,138,0.28)",
                                   "rgba(224,138,60,0.30)", "rgba(217,84,79,0.30)"};

const char* const kBarColor[4] = {"#d3e9de", "#cfe7db", "#7cc7ae", "#178f74"};
const char* const kBarColorNight[4] = {"#1c3a42", "#265057", "#3f9a8f", "#8fe3d0"};

/* every caption, readout and button label is drawn 20% larger than the
 * original layout; only the big driver-state name keeps its own size */
constexpr double kTextScale = 1.2;

void setFontPx(QWidget* widget, int pixelSize, bool bold, int letterSpacing = 0) {
    QFont font = widget->font();
    font.setPixelSize(std::max(5, pixelSize));
    font.setBold(bold);
    if (letterSpacing > 0)
        font.setLetterSpacing(QFont::AbsoluteSpacing, letterSpacing);
    else
        font.setLetterSpacing(QFont::PercentageSpacing, 100.0);
    widget->setFont(font);
}

QPixmap powerIconPixmap(int size, const QColor& color) {
    QPixmap pixmap(size, size);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing, true);

    QPen pen(color, std::max(1.6, size / 12.0));
    pen.setCapStyle(Qt::RoundCap);
    painter.setPen(pen);

    const double margin = size * 0.18;
    painter.drawArc(QRectF(margin, margin, size - 2.0 * margin, size - 2.0 * margin), 50 * 16,
                    -280 * 16);
    painter.drawLine(QPointF(size / 2.0, size * 0.08), QPointF(size / 2.0, size * 0.46));
    painter.end();
    return pixmap;
}

/* Posture icon: three rows of a dot and a line (like a list of body parts). */
QPixmap postureIconPixmap(int size, const QColor& color) {
    QPixmap pixmap(size, size);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing, true);

    QPen pen(color, std::max(1.3, size / 15.0), Qt::SolidLine, Qt::RoundCap);
    painter.setPen(pen);
    for (int i = 0; i < 3; ++i) {
        const double y = size * (0.26 + 0.24 * i);
        painter.drawLine(QPointF(size * 0.36, y), QPointF(size * 0.88, y));
        painter.setBrush(color);
        painter.drawEllipse(QPointF(size * 0.16, y), std::max(1.0, size / 20.0),
                            std::max(1.0, size / 20.0));
        painter.setBrush(Qt::NoBrush);
    }
    painter.end();
    return pixmap;
}

QPixmap exitIconPixmap(int size, const QColor& color) {
    QPixmap pixmap(size, size);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing, true);

    QPen pen(color, std::max(1.4, size / 12.0), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
    painter.setPen(pen);

    const double doorWidth = size * 0.42;
    const double doorHeight = size * 0.78;
    painter.drawRoundedRect(
        QRectF(size * 0.06, (size - doorHeight) / 2.0, doorWidth, doorHeight), size * 0.1,
        size * 0.1);

    const double midY = size / 2.0;
    const double tipX = size * 0.96;
    painter.drawLine(QPointF(size * 0.46, midY), QPointF(tipX, midY));
    painter.drawLine(QPointF(tipX, midY), QPointF(tipX - size * 0.24, midY - size * 0.18));
    painter.drawLine(QPointF(tipX, midY), QPointF(tipX - size * 0.24, midY + size * 0.18));

    painter.end();
    return pixmap;
}

/* ---- scenic background ------------------------------------------------- */

/* Artwork pasted from the reference layout. scripts/run.sh starts the binary
 * from the project root, hence the relative candidates; results are cached. */
QPixmap loadAsset(const QString& fileName) {
    const QStringList candidates = {"assets/" + fileName, "../assets/" + fileName,
                                    "../../assets/" + fileName};
    for (const QString& path : candidates) {
        QPixmap candidate(path);
        if (!candidate.isNull())
            return candidate;
    }
    return QPixmap();
}

/* Whole scenery (sky, clouds, ridge, road, bottom panel) as one image. */
const QPixmap& backgroundPixmap() {
    static const QPixmap pixmap = loadAsset("bg_day.png");
    return pixmap;
}

/* Night scenery: same composition, moon and stars instead of the sun. */
const QPixmap& nightBackgroundPixmap() {
    static const QPixmap pixmap = loadAsset("bg_night.png");
    return pixmap;
}

/* Night palette, sampled from the dark reference layout. */
const char* const kLevelColorNight[4] = {"#7fe0cd", "#7fe0cd", "#f0b64b", "#ef7a72"};
const char* const kLevelRingNight[4] = {"rgba(127,224,205,0.30)", "rgba(127,224,205,0.30)",
                                        "rgba(240,182,75,0.32)", "rgba(239,122,114,0.32)"};

/* Rewrites a day stylesheet into its night counterpart (idempotent per widget). */
QString nightSheet(const QString& day) {
    static const char* const kPairs[][2] = {
        {"rgba(255,255,255,0.62)", "rgba(8,26,30,0.80)"},
        {"rgba(255,255,255,0.92)", "rgba(96,196,186,0.22)"},
        {"rgba(255,255,255,0.86)", "rgba(7,20,28,0.82)"},
        {"rgba(255,255,255,0.95)", "rgba(96,196,186,0.24)"},
        {"rgba(232,245,242,0.92)", "rgba(10,34,34,0.90)"},
        {"rgba(253,236,236,0.92)", "rgba(34,12,14,0.90)"},
        {"rgba(240,244,246,0.85)", "rgba(14,26,32,0.85)"},
        {"rgba(47,143,138,0.35)", "rgba(127,224,205,0.45)"},
        {"rgba(217,84,79,0.35)", "rgba(239,122,114,0.45)"},
        {"border-radius:18px", "border-radius:12px"},
        {"border-radius:16px", "border-radius:12px"},
        {"#8b9aa6", "#8fa8a6"},
        {"#9aa8b4", "#7d979b"},
        {"#3b4b57", "#dff2ec"},
        {"#2f8f8a", "#7fe0cd"},
        {"#e08a3c", "#f0b64b"},
        {"#d9544f", "#ef7a72"},
        {"#e6edf1", "rgba(126,196,190,0.18)"},
        {"#cfd9df", "rgba(150,190,190,0.28)"},
        {"#b7c5ce", "rgba(170,205,205,0.38)"},
        {"#c8d3da", "#7d979b"},
        {"#aeb9c1", "#5c6f75"},
    };
    QString out = day;
    for (const auto& pair : kPairs)
        out.replace(QString::fromLatin1(pair[0]), QString::fromLatin1(pair[1]));
    return out;
}
/* Car cut out of the day reference image. */
const QPixmap& carPixmap() {
    static const QPixmap pixmap = loadAsset("car_day.png");
    return pixmap;
}

/* Line-art car cut out of the dark reference image. */
const QPixmap& carNightPixmap() {
    static const QPixmap pixmap = loadAsset("car_night.png");
    return pixmap;
}

}  // namespace

/* ======================================================================= */

class ScenicCanvas : public QWidget {
public:
    explicit ScenicCanvas(QWidget* parent = nullptr) : QWidget(parent) {
        setAttribute(Qt::WA_OpaquePaintEvent, true);
        /* drives the scrolling lane dashes and the gentle body bob */
        anim_ = new QTimer(this);
        anim_->setInterval(50);
        connect(anim_, &QTimer::timeout, this, [this] {
            scroll_ += 2.4;
            if (scroll_ > 4600.0)
                scroll_ -= 4600.0;
            bobPhase_ += 0.21;
            if (bobPhase_ > 6.283185307179586)
                bobPhase_ -= 6.283185307179586;
            update();
        });
    }

    /* the scenery only moves while detection is running */
    void setRunning(bool running) {
        if (running_ == running)
            return;
        running_ = running;
        if (running_) {
            anim_->start();
        } else {
            /* freeze in place, so the scenery does not jump when stopping */
            anim_->stop();
        }
    }

    void setFrame(double scale, int offsetX, int offsetY) {
        scale_ = scale;
        offsetX_ = offsetX;
        offsetY_ = offsetY;
        update();
    }

    /* swaps the pasted scenery between the day and the night artwork */
    void setNight(bool night) {
        if (night_ == night)
            return;
        night_ = night;
        update();
    }

protected:
    void paintEvent(QPaintEvent*) override;

private:
    bool night_ = false;
    double scale_ = 1.0;
    int offsetX_ = 0;
    int offsetY_ = 0;
    double scroll_ = 0.0;
    double bobPhase_ = 0.0;
    bool running_ = false;
    QTimer* anim_ = nullptr;
};

void ScenicCanvas::paintEvent(QPaintEvent*) {
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setRenderHint(QPainter::SmoothPixmapTransform, true);

    const double s = scale_;
    const int ox = offsetX_;
    const int oy = offsetY_;
    const auto px = [&](double v) { return ox + v * s; };
    const auto py = [&](double v) { return oy + v * s; };

    painter.fillRect(rect(), QColor("#f1f6f8"));

    painter.save();
    painter.setClipRect(QRectF(px(0), py(0), 1440 * s, 900 * s));

    /* scenery: one pasted image, identical to the reference layout */
    const QPixmap& background = night_ ? nightBackgroundPixmap() : backgroundPixmap();
    if (background.isNull()) {
        painter.fillRect(QRectF(px(0), py(0), 1440 * s, 900 * s), QColor("#dcebf0"));
    } else {
        painter.drawPixmap(QRectF(px(0), py(0), 1440 * s, 900 * s), background,
                           QRectF(background.rect()));

        /* The lane markings baked into the artwork sit at y 597..603 of the
         * canvas, together with the soft light they cast on the tarmac. Replace
         * that strip with clean tarmac taken from just below it, put the missing
         * light back, then draw the dashes ourselves so they can travel. */
        const double sy = background.height() / 900.0;
        const QRectF laneBand(px(0), py(595), 1440 * s, 10 * s);
        painter.drawPixmap(laneBand, background,
                           QRectF(0, 605.0 * sy, background.width(), 10.0 * sy));

        const QColor glowColor = night_ ? QColor(150, 214, 214, 34) : QColor(255, 255, 255, 56);
        QLinearGradient glow(laneBand.topLeft(), laneBand.bottomLeft());
        glow.setColorAt(0.0, QColor(glowColor.red(), glowColor.green(), glowColor.blue(), 0));
        glow.setColorAt(0.5, glowColor);
        glow.setColorAt(1.0, QColor(glowColor.red(), glowColor.green(), glowColor.blue(), 0));
        painter.fillRect(laneBand, glow);

        const QColor dash = night_ ? QColor(148, 216, 210, 195) : QColor(255, 255, 255, 210);
        const double dashWidth = 22 * s;
        const double period = 46 * s;
        const double dashTop = py(597);
        const double dashHeight = std::max(1.0, 5 * s);
        double x = px(0) - period + std::fmod(scroll_ * s, period);
        while (x < px(1440)) {
            if (x + dashWidth > px(0))
                painter.fillRect(QRectF(x, dashTop, dashWidth, dashHeight), dash);
            x += period;
        }
    }

    /* car: reference artwork pasted 1:1 at its position on the 1440 x 900 canvas,
     * lifted by a slow bob so it reads as driving along */
    const QPixmap& car = (night_ && !carNightPixmap().isNull()) ? carNightPixmap() : carPixmap();
    if (!car.isNull()) {
        const double carWidth = 420.0;
        const double carHeight = carWidth * car.height() / car.width();
        const double bob = 1.8 * std::sin(bobPhase_);
        painter.drawPixmap(QRectF(px(510), py(502 + bob), carWidth * s, carHeight * s), car,
                           QRectF(car.rect()));

        /* headlamp: the lamp itself (asset x 420..459, y 54..63) plus the pool of
         * light it throws on the tarmac, only lit at night */
        if (night_) {
            painter.setPen(Qt::NoPen);

            const QPointF lamp(px(912), py(555 + bob));
            QRadialGradient halo(lamp, 26 * s);
            halo.setColorAt(0.0, QColor(255, 108, 96, 205));
            halo.setColorAt(0.45, QColor(238, 62, 52, 92));
            halo.setColorAt(1.0, QColor(230, 52, 46, 0));
            painter.setBrush(halo);
            painter.drawEllipse(lamp, 26 * s, 18 * s);

            const QPointF pool(px(1075), py(604));
            QRadialGradient beam(pool, 92 * s);
            beam.setColorAt(0.0, QColor(255, 100, 88, 64));
            beam.setColorAt(1.0, QColor(240, 70, 60, 0));
            painter.setBrush(beam);
            painter.drawEllipse(pool, 92 * s, 18 * s);

            /* lamp at the other end of the body, carrying the warm beam */
            const QPointF tail(px(521), py(563 + bob));
            QRadialGradient tailHalo(tail, 34 * s);
            tailHalo.setColorAt(0.0, QColor(255, 238, 196, 210));
            tailHalo.setColorAt(0.4, QColor(255, 198, 100, 96));
            tailHalo.setColorAt(1.0, QColor(255, 190, 90, 0));
            painter.setBrush(tailHalo);
            painter.drawEllipse(tail, 34 * s, 24 * s);

            const QPointF trail(px(468), py(600));
            QRadialGradient tailBeam(trail, 160 * s);
            tailBeam.setColorAt(0.0, QColor(255, 232, 176, 96));
            tailBeam.setColorAt(0.45, QColor(255, 214, 140, 44));
            tailBeam.setColorAt(1.0, QColor(255, 206, 128, 0));
            painter.setBrush(tailBeam);
            painter.drawEllipse(trail, 160 * s, 26 * s);
        }
    }

    painter.restore();
}

/* ======================================================================= */

class VideoView : public QWidget {
public:
    explicit VideoView(QWidget* parent = nullptr) : QWidget(parent) {}

    void setImage(const QImage& image) {
        image_ = image;
        update();
    }
    void setScaleFactor(double scale) {
        scale_ = scale;
        update();
    }

    void setNight(bool night) {
        night_ = night;
        update();
    }


protected:
    void paintEvent(QPaintEvent*) override {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing, true);
        painter.setRenderHint(QPainter::SmoothPixmapTransform, true);

        QPainterPath clip;
        const double radius = std::max(4.0, 12.0 * scale_);
        clip.addRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), radius, radius);
        painter.setClipPath(clip);

        if (image_.isNull()) {
            QLinearGradient gradient(0, 0, 0, height());
            gradient.setColorAt(0.0, night_ ? QColor("#12333a") : QColor("#71808b"));
            gradient.setColorAt(1.0, night_ ? QColor("#1f4a4e") : QColor("#94a3ad"));
            painter.fillRect(rect(), gradient);

            /* stylised head and shoulders, shown until the first frame */
            painter.setPen(Qt::NoPen);
            painter.setBrush(night_ ? QColor(127, 224, 205, 34) : QColor(255, 255, 255, 46));
            const double w = width();
            const double h = height();
            painter.drawEllipse(QPointF(w * 0.5, h * 0.42), w * 0.085, h * 0.22);

            QPainterPath shoulders;
            shoulders.moveTo(w * 0.20, h);
            shoulders.cubicTo(w * 0.26, h * 0.74, w * 0.38, h * 0.65, w * 0.5, h * 0.65);
            shoulders.cubicTo(w * 0.62, h * 0.65, w * 0.74, h * 0.74, w * 0.80, h);
            shoulders.closeSubpath();
            painter.drawPath(shoulders);
            return;
        }

        const QImage scaled =
            image_.scaled(size(), Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
        painter.drawImage(QPoint((width() - scaled.width()) / 2,
                                 (height() - scaled.height()) / 2),
                          scaled);
    }

private:
    QImage image_;
    bool night_ = false;
    double scale_ = 1.0;
};

/* ======================================================================= */

class HistoryChart : public QWidget {
public:
    struct Slot {
        bool used = false;
        int level = 0;
        int state = -1;
        int hour = 0;
        int minute = 0;
    };

    explicit HistoryChart(QWidget* parent = nullptr) : QWidget(parent) {}

    void setSlots(const std::vector<Slot>& data) {
        slots_ = data;
        update();
    }
    void setScaleFactor(double scale) {
        scale_ = scale;
        update();
    }
    /* the chart can be dragged; the handler receives the slot delta, +1 = older */
    void setScrollHandler(std::function<void(int)> handler) {
        onScroll_ = std::move(handler);
    }

    void setNight(bool night) {
        night_ = night;
        update();
    }


protected:
    void paintEvent(QPaintEvent*) override {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing, true);
        painter.setRenderHint(QPainter::TextAntialiasing, true);

        const double w = width();
        const double h = height();
        const int count = int(slots_.size());
        if (w < 40 || h < 40 || count <= 0)
            return;

        const double labelBand = h * 0.16;
        const double numberBand = h * 0.15;
        const double baseY = h - labelBand;
        const double maxBarHeight = baseY - numberBand - h * 0.03;
        const double slotWidth = w / count;
        slotWidth_ = slotWidth;
        const double barWidth = slotWidth * 0.66;
        const double radius = barWidth * 0.2;

        painter.setPen(QPen(night_ ? QColor(126, 196, 190, 46) : QColor("#e8eef1"), std::max(1.0, scale_)));
        painter.drawLine(QPointF(0, baseY), QPointF(w, baseY));

        QFont numberFont = font();
        numberFont.setPixelSize(std::max(8, int(std::lround(11 * scale_))));
        numberFont.setLetterSpacing(QFont::PercentageSpacing, 100.0);
        painter.setFont(numberFont);

        static const double kFraction[4] = {0.0, 0.34, 0.58, 0.84};

        for (int i = 0; i < count; ++i) {
            if (!slots_[static_cast<size_t>(i)].used)
                continue;

            const int level = std::min(3, std::max(1, slots_[static_cast<size_t>(i)].level));
            const int state = slots_[static_cast<size_t>(i)].state;
            const double barHeight = std::max(6.0, maxBarHeight * kFraction[level]);
            const double centerX = slotWidth * (i + 0.5);
            const double left = centerX - barWidth / 2.0;
            const double top = baseY - barHeight;

            QPainterPath bar;
            bar.addRoundedRect(QRectF(left, top, barWidth, barHeight + radius), radius, radius);
            const QColor fill = night_ ? QColor(kBarColorNight[level]) : QColor(kBarColor[level]);
            painter.save();
            painter.setClipRect(QRectF(left, top, barWidth, barHeight));
            painter.setPen(Qt::NoPen);
            painter.setBrush(fill);
            painter.drawPath(bar);
            painter.restore();

            painter.setPen(night_ ? QColor("#8fa8a6") : QColor("#8b9aa6"));
            painter.drawText(QRectF(centerX - slotWidth / 2.0, top - numberBand, slotWidth,
                                    numberBand),
                             Qt::AlignHCenter | Qt::AlignBottom, QString::number(level));

            /* which posture raised this alert, written inside the bar */
            if (state >= 0 && state < kStates && barHeight > numberBand) {
                const int namePx = std::max(9, int(std::lround(11 * scale_)));
                const double nameBand = std::min(barHeight * 0.62, namePx * 1.35);
                painter.save();
                QFont nameFont = font();
                nameFont.setPixelSize(namePx);
                nameFont.setBold(true);
                nameFont.setLetterSpacing(QFont::PercentageSpacing, 100.0);
                painter.setFont(nameFont);
                const int luminance =
                    (fill.red() * 299 + fill.green() * 587 + fill.blue() * 114) / 1000;
                painter.setPen(luminance > 150 ? QColor(30, 74, 78, 220)
                                               : QColor(255, 255, 255, 230));
                painter.drawText(QRectF(left - 3 * scale_, top + barHeight - nameBand,
                                        barWidth + 6 * scale_, nameBand),
                                 Qt::AlignHCenter | Qt::AlignBottom,
                                 QString::fromLatin1(kStateAbbr[state]));
                painter.restore();
            }
        }

        /* the time axis starts at the first alert: HH:MM every three slots */
        painter.setPen(night_ ? QColor("#7d979b") : QColor("#9aa8b4"));
        for (int i = 0; i < count; i += 3) {
            const Slot& slot = slots_[static_cast<size_t>(i)];
            if (!slot.used)
                continue;
            const double centerX = slotWidth * (i + 0.5);
            painter.drawText(QRectF(centerX - slotWidth, baseY + labelBand * 0.15,
                                    slotWidth * 2.0, labelBand),
                             Qt::AlignHCenter | Qt::AlignTop,
                             QStringLiteral("%1:%2")
                                 .arg(slot.hour, 2, 10, QLatin1Char('0'))
                                 .arg(slot.minute, 2, 10, QLatin1Char('0')));
        }
    }

protected:
    void mousePressEvent(QMouseEvent* event) override {
        dragging_ = true;
        pressX_ = event->pos().x();
        lastStep_ = 0;
    }
    void mouseMoveEvent(QMouseEvent* event) override {
        if (!dragging_ || !onScroll_)
            return;
        const double slot = std::max(4.0, slotWidth_);
        const int step = int(double(event->pos().x() - pressX_) / slot);
        if (step == lastStep_)
            return;
        /* dragging to the right walks back to earlier alerts */
        onScroll_(lastStep_ - step);
        lastStep_ = step;
    }
    void mouseReleaseEvent(QMouseEvent*) override { dragging_ = false; }

private:
    std::vector<Slot> slots_;
    std::function<void(int)> onScroll_;
    bool night_ = false;
    double scale_ = 1.0;
    double slotWidth_ = 1.0;
    int pressX_ = 0;
    int lastStep_ = 0;
    bool dragging_ = false;
};

/* ======================================================================= */

/* AlertGlow — alarm overlay. Level 1 pulses a yellow halo around the driver
 * state card, level 2 lays a lighter yellow wash over the whole dashboard at a
 * slower rhythm, level 3 pulses red across the screen. The overlay is mouse
 * transparent and always raised above the rest of the widgets. */
class AlertGlow : public QWidget {
public:
    explicit AlertGlow(QWidget* parent) : QWidget(parent) {
        setAttribute(Qt::WA_TransparentForMouseEvents, true);
        setAttribute(Qt::WA_NoSystemBackground, true);
    }

    int level() const { return level_; }

    void setFrame(double scale, int offsetX, int offsetY) {
        scale_ = scale;
        offsetX_ = offsetX;
        offsetY_ = offsetY;
        update();
    }

    void setLevel(int level) {
        if (level_ == level)
            return;
        level_ = level;
        update();
    }

    void setPulse(double pulse) {
        pulse_ = std::min(1.0, std::max(0.0, pulse));
        if (level_ >= 1)
            update();
    }

protected:
    void paintEvent(QPaintEvent*) override {
        if (level_ < 1 || width() <= 0 || height() <= 0)
            return;

        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing, true);

        const double s = scale_;
        auto px = [s](double v) { return v * s; };
        const double pulse = pulse_;

        if (level_ == 1) {
            /* level 1: a breathing yellow halo hugging the driver state card */
            const QRectF card(offsetX_ + px(24), offsetY_ + px(24), px(304), px(176));
            painter.setBrush(Qt::NoBrush);
            for (int ring = 1; ring <= 9; ++ring) {
                QColor halo(240, 190, 60);
                halo.setAlphaF(std::max(0.0, 0.46 - 0.045 * ring) * (0.30 + 0.70 * pulse));
                const double spread = px(2.0) * ring;
                painter.setPen(QPen(halo, px(2.4)));
                painter.drawRoundedRect(card.adjusted(-spread, -spread, spread, spread),
                                        px(18) + spread, px(18) + spread);
            }
            return;
        }

        /* level 2 paints a softer yellow wash, level 3 a stronger red one */
        const bool soft = (level_ == 2);
        const QColor tint = soft ? QColor(240, 190, 60) : QColor(217, 84, 79);
        QColor wash = tint;
        wash.setAlphaF(soft ? (0.03 + 0.07 * pulse) : (0.06 + 0.13 * pulse));
        painter.fillRect(rect(), wash);

        const int band = int(std::max(48.0, 170.0 * s));
        QColor edge = tint;
        edge.setAlphaF(soft ? (0.10 + 0.22 * pulse) : (0.20 + 0.40 * pulse));
        QColor clearColor = edge;
        clearColor.setAlphaF(0.0);

        QLinearGradient gradients[4] = {
            QLinearGradient(0, 0, 0, band), QLinearGradient(0, height(), 0, height() - band),
            QLinearGradient(0, 0, band, 0), QLinearGradient(width(), 0, width() - band, 0)};
        const QRect bands[4] = {QRect(0, 0, width(), band),
                                QRect(0, height() - band, width(), band),
                                QRect(0, 0, band, height()),
                                QRect(width() - band, 0, band, height())};
        for (int i = 0; i < 4; ++i) {
            gradients[i].setColorAt(0.0, edge);
            gradients[i].setColorAt(1.0, clearColor);
            painter.fillRect(bands[i], gradients[i]);
        }
    }

private:
    int level_ = 0;
    double pulse_ = 0.0;
    double scale_ = 1.0;
    int offsetX_ = 0;
    int offsetY_ = 0;
};

/* ================= POSTURE OVERVIEW PANEL =================
 * Child page opened from the POSTURE button: lists every posture the
 * detector can report together with its alarm level. Painted by hand so it
 * follows the shared scale factor and the day/night palette. */

class PosturePanel : public QWidget {
public:
    explicit PosturePanel(QWidget* parent = nullptr) : QWidget(parent) { hide(); }

    void setScale(double scale) {
        scale_ = scale;
        update();
    }

    void setNight(bool night) {
        night_ = night;
        update();
    }

    std::function<void()> onClose;

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing, true);
        painter.setRenderHint(QPainter::TextAntialiasing, true);

        const double s = scale_;
        auto px = [s](double v) { return v * s; };

        /* dim the dashboard behind the page */
        painter.fillRect(rect(), QColor(4, 14, 18, night_ ? 176 : 116));

        const QRectF card(px(340), px(190), px(760), px(520));
        painter.setPen(QPen(night_ ? QColor(96, 196, 186, 64) : QColor(255, 255, 255, 235),
                            std::max(1.0, px(1.2))));
        painter.setBrush(night_ ? QColor(8, 26, 30, 244) : QColor(255, 255, 255, 244));
        painter.drawRoundedRect(card, px(16), px(16));

        const QColor ink = night_ ? QColor("#dff2ec") : QColor("#3b4b57");
        const QColor tiny = night_ ? QColor("#7d979b") : QColor("#9aa8b4");

        QFont f = font();
        f.setBold(true);
        f.setPixelSize(std::max(7, int(px(26))));
        painter.setFont(f);
        painter.setPen(ink);
        painter.drawText(QRectF(card.left() + px(36), card.top() + px(30),
                                card.width() - px(72), px(30)),
                         Qt::AlignLeft | Qt::AlignVCenter,
                         QStringLiteral("ALERT POSTURES"));

        f.setBold(false);
        f.setPixelSize(std::max(6, int(px(13))));
        painter.setFont(f);
        painter.setPen(tiny);
        painter.drawText(QRectF(card.left() + px(36), card.top() + px(58),
                                card.width() - px(72), px(18)),
                         Qt::AlignLeft | Qt::AlignVCenter,
                         QStringLiteral("LEVEL MAPPING  \u00b7  CLICK OUTSIDE TO CLOSE"));

        static const char* const levelName[4] = {"NORMAL", "LOW", "MEDIUM", "HIGH"};
        static const char* const levelDay[4] = {"#2f8f8a", "#2f8f8a", "#e08a3c", "#d9544f"};
        static const char* const levelNight[4] = {"#7fe0cd", "#7fe0cd", "#f0b64b", "#ef7a72"};

        for (int i = 0; i < kStates; ++i) {
            const int level = kStateLevel[i];
            const QRectF row(card.left() + px(36), card.top() + px(96) + i * px(46),
                             card.width() - px(72), px(38));

            painter.setPen(Qt::NoPen);
            painter.setBrush(night_ ? QColor(255, 255, 255, 12) : QColor(59, 75, 87, 12));
            painter.drawRoundedRect(row, px(9), px(9));

            f.setBold(true);
            f.setPixelSize(std::max(7, int(px(19))));
            painter.setFont(f);
            painter.setPen(ink);
            painter.drawText(QRectF(row.left() + px(18), row.top(), row.width() * 0.62,
                                    row.height()),
                             Qt::AlignLeft | Qt::AlignVCenter,
                             QString::fromLatin1(kStateNames[i]));

            const QColor tint(night_ ? levelNight[level] : levelDay[level]);
            const QRectF chip(row.right() - px(168), row.top() + px(6), px(150), px(26));
            QColor chipFill = tint;
            chipFill.setAlpha(38);
            painter.setPen(QPen(tint, std::max(1.0, px(1.0))));
            painter.setBrush(chipFill);
            painter.drawRoundedRect(chip, px(13), px(13));

            f.setPixelSize(std::max(6, int(px(14))));
            painter.setFont(f);
            painter.setPen(tint);
            painter.drawText(chip,
                             Qt::AlignCenter,
                             QStringLiteral("LEVEL %1  \u00b7  %2")
                                 .arg(level)
                                 .arg(QString::fromLatin1(levelName[level])));
        }

        /* back button, bottom right of the card */
        const QRectF back = backRect(card);
        painter.setPen(QPen(night_ ? QColor(126, 196, 190, 72) : QColor(0, 0, 0, 26),
                            std::max(1.0, px(1.0))));
        painter.setBrush(night_ ? QColor(255, 255, 255, 16) : QColor(59, 75, 87, 14));
        painter.drawRoundedRect(back, px(11), px(11));

        f.setBold(true);
        f.setPixelSize(std::max(7, int(px(16))));
        painter.setFont(f);
        painter.setPen(ink);
        painter.drawText(back, Qt::AlignCenter, QStringLiteral("\u2190   BACK"));
    }

    void mousePressEvent(QMouseEvent* event) override {
        const double s = scale_ > 0.0 ? scale_ : 1.0;
        const QPointF pos = event->position() / s;
        const QRectF card(340, 190, 760, 520);
        if (backRect(card).contains(pos) || !card.contains(pos)) {
            if (onClose)
                onClose();
            return;
        }
        QWidget::mousePressEvent(event);
    }

private:
    /* back button inside the card, design coordinates */
    static QRectF backRect(const QRectF& card) {
        return QRectF(card.right() - 212, card.top() + 470, 176, 36);
    }

    double scale_ = 1.0;
    bool night_ = false;
};
MainWindow::MainWindow(const QString& source, QWidget* parent)
    : QMainWindow(parent), source_(source) {
    buildUi();

    const QSize available = QGuiApplication::primaryScreen()
                                ? QGuiApplication::primaryScreen()->availableGeometry().size()
                                : QSize(kDesignWidth, kDesignHeight);
    const double fit = std::min({1.0, double(available.width()) / double(kDesignWidth),
                                 double(available.height()) / double(kDesignHeight)});
    resize(int(kDesignWidth * fit), int(kDesignHeight * fit));
    setWindowTitle(QStringLiteral("DMS Driver Monitor"));
    applyScale();
}

MainWindow::~MainWindow() {
    stopPipeline();
}

void MainWindow::registerItem(QWidget* widget, const QRect& rect, int fontPx, bool bold,
                              int letterSpacing) {
    LayoutItem item;
    item.widget = widget;
    item.rect = rect;
    item.fontPx = fontPx;
    item.bold = bold;
    item.letterSpacing = letterSpacing;
    items_.push_back(item);
}

QLabel* MainWindow::createLabel(const QRect& rect, const QString& text, int fontPx, bool bold,
                                const QString& color, int letterSpacing, bool enlargeText) {
    auto* label = new QLabel(text, canvas_);
    label->setGeometry(rect);
    if (fontPx > 0 && enlargeText)
        fontPx = std::max(5, int(std::lround(fontPx * kTextScale)));
    if (fontPx > 0)
        setFontPx(label, fontPx, bold, letterSpacing);
    styleWidget(label, QStringLiteral("color:%1;background:transparent;").arg(color));
    registerItem(label, rect, fontPx, bold, letterSpacing);
    return label;
}

void MainWindow::createCard(const QRect& rect) {
    auto* frame = new QFrame(canvas_);
    frame->setGeometry(rect);
    styleWidget(frame, QStringLiteral(
        "QFrame{background:rgba(255,255,255,0.62);border:1px solid rgba(255,255,255,0.92);"
        "border-radius:18px;}"));
    registerItem(frame, rect);
}

void MainWindow::styleWidget(QWidget* widget, const QString& daySheet) {
    if (!widget)
        return;
    themedSheets_.insert(widget, daySheet);
    widget->setStyleSheet(nightMode_ ? nightSheet(daySheet) : daySheet);
}

void MainWindow::applyTheme(bool night) {
    nightMode_ = night;
    if (canvas_)
        canvas_->setNight(night);
    if (video_)
        video_->setNight(night);
    if (history_)
        history_->setNight(night);
    if (posturePanel_)
        posturePanel_->setNight(night);

    for (auto it = themedSheets_.constBegin(); it != themedSheets_.constEnd(); ++it) {
        if (it.key())
            it.key()->setStyleSheet(night ? nightSheet(it.value()) : it.value());
    }

    /* state dots, engine colours and the chart depend on the theme as well */
    refreshEngineButton();
    refreshThemeButtons();
    updateDriverState();
    updateHistory();
}

void MainWindow::buildUi() {
    canvas_ = new ScenicCanvas(this);
    setCentralWidget(canvas_);

    /* ---------------- driver state card ---------------- */
    createCard(QRect(24, 24, 304, 176));
    createLabel(QRect(44, 44, 220, 18), QStringLiteral("DRIVER STATE"), 10, true, kInkSoft, 1);

    stateDotRing_ = new QFrame(canvas_);
    stateDotRing_->setGeometry(44, 102, 20, 20);
    styleWidget(stateDotRing_, QStringLiteral("QFrame{background:transparent;border:2px solid %1;"
                                                "border-radius:10px;}").arg(kLevelRing[0]));

    stateDot_ = new QFrame(canvas_);
    stateDot_->setGeometry(50, 108, 8, 8);
    styleWidget(stateDot_, QStringLiteral("QFrame{background:%1;border:none;border-radius:4px;}")
                                 .arg(kLevelColor[0]));

    stateNameLabel_ = createLabel(QRect(24, 88, 304, 48), QStringLiteral("PARKED"), 32, true,
                                  kTeal, 0, false);
    stateNameLabel_->setAlignment(Qt::AlignHCenter | Qt::AlignVCenter);
    stateSubLabel_ = createLabel(QRect(44, 164, 264, 18), QStringLiteral("--"), 12, false,
                                 kInkSoft);

    /* ---------------- head pose card ---------------- */
    createCard(QRect(24, 216, 304, 176));
    createLabel(QRect(44, 236, 220, 18), QStringLiteral("HEAD POSE"), 10, true, kInkSoft, 1);

    static const char* const kPoseNames[3] = {"YAW", "PITCH", "ROLL"};
    static const int kPoseRowY[3] = {268, 310, 352};

    for (int i = 0; i < 3; ++i) {
        const int rowY = kPoseRowY[i];
        createLabel(QRect(44, rowY, 60, 20), QString::fromLatin1(kPoseNames[i]), 10, true,
                    kInkTiny, 1);

        auto* track = new QFrame(canvas_);
        track->setGeometry(112, rowY + 9, 132, 2);
        styleWidget(track, QStringLiteral("QFrame{background:#cfd9df;border:none;"
                                            "border-radius:1px;}"));
        registerItem(track, QRect(112, rowY + 9, 132, 2));

        auto* tick = new QFrame(canvas_);
        tick->setGeometry(176, rowY + 8, 4, 4);
        styleWidget(tick, QStringLiteral("QFrame{background:#b7c5ce;border:none;"
                                           "border-radius:2px;}"));
        registerItem(tick, QRect(176, rowY + 8, 4, 4));

        poseThumb_[i] = new QFrame(canvas_);

        poseValueLabels_[i] = createLabel(QRect(250, rowY, 62, 20), QStringLiteral("--"), 10, true,
                                          kInk);
        poseValueLabels_[i]->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    }

    /* ---------------- cabin camera card ---------------- */
    createCard(QRect(1050, 24, 366, 288));
    createLabel(QRect(1068, 42, 220, 18), QStringLiteral("CAM 01  \u00b7  CABIN"), 10, true,
                kInkSoft, 1);

    liveDot_ = new QFrame(canvas_);
    liveDot_->setGeometry(1366, 45, 4, 4);
    styleWidget(liveDot_, QStringLiteral("QFrame{background:#c8d3da;border:none;"
                                           "border-radius:2px;}"));
    registerItem(liveDot_, QRect(1366, 45, 4, 4));

    liveLabel_ = createLabel(QRect(1374, 38, 40, 18), QStringLiteral("live"), 9, true, kInkTiny, 1);
    liveLabel_->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);

    video_ = new VideoView(canvas_);
    video_->setGeometry(1068, 64, 330, 186);
    registerItem(video_, QRect(1068, 64, 330, 186));

    auto* strip = new QFrame(canvas_);
    strip->setGeometry(1062, 256, 342, 44);
    styleWidget(strip, QStringLiteral("QFrame{background:rgba(255,255,255,0.86);"
                                        "border:1px solid rgba(255,255,255,0.95);"
                                        "border-radius:12px;}"));
    registerItem(strip, QRect(1062, 256, 342, 44));

    clockLabel_ = createLabel(QRect(1078, 262, 170, 32), QStringLiteral("--:--:--"), 20, true,
                              kInk);
    clockLabel_->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    dateLabel_ = createLabel(QRect(1190, 270, 198, 18), QStringLiteral("--"), 9, true, kInkTiny, 1);
    dateLabel_->setAlignment(Qt::AlignRight | Qt::AlignVCenter);

    /* ---------------- day / night switch ---------------- */
    dayButton_ = new QToolButton(canvas_);
    dayButton_->setGeometry(1050, 324, 178, 40);
    dayButton_->setCursor(Qt::PointingHandCursor);
    dayButton_->setText(QStringLiteral("DAY"));
    connect(dayButton_, &QToolButton::clicked, this, [this]() {
        manualNight_ = 0;
        applyTheme(false);
    });
    registerItem(dayButton_, QRect(1050, 324, 178, 40), 10, true, 1);

    nightButton_ = new QToolButton(canvas_);
    nightButton_->setGeometry(1238, 324, 178, 40);
    nightButton_->setCursor(Qt::PointingHandCursor);
    nightButton_->setText(QStringLiteral("NIGHT"));
    connect(nightButton_, &QToolButton::clicked, this, [this]() {
        manualNight_ = 1;
        applyTheme(true);
    });
    registerItem(nightButton_, QRect(1238, 324, 178, 40), 10, true, 1);

    /* ---------------- action buttons ---------------- */
    engineButton_ = new QToolButton(canvas_);
    engineButton_->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
    engineButton_->setGeometry(24, 440, 90, 80);
    engineButton_->setCursor(Qt::PointingHandCursor);
    engineButton_->setText(QStringLiteral("START"));
    engineButton_->setIconSize(QSize(24, 24));
    engineButton_->setIcon(QIcon(powerIconPixmap(24, QColor(kTeal))));
    connect(engineButton_, &QToolButton::clicked, this, &MainWindow::onEngineButtonClicked);
    registerItem(engineButton_, QRect(24, 440, 90, 80), 10, true, 1);

    postureButton_ = new QToolButton(canvas_);
    postureButton_->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
    postureButton_->setGeometry(131, 440, 90, 80);
    postureButton_->setCursor(Qt::PointingHandCursor);
    postureButton_->setText(QStringLiteral("POSTURE"));
    postureButton_->setIconSize(QSize(24, 24));
    postureButton_->setIcon(QIcon(postureIconPixmap(24, QColor(kInkSoft))));
    styleWidget(postureButton_, 
        QStringLiteral("QToolButton{background:rgba(255,255,255,0.86);"
                       "border:1px solid rgba(255,255,255,0.95);border-radius:16px;"
                       "color:%1;padding-top:8px;font-size:14px;font-weight:600;}")
            .arg(QString::fromLatin1(kInkSoft)));
    connect(postureButton_, &QToolButton::clicked, this, &MainWindow::onPostureButtonClicked);
    registerItem(postureButton_, QRect(131, 440, 90, 80), 10, true, 1);

    exitButton_ = new QToolButton(canvas_);
    exitButton_->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
    exitButton_->setGeometry(238, 440, 90, 80);
    exitButton_->setCursor(Qt::PointingHandCursor);
    exitButton_->setText(QStringLiteral("EXIT"));
    exitButton_->setIconSize(QSize(24, 24));
    exitButton_->setIcon(QIcon(exitIconPixmap(24, QColor(kRed))));
    styleWidget(exitButton_, 
        QStringLiteral("QToolButton{background:rgba(255,255,255,0.86);"
                       "border:1px solid rgba(217,84,79,0.35);border-radius:16px;"
                       "color:%1;padding-top:8px;font-size:14px;font-weight:600;}")
            .arg(QString::fromLatin1(kRed)));
    connect(exitButton_, &QToolButton::clicked, this, &MainWindow::onExitButtonClicked);
    registerItem(exitButton_, QRect(238, 440, 90, 80), 10, true, 1);

    /* ---------------- alert history ---------------- */
    createLabel(QRect(24, 692, 620, 16),
                QStringLiteral("ALERT HISTORY  \u00b7  24 HOURS  \u00b7  LEVEL 1 TO 3"), 10, true,
                kInkSoft, 1);

    static const char* const kLegendColor[3] = {"#cfe7db", "#7cc7ae", "#178f74"};
    const QRect swatchRects[3] = {QRect(1150, 694, 10, 10), QRect(1246, 694, 10, 10),
                                  QRect(1340, 694, 10, 10)};
    for (int i = 0; i < 3; ++i) {
        auto* swatch = new QFrame(canvas_);
        swatch->setGeometry(swatchRects[i]);
        styleWidget(swatch, 
            QStringLiteral("QFrame{background:%1;border:none;border-radius:2px;}")
                .arg(QString::fromLatin1(kLegendColor[i])));
        registerItem(swatch, swatchRects[i]);
    }

    lowCountLabel_ = createLabel(QRect(1166, 690, 66, 18), QStringLiteral("LOW 0"), 9, true,
                                 kInkTiny, 1);
    medCountLabel_ = createLabel(QRect(1262, 690, 74, 18), QStringLiteral("MEDIUM 0"), 9, true,
                                 kInkTiny, 1);
    highCountLabel_ = createLabel(QRect(1356, 690, 62, 18), QStringLiteral("HIGH 0"), 9, true,
                                  kInkTiny, 1);

    history_ = new HistoryChart(canvas_);
    history_->setGeometry(24, 718, 1392, 166);
    history_->setCursor(Qt::OpenHandCursor);
    history_->setScrollHandler([this](int deltaSlots) { scrollHistory(deltaSlots); });
    registerItem(history_, QRect(24, 718, 1392, 166));

    /* posture overview child page, kept under the alarm overlay */
    posturePanel_ = new PosturePanel(canvas_);
    posturePanel_->setGeometry(0, 0, kDesignWidth, kDesignHeight);
    posturePanel_->onClose = [this]() { posturePanel_->hide(); };
    registerItem(posturePanel_, QRect(0, 0, kDesignWidth, kDesignHeight));

    /* pulsing alarm overlay, created last so it sits above every other widget */
    alertGlow_ = new AlertGlow(canvas_);
    alertGlow_->setGeometry(0, 0, width(), height());
    alertGlow_->raise();

    alertTimer_ = new QTimer(this);
    alertTimer_->setInterval(50);
    connect(alertTimer_, &QTimer::timeout, this, [this] {
        /* level 2 breathes at a lower frequency than level 1 / level 3 */
        const double step =
            (alertGlow_ && alertGlow_->level() == 2) ? 0.05 / 2.6 : 0.05;
        alertPhase_ += step;
        if (alertPhase_ >= 1.0)
            alertPhase_ -= 1.0;
        if (alertGlow_)
            alertGlow_->setPulse(0.5 + 0.5 * std::sin(alertPhase_ * 6.283185307179586));
    });

    refreshEngineButton();
    refreshThemeButtons();
    updateDriverState();
    updateHistory();
}

void MainWindow::applyScale() {
    const double fit = std::min(double(width()) / double(kDesignWidth),
                                double(height()) / double(kDesignHeight));
    scale_ = std::max(0.05, fit);
    offsetX_ = (width() - int(kDesignWidth * scale_)) / 2;
    offsetY_ = (height() - int(kDesignHeight * scale_)) / 2;

    if (canvas_)
        canvas_->setFrame(scale_, offsetX_, offsetY_);

    for (auto& item : items_) {
        if (!item.widget)
            continue;
        item.widget->setGeometry(offsetX_ + int(item.rect.x() * scale_),
                                 offsetY_ + int(item.rect.y() * scale_),
                                 std::max(1, int(item.rect.width() * scale_)),
                                 std::max(1, int(item.rect.height() * scale_)));
        if (item.fontPx > 0)
            setFontPx(item.widget, std::max(5, int(std::lround(item.fontPx * scale_))),
                      item.bold, std::max(0, int(std::lround(item.letterSpacing * scale_))));
    }

    if (video_)
        video_->setScaleFactor(scale_);
    if (history_)
        history_->setScaleFactor(scale_);
    if (posturePanel_)
        posturePanel_->setScale(scale_);
    if (alertGlow_) {
        alertGlow_->setGeometry(0, 0, width(), height());
        alertGlow_->setFrame(scale_, offsetX_, offsetY_);
        alertGlow_->raise();
    }

    /* slider thumbs are circles: size and border are rebuilt at the new scale */
    const int thumbSize = std::max(8, int(std::lround(12 * scale_)));
    const int thumbBorder = std::max(1, int(std::lround(2 * scale_)));
    for (int i = 0; i < 3; ++i) {
        if (!poseThumb_[i])
            continue;
        poseThumb_[i]->setFixedSize(thumbSize, thumbSize);
        styleWidget(poseThumb_[i], 
            QStringLiteral("QFrame{background:#ffffff;border:%1px solid %2;border-radius:%3px;}")
                .arg(thumbBorder)
                .arg(QString::fromLatin1(kTeal))
                .arg(thumbSize / 2));
        positionPoseThumb(i);
    }

    /* raster icons must be regenerated at the scaled size */
    const int actionIcon = std::max(12, int(std::lround(24.0 * scale_)));
    if (engineButton_) {
        engineButton_->setIconSize(QSize(actionIcon, actionIcon));
        engineButton_->setIcon(QIcon(powerIconPixmap(actionIcon, QColor(
            engineOn_ ? kRed : kTeal))));
    }
    if (postureButton_) {
        const int iconSize = std::max(10, int(std::lround(22.0 * scale_)));
        postureButton_->setIconSize(QSize(iconSize, iconSize));
        postureButton_->setIcon(QIcon(postureIconPixmap(iconSize, QColor(kInkSoft))));
    }
    if (exitButton_) {
        const int iconSize = std::max(10, int(std::lround(22.0 * scale_)));
        exitButton_->setIconSize(QSize(iconSize, iconSize));
        exitButton_->setIcon(QIcon(exitIconPixmap(iconSize, QColor(kRed))));
    }

    /* one-shot diagnostic for the console */
    static bool logged = false;
    if (!logged && width() > 100 && height() > 100) {
        logged = true;
        std::fprintf(stderr, "[UI] window=%dx%d scale=%.3f offset=(%d,%d) widgets=%zu\n", width(),
                     height(), scale_, offsetX_, offsetY_, items_.size());
        std::fflush(stderr);
    }
}

void MainWindow::positionPoseThumb(int index) {
    if (index < 0 || index > 2 || !poseThumb_[index])
        return;

    static const int kPoseRowY[3] = {268, 310, 352};
    const int trackLeft = offsetX_ + int(112 * scale_);
    const int trackWidth = std::max(1, int(132 * scale_));
    const int center = trackLeft + trackWidth / 2;

    const double ratio = std::min(1.0, std::max(-1.0, poseRatio_[index]));
    const int travel = int(trackWidth * 0.5 * ratio);
    const int size = poseThumb_[index]->width();
    const int y = offsetY_ + int((kPoseRowY[index] + 4) * scale_);
    poseThumb_[index]->move(center + travel - size / 2, y);
}

void MainWindow::startPipe() {
    hub_ = std::make_shared<FrameHub>();

    camera_ = new CameraWorker(source_.toStdString(), hub_, this);
    connect(camera_, &CameraWorker::previewReady, this, &MainWindow::onPreview);
    connect(camera_, &CameraWorker::captureError, this, &MainWindow::onCameraError);
    connect(camera_, &CameraWorker::sourceOpened, this, &MainWindow::onCameraOpened);
    camera_->start();

    algorithm_ = new DmsAlgorithm(hub_, this);
    connect(algorithm_, &DmsAlgorithm::initializedChanged, this, &MainWindow::onAlgorithmStatus);
    connect(algorithm_, &DmsAlgorithm::resultReady, this, &MainWindow::onAlgorithmResult);
    connect(algorithm_, &DmsAlgorithm::algorithmError, this, &MainWindow::onAlgorithmError);
    algorithm_->start();
    algorithm_->setDetectionEnabled(engineOn_);

    if (!uiTimer_) {
        uiTimer_ = new QTimer(this);
        connect(uiTimer_, &QTimer::timeout, this, &MainWindow::onUiTimer);
        uiTimer_->start(1000);
    }

    updateClock();
}

void MainWindow::stopPipeline() {
    if (uiTimer_) {
        uiTimer_->stop();
        uiTimer_ = nullptr;
    }
    if (algorithm_) {
        algorithm_->setDetectionEnabled(false);
        algorithm_->shutdown();
        algorithm_->deleteLater();
        algorithm_ = nullptr;
    }
    if (camera_) {
        camera_->stop();
        camera_->deleteLater();
        camera_ = nullptr;
    }
}

void MainWindow::resizeEvent(QResizeEvent* event) {
    QMainWindow::resizeEvent(event);
    applyScale();
}

void MainWindow::closeEvent(QCloseEvent* event) {
    stopPipeline();
    QMainWindow::closeEvent(event);
}

void MainWindow::onEngineButtonClicked() {
    setEngineOn(!engineOn_);
}

void MainWindow::onPostureButtonClicked() {
    /* opens the posture / level overview child page */
    if (!posturePanel_)
        return;
    posturePanel_->setScale(scale_);
    posturePanel_->show();
    posturePanel_->raise();
    if (alertGlow_)
        alertGlow_->raise();
}

void MainWindow::onExitButtonClicked() {
    close();
}

void MainWindow::setEngineOn(bool on) {
    if (on && !algorithmReady_)
        return;

    engineOn_ = on;
    if (canvas_)
        canvas_->setRunning(on);
    if (algorithm_)
        algorithm_->setDetectionEnabled(on);

    for (int i = 0; i < kStateCount; ++i) {
        eventStartMs_[i] = -1;
        lastTrueMs_[i] = -1;
        alertStartMs_[i] = -1;
        qualified_[i] = false;
        stabilized_[i] = false;
    }
    alarmShown_ = false;
    alarmState_ = -1;
    alarmSinceMs_ = -1;
    alarmLostMs_ = -1;
    shownState_ = -1;
    alertShownState_ = -1;

    if (!on) {
        /* Stopping drops the last inference result so the tracking boxes are
         * removed from the preview immediately. */
        hasResult_ = false;
        lastResults_ = DMSResult_t();
        for (int i = 0; i < 3; ++i) {
            poseOffset_[i] = 0.0;
            poseRaw_[i] = 0.0;
        }
    }

    refreshEngineButton();
    updateDriverState();
    updatePose(lastResults_, false);
    refreshPreview();
}

void MainWindow::refreshEngineButton() {
    if (!engineButton_)
        return;

    engineButton_->setEnabled(algorithmReady_);
    engineButton_->setText(engineOn_ ? QStringLiteral("STOP") : QStringLiteral("START"));

    const char* textColor = engineOn_ ? (nightMode_ ? "#ef7a72" : kRed)
                                     : (nightMode_ ? "#7fe0cd" : kTeal);
    const char* border = engineOn_ ? "rgba(217,84,79,0.35)" : "rgba(47,143,138,0.35)";
    const char* fill = engineOn_ ? "rgba(253,236,236,0.92)" : "rgba(232,245,242,0.92)";

    styleWidget(engineButton_, 
        QStringLiteral("QToolButton{background:%1;border:1px solid %2;border-radius:16px;"
                       "color:%3;padding-top:8px;font-size:14px;font-weight:600;}")
            .arg(QString::fromLatin1(fill), QString::fromLatin1(border),
                 QString::fromLatin1(textColor)));

    if (!algorithmReady_) {
        styleWidget(engineButton_, QStringLiteral(
            "QToolButton{background:rgba(240,244,246,0.85);border:1px solid rgba(0,0,0,0.06);"
            "border-radius:16px;color:#aeb9c1;padding-top:8px;font-size:14px;font-weight:600;}"));
    }

    if (engineButton_->iconSize().isValid()) {
        const int iconSize = std::min(engineButton_->iconSize().width(),
                                      engineButton_->iconSize().height());
        engineButton_->setIcon(
            QIcon(powerIconPixmap(iconSize, QColor(engineOn_ ? (nightMode_ ? "#ef7a72" : kRed)
                                                             : (nightMode_ ? "#7fe0cd" : kTeal)))));
    }
}

void MainWindow::onUiTimer() {
    updateClock();
    updateDriverState();
}

void MainWindow::refreshThemeButtons() {
    if (!dayButton_ || !nightButton_)
        return;

    const QString base = QStringLiteral(
        "QToolButton{border-radius:12px;font-size:13px;font-weight:700;letter-spacing:1px;"
        "border:1px solid %1;background:%2;color:%3;}");

    const bool night = nightMode_;
    dayButton_->setStyleSheet(base.arg(night ? QStringLiteral("rgba(126,196,190,0.24)")
                                             : QStringLiteral("rgba(47,143,138,0.55)"),
                                      night ? QStringLiteral("rgba(255,255,255,0.06)")
                                             : QStringLiteral("rgba(255,255,255,0.92)"),
                                      night ? QStringLiteral("#7d979b") : QStringLiteral("#2f8f8a")));
    nightButton_->setStyleSheet(base.arg(night ? QStringLiteral("rgba(126,196,190,0.55)")
                                                : QStringLiteral("rgba(0,0,0,0.10)"),
                                         night ? QStringLiteral("rgba(255,255,255,0.10)")
                                                : QStringLiteral("rgba(255,255,255,0.72)"),
                                         night ? QStringLiteral("#7fe0cd") : QStringLiteral("#8b9aa6")));
}
void MainWindow::updateClock() {
    const QDateTime now = QDateTime::currentDateTime();
    clockLabel_->setText(now.time().toString(QStringLiteral("HH:mm:ss")));
    dateLabel_->setText(now.toString(QStringLiteral("ddd \u00b7 dd MMM \u00b7 'UTC'")).toUpper());

    /* 06:00 - 18:00 keeps the day scene, the rest of the day is the night scene */
    const int hour = now.time().hour();
    const bool night = (hour < 6 || hour >= 18);

    /* crossing 06:00 / 18:00 drops any manual switch and follows the clock again */
    if (autoNight_ < 0 || night != bool(autoNight_)) {
        autoNight_ = night ? 1 : 0;
        manualNight_ = -1;
    }

    if (manualNight_ >= 0) {
        if (nightMode_ != (manualNight_ != 0))
            applyTheme(manualNight_ != 0);
    } else if (night != nightMode_) {
        applyTheme(night);
    }
}

void MainWindow::onPreview(const QImage& image) {
    if (image.isNull())
        return;
    lastPreview_ = image;
    refreshPreview();
}

void MainWindow::refreshPreview() {
    if (!video_)
        return;
    if (lastPreview_.isNull()) {
        video_->setImage(QImage());
        return;
    }
    const DMSResult_t empty;
    video_->setImage(drawOverlay(lastPreview_, hasResult_ ? lastResults_ : empty));
}

void MainWindow::onCameraOpened(const QString& sourceId, const QString& displayName,
                                bool stillImage) {
    Q_UNUSED(sourceId);
    Q_UNUSED(displayName);
    Q_UNUSED(stillImage);
    styleWidget(liveDot_, 
        QStringLiteral("QFrame{background:%1;border:none;border-radius:3px;}").arg(kRed));
    styleWidget(liveLabel_, 
        QStringLiteral("color:%1;background:transparent;").arg(QString::fromLatin1(kRed)));
}

void MainWindow::onCameraError(const QString& msg) {
    styleWidget(liveDot_, 
        QStringLiteral("QFrame{background:#c8d3da;border:none;border-radius:3px;}"));
    styleWidget(liveLabel_, 
        QStringLiteral("color:%1;background:transparent;").arg(QString::fromLatin1(kInkTiny)));
    Q_UNUSED(msg);
}

void MainWindow::onAlgorithmStatus(bool ok, const QString& info) {
    algorithmReady_ = ok;
    algorithmNote_ = ok ? QString() : info;
    refreshEngineButton();
    updateDriverState();
}

void MainWindow::onAlgorithmError(const QString& msg) {
    if (!msg.isEmpty())
        algorithmNote_ = msg;
    refreshEngineButton();
}

void MainWindow::onAlgorithmResult(const PersonStatus_t& status, const DMSResult_t& results,
                                   double fps, double inferenceMs) {
    Q_UNUSED(fps);
    Q_UNUSED(inferenceMs);
    if (!engineOn_)
        return;

    lastResults_ = results;
    hasResult_ = true;

    applyStabilizer(status);

    for (int i = 0; i < kStateCount; ++i) {
        if (stabilized_[i]) {
            if (alertStartMs_[i] < 0)
                alertStartMs_[i] = QDateTime::currentMSecsSinceEpoch();
        } else {
            alertStartMs_[i] = -1;
        }
    }

    /* the history bar itself is raised inside updateDriverState, so that it
     * shows up in the same frame as the caption and the alarm overlay */
    updateDriverState();
    updatePose(results, true);
    refreshPreview();
}

bool MainWindow::stateActive(int index, const PersonStatus_t& status) const {
    switch (index) {
        case 0: return status.occlusion;
        case 1: return status.offsit;
        case 2: return status.calling;
        case 3: return status.smoking;
        case 4: return status.wearmask;
        case 5: return status.distraction;
        case 6: return status.eyedetect;
        case 7: return status.mouthdetect;
        default: return false;
    }
}

void MainWindow::applyStabilizer(const PersonStatus_t& status) {
    const qint64 now = QDateTime::currentMSecsSinceEpoch();

    for (int i = 0; i < kStateCount; ++i) {
        const bool raw = stateActive(i, status);

        /* Level 2 and level 3 states (occlusion / seat away / phone use /
         * distraction / eyes closed) plus smoking and yawn are temporally
         * filtered, otherwise a wobbly SDK flag would toggle the alarm on and
         * off. Face mask is stable on its own and passes straight through. */
        if (kStateLevel[i] < 2 && i != 3 && i != 7) {
            stabilized_[i] = raw;
            continue;
        }

        if (raw) {
            if (eventStartMs_[i] < 0 || now - lastTrueMs_[i] > kGapMs)
                eventStartMs_[i] = now;
            lastTrueMs_[i] = now;
            if (!qualified_[i] && now - eventStartMs_[i] >= kHoldMs)
                qualified_[i] = true;
        } else if (qualified_[i] && now - lastTrueMs_[i] > kLingerMs) {
            qualified_[i] = false;
            eventStartMs_[i] = -1;
        }

        stabilized_[i] = qualified_[i];
    }
}

void MainWindow::updateDriverState() {
    if (!stateNameLabel_ || !stateSubLabel_)
        return;

    int worst = -1;
    for (int i = 0; i < kStateCount; ++i) {
        if (!stabilized_[i])
            continue;
        if (worst < 0 || kStateLevel[i] > kStateLevel[worst])
            worst = i;
    }

    /* Level 2/3 display latch, so a wobbling classifier output does not make the
     * yellow wash or the full-screen red alarm blink. Level 3 has to persist for
     * kAlarmConfirmMs before it is raised, level 2 is raised right away; both
     * stay on screen for kAlarmReleaseMs after the raw state drops back. */
    constexpr qint64 kAlarmConfirmMs = 400;
    constexpr qint64 kAlarmReleaseMs = 1000;

    const qint64 nowMs = QDateTime::currentMSecsSinceEpoch();
    const bool rawAlarm = engineOn_ && worst >= 0 && kStateLevel[worst] >= 2;
    int displayWorst = worst;

    if (!engineOn_) {
        alarmShown_ = false;
        alarmState_ = -1;
        alarmSinceMs_ = -1;
        alarmLostMs_ = -1;
        shownState_ = -1;
        displayWorst = -1;
    } else if (rawAlarm) {
        if (alarmSinceMs_ < 0)
            alarmSinceMs_ = nowMs;
        alarmState_ = worst;
        alarmLostMs_ = -1;
        if (!alarmShown_) {
            const qint64 confirmMs = (kStateLevel[worst] >= 3) ? kAlarmConfirmMs : 0;
            if (nowMs - alarmSinceMs_ >= confirmMs)
                alarmShown_ = true;
        }
        /* during the confirmation window keep the previous caption */
        displayWorst = alarmShown_ ? worst : shownState_;
    } else {
        alarmSinceMs_ = -1;
        if (!alarmShown_) {
            displayWorst = worst;
        } else {
            if (alarmLostMs_ < 0)
                alarmLostMs_ = nowMs;
            if (nowMs - alarmLostMs_ >= kAlarmReleaseMs) {
                alarmShown_ = false;
                alarmState_ = -1;
                alarmLostMs_ = -1;
                displayWorst = worst;
            } else {
                /* hold the latched alarm state on screen */
                displayWorst = alarmState_;
            }
        }
    }

    worst = displayWorst;
    if (engineOn_)
        shownState_ = worst;

    int level = 0;
    QString name = QStringLiteral("ATTENTIVE");
    if (!engineOn_) {
        name = QStringLiteral("PARKED");
    } else if (worst >= 0) {
        level = kStateLevel[worst];
        name = QString::fromLatin1(kStateNames[worst]);
    }

    /* record the alert at the very moment it becomes visible, so the history bar
     * never lags behind or runs ahead of the caption and the overlay */
    if (engineOn_ && worst >= 0) {
        if (worst != alertShownState_) {
            alertShownState_ = worst;
            pushAlert(worst, level);
        }
    } else {
        alertShownState_ = -1;
    }

    const char* color = nightMode_ ? kLevelColorNight[level] : kLevelColor[level];
    if (alertGlow_)
        alertGlow_->setLevel(level);
    if (alertTimer_) {
        if (level >= 1) {
            if (!alertTimer_->isActive())
                alertTimer_->start();
        } else {
            alertTimer_->stop();
        }
    }
    QString html = QStringLiteral("<span style=\"color:%1;\">%2</span>")
                       .arg(QString::fromLatin1(color), name);
    if (level > 0) {
        html += QStringLiteral("<span style=\"color:%1;font-size:%2px;\"> / LEVEL %3</span>")
                    .arg(QString::fromLatin1(kInkTiny))
                    .arg(std::max(9, int(std::lround(11 * scale_))))
                    .arg(level);
    }
    stateNameLabel_->setText(html);

    /* centre the caption and pin the level dot right before it */
    const QFontMetrics metrics = stateNameLabel_->fontMetrics();
    int textWidth = metrics.horizontalAdvance(name);
    if (level > 0)
        textWidth += int(metrics.horizontalAdvance(QStringLiteral(" / LEVEL %1").arg(level))
                         * 11.0 / 32.0);
    const QRect nameRect = stateNameLabel_->geometry();
    const int textLeft = nameRect.center().x() - textWidth / 2;
    const int centreY = nameRect.center().y();
    const int ringSize = std::max(10, int(std::lround(18 * scale_)));
    const int dotSize = std::max(4, int(std::lround(8 * scale_)));
    const int gap = std::max(5, int(std::lround(7 * scale_)));

    stateDotRing_->setGeometry(textLeft - gap - ringSize, centreY - ringSize / 2, ringSize,
                               ringSize);
    stateDot_->setGeometry(textLeft - gap - ringSize + (ringSize - dotSize) / 2,
                           centreY - dotSize / 2, dotSize, dotSize);
    styleWidget(stateDot_, 
        QStringLiteral("QFrame{background:%1;border:none;border-radius:%2px;}")
            .arg(QString::fromLatin1(color))
            .arg(dotSize / 2));
    styleWidget(stateDotRing_, 
        QStringLiteral("QFrame{background:transparent;border:%1px solid %2;border-radius:%3px;}")
            .arg(std::max(1, int(std::lround(2 * scale_))))
            .arg(QString::fromLatin1(nightMode_ ? kLevelRingNight[level] : kLevelRing[level]))
            .arg(ringSize / 2));

    const QString alertCount = QStringLiteral("%1").arg(alertsToday_, 2, 10, QLatin1Char('0'));
    if (!algorithmReady_) {
        stateSubLabel_->setText(algorithmNote_.isEmpty()
                                    ? QStringLiteral("starting engine")
                                    : QStringLiteral("engine failed  \u00b7  ") + algorithmNote_);
    } else if (!engineOn_) {
        stateSubLabel_->setText(
            QStringLiteral("detection paused  \u00b7  alert %1 today").arg(alertCount));
    } else if (level > 0 && worst >= 0) {
        if (alertStartMs_[worst] > 0) {
            const double sustained = double(nowMs - alertStartMs_[worst]) / 1000.0;
            stateSubLabel_->setText(QStringLiteral("sustained %1 s  \u00b7  alert %2 today")
                                        .arg(QString::number(sustained, 'f', 1), alertCount));
        } else {
            stateSubLabel_->setText(
                QStringLiteral("alerting  \u00b7  alert %1 today").arg(alertCount));
        }
    } else {
        stateSubLabel_->setText(
            QStringLiteral("no anomaly  \u00b7  alert %1 today").arg(alertCount));
    }
}

void MainWindow::updatePose(const DMSResult_t& results, bool ready) {
    if (!engineOn_ || !ready) {
        poseHoldMs_ = -1;
        for (int i = 0; i < 3; ++i) {
            poseRaw_[i] = 0.0;
            poseRatio_[i] = 0.0;
            if (poseValueLabels_[i])
                poseValueLabels_[i]->setText(QStringLiteral("--"));
            positionPoseThumb(i);
        }
        return;
    }

    /* The SDK omits the head pose on some frames, typically while another flag
     * (distraction, smoking, ...) is being reported. Hold the last valid reading
     * briefly instead of blanking the card on every gap. */
    constexpr qint64 kPoseHoldMs = 1500;
    const qint64 nowMs = QDateTime::currentMSecsSinceEpoch();
    if (results.handposes.empty()) {
        if (poseHoldMs_ > 0 && nowMs - poseHoldMs_ <= kPoseHoldMs)
            return;
        for (int i = 0; i < 3; ++i) {
            poseRaw_[i] = 0.0;
            poseRatio_[i] = 0.0;
            if (poseValueLabels_[i])
                poseValueLabels_[i]->setText(QStringLiteral("--"));
            positionPoseThumb(i);
        }
        return;
    }
    poseHoldMs_ = nowMs;

    const Handpose_t& pose = results.handposes.front();
    const double raw[3] = {pose.pitch, pose.yaw, pose.roll};
    for (int i = 0; i < 3; ++i) {
        poseRaw_[i] = raw[i];
        const double shown = raw[i] - poseOffset_[i];
        const QString number = QString::number(shown, 'f', 0);
        poseValueLabels_[i]->setText(
            QStringLiteral("%1%2\u00b0").arg(shown >= 0.0 ? QStringLiteral("+") : QString(), number));
        poseRatio_[i] = std::min(1.0, std::max(-1.0, shown / kPoseFullScaleDeg));
        positionPoseThumb(i);
    }
}

void MainWindow::pushAlert(int index, int level) {
    ++alertsToday_;
    const int clamped = std::min(3, std::max(1, level));
    ++levelCounts_[clamped];

    /* every alert is kept with its own timestamp; the chart scrolls over them */
    const QTime now = QTime::currentTime();
    AlertRecord record;
    record.level = clamped;
    record.state = index;
    record.hour = now.hour();
    record.minute = now.minute();
    alerts_.push_back(record);

    if (historyFollow_)
        historyOffset_ = std::max(0, int(alerts_.size()) - kHistorySlots);

    updateHistory();
}

void MainWindow::scrollHistory(int deltaSlots) {
    if (alerts_.empty())
        return;

    const int maxOffset = std::max(0, int(alerts_.size()) - kHistorySlots);
    historyOffset_ = std::min(maxOffset, std::max(0, historyOffset_ + deltaSlots));
    historyFollow_ = (historyOffset_ == maxOffset);
    updateHistory();
}

void MainWindow::updateHistory() {
    if (!history_)
        return;

    const int total = int(alerts_.size());
    const int maxOffset = std::max(0, total - kHistorySlots);
    historyOffset_ = std::min(historyOffset_, maxOffset);

    std::vector<HistoryChart::Slot> bars;
    bars.reserve(kHistorySlots);
    for (int i = 0; i < kHistorySlots; ++i) {
        HistoryChart::Slot slot;
        const int index = historyOffset_ + i;
        if (index < total) {
            slot.used = true;
            slot.level = alerts_[static_cast<size_t>(index)].level;
            slot.state = alerts_[static_cast<size_t>(index)].state;
            slot.hour = alerts_[static_cast<size_t>(index)].hour;
            slot.minute = alerts_[static_cast<size_t>(index)].minute;
        }
        bars.push_back(slot);
    }
    history_->setSlots(bars);

    if (lowCountLabel_)
        lowCountLabel_->setText(QStringLiteral("LOW %1").arg(levelCounts_[1]));
    if (medCountLabel_)
        medCountLabel_->setText(QStringLiteral("MEDIUM %1").arg(levelCounts_[2]));
    if (highCountLabel_)
        highCountLabel_->setText(QStringLiteral("HIGH %1").arg(levelCounts_[3]));
}

QImage MainWindow::drawOverlay(const QImage& base, const DMSResult_t& results) const {
    if (base.isNull())
        return base;

    QImage output = base.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    QPainter painter(&output);
    painter.setRenderHint(QPainter::Antialiasing, true);

    const double penWidth = std::max(2.0, base.width() / 320.0);
    const auto box = [&](const cv::Rect& rect, const QColor& color) {
        painter.setPen(QPen(color, penWidth));
        painter.setBrush(Qt::NoBrush);
        painter.drawRoundedRect(QRectF(rect.x, rect.y, rect.width, rect.height), 6, 6);
    };

    for (const auto& rect : results.persons)
        box(rect, QColor("#22c55e"));
    for (const auto& rect : results.calls)
        box(rect, QColor("#f59e0b"));
    for (const auto& rect : results.smokings)
        box(rect, QColor("#ef4444"));
    for (const auto& rect : results.masks)
        box(rect, QColor("#3b82f6"));

    painter.setPen(Qt::NoPen);
    painter.setBrush(QColor(56, 189, 248, 170));
    for (size_t i = 0; i + 1 < results.face_keys.size(); i += 2)
        painter.drawEllipse(QPointF(results.face_keys[i], results.face_keys[i + 1]),
                            penWidth * 1.1, penWidth * 1.1);

    painter.end();
    return output;
}
