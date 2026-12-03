#ifndef RPC_CONTROLLER_H
#define RPC_CONTROLLER_H

#include <string>
#include <nlohmann/json.hpp>
#include "../camera/camera.h"
#include "../face/face_recognizer.h"
#include "../face/face_detector.h"

class RPCController {
private:
    nlohmann::json getDeviceStatus();
    nlohmann::json registerUser(const nlohmann::json& infoUser);
    nlohmann::json checkAttendance();
    nlohmann::json getAttendanceLogs();
    nlohmann::json listUsers();
    nlohmann::json deleteUser(const nlohmann::json& params);

    Camera& camera;
    FaceDetector& faceDetector;
    FaceRecognizer& faceRecognizer;
    std::string databasePath;
    double faceMatchThreshold;
public:
    RPCController(Camera& camera, FaceDetector& faceDetector, FaceRecognizer& faceRecognizer);
    nlohmann::json handleRequest(const nlohmann::json& request);
};


#endif // RPC_CONTROLLER_H
