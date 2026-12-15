#pragma once
/* dms_algorithm.h — DMS SDK inference wrapper (QObject + dedicated thread)
 *
 * Initializes the 4 models and authorization in a worker thread, pulls the
 * "latest frame" from the FrameHub, runs inference, and emits PersonStatus_t /
 * DMSResult_t back to the UI thread via signals. The UI only depends on the
 * types exposed here; all SDK call details stay in this translation unit.
 */
#include <QMetaType>
#include <QObject>
#include <QString>
#include <opencv2/core.hpp>

#include <atomic>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#include "DMSEngine.h"
#include "camera_worker.h"   // FrameHub

/* Register the two SDK structs as metatypes for cross-thread (queued) signals. */
Q_DECLARE_METATYPE(PersonStatus_t)
Q_DECLARE_METATYPE(DMSResult_t)

class DmsAlgorithm : public QObject {
    Q_OBJECT
public:
    explicit DmsAlgorithm(std::shared_ptr<FrameHub> hub, QObject* parent = nullptr);
    ~DmsAlgorithm() override;

    void start();        // spawn the inference thread
    void shutdown();     // stop the thread and release SDK resources
    /* Engine switch: while disabled the loop idles and emits nothing, so the
     * vehicle can stay parked with the camera preview still running. */
    void setDetectionEnabled(bool enabled);

    bool isInitialized() const;
    QString lastError() const;

signals:
    void initializedChanged(bool ok, const QString& info);
    /* status = 8 behavior flags; results = boxes/keypoints/head pose
     * (coordinates in the original frame space). */
    void resultReady(const PersonStatus_t& status, const DMSResult_t& results,
                     double fps, double inferenceMs);
    void algorithmError(const QString& message);

private:
    void runLoop();
    bool initializeFromEnvironment(std::string& error);
    bool infer(const cv::Mat& frame, PersonStatus_t& status, DMSResult_t& results,
               double& inferenceMs, std::string& error);

    DMSEngine m_engine;
    bool m_initialized = false;
    std::vector<char> m_yoloModel;
    std::vector<char> m_callModel;
    std::vector<char> m_faceModel;
    std::vector<char> m_headModel;
    std::vector<char> m_licensePath;
    std::vector<char> m_authCode;

    std::shared_ptr<FrameHub> hub_;
    std::atomic<bool> running_{false};
    std::atomic<bool> enabled_{false};
    std::thread thread_;

    std::shared_ptr<cv::Mat> lastProcessed_;   // algorithm thread only
    QString lastError_;
};