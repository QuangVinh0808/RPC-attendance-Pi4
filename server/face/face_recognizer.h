#ifndef FACE_RECOGNIZER
#define FACE_RECOGNIZER

#include <string>
#include <opencv2/core.hpp>
#include <opencv2/objdetect/face.hpp>

class FaceRecognizer{
private:
    cv::Ptr<cv::FaceRecognizerSF> recognizer;
public:
    explicit FaceRecognizer(const std::string& modelPath);
    cv::Mat extractFeature(const cv::Mat& alignedFace);
    cv::Mat alignedFace(const cv::Mat& frame, const cv::Mat& face);
    double compareFeature(const cv::Mat& feature1, const cv::Mat& feature2);
};


#endif //FACE_RECOGNIZER