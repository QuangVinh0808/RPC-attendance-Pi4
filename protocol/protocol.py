import json
import struct

MAX_MESSAGE_SIZE = 1024 * 1024


def _recv_exact(sock, size):
    data = bytearray()
    while len(data) < size:
        chunk = sock.recv(size - len(data))
        if not chunk:
            raise ConnectionError("Ket noi dong truoc khi du lieu duoc nhan het !")
        data.extend(chunk)
    return bytes(data)


def send_message(sock, message):
    payload = json.dumps(message, ensure_ascii=False, allow_nan=False).encode("utf-8")
    if not 0 < len(payload) <= MAX_MESSAGE_SIZE:
        raise ValueError("Lỗi kích thước massage")
    sock.sendall(struct.pack("!I", len(payload)) + payload)


def receive_message(sock):
    (size,) = struct.unpack("!I", _recv_exact(sock, 4))
    if not 0 < size <= MAX_MESSAGE_SIZE:
        raise ValueError("Lỗi kích thước massage")
    message = json.loads(_recv_exact(sock, size).decode("utf-8"))
    if not isinstance(message, dict):
        raise ValueError("Message phải là một Json")
    return message
