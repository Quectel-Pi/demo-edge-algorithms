#include "dms_algorithm.h"

#include <QThread>
#include <chrono>
#include <cstdlib>
#include <limits.h>
#include <unistd.h>
#include <vector>

namespace {

std::vector<char> mutableString(const std::string& value) {
    std::vector<char> result(value.begin(), value.end());
    result.push_back('\0');
    return result;
}

bool resolveProjectModel(const std::string& projectRoot, const std::string& modelPath,
                         std::vector<char>& resolved, std::string& error) {
    char canonicalPath[PATH_MAX];
    if (realpath(modelPath.c_str(), canonicalPath) == nullptr) {
        error = "Cannot resolve DMS model inside DMS_Driver_Monitor: " + modelPath;
        return false;
    }
    const std::string canonicalModel(canonicalPath);
    if (canonicalModel.compare(0, projectRoot.size(), projectRoot) != 0 ||
        canonicalModel.size() <= projectRoot.size() ||
        canonicalModel[projectRoot.size()] != '/') {
        error = "DMS model resolves outside DMS_Driver_Monitor: " + modelPath;
        return false;
    }
    resolved = mutableString(canonicalModel);
    return true;
}

}  // namespace

DmsAlgorithm::DmsAlgorithm(std::shared_ptr<FrameHub> hub, QObject* parent)
    : QObject(parent), hub_(std::move(hub)), m_initialized(false) {}

DmsAlgorithm::~DmsAlgorithm() {
    shutdown();
}

bool DmsAlgorithm::isInitialized() const {
    return m_initialized;
}

QString DmsAlgorithm::lastError() const {
    return lastError_;
}

void DmsAlgorithm::start() {
    if (thread_.joinable()) {
        return;
    }
    running_.store(true);
    thread_ = std::thread([this] { runLoop(); });
}

void DmsAlgorithm::shutdown() {
    running_.store(false);
    if (thread_.joinable()) {
        thread_.join();
    }
}

void DmsAlgorithm::setDetectionEnabled(bool enabled) {
    enabled_.store(enabled);
}

void DmsAlgorithm::runLoop() {
    /* Initialization runs inside this thread so the UI is never blocked. */
    {
        std::string error;
        if (!initializeFromEnvironment(error)) {
            lastError_ = QString::fromStdString(error);
            emit initializedChanged(false, lastError_);
            emit algorithmError(lastError_);
        } else {
            m_initialized = true;
            emit initializedChanged(true, QStringLiteral("DMS algorithm ready"));
        }
    }

    if (!m_initialized) {
        /* Initialization failed: keep the thread alive only until shutdown. */
        while (running_.load()) {
            QThread::msleep(100);
        }
        return;
    }

    auto lastInferTime = std::chrono::steady_clock::now();
    bool hasLastInfer = false;

    while (running_.load()) {
        if (!enabled_.load()) {
            /* Parked: drop any pending frame so detection resumes fresh. */
            lastProcessed_.reset();
            QThread::msleep(30);
            continue;
        }

        std::shared_ptr<cv::Mat> latest = hub_ ? hub_->takeLatest() : nullptr;
        if (latest && latest != lastProcessed_) {
            lastProcessed_ = latest;
            PersonStatus_t status;
            DMSResult_t results;
            double inferenceMs = 0.0;
            std::string error;
            if (!infer(*latest, status, results, inferenceMs, error)) {
                lastError_ = QString::fromStdString(error);
                emit algorithmError(lastError_);
                continue;
            }
            const auto now = std::chrono::steady_clock::now();
            const double fps = hasLastInfer
                ? 1.0 / std::chrono::duration<double>(now - lastInferTime).count()
                : 0.0;
            lastInferTime = now;
            hasLastInfer = true;
            emit resultReady(status, results, fps, inferenceMs);
        } else {
            QThread::msleep(10);
        }
    }

    if (m_initialized) {
        m_engine.uinit();
        m_initialized = false;
    }
}

bool DmsAlgorithm::initializeFromEnvironment(std::string& error) {
    const char* authCodeEnv = std::getenv("DMS_AUTH_CODE");
    const char* appIdEnv = std::getenv("DMS_APP_ID");
    if (authCodeEnv == nullptr || *authCodeEnv == '\0' ||
        appIdEnv == nullptr || *appIdEnv == '\0') {
        error = "Set DMS_AUTH_CODE and DMS_APP_ID in .env before running.";
        return false;
    }

    char* appIdEnd = nullptr;
    const long appIdValue = std::strtol(appIdEnv, &appIdEnd, 10);
    if (appIdEnd == appIdEnv || *appIdEnd != '\0' ||
        appIdValue <= 0 || appIdValue > 2147483647L) {
        error = "DMS_APP_ID must be a positive integer.";
        return false;
    }

    char workingDirectory[PATH_MAX];
    char canonicalRoot[PATH_MAX];
    if (getcwd(workingDirectory, sizeof(workingDirectory)) == nullptr ||
        realpath(workingDirectory, canonicalRoot) == nullptr) {
        error = "Cannot resolve DMS_Driver_Monitor root directory.";
        return false;
    }
    const std::string projectRoot(canonicalRoot);
    const std::string modelRoot = projectRoot + "/sdk/model/rknn/RK3576/";
    const char* licenseEnv = std::getenv("DMS_LICENSE_FILE");
    const std::string licenseFile = licenseEnv != nullptr
        ? licenseEnv : projectRoot + "/.runtime/dms_license.ini";
    if (!resolveProjectModel(projectRoot, modelRoot + "yolo11n_q_3576_enc.rknn", m_yoloModel, error) ||
        !resolveProjectModel(projectRoot, modelRoot + "call_q_3576_enc.rknn", m_callModel, error) ||
        !resolveProjectModel(projectRoot, modelRoot + "faceland_q_3576_enc.rknn", m_faceModel, error) ||
        !resolveProjectModel(projectRoot, modelRoot + "head_q_3576_enc.rknn", m_headModel, error)) {
        return false;
    }
    m_licensePath = mutableString(licenseFile);
    m_authCode = mutableString(authCodeEnv);

    const DMS_RES_CODE initCode = m_engine.init(
        m_yoloModel.data(), m_callModel.data(), m_faceModel.data(), m_headModel.data(),
        m_licensePath.data(), DEV_RK3576, m_authCode.data(), static_cast<int>(appIdValue));
    const int algorithmStatus = m_engine.get_status(0);
    const int authorizationStatus = m_engine.get_status(1);
    if (initCode != DMS_OK || algorithmStatus != DMS_OK || authorizationStatus != AUTH_OK) {
        error = "DMS initialization failed: init=" + std::to_string(static_cast<int>(initCode)) +
                " algorithm=" + std::to_string(algorithmStatus) +
                " authorization=" + std::to_string(authorizationStatus);
        return false;
    }

    m_engine.set_param(0.30f, 0.35f, 0.35f, 0.40f, 0.25f, 0.35f);
    JudgmentParams_t judgment;
    m_engine.set_judge_param(judgment);
    return true;
}

bool DmsAlgorithm::infer(const cv::Mat& frame, PersonStatus_t& status,
                         DMSResult_t& results, double& inferenceMs,
                         std::string& error) {
    if (!m_initialized) {
        error = "DMS algorithm is not initialized.";
        return false;
    }
    if (frame.empty() || frame.channels() != 3) {
        error = "DMS input must be a non-empty BGR image.";
        return false;
    }

    const auto start = std::chrono::steady_clock::now();
    const DMS_RES_CODE result = m_engine.inference(
        const_cast<unsigned char*>(frame.data),
        frame.rows, frame.cols, frame.channels(),
        status, results);
    const auto finish = std::chrono::steady_clock::now();
    inferenceMs = std::chrono::duration<double, std::milli>(finish - start).count();
    if (result != DMS_OK) {
        error = "DMS inference failed: " + std::to_string(static_cast<int>(result));
        return false;
    }
    return true;
}