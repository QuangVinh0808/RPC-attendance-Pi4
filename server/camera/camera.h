#ifndef CAMERA_H
#define CAMERA_H

#include <opencv2/opencv.hpp>
#include <opencv2/videoio.hpp>

class Camera {
private:
    int height;
    int width;
    int fps;
    cv::VideoCapture camera;
public:
    Camera(int width = 1920, int height = 1080, int fps = 30);
    ~Camera();
    bool isOpened();
    bool open();
    void close();
    bool read(cv::Mat& frame);

};

#endif // CAMERA_H
