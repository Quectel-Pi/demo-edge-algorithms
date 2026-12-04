#include "camera_worker.h"

#include <QThread>
#include <opencv2/imgcodecs.hpp>
#include <opencv2/imgproc.hpp>
#include <opencv2/videoio.hpp>

#include <algorithm>
#include <string>
#include <vector>

namespace {

bool normalizeBgr(cv::Mat& frame) {
    if (frame.empty()) {
        return false;
    }
    if (frame.channels() == 4) {
        cv::cvtColor(frame, frame, cv::COLOR_BGRA2BGR);
    } else if (frame.channels() == 1) {
        cv::cvtColor(frame, frame, cv::COLOR_GRAY2BGR);
    } else if (frame.channels() != 3) {
        return false;
    }
    if (!frame.isContinuous()) {
        frame = frame.clone();
    }
    return true;
}

/* BGR -> RGB QImage. .copy() performs a deep copy so the image is safe to pass
 * across threads. No resize: keeps the same coordinate space as the inference
 * frame so detection boxes overlay 1:1. */
QImage matToQImage(const cv::Mat& src) {
    if (src.empty()) {
        return {};
    }
    cv::Mat rgb;
    if (src.channels() == 3) {
        cv::cvtColor(src, rgb, cv::COLOR_BGR2RGB);
    } else if (src.channels() == 1) {
        cv::cvtColor(src, rgb, cv::COLOR_GRAY2RGB);
    } else {
        return {};
    }
    return QImage(rgb.data, rgb.cols, rgb.rows,
                  static_cast<int>(rgb.step), QImage::Format_RGB888).copy();
}

}  // namespace

CameraWorker::CameraWorker(const std::string& source,
                           std::shared_ptr<FrameHub> hub,
                           QObject* parent)
    : QObject(parent), source_(source), hub_(std::move(hub)) {}

CameraWorker::~CameraWorker() {
    stop();
}

bool CameraWorker::isRunning() const {
    return running_.load();
}

void CameraWorker::start() {
    if (thread_.joinable()) {
        return;
    }
    running_.store(true);
    thread_ = std::thread([this] { runLoop(); });
}

void CameraWorker::stop() {
    running_.store(false);
    if (thread_.joinable()) {
        thread_.join();
    }
}

bool CameraWorker::openSource(cv::VideoCapture& capture, std::string& error) {
    capture.release();
    stillImage_.release();
    pendingFrame_.release();
    pendingReady_ = false;
    isStillImage_ = false;
    stillImageRead_ = false;
    sourceId_.clear();
    displayName_.clear();

    if (source_.empty()) {
        std::vector<cv::String> cameras;
        cv::glob("/dev/video*", cameras, false);
        std::sort(cameras.begin(), cameras.end());

        for (const cv::String& cameraPath : cameras) {
            if (!capture.open(cameraPath)) {
                continue;
            }
            cv::Mat firstFrame;
            if (!capture.read(firstFrame) || !normalizeBgr(firstFrame)) {
                capture.release();
                continue;
            }
            pendingFrame_ = firstFrame;
            pendingReady_ = true;
            sourceId_ = cameraPath;
            displayName_ = "Camera " +
                cameraPath.substr(cameraPath.find_last_of('/') + 1);
            return true;
        }

        error = "No working camera was found under /dev/video*. Check camera "
                "connection and current user permissions.";
        return false;
    }

    stillImage_ = cv::imread(source_, cv::IMREAD_COLOR);
    if (!stillImage_.empty()) {
        isStillImage_ = true;
        sourceId_ = source_;
        displayName_ = "Image input";
        return true;
    }

    capture.open(source_);
    if (!capture.isOpened()) {
        error = "Cannot open input file: " + source_ +
                ". Check the video or image path.";
        return false;
    }
    sourceId_ = source_;
    displayName_ = "Video input";
    return true;
}

bool CameraWorker::readFrame(cv::VideoCapture& capture, cv::Mat& frame) {
    if (pendingReady_) {
        frame = pendingFrame_;
        pendingFrame_.release();
        pendingReady_ = false;
        return true;
    }
    if (isStillImage_) {
        if (stillImageRead_) {
            return false;
        }
        frame = stillImage_;
        stillImageRead_ = true;
        return normalizeBgr(frame);
    }
    if (!capture.read(frame) || frame.empty()) {
        return false;
    }
    return normalizeBgr(frame);
}

void CameraWorker::runLoop() {
    cv::VideoCapture capture;
    bool opened = false;

    while (running_.load()) {
        if (!opened) {
            std::string error;
            if (!openSource(capture, error)) {
                emit captureError(QString::fromStdString(error));
                QThread::msleep(1000);
                continue;
            }
            opened = true;
            emit sourceOpened(QString::fromStdString(sourceId_),
                              QString::fromStdString(displayName_),
                              isStillImage_);
        }

        cv::Mat frame;
        if (!readFrame(capture, frame)) {
            if (isStillImage_) {
                break;  // the single image has been emitted once
            }
            emit captureError(QStringLiteral("Failed to read a frame from the input"));
            QThread::msleep(50);
            continue;
        }

        auto bgr = std::make_shared<cv::Mat>(frame.clone());
        if (hub_) {
            hub_->publish(bgr);
        }
        emit previewReady(matToQImage(frame));

        if (isStillImage_) {
            break;  // still images are emitted only once
        }
    }
}