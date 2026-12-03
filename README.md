***Đồ án môn học Hệ điều hành***

# Sinh viên thực hiện: Đinh Quang Vinh & Đinh Ngọc Hoàng

*Giảng viên hướng dấn: TS. Bùi Tiến Cường*

# 1. Mục tiêu
Tìm hiểu và triển khai cơ chế RPC (Remote Procedure Call) giữa hai máy chạy các hệ điều hành khác nhau. Nhóm xây dựng hệ thống chấm công khuôn mặt đơn giản, gồm client Python trên Windows và server C++ trên Raspberry Pi 4 chạy Linux.

Client gọi các hàm trên Pi thông qua TCP socket. Server nhận yêu cầu, thực hiện xử lý và gửi kết quả về client.

# 2. Kiến trúc hệ thống

Hệ thống gồm hai thành phần:

- Laptop Windows: chạy giao diện PySide6 và RPC client Python.
- Raspberry Pi 4: chạy RPC server C++, kết nối camera, xử lý khuôn mặt và lưu dữ liệu CSV.

# 3. Cấu trúc thư mục
```text
RPC-attendance-Pi4/
├── gui_client.py                  # Giao diện PySide6 trên laptop
├── rpc_client.py                  # Tạo request và gọi RPC tới Pi
├── requirements.txt               # Thư viện Python cần cài đặt
├── README.md                      # Giới thiệu và hướng dẫn chạy
│
├── protocol/
│   └── protocol.py                # Đóng gói và truyền nhận JSON phía Python
├── client/
|    └── client.py                  # test thử client gửi Pi
├── server/
│   ├── main.cpp                   # Khởi tạo và chạy vòng lặp server
│   │
│   ├── camera/
│   │   ├── camera.h
│   │   └── camera.cpp             # Mở, đọc ảnh và đóng camera
│   │
│   ├── face/
│   │   ├── face_detector.h
│   │   ├── face_detector.cpp      # Phát hiện khuôn mặt bằng YuNet
│   │   ├── face_recognizer.h
│   │   └── face_recognizer.cpp    # Căn chỉnh, trích xuất và so sánh đặc trưng
│   │
│   ├── network/
│   │   ├── tcp_server.h
│   │   └── tcp_server.cpp         # Tạo socket, lắng nghe và nhận kết nối
│   │
│   ├── rpc/
│   │   ├── protocol.h
│   │   ├── protocol.cpp           # Đóng gói và truyền nhận JSON phía C++
│   │   ├── rpc_controller.h
│   │   ├── rpc_controller.cpp     # Điều phối và thực hiện các phương thức RPC
│   │   ├── csv_utils.h
│   │   └── csv_utils.cpp          # Đọc và ghi trường dữ liệu CSV
│   │
│   └── models/
│       ├── face_detection_yunet_2023mar.onnx
│       └── face_recognition_sface_2021dec.onnx
│
├── database/
│   ├── database.csv               # Thông tin và đặc trưng khuôn mặt nhân viên
│   └── attendance.csv             # Lịch sử chấm công, tạo khi ghi lần đầu
```

# 4. Cách chạy chương trình
- Biên dịch chương trình trên Pi (server):
g++ -std=c++17 -O2 \
        server/main.cpp \
        server/camera/camera.cpp \
        server/face/face_detector.cpp \
        server/face/face_recognizer.cpp \
        server/network/tcp_server.cpp \
        server/rpc/protocol.cpp \
        server/rpc/csv_utils.cpp \
        server/rpc/rpc_controller.cpp \
        -o attendance_server \
        $(pkg-config --cflags --libs opencv4)

Sau đó chạy server: ./attendance_server

- Sau khi bật server thì bắt đầu chạy client:

    + Tạo môi trường ảo và cài requirements.txt
    + Kích hoạt môi trường ảo vừa tạo
    + Chạy lệnh: python gui_client.py


