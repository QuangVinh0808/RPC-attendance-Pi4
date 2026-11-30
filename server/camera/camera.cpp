#include "camera.h"

#include <string>

Camera::Camera(int width, int height, int fps) : height(height), width(width), fps(fps) {
    open();
}

Camera::~Camera() {
    close();
}

bool Camera::open() {
    if (!camera.isOpened()) {
        std::string cameraPipeline = "libcamerasrc ! "
                                     "video/x-raw,format=NV12,colorimetry=bt709,width=" + std::to_string(width) +
                                     ",height=" + std::to_string(height) + ",framerate=" + std::to_string(fps) + "/1 ! "
                                     "videoconvert ! video/x-raw,format=BGR ! "
                                     "appsink max-buffers=1 drop=true sync=false";
        camera.open(cameraPipeline, cv::CAP_GSTREAMER);
    }
    return camera.isOpened();
}

void Camera::close() {
    if (camera.isOpened()) {
        camera.release();
    }
}

bool Camera::isOpened() {
    return camera.isOpened();
}

bool Camera::read(cv::Mat& frame) {
    frame.release();
    if (!camera.isOpened()) {
        return false;
    }

    return camera.read(frame) && !frame.empty();
}
