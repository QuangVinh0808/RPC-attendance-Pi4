#include <chrono>
#include <cstdlib>
#include <iostream>
#include <string>

#include <opencv2/highgui.hpp>
#include <opencv2/imgproc.hpp>
#include <opencv2/objdetect/face.hpp>
#include <opencv2/videoio.hpp>

cv::Mat extractEmbedding(cv::FaceRecognizerSF& recognizer,
                         const cv::Mat& image,
                         const cv::Mat& face)
{
    cv::Mat alignedFace;
    cv::Mat embedding;

    // Can chinh mat bang 5 diem moc ma YuNet tra ve.
    recognizer.alignCrop(image, face, alignedFace);
    recognizer.feature(alignedFace, embedding);
    return embedding;
}

int main()
{
    if (!std::getenv("DISPLAY") && !std::getenv("WAYLAND_DISPLAY")) {
        std::cerr << "Hay chay chuong trinh tu Terminal tren Desktop cua Pi.\n";
        return 1;
    }

    const char* detectorPath = "models/face_detection_yunet_2023mar.onnx";
    const char* recognizerPath = "models/face_recognition_sface_2021dec.onnx";
    const cv::Size detectionSize(640, 360);
    cv::Ptr<cv::FaceDetectorYN> faceDetector;
    cv::Ptr<cv::FaceRecognizerSF> faceRecognizer;

    try {
        faceDetector = cv::FaceDetectorYN::create(detectorPath, "", detectionSize);
        faceRecognizer = cv::FaceRecognizerSF::create(recognizerPath, "");
    } catch (const cv::Exception& error) {
        std::cerr << "Khong nap duoc model YuNet hoac SFace. Kiem tra thu muc models/.\n";
        std::cerr << error.what() << '\n';
        return 1;
    }

    // Lay anh 1920 x 1080 tu camera CSI, yeu cau 30 FPS.
    const char* cameraPipeline =
        "libcamerasrc ! "
        "video/x-raw,format=NV12,colorimetry=bt709,width=1920,height=1080,framerate=30/1 ! "
        "videoconvert ! video/x-raw,format=BGR ! "
        "appsink max-buffers=1 drop=true sync=false";

    cv::VideoCapture camera(cameraPipeline, cv::CAP_GSTREAMER);
    if (!camera.isOpened()) {
        std::cerr << "Khong mo duoc camera. Hay kiem tra camera va GStreamer.\n";
        return 1;
    }

    const char* windowName = "Camera Pi 4";
    cv::namedWindow(windowName, cv::WINDOW_NORMAL);
    cv::setWindowProperty(windowName, cv::WND_PROP_FULLSCREEN, cv::WINDOW_FULLSCREEN);
    std::cout << "Nhan S de trich xuat dac trung, Q hoac Esc de thoat.\n";

    cv::Mat frame;
    cv::Mat resizedFrame;
    cv::Mat faces;
    double fps = 0.0;

    while (true) {
        const auto startTime = std::chrono::steady_clock::now();

        if (!camera.read(frame) || frame.empty()) {
            std::cerr << "Khong doc duoc anh tu camera.\n";
            return 1;
        }

        // Thu nho anh truoc khi dua vao YuNet.
        cv::resize(frame, resizedFrame, detectionSize);
        faceDetector->detect(resizedFrame, faces);

        const float scaleX = static_cast<float>(frame.cols) / resizedFrame.cols;
        const float scaleY = static_cast<float>(frame.rows) / resizedFrame.rows;

        for (int i = 0; i < faces.rows; ++i) {
            const float* face = faces.ptr<float>(i);

            // Doi toa do khung tu anh nho ve anh goc.
            cv::Rect faceBox(
                cvRound(face[0] * scaleX),
                cvRound(face[1] * scaleY),
                cvRound(face[2] * scaleX),
                cvRound(face[3] * scaleY)
            );

            cv::rectangle(frame, faceBox, cv::Scalar(0, 255, 0), 2);
        }

        // Hien FPS cua vong lap truoc vi vong hien tai chua ket thuc.
        const std::string fpsText = fps > 0.0
            ? cv::format("FPS: %.1f", fps)
            : "FPS: --";
        cv::putText(frame, fpsText, cv::Point(30, 50), cv::FONT_HERSHEY_SIMPLEX,
                    1.2, cv::Scalar(0, 255, 0), 2);
        cv::imshow(windowName, frame);

        int key = cv::waitKey(1);
        if (key == 'q' || key == 'Q' || key == 27) {
            break;
        }

        if (key == 's' || key == 'S') {
            if (faces.rows != 1) {
                std::cout << "Can dung 1 khuon mat. Hien co "
                          << faces.rows << " khuon mat." << std::endl;
            } else {
                try {
                    // Dung anh nho vi toa do cua YuNet nam tren anh nay.
                    const cv::Mat embedding =
                        extractEmbedding(*faceRecognizer, resizedFrame, faces.row(0));
                    std::cout << "So chieu embedding: " << embedding.total() << '\n'
                              << embedding << std::endl;
                } catch (const cv::Exception& error) {
                    std::cerr << "Khong trich xuat duoc dac trung: " << error.what() << '\n';
                }
            }
        }

        const auto endTime = std::chrono::steady_clock::now();
        const double elapsedSeconds =
            std::chrono::duration<double>(endTime - startTime).count();
        fps = elapsedSeconds > 0.0 ? 1.0 / elapsedSeconds : 0.0;
    }

    camera.release();
    cv::destroyWindow(windowName);
    return 0;
}
