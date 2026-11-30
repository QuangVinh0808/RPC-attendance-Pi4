#include "face_detector.h"
#include <opencv2/imgproc.hpp>
FaceDetector::FaceDetector(const std::string& modelPath, cv::Size inputSize, float scoreThreshold, float nmsThreshold)
    : inputSize(inputSize) {
    detector = cv::FaceDetectorYN::create(modelPath, "", inputSize, scoreThreshold, nmsThreshold);
}

cv::Mat FaceDetector::detect(const cv::Mat& frame) {
    if(frame.empty()){
        return cv::Mat();
    }
    cv::Mat resizedFrame;
    cv::resize(frame, resizedFrame, inputSize);
    cv::Mat faces;
    detector->detect(resizedFrame, faces);
    return faces;
}