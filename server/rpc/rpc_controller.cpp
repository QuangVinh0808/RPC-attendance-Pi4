#include "rpc_controller.h"
#include "csv_utils.h"

#include <cmath>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <vector>
#include <opencv2/imgproc.hpp>

#include <ctime>
#include <iomanip>
#include <limits>
#include <locale>
#include <sstream>

RPCController::RPCController(Camera& camera, FaceDetector& faceDetector, FaceRecognizer& faceRecognizer)
    : camera(camera), faceDetector(faceDetector), faceRecognizer(faceRecognizer) {
    databasePath = "database/database.csv";
    faceMatchThreshold = 0.363;
}

nlohmann::json RPCController::getDeviceStatus() {
    nlohmann::json status;
    status["Name device"] = "Pi 4";
    status["camera_ready"] = camera.isOpened();
    return status;
}

nlohmann::json RPCController::handleRequest(const nlohmann::json& request) {
    nlohmann::json response;
    response["id"] = nullptr;

    if (request.is_object() && request.contains("id")) {
        response["id"] = request["id"];
    }

    try {
        if (!request.is_object() || !request.contains("method") ||
            !request["method"].is_string()) {
            throw std::runtime_error("Request phai co method la chuoi");
        }

        std::string method = request["method"].get<std::string>();
        if (method == "getDeviceStatus") {
            response["result"] = getDeviceStatus();
        } else if (method == "registerUser") {
            if (!request.contains("params")) {
                throw std::runtime_error("Thieu thong tin user trong params");
            }
            response["result"] = registerUser(request["params"]);
        }else if (method == "checkAttendance"){
            response["result"] = checkAttendance();
        }else if(method == "getAttendanceLogs"){
            response["result"] = getAttendanceLogs();
        } else if (method == "listUsers") {
            response["result"] = listUsers();
        } else if (method == "deleteUser") {
            if (!request.contains("params")) {
                throw std::runtime_error("Thieu params de xoa nguoi dung");
            }
            response["result"] = deleteUser(request["params"]);
        }else {
            throw std::runtime_error("Khong co phuong thuc: " + method);
        }
    } catch (const std::exception& error) {
        response["error"]["code"] = "RPC_FAILED";
        response["error"]["message"] = error.what();
    }

    return response;
}

nlohmann::json RPCController::registerUser(const nlohmann::json& infoUser) {
    // 1. Kiem tra thong tin client gui len.
    if (!infoUser.is_object() || !infoUser.contains("userID") ||
        !infoUser.contains("name") || !infoUser.contains("age")) {
        throw std::runtime_error("Can truyen du userID, name va age");
    }
    if (!infoUser["userID"].is_string() || !infoUser["name"].is_string()) {
        throw std::runtime_error("userID va name phai la chuoi");
    }

    std::string userID = infoUser["userID"].get<std::string>();
    std::string name = infoUser["name"].get<std::string>();
    if (userID.find_first_not_of(" \t\r\n") == std::string::npos ||
        name.find_first_not_of(" \t\r\n") == std::string::npos) {
        throw std::runtime_error("userID va name khong duoc rong");
    }

    std::string age;
    if (infoUser["age"].is_string()) {
        age = infoUser["age"].get<std::string>();
    } else if (infoUser["age"].is_number_integer()) {
        age = infoUser["age"].dump();
    } else {
        throw std::runtime_error("age phai la so nguyen hoac chuoi so");
    }
    if (age.empty() || age.find_first_not_of("0123456789") != std::string::npos) {
        throw std::runtime_error("age phai la so nguyen khong am");
    }

    // doc database
    std::vector<std::vector<std::string>> users;
    bool hasData = false;
    bool needsNewline = false;
    if (std::filesystem::exists(databasePath)) {
        hasData = std::filesystem::file_size(databasePath) > 0;
    }

    if (hasData) {
        std::ifstream file(databasePath, std::ios::binary);
        if (!file.is_open()) {
            throw std::runtime_error("Khong mo duoc database de doc");
        }

        std::vector<std::string> row;
        readCSVRecord(file, row);
        std::vector<std::string> header = {"userID", "name", "age", "feature"};
        if (row != header) {
            throw std::runtime_error("Header database khong dung dinh dang");
        }

        while (readCSVRecord(file, row)) {
            if (row.size() == 1 && row[0].empty()) {
                continue;
            }
            if (row.size() != 4 || row[0].empty()) {
                throw std::runtime_error("Database co dong du lieu bi loi");
            }
            if (row[0] == userID) {
                throw std::runtime_error("userID da ton tai: " + userID);
            }
            users.push_back(row);
        }
        file.clear();
        file.seekg(-1, std::ios::end);
        char lastCharacter;
        if (!file.get(lastCharacter)) {
            throw std::runtime_error("Khong doc duoc cuoi file database");
        }
        needsNewline = lastCharacter != '\n' && lastCharacter != '\r';
    }

    // 3. Lay anh va yeu cau chi co mot khuon mat.
    cv::Mat frame;
    if (!camera.read(frame) || frame.empty()) {
        throw std::runtime_error("Khong doc duoc camera");
    }

    cv::Mat resizedFrame;
    cv::resize(frame, resizedFrame, faceDetector.getInputSize());
    cv::Mat faces = faceDetector.detect(resizedFrame);
    if (faces.rows != 1) {
        throw std::runtime_error("Can dung 1 khuon mat. Hien co " +
                                 std::to_string(faces.rows));
    }

    cv::Mat aligned = faceRecognizer.alignedFace(resizedFrame, faces.row(0));
    cv::Mat feature = faceRecognizer.extractFeature(aligned).clone();
    if (feature.empty() || feature.type() != CV_32FC1 ||
        !cv::checkRange(feature) || cv::norm(feature) == 0) {
        throw std::runtime_error("Dac trung khuon mat khong hop le");
    }
    feature = feature.reshape(1, 1);

    // So sanh voi tung khuon mat da luu trong database.
    for (std::size_t i = 0; i < users.size(); i++) {
        nlohmann::json savedFeature = nlohmann::json::parse(users[i][3]);
        std::vector<float> values = savedFeature.get<std::vector<float>>();

        if (values.size() != feature.total()) {
            throw std::runtime_error("Dac trung trong database sai kich thuoc");
        }

        cv::Mat oldFeature(1, feature.cols, CV_32FC1);
        for (int j = 0; j < oldFeature.cols; j++) {
            oldFeature.at<float>(0, j) = values[j];
        }
        if (!cv::checkRange(oldFeature) || cv::norm(oldFeature) == 0) {
            throw std::runtime_error("Dac trung trong database bi loi");
        }

        double score = faceRecognizer.compareFeature(feature, oldFeature);
        if (!std::isfinite(score)) {
            throw std::runtime_error("Khong so sanh duoc khuon mat");
        }
        if (score >= faceMatchThreshold) {
            throw std::runtime_error("Khuon mat da dang ky voi userID: " + users[i][0]);
        }
    }

    // Khong trung ID va khuon mat thi them user vao cuoi file.
    nlohmann::json featureData = nlohmann::json::array();
    for (int i = 0; i < feature.cols; i++) {
        featureData.push_back(feature.at<float>(0, i));
    }

    std::filesystem::create_directories("database");
    std::ofstream file(databasePath, std::ios::binary | std::ios::app);
    if (!file.is_open()) {
        throw std::runtime_error("Khong mo duoc database de ghi");
    }
    if (!hasData) {
        file << "userID,name,age,feature\n";
    }
    if (needsNewline) {
        file << '\n';
    }
    file << escapeCSV(userID) << "," << escapeCSV(name) << ","
         << escapeCSV(age) << "," << escapeCSV(featureData.dump()) << "\n";
    file.close();
    if (file.fail()) {
        throw std::runtime_error("Ghi database that bai");
    }

    nlohmann::json result;
    result["success"] = true;
    result["userID"] = userID;
    result["name"] = name;
    result["age"] = age;
    return result;
}

nlohmann::json RPCController::checkAttendance(){
    // Doc trong database
    std::ifstream database(databasePath, std::ios::binary);
    if (!database.is_open()) {
        throw std::runtime_error("Khong mo duoc database de cham cong");
    }

    std::vector<std::string> row;
    std::vector<std::string> expectedHeader = {
        "userID", "name", "age", "feature"
    };

    if (!readCSVRecord(database, row) || row != expectedHeader) {
        throw std::runtime_error("Header database khong dung dinh dang");
    }

    std::vector<std::vector<std::string>> users;

    while (readCSVRecord(database, row)) {
        if (row.size() == 1 && row[0].empty()) {
            continue;
        }

        if (row.size() != 4 || row[0].empty() || row[1].empty()) {
            throw std::runtime_error("Database co dong du lieu bi loi");
        }

        users.push_back(row);
    }

    if (users.empty()) {
        throw std::runtime_error("Chua co nguoi dung nao dang ky");
    }
    //Lay cam
    cv::Mat frame;
    if(!camera.read(frame) || frame.empty()){
        throw std::runtime_error("Khong doc duoc camera !");
    }

    cv::Mat resizeFrame;
    cv::resize(frame, resizeFrame, faceDetector.getInputSize());
    cv::Mat faces = faceDetector.detect(resizeFrame);

    if(faces.rows != 1){
        throw std::runtime_error( "Can dung 1 khuon mat. Hien co " + std::to_string(faces.rows));
    }

    cv::Mat aligned = faceRecognizer.alignedFace( resizeFrame, faces.row(0));
    cv::Mat feature = faceRecognizer.extractFeature(aligned).clone();

    if (feature.empty() || feature.type() != CV_32FC1 || !cv::checkRange(feature) || cv::norm(feature) == 0) {
        throw std::runtime_error("Dac trung khuon mat khong hop le");
    }

    feature = feature.reshape(1, 1);

    //Tim nguoi
    int bestIndex = -1;
    double bestScore = std::numeric_limits<double>::lowest();

    for(std::size_t i = 0; i < users.size(); i++){
        nlohmann::json savedFeature = nlohmann::json::parse(users[i][3]);
        std::vector<float> values = savedFeature.get<std::vector <float>>();
        if(values.size() != feature.total()){
            throw std::runtime_error("Du lieu sai kich thuoc");
        }

        cv::Mat oldFeature(1, feature.cols, CV_32FC1);
        for (int j = 0; j < oldFeature.cols; j++) {
            oldFeature.at<float>(0, j) = values[j];
        }

        if (!cv::checkRange(oldFeature) || cv::norm(oldFeature) == 0) {
            throw std::runtime_error(
                "Dac trung trong database bi loi"
            );
        }
        double score = faceRecognizer.compareFeature(feature, oldFeature);
        if (!std::isfinite(score)) {
            throw std::runtime_error("Khong so sanh duoc khuon mat");
        }

        if (score > bestScore) {
            bestScore = score;
            bestIndex = static_cast<int>(i);
        }
    }

    if (bestIndex == -1 || bestScore < faceMatchThreshold) {
        return {
            {"success", false},
            {"code", "UNKNOWN_FACE"},
            {"message", "Khong nhan dien duoc nguoi dung"},
            {"score", bestScore},
            {"threshold", faceMatchThreshold}
        };
    }

    const std::string& userID = users[bestIndex][0];
    const std::string& name = users[bestIndex][1];

    std::time_t now = std::time(nullptr);
    if (now == static_cast<std::time_t>(-1)) {
        throw std::runtime_error("Khong lay duoc thoi gian he thong");
    }

    std::tm utcTime{};
    if (gmtime_r(&now, &utcTime) == nullptr) {
        throw std::runtime_error("Khong chuyen doi duoc thoi gian");
    }

    std::ostringstream timeStream;
    timeStream << std::put_time(&utcTime, "%Y-%m-%dT%H:%M:%SZ" );
    if (!timeStream) {
        throw std::runtime_error("Khong dinh dang duoc thoi gian");
    }
    std::string attendanceTime = timeStream.str();

    //Ghi vao data
    std::string attendancePath = "database/attendance.csv";
    bool hasData = false;
    bool needsNewline = false;

    if (std::filesystem::exists(attendancePath)) {
        hasData = std::filesystem::file_size(attendancePath) > 0;
    }

        if (hasData) {
        std::ifstream file(attendancePath, std::ios::binary);
        if (!file.is_open()) {
            throw std::runtime_error("Khong mo duoc lich su cham cong");
        }

        std::vector<std::string> header = {
            "userID", "name", "time_utc", "score"
        };

        if (!readCSVRecord(file, row) || row != header) {
            throw std::runtime_error(
                "Header lich su cham cong khong dung dinh dang"
            );
        }

        // Tim lan cham cong gan nhat cua nguoi vua nhan dien.
        bool foundPreviousAttendance = false;
        std::time_t lastAttendance = 0;
        std::string lastAttendanceText;

        while (readCSVRecord(file, row)) {
            if (row.size() == 1 && row[0].empty()) {
                continue;
            }

            if (row.size() != 4) {
                throw std::runtime_error(
                    "Lich su cham cong co dong sai dinh dang"
                );
            }
            if (row[0] != userID) continue;
            std::tm savedTime{};
            std::istringstream timeParser(row[2]);

            timeParser >> std::get_time( &savedTime, "%Y-%m-%dT%H:%M:%SZ");
            if (timeParser.fail()) {
                throw std::runtime_error(
                    "Thoi gian trong lich su cham cong bi loi"
                );
            }

            if (timeParser.peek() != std::char_traits<char>::eof()) {
                throw std::runtime_error(
                    "Thoi gian trong lich su co ky tu thua"
                );
            }
            std::time_t savedTimestamp = timegm(&savedTime);
            if (savedTimestamp == static_cast<std::time_t>(-1)) {
                throw std::runtime_error(
                    "Khong chuyen doi duoc thoi gian da luu"
                );
            }
            std::ostringstream normalizedTime;
            normalizedTime << std::put_time(
                &savedTime, "%Y-%m-%dT%H:%M:%SZ"
            );

            if (normalizedTime.str() != row[2]) {
                throw std::runtime_error(
                    "Ngay gio trong lich su khong hop le"
                );
            }

            if (!foundPreviousAttendance ||
                savedTimestamp > lastAttendance) {
                foundPreviousAttendance = true;
                lastAttendance = savedTimestamp;
                lastAttendanceText = row[2];
            }
        }

        const long long cooldownSeconds = 20LL * 60 * 60; // 20 tieng

        if (foundPreviousAttendance) {
            double elapsedSeconds = std::difftime(now, lastAttendance);

            if (elapsedSeconds < 0) {
                throw std::runtime_error(
                    "Gio he thong dang som hon lan cham cong da luu"
                );
            }
            if (elapsedSeconds < cooldownSeconds) {
                long long remainingSeconds =
                    cooldownSeconds -
                    static_cast<long long>(elapsedSeconds);
                return {
                    {"success", false},
                    {"code", "ATTENDANCE_COOLDOWN"},
                    {"message",
                     "Ban da cham cong !"},
                    {"userID", userID},
                    {"name", name},
                    {"lastAttendance", lastAttendanceText},
                    {"retryAfterSeconds", remainingSeconds}
                };
            }
        }

        file.clear();
        file.seekg(-1, std::ios::end);

        char lastCharacter;
        if (!file.get(lastCharacter)) {
            throw std::runtime_error(
                "Khong doc duoc cuoi file cham cong"
            );
        }

        needsNewline = lastCharacter != '\n' && lastCharacter != '\r';
    }

    //Ghi ket qua vao CSV.
    std::filesystem::create_directories("database");
    std::ofstream file(
        attendancePath, std::ios::binary | std::ios::app
    );

    if (!file.is_open()) {
        throw std::runtime_error("Khong mo duoc file de ghi cham cong");
    }

    // Bao dam so thap phan dung dau cham.
    file.imbue(std::locale::classic());

    if (!hasData) {
        file << "userID,name,time_utc,score\n";
    }

    if (needsNewline) {
        file << '\n';
    }

    file << escapeCSV(userID) << ","
         << escapeCSV(name) << ","
         << escapeCSV(attendanceTime) << ","
         << std::setprecision(
                std::numeric_limits<double>::max_digits10
            )
         << bestScore << "\n";

    file.close();

    if (file.fail()) {
        throw std::runtime_error("Ghi cham cong that bai");
    }
    return {
        {"success", true},
        {"code", "ATTENDANCE_RECORDED"},
        {"userID", userID},
        {"name", name},
        {"age", users[bestIndex][2]},
        {"time", attendanceTime},
        {"score", bestScore}
    };

}
nlohmann::json RPCController::getAttendanceLogs() {
    std::string attendancePath = "database/attendance.csv";
    nlohmann::json records = nlohmann::json::array();

    if (!std::filesystem::exists(attendancePath)) {
        return {
            {"success", true},
            {"total", 0},
            {"records", records}
        };
    }

    std::ifstream file(attendancePath, std::ios::binary);
    if (!file.is_open()) {
        throw std::runtime_error(
            "Khong mo duoc lich su cham cong"
        );
    }

    std::vector<std::string> row;
    if (!readCSVRecord(file, row)) {
        return {
            {"success", true},
            {"total", 0},
            {"records", records}
        };
    }
    std::vector<std::string> expectedHeader = {
        "userID", "name", "time_utc", "score"
    };

    if (row != expectedHeader) {
        throw std::runtime_error(
            "Header lich su cham cong khong dung dinh dang"
        );
    }

    while (readCSVRecord(file, row)) {
        if (row.size() == 1 && row[0].empty()) {
            continue; // bo qua header
        }

        if (row.size() != 4 ||
            row[0].empty() ||
            row[1].empty() ||
            row[2].empty()) {
            throw std::runtime_error(
                "Lich su cham cong co dong du lieu bi loi"
            );
        }

        std::istringstream scoreParser(row[3]);
        scoreParser.imbue(std::locale::classic());

        double score;
        if (!(scoreParser >> score) || !std::isfinite(score)) {
            throw std::runtime_error(
                "Diem nhan dien trong lich su khong hop le"
            );
        }

        scoreParser >> std::ws;

        if (!scoreParser.eof()) {
            throw std::runtime_error(
                "Diem nhan dien co ky tu khong hop le"
            );
        }
        records.push_back({
            {"userID", row[0]},
            {"name", row[1]},
            {"time", row[2]},
            {"score", score}
        });
    }
    return {
        {"success", true},
        {"total", records.size()},
        {"records", records}
    };
}

nlohmann::json RPCController::listUsers(){
    nlohmann::json users = nlohmann::json::array();
    if (!std::filesystem::exists(databasePath)) {
        return {
            {"success", true},
            {"total", 0},
            {"users", users}
        };
    }
    std::ifstream file(databasePath, std::ios::binary);
    if (!file.is_open()) {
        throw std::runtime_error("Khong mo duoc database");
    }

    std::vector<std::string> row;
    if (!readCSVRecord(file, row)) {
        return {
            {"success", true},
            {"total", 0},
            {"users", users}
        };
    }

    std::vector<std::string> expectedHeader = {
        "userID", "name", "age", "feature"
    };
    if (row != expectedHeader) {
        throw std::runtime_error(
            "Header database khong dung dinh dang"
        );
    }

    while (readCSVRecord(file, row)) {
        if (row.size() == 1 && row[0].empty()) {
            continue;
        }

        if (row.size() != 4 ||
            row[0].empty() ||
            row[1].empty()) {
            throw std::runtime_error(
                "Database co dong du lieu bi loi"
            );
        }

        users.push_back({
            {"userID", row[0]},
            {"name", row[1]},
            {"age", row[2]}
        });
    }

    return {
        {"success", true},
        {"total", users.size()},
        {"users", users}
    };

}

nlohmann::json RPCController::deleteUser(const nlohmann::json& params) {
    if (!params.is_object() ||
        !params.contains("userID") ||
        !params["userID"].is_string()) {
        throw std::runtime_error(
            "Can truyen userID la chuoi trong params"
        );
    }

    std::string userID = params["userID"].get<std::string>();
    if (userID.find_first_not_of(" \t\r\n") == std::string::npos) {
        throw std::runtime_error("userID khong duoc rong");
    }

    if (!std::filesystem::exists(databasePath)) {
        return {
            {"success", false},
            {"code", "USER_NOT_FOUND"},
            {"message", "Khong tim thay nguoi dung"},
            {"userID", userID}
        };
    }

    std::ifstream file(databasePath, std::ios::binary);

    if (!file.is_open()) {
        throw std::runtime_error("Khong mo duoc database");
    }

    std::vector<std::string> row;

    if (!readCSVRecord(file, row)) {
        return {
            {"success", false},
            {"code", "USER_NOT_FOUND"},
            {"message", "Khong tim thay nguoi dung"},
            {"userID", userID}
        };
    }
    std::vector<std::string> expectedHeader = {
        "userID", "name", "age", "feature"
    };

    if (row != expectedHeader) {
        throw std::runtime_error(
            "Header database khong dung dinh dang"
        );
    }

    bool found = false;
    std::string deletedName;
    std::vector<std::vector<std::string>> remainingUsers;

    while (readCSVRecord(file, row)) {
        if (row.size() == 1 && row[0].empty()) {
            continue;
        }

        if (row.size() != 4 ||
            row[0].empty() ||
            row[1].empty()) {
            throw std::runtime_error(
                "Database co dong du lieu bi loi"
            );
        }

        if (row[0] == userID) {
            found = true;
            deletedName = row[1];

            // Khong dua nguoi can xoa vao danh sach giu lai.
            continue;
        }

        remainingUsers.push_back(row);
    }

    file.close();

    if (!found) {
        return {
            {"success", false},
            {"code", "USER_NOT_FOUND"},
            {"message", "Khong tim thay nguoi dung"},
            {"userID", userID}
        };
    }

    std::string temporaryPath = databasePath + ".tmp";

    try {
        std::ofstream output(
            temporaryPath,
            std::ios::binary | std::ios::trunc
        );

        if (!output.is_open()) {
            throw std::runtime_error(
                "Khong mo duoc file database tam"
            );
        }

        output << "userID,name,age,feature\n";

        for (std::size_t i = 0; i < remainingUsers.size(); i++) {
            const std::vector<std::string>& user =
                remainingUsers[i];

            output << escapeCSV(user[0]) << ","
                   << escapeCSV(user[1]) << ","
                   << escapeCSV(user[2]) << ","
                   << escapeCSV(user[3]) << "\n";
        }

        output.close();

        if (output.fail()) {
            throw std::runtime_error(
                "Ghi database tam that bai"
            );
        }

        std::filesystem::rename(temporaryPath, databasePath);
    } catch (...) {
        std::error_code cleanupError;
        std::filesystem::remove(temporaryPath, cleanupError);
        throw;
    }

    return {
        {"success", true},
        {"code", "USER_DELETED"},
        {"message", "Da xoa nguoi dung"},
        {"userID", userID},
        {"name", deletedName}
    };
}