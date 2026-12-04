#pragma once
/* camera_worker.h — DMS camera capture module (QObject + dedicated thread)
 *
 * Captures frames in a worker thread from a source:
 *   - empty string -> auto-scan /dev/video* for the first working camera
 *   - otherwise     -> treat as an image or video file path
 * It writes BGR frames into a shared FrameHub for the algorithm thread to pull
 * the "latest frame", and emits RGB QImage previews to the UI thread.
 */
#include <QImage>
#include <QObject>
#include <opencv2/core.hpp>
#include <opencv2/videoio.hpp>

#include <atomic>
#include <memory>
#include <mutex>
#include <string>
#include <thread>

/* Cross-thread "latest frame only" cache: the capture thread overwrites the
 * newest frame; the algorithm thread pulls whatever is latest. */
class FrameHub {
public:
    void publish(std::shared_ptr<cv::Mat> frame) {
        std::lock_guard<std::mutex> lock(mtx_);
        latest_ = std::move(frame);
    }
    std::shared_ptr<cv::Mat> takeLatest() {
        std::lock_guard<std::mutex> lock(mtx_);
        return latest_;
    }

private:
    std::mutex mtx_;
    std::shared_ptr<cv::Mat> latest_;
};

class CameraWorker : public QObject {
    Q_OBJECT
public:
    explicit CameraWorker(const std::string& source,
                          std::shared_ptr<FrameHub> hub,
                          QObject* parent = nullptr);
    ~CameraWorker() override;

    bool isRunning() const;

public slots:
    void start();   // start capture (spawns its own thread)
    void stop();    // stop and join the thread

signals:
    /* RGB preview frame (same size as the inference frame, so overlay boxes
     * share the same coordinate space). */
    void previewReady(const QImage& image);
    void captureError(const QString& message);
    void sourceOpened(const QString& sourceId, const QString& displayName, bool stillImage);

private:
    void runLoop();
    bool openSource(cv::VideoCapture& capture, std::string& error);
    bool readFrame(cv::VideoCapture& capture, cv::Mat& frame);

    std::string source_;
    std::shared_ptr<FrameHub> hub_;
    std::atomic<bool> running_{false};
    std::thread thread_;

    /* Members below are only touched inside the capture thread. */
    cv::Mat stillImage_;
    cv::Mat pendingFrame_;
    bool pendingReady_ = false;
    bool isStillImage_ = false;
    bool stillImageRead_ = false;
    std::string sourceId_;
    std::string displayName_;
};