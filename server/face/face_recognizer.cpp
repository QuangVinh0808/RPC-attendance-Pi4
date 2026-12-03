#include "face_recognizer.h"

FaceRecognizer::FaceRecognizer(const std::string& modelPath) {
    recognizer = cv::FaceRecognizerSF::create(modelPath, "");
}
double FaceRecognizer::compareFeature(const cv::Mat& feature1, const cv::Mat& feature2){
    return recognizer->match(feature1, feature2, cv::FaceRecognizerSF::FR_COSINE);
}

cv::Mat FaceRecognizer::alignedFace(const cv::Mat& frame, const cv::Mat& face){
    cv::Mat alignedFace;
    recognizer->alignCrop(frame, face, alignedFace);
    return alignedFace;
}

cv::Mat FaceRecognizer::extractFeature(const cv::Mat& alignedFace){
    cv::Mat faceFeature;
    recognizer->feature(alignedFace, faceFeature);
    return faceFeature;
}
