# Quectel Pi Algorithm Demos

[English](README.md) | [简体中文](README_zh.md)

This repository is dedicated to AI edge-algorithm demos for Quectel Pi. It provides runnable examples and integration references for developers. Each subdirectory is an independent demo with its own source code, build and run scripts, and documentation.

### Demos

| Directory | Demo | Documentation |
| --- | --- | --- |
| [`face_project`](face_project/README.md) | Face recognition | Camera and local-image recognition, including face registration. |
| [`facial_attributes_project`](facial_attributes_project/README.md) | Facial attributes | Multi-face emotion, age and gender prediction with annotated JPG and JSON export. |
| [`gesture_project`](gesture_project/README.md) | Gesture recognition | Hand detection and gesture classification from a camera or local image. |
| [`helmet_project`](helmet_project/README.md) | Helmet detection | Person and head detection with helmet-wearing classification (person / no helmet / helmet worn) from a camera, local video or image, with annotated, TXT, JSON and LabelMe export. |
| [`human_segmentation_project`](human_segmentation_project/README.md) | Human segmentation | Human foreground contour extraction from a camera, local video or image, with contour, white-background and original views, and PNG, TXT, JSON and LabelMe polygon export. |
| [`maskdet_project`](maskdet_project/README.md) | Mask detection | Mask-wearing detection (correct / no mask / incorrect) from a camera or local image, with annotated, TXT, JSON and LabelMe export. |
| [`ocr_project`](ocr_project/README.md) | OCR text recognition | Text detection and recognition from a camera or local image, with annotated, TXT, JSON and LabelMe export. |
| [`posture_detection_project`](posture_detection_project/README.md) | Posture detection | Human keypoint based sitting-posture detection (cheek support, head bowing, unbalanced shoulders) with real-time preview. |
| [`ans_project`](ans_project/README.md) | Audio Denoising | Real-time audio capture and frame-by-frame denoising; stationary noise suppression + non-stationary noise suppression; supports WAV export. |
| [`asr_project`](asr_project/README.md) | Speech Recognition | Real-time streaming speech recognition; displays recognized Chinese characters in real time. |
| [`kws_project`](kws_project/README.md) | Keyword Spotting | Streaming wake-word detection; supports multiple editable wake words; keeps a history of wake-ups. |
| [`tts_project`](tts_project/README.md) | Speech Synthesis | Chinese speech synthesis from input text; output through the speaker; supports WAV export. |
| [`DMS_Driver_Monitor`](DMS_Driver_Monitor/README.md) | Driver Monitoring System | Real-time monitoring of driver posture, alerts in hazardous states, with a 24-hour alert history retained. |


Follow the README in each demo directory for its device setup, SDK requirements, build, and run instructions. SDKs, proprietary runtime libraries, models, and device authorization materials are not included in this repository. Obtain them through authorized channels, and do not commit authorization data or sensitive biometric data.

## Reporting Issues

If you encounter any issues during use, please submit technical inquiries on the [Quectel Official Forum](https://forumschinese.quectel.com/c/quectel-pi/58). Our technical support team will respond promptly. Feel free to submit Issues and Pull Requests to improve this project.