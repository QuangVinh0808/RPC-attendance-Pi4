#include <arpa/inet.h>
#include <cerrno>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <iostream>
#include <poll.h>
#include <stdexcept>
#include <string>
#include <sys/socket.h>
#include <unistd.h>

#include <nlohmann/json.hpp>

using Json = nlohmann::json;
using Clock = std::chrono::steady_clock;
constexpr std::uint32_t maxMessageSize = 1024 * 1024;

class Socket
{
public:
    explicit Socket(int descriptor) : fd(descriptor) {}
    ~Socket() { if (fd >= 0) close(fd); }
    Socket(const Socket&) = delete;
    Socket& operator=(const Socket&) = delete;

    int fd;
};

void transferExact(int fd, void* buffer, std::size_t size, bool sending, Clock::time_point deadline)
{
    auto* bytes = static_cast<char*>(buffer);
    std::size_t offset = 0;

    while (offset < size) {
        const auto remaining = std::chrono::duration_cast<std::chrono::milliseconds>(deadline - Clock::now());
        if (remaining.count() <= 0) {
            throw std::runtime_error("Het thoi gian truyen du lieu");
        }

        pollfd event{fd, static_cast<short>(sending ? POLLOUT : POLLIN), 0};
        const int ready = poll(&event, 1, static_cast<int>(remaining.count()));
        if (ready < 0 && errno == EINTR) continue;
        if (ready <= 0) {
            throw std::runtime_error("Socket timeout hoac poll bi loi");
        }

        const ssize_t count = sending
            ? send(fd, bytes + offset, size - offset, MSG_NOSIGNAL | MSG_DONTWAIT)
            : recv(fd, bytes + offset, size - offset, MSG_DONTWAIT);
        if (count < 0 && (errno == EINTR || errno == EAGAIN || errno == EWOULDBLOCK)) {
            continue;
        }
        if (count <= 0) {
            throw std::runtime_error("Ket noi dong hoac truyen du lieu bi loi");
        }
        offset += static_cast<std::size_t>(count);
    }
}

Json receiveMessage(int fd)
{
    const auto deadline = Clock::now() + std::chrono::seconds(3);
    std::uint32_t networkSize = 0;
    transferExact(fd, &networkSize, sizeof(networkSize), false, deadline);
    const std::uint32_t size = ntohl(networkSize);
    if (size == 0 || size > maxMessageSize) {
        throw std::runtime_error("Kich thuoc message khong hop le");
    }

    std::string payload(size, '\0');
    transferExact(fd, payload.data(), payload.size(), false, deadline);
    return Json::parse(payload);
}

void sendMessage(int fd, const Json& message)
{
    std::string payload = message.dump();
    if (payload.empty() || payload.size() > maxMessageSize) {
        throw std::runtime_error("Kich thuoc message khong hop le");
    }

    const auto deadline = Clock::now() + std::chrono::seconds(3);
    std::uint32_t networkSize = htonl(static_cast<std::uint32_t>(payload.size()));
    transferExact(fd, &networkSize, sizeof(networkSize), true, deadline);
    transferExact(fd, payload.data(), payload.size(), true, deadline);
}

int createListener(int port)
{
    const int fd = socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0);
    if (fd < 0) throw std::runtime_error("Khong tao duoc socket");

    const int enabled = 1;
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_port = htons(static_cast<std::uint16_t>(port));
    address.sin_addr.s_addr = htonl(INADDR_ANY);

    if (setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &enabled, sizeof(enabled)) < 0 ||
        bind(fd, reinterpret_cast<sockaddr*>(&address), sizeof(address)) < 0 ||
        listen(fd, 8) < 0) {
        const std::string message = std::strerror(errno);
        close(fd);
        throw std::runtime_error("Khong mo duoc port: " + message);
    }
    return fd;
}

using RPCHandler = std::function<Json(const std::string&)>;

Json dispatchRequest(const Json& request, const RPCHandler& handler)
{
    Json response = {{"id", nullptr}};
    if (request.is_object() && request.contains("id")) {
        response["id"] = request["id"];
    }

    if (!request.is_object() || !request.contains("id") || !request["id"].is_string() ||
        !request.contains("method") || !request["method"].is_string() ||
        !request.contains("params") || !request["params"].is_object() ||
        !request["params"].empty()) {
        response["error"] = {{"code", "INVALID_REQUEST"},
                             {"message", "Can id, method va params la object rong"}};
        return response;
    }

    try {
        response["result"] = handler(request["method"].get<std::string>());
    } catch (const std::exception& error) {
        response["error"] = {{"code", "RPC_FAILED"}, {"message", error.what()}};
    }
    return response;
}

// Moi frame xu ly toi da 1 client. Moi ket noi mang 1 request va 1 response.
void serveOneClient(int listener, const RPCHandler& handler)
{
    const int fd = accept4(listener, nullptr, nullptr, SOCK_CLOEXEC | SOCK_NONBLOCK);
    if (fd < 0) {
        if (errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR) {
            std::cerr << "Accept bi loi: " << std::strerror(errno) << '\n';
        }
        return;
    }

    Socket client(fd);
    try {
        Json response;
        try {
            response = dispatchRequest(receiveMessage(client.fd), handler);
        } catch (const Json::parse_error&) {
            response = {{"id", nullptr},
                        {"error", {{"code", "INVALID_JSON"}, {"message", "JSON khong hop le"}}}};
        }
        sendMessage(client.fd, response);
    } catch (const std::exception& error) {
        std::cerr << "Ket noi RPC: " << error.what() << '\n';
    }
}

#include <csignal>
#include <opencv2/highgui.hpp>
#include <opencv2/imgproc.hpp>
#include <opencv2/objdetect/face.hpp>
#include <opencv2/videoio.hpp>

volatile std::sig_atomic_t stopRequested = 0;

void requestStop(int)
{
    stopRequested = 1;
}

cv::Mat extractEmbedding(cv::FaceRecognizerSF& recognizer,
                         const cv::Mat& image, const cv::Mat& face)
{
    cv::Mat alignedFace;
    cv::Mat embedding;
    recognizer.alignCrop(image, face, alignedFace);
    recognizer.feature(alignedFace, embedding);
    return embedding.clone();
}

int main(int argc, char* argv[])
{
    bool headless = false;
    int port = 5000;

    try {
        for (int i = 1; i < argc; ++i) {
            const std::string argument = argv[i];
            if (argument == "--headless") {
                headless = true;
            } else if (argument == "--port" && i + 1 < argc) {
                const std::string value = argv[++i];
                std::size_t parsed = 0;
                port = std::stoi(value, &parsed);
                if (parsed != value.size() || port < 1 || port > 65535) {
                    throw std::runtime_error("Port phai nam trong 1..65535");
                }
            } else {
                throw std::runtime_error("Cach dung: ./server [--headless] [--port 5000]");
            }
        }

        if (!headless && !std::getenv("DISPLAY") && !std::getenv("WAYLAND_DISPLAY")) {
            throw std::runtime_error("Hay chay tren Desktop Pi hoac them --headless");
        }

        const cv::Size detectionSize(640, 360);
        auto detector = cv::FaceDetectorYN::create(
            "models/face_detection_yunet_2023mar.onnx", "", detectionSize);
        auto recognizer = cv::FaceRecognizerSF::create(
            "models/face_recognition_sface_2021dec.onnx", "");

        const char* cameraPipeline =
            "libcamerasrc ! "
            "video/x-raw,format=NV12,colorimetry=bt709,width=1920,height=1080,framerate=30/1 ! "
            "videoconvert ! video/x-raw,format=BGR ! "
            "appsink max-buffers=1 drop=true sync=false";

        cv::VideoCapture camera(cameraPipeline, cv::CAP_GSTREAMER);
        if (!camera.isOpened()) throw std::runtime_error("Khong mo duoc camera");

        Socket listener(createListener(port));
        std::signal(SIGINT, requestStop);
        std::signal(SIGTERM, requestStop);
        const char* windowName = "Camera Pi 4";
        if (!headless) {
            cv::namedWindow(windowName, cv::WINDOW_NORMAL);
            cv::setWindowProperty(windowName, cv::WND_PROP_FULLSCREEN, cv::WINDOW_FULLSCREEN);
        }

        std::cout << "RPC dang lang nghe tai 0.0.0.0:" << port << std::endl;
        std::cout << "Nhan S de trich xuat, Q/Esc hoac Ctrl+C de thoat." << std::endl;

        cv::Mat frame, resizedFrame, faces;
        double fps = 0.0;
        while (!stopRequested) {
            const auto startTime = Clock::now();
            if (!camera.read(frame) || frame.empty()) {
                throw std::runtime_error("Khong doc duoc frame");
            }
            cv::resize(frame, resizedFrame, detectionSize);
            detector->detect(resizedFrame, faces);

            // Ca ban phim va RPC dung cung anh va ham trich xuat.
            const RPCHandler handler = [&](const std::string& method) -> Json {
                if (method == "getDeviceStatus") {
                    return {{"device", "Raspberry Pi 4"}, {"camera_ready", true},
                            {"face_count", faces.rows}, {"fps", fps},
                            {"frame_width", frame.cols}, {"frame_height", frame.rows},
                            {"methods", {"getDeviceStatus", "extractFaceFeature"}}};
                }
                if (method == "extractFaceFeature") {
                    if (faces.rows != 1) {
                        throw std::runtime_error("Can dung 1 khuon mat. Hien co " +
                                                 std::to_string(faces.rows));
                    }
                    const cv::Mat embedding =
                        extractEmbedding(*recognizer, resizedFrame, faces.row(0));
                    if (embedding.empty() || embedding.type() != CV_32FC1 ||
                        !cv::checkRange(embedding)) {
                        throw std::runtime_error("Embedding khong hop le");
                    }

                    Json values = Json::array();
                    const cv::Mat row = embedding.reshape(1, 1);
                    for (int i = 0; i < row.cols; ++i) {
                        values.push_back(row.at<float>(0, i));
                    }
                    return {{"model", "sface_2021dec"}, {"dimensions", values.size()},
                            {"embedding", values}};
                }
                throw std::runtime_error("Khong co method: " + method);
            };
            serveOneClient(listener.fd, handler);

            if (!headless) {
                const float scaleX = static_cast<float>(frame.cols) / resizedFrame.cols;
                const float scaleY = static_cast<float>(frame.rows) / resizedFrame.rows;
                for (int i = 0; i < faces.rows; ++i) {
                    const float* face = faces.ptr<float>(i);
                    cv::Rect faceBox(cvRound(face[0] * scaleX), cvRound(face[1] * scaleY),
                                     cvRound(face[2] * scaleX), cvRound(face[3] * scaleY));
                    cv::rectangle(frame, faceBox, cv::Scalar(0, 255, 0), 2);
                }
                const std::string text = fps > 0.0 ? cv::format("FPS: %.1f", fps) : "FPS: --";
                cv::putText(frame, text, cv::Point(30, 50), cv::FONT_HERSHEY_SIMPLEX,
                            1.2, cv::Scalar(0, 255, 0), 2);
                cv::imshow(windowName, frame);
                const int key = cv::waitKey(1);
                if (key == 'q' || key == 'Q' || key == 27) break;
                if (key == 's' || key == 'S') {
                    try {
                        std::cout << handler("extractFaceFeature").dump(2) << std::endl;
                    } catch (const std::exception& error) {
                        std::cerr << error.what() << '\n';
                    }
                }
            }

            const double elapsedSeconds =
                std::chrono::duration<double>(Clock::now() - startTime).count();
            fps = elapsedSeconds > 0.0 ? 1.0 / elapsedSeconds : 0.0;
        }
        if (!headless) cv::destroyAllWindows();
    } catch (const std::exception& error) {
        std::cerr << "Server: " << error.what() << '\n';
        return 1;
    }
    return 0;
}
