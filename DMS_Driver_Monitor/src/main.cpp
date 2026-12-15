#include <QApplication>
#include <QMetaType>
#include <QStyleFactory>

#include <cstdlib>
#include <cstring>
#include <iostream>
#include <limits.h>
#include <string>
#include <unistd.h>

#include "dms_algorithm.h"
#include "main_window.h"
#include "camera_worker.h"

namespace {

void printUsage() {
    std::cout
        << "Usage: DMS_Driver_Monitor [--video FILE | --image FILE]\n"
        << "  (no argument)      first working camera under /dev/video*\n"
        << "  --video FILE       play a video file\n"
        << "  --image FILE       process a single image file\n";
}

}  // namespace

int main(int argc, char** argv) {
    /* Register the SDK structs as metatypes before any cross-thread (queued)
     * signal/slot connection is established. */
    qRegisterMetaType<PersonStatus_t>("PersonStatus_t");
    qRegisterMetaType<DMSResult_t>("DMSResult_t");

    std::string inputPath;
    for (int i = 1; i < argc; ++i) {
        const std::string arg(argv[i]);
        if (arg == "--help" || arg == "-h") {
            printUsage();
            return 0;
        }
        if ((arg == "--video" || arg == "--image") && i + 1 < argc) {
            inputPath = argv[++i];
            continue;
        }
        std::cerr << "Unknown or incomplete argument: " << arg << '\n';
        return 2;
    }

    /* DmsAlgorithm locates models relative to the current working directory,
     * so resolve the project root and chdir into it (same as the original). */
    char workingDirectory[PATH_MAX];
    char canonicalRoot[PATH_MAX];
    if (getcwd(workingDirectory, sizeof(workingDirectory)) == nullptr ||
        realpath(workingDirectory, canonicalRoot) == nullptr) {
        std::cerr << "Cannot determine DMS_Driver_Monitor working directory.\n";
        return 2;
    }
    const std::string projectRoot(canonicalRoot);
    if (access((projectRoot + "/sdk/include/DMSEngine.h").c_str(), R_OK) != 0) {
        std::cerr << "Run DMS_Driver_Monitor from the DMS_Driver_Monitor root directory.\n";
        return 2;
    }
    if (chdir(projectRoot.c_str()) != 0) {
        std::cerr << "Cannot enter DMS_Driver_Monitor root directory.\n";
        return 2;
    }

    QApplication app(argc, argv);
    app.setStyle(QStyleFactory::create(QStringLiteral("Fusion")));

    MainWindow window(QString::fromStdString(inputPath));
    window.startPipe();
    window.show();

    return app.exec();
}