# Python RPC client

Client dùng thư viện chuẩn Python, không cần cài thêm package. Camera và xử lý
khuôn mặt chạy trên Raspberry Pi. Client sử dụng `protocol/protocol.py` có sẵn.

Chạy các lệnh sau **từ thư mục gốc Operating_System**, thay IP ví dụ bằng IP của Pi:

```powershell
python -m client.client --host 192.168.1.100 --method getDeviceStatus
python -m client.client --host 192.168.1.100 --port 5000 --method extractFaceFeature --output feature.json
python -m client.client --help
```

Pi phải đang chạy server và truy cập được qua mạng. `extractFaceFeature` yêu cầu
camera Pi thấy đúng một khuôn mặt. Lệnh chỉ in tên model và số chiều embedding;
`--output` lưu toàn bộ result dưới dạng JSON UTF-8. Thư mục cha phải tồn tại và
file đích phải là file mới (không ghi đè dữ liệu đã có).

`--timeout` mặc định 5 giây cho mỗi thao tác socket, không phải giới hạn tổng
thời gian của lời gọi. Mỗi request mở kết nối mới và không tự động retry.

Sử dụng trong Python, từ môi trường có thư mục gốc dự án trên đường dẫn import:

```python
from client.client import call_rpc, RPCError, RPCProtocolError

try:
    result = call_rpc("192.168.1.100", 5000, "getDeviceStatus", timeout=5.0)
    print(result)
except RPCError as error:
    print(f"Server: {error.code}: {error.message}")
except RPCProtocolError as error:
    print(f"Sai giao thức: {error}")
except OSError as error:
    print(f"Lỗi kết nối hoặc timeout: {error}")
```

Mã thoát CLI: `0` thành công, `1` lỗi RPC/kết nối/giao thức/lưu file,
`2` sai tham số, `130` khi người dùng nhấn Ctrl+C.

Kiểm thử bằng TCP server giả lập trên máy cục bộ, không cần Pi hay camera:

```powershell
python -B -m unittest discover -s tests -p test_client.py -v
```
