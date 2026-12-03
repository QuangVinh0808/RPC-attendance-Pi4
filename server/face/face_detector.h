#ifndef FACE_DETECTOR
#define FACE_DETECTOR

#include <string>
#include <opencv2/core.hpp>
#include <opencv2/objdetect/face.hpp>

class FaceDetector{
private:
    cv::Ptr<cv::FaceDetectorYN> detector;
    cv::Size inputSize;
public:
    FaceDetector(
        const std::string& modelPath,
        cv::Size inputSize = cv::Size(640, 360),
        float scoreThreshold = 0.9f,
        float nmsThreshold = 0.3f
    );
    cv::Mat detect(const cv::Mat& frame);
    cv::Size getInputSize() const { return inputSize; }
};

#endif //FACE_DETECTOR
