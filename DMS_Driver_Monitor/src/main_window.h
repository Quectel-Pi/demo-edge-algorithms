#pragma once
/* main_window.h — DMS driver monitor dashboard (Qt Widgets, 1440x900 canvas)
 *
 * Layout follows the reference design: a painted scenic background (sky,
 * mountains, road and a car) with floating translucent cards for the driver
 * state, head pose and the cabin camera, a START / POSTURE / EXIT button row
 * and a 24 slot alert history chart along the bottom.
 *
 * Everything is written in 1440x900 design coordinates and scaled uniformly
 * when the window is resized, so the layout is pixel identical at the
 * reference resolution and keeps its proportions at any other size.
 *
 * The alert history starts empty and fills one slot at a time, left to right,
 * in the order anomalies are detected.
 */
#include <QImage>
#include <QMainWindow>
#include <QString>

#include <memory>
#include <QHash>
#include <vector>

#include "dms_algorithm.h"

class QCloseEvent;
class QFrame;
class QLabel;
class QResizeEvent;
class QTimer;
class QToolButton;
class AlertGlow;
class HistoryChart;
class ScenicCanvas;
class VideoView;

class PosturePanel;

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(const QString& source, QWidget* parent = nullptr);
    ~MainWindow() override;

    void startPipe();

private slots:
    void onPreview(const QImage& image);
    void onAlgorithmResult(const PersonStatus_t& status, const DMSResult_t& results,
                           double fps, double inferenceMs);
    void onAlgorithmStatus(bool ok, const QString& info);
    void onAlgorithmError(const QString& msg);
    void onCameraOpened(const QString& sourceId, const QString& displayName, bool stillImage);
    void onCameraError(const QString& msg);
    void onUiTimer();
    void onEngineButtonClicked();
    void onPostureButtonClicked();
    void onExitButtonClicked();

protected:
    void resizeEvent(QResizeEvent* event) override;
    void closeEvent(QCloseEvent* event) override;

private:
    struct LayoutItem {
        QWidget* widget = nullptr;
        QRect rect;
        int fontPx = 0;
        bool bold = false;
        int letterSpacing = 0;
    };

    struct AlertRecord {
        int level = 0;
        int state = -1;
        int hour = 0;
        int minute = 0;
    };

    void buildUi();
    void applyScale();
    void registerItem(QWidget* widget, const QRect& rect, int fontPx = 0, bool bold = false,
                      int letterSpacing = 0);
    QLabel* createLabel(const QRect& rect, const QString& text, int fontPx, bool bold,
                        const QString& color, int letterSpacing = 0, bool enlargeText = true);
    void createCard(const QRect& rect);
    void styleWidget(QWidget* widget, const QString& daySheet);
    void applyTheme(bool night);
    void refreshThemeButtons();

    void stopPipeline();
    void setEngineOn(bool on);
    void refreshEngineButton();

    bool stateActive(int index, const PersonStatus_t& status) const;
    void applyStabilizer(const PersonStatus_t& status);
    void updateDriverState();
    void updatePose(const DMSResult_t& results, bool ready);
    void positionPoseThumb(int index);
    void updateClock();

    void pushAlert(int index, int level);
    void updateHistory();
    void scrollHistory(int deltaSlots);

    QImage drawOverlay(const QImage& base, const DMSResult_t& results) const;
    void refreshPreview();

    static constexpr int kDesignWidth = 1440;
    static constexpr int kDesignHeight = 900;

    /* The SDK already applies its own frame window, so its flags arrive as
     * periodic pulses and counting video frames can never reach a vote
     * threshold. The judgment is therefore time based: an event must stay
     * detected for kHoldMs before it is reported, and pulses farther apart
     * than kGapMs belong to a new event. */
    static constexpr qint64 kHoldMs = 400;
    static constexpr qint64 kGapMs = 3000;
    static constexpr qint64 kLingerMs = 300;

    static constexpr int kStateCount = 8;
    static constexpr int kHistorySlots = 24;
    static constexpr double kPoseFullScaleDeg = 90.0;

    qint64 eventStartMs_[kStateCount] = {-1, -1, -1, -1, -1, -1, -1, -1};
    qint64 lastTrueMs_[kStateCount] = {-1, -1, -1, -1, -1, -1, -1, -1};
    qint64 alertStartMs_[kStateCount] = {-1, -1, -1, -1, -1, -1, -1, -1};
    bool qualified_[kStateCount] = {false, false, false, false, false, false, false, false};
    bool stabilized_[kStateCount] = {false, false, false, false, false, false, false, false};

    /* level 2/3 display latch, keeps the yellow wash and the full-screen alarm
     * from flickering; level 2 is raised without the confirmation delay */
    bool alarmShown_ = false;
    int alarmState_ = -1;
    int shownState_ = -1;
    int alertShownState_ = -1;
    qint64 alarmSinceMs_ = -1;
    qint64 alarmLostMs_ = -1;
    qint64 poseHoldMs_ = -1;

    ScenicCanvas* canvas_ = nullptr;
    VideoView* video_ = nullptr;
    HistoryChart* history_ = nullptr;

    QLabel* stateNameLabel_ = nullptr;
    QLabel* stateSubLabel_ = nullptr;
    QFrame* stateDotRing_ = nullptr;
    QFrame* stateDot_ = nullptr;

    QLabel* poseValueLabels_[3] = {nullptr, nullptr, nullptr};
    QWidget* poseThumb_[3] = {nullptr, nullptr, nullptr};
    double poseRatio_[3] = {0.0, 0.0, 0.0};
    double poseRaw_[3] = {0.0, 0.0, 0.0};
    double poseOffset_[3] = {0.0, 0.0, 0.0};

    QLabel* liveLabel_ = nullptr;
    QFrame* liveDot_ = nullptr;
    QLabel* clockLabel_ = nullptr;
    QLabel* dateLabel_ = nullptr;
    QLabel* lowCountLabel_ = nullptr;
    QLabel* medCountLabel_ = nullptr;
    QLabel* highCountLabel_ = nullptr;

    QToolButton* engineButton_ = nullptr;
    QToolButton* postureButton_ = nullptr;
    QToolButton* exitButton_ = nullptr;

    CameraWorker* camera_ = nullptr;
    DmsAlgorithm* algorithm_ = nullptr;
    std::shared_ptr<FrameHub> hub_;
    QString source_;

    bool engineOn_ = false;
    bool algorithmReady_ = false;
    QString algorithmNote_;

    QTimer* uiTimer_ = nullptr;
    QTimer* alertTimer_ = nullptr;
    AlertGlow* alertGlow_ = nullptr;
    double alertPhase_ = 0.0;
    bool nightMode_ = false;
    QHash<QWidget*, QString> themedSheets_;
    PosturePanel* posturePanel_ = nullptr;
    QToolButton* dayButton_ = nullptr;
    QToolButton* nightButton_ = nullptr;
    int autoNight_ = -1;
    int manualNight_ = -1;
    QImage lastPreview_;
    DMSResult_t lastResults_;
    bool hasResult_ = false;

    /* alert bookkeeping for the history chart */
    int alertsToday_ = 0;
    std::vector<AlertRecord> alerts_;
    int historyOffset_ = 0;
    bool historyFollow_ = true;
    int levelCounts_[4] = {0, 0, 0, 0};

    std::vector<LayoutItem> items_;
    double scale_ = 1.0;
    int offsetX_ = 0;
    int offsetY_ = 0;
};
