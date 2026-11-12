#include <cstdlib>
#include <iostream>
#include <opencv2/highgui.hpp>
#include <opencv2/videoio.hpp>

int main()
{
    if (!std::getenv("DISPLAY") && !std::getenv("WAYLAND_DISPLAY")) {
        std::cerr << "Hay chay chuong trinh tu Terminal tren Desktop cua Pi.\n";
        return 1;
    }

    // Lay anh tu camera CSI, kich thuoc 1920 x 1080, yeu cau 30 FPS.
    const char* luong_camera =
        "libcamerasrc ! "
        "video/x-raw,format=NV12,colorimetry=bt709,width=1920,height=1080,framerate=30/1 ! "
        "videoconvert ! video/x-raw,format=BGR ! "
        "appsink max-buffers=1 drop=true sync=false";

    cv::VideoCapture camera(luong_camera, cv::CAP_GSTREAMER);
    if (!camera.isOpened()) {
        std::cerr << "Khong mo duoc camera. Hay kiem tra camera va GStreamer.\n";
        return 1;
    }

    const char* windowName = "Camera Pi 4";
    cv::namedWindow(windowName, cv::WINDOW_NORMAL);
    std::cout << "Nhan Q hoac Esc de thoat.\n";

    cv::Mat image;
    while (true) {
        // Doc va hien thi tung anh.
        if (!camera.read(image) || image.empty()) {
            std::cerr << "Khong doc duoc anh tu camera.\n";
            return 1;
        }

        cv::imshow(windowName, image);

        int phim = cv::waitKey(1);
        if (phim == 'q' || phim == 'Q' || phim == 27) {
            break;
        }
    }

    camera.release();
    cv::destroyWindow(windowName);
    return 0;
}
