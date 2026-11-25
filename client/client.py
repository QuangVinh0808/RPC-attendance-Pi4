"""Run from the project root: python -m client.client --host <PI_IP> --method <METHOD>."""

import argparse
import json
import math
import socket
import sys
import uuid
from pathlib import Path

from protocol.protocol import receive_message, send_message


METHODS = ("getDeviceStatus", "extractFaceFeature")


class RPCProtocolError(Exception):
    """The response does not follow the project's RPC protocol."""


class RPCError(Exception):
    """An error returned by the remote server."""

    def __init__(self, code, message):
        self.code = code
        self.message = message
        super().__init__(f"{code}: {message}")


def call_rpc(host, port, method, timeout=5.0):
    """Call one remote method and return its result dictionary.

    Each call opens a new TCP connection, as required by server.cpp.
    timeout applies to socket operations, not the entire end-to-end call.
    Raises RPCError for remote failures, RPCProtocolError for invalid replies,
    OSError/TimeoutError for connection failures, and ValueError for bad inputs.
    """
    if not isinstance(host, str) or not host.strip():
        raise ValueError("Host không được để trống.")
    if type(port) is not int or not 1 <= port <= 65535:
        raise ValueError("Port phải nằm trong khoảng 1..65535.")
    if method not in METHODS:
        raise ValueError(f"Method phải là một trong: {', '.join(METHODS)}.")
    if (isinstance(timeout, bool) or not isinstance(timeout, (int, float))
            or not math.isfinite(timeout) or timeout <= 0):
        raise ValueError("Timeout phải là số hữu hạn lớn hơn 0.")

    request_id = str(uuid.uuid4())
    request = {"id": request_id, "method": method, "params": {}}
    with socket.create_connection((host.strip(), port), timeout=timeout) as sock:
        send_message(sock, request)
        try:
            response = receive_message(sock)
        except ValueError as exc:
            raise RPCProtocolError(f"Không đọc được message hợp lệ: {exc}") from exc

    if response.get("id") != request_id:
        raise RPCProtocolError("ID của response không khớp với request.")
    if ("result" in response) == ("error" in response):
        raise RPCProtocolError("Response phải có đúng một trường result hoặc error.")
    if "error" in response:
        error = response["error"]
        if (not isinstance(error, dict)
                or not isinstance(error.get("code"), str)
                or not isinstance(error.get("message"), str)):
            raise RPCProtocolError("Trường error phải chứa code và message dạng chuỗi.")
        raise RPCError(error["code"], error["message"])
    if not isinstance(response["result"], dict):
        raise RPCProtocolError("Result của method này phải là một JSON object.")
    return response["result"]


def _port(value):
    try:
        port = int(value)
    except ValueError as exc:
        raise argparse.ArgumentTypeError("Port phải là số nguyên.") from exc
    if not 1 <= port <= 65535:
        raise argparse.ArgumentTypeError("Port phải nằm trong khoảng 1..65535.")
    return port


def _timeout(value):
    try:
        timeout = float(value)
    except ValueError as exc:
        raise argparse.ArgumentTypeError("Timeout phải là một số.") from exc
    if not math.isfinite(timeout) or timeout <= 0:
        raise argparse.ArgumentTypeError("Timeout phải hữu hạn và lớn hơn 0.")
    return timeout


def main(argv=None):
    parser = argparse.ArgumentParser(description="Gọi RPC trên Raspberry Pi qua TCP.")
    parser.add_argument("--host", required=True, help="IP hoặc hostname của Raspberry Pi")
    parser.add_argument("--port", type=_port, default=5000, help="Cổng RPC (mặc định: 5000)")
    parser.add_argument("--method", required=True, choices=METHODS)
    parser.add_argument("--timeout", type=_timeout, default=5.0,
                        help="Timeout mỗi thao tác socket, tính bằng giây (mặc định: 5)")
    parser.add_argument("--output", type=Path, help="Lưu toàn bộ result vào file JSON mới")
    args = parser.parse_args(argv)

    try:
        result = call_rpc(args.host, args.port, args.method, args.timeout)
    except RPCError as exc:
        print(f"Lỗi từ server [{exc.code}]: {exc.message}", file=sys.stderr)
        return 1
    except RPCProtocolError as exc:
        print(f"Lỗi giao thức: {exc}", file=sys.stderr)
        return 1
    except TimeoutError:
        print(f"Hết thời gian chờ ({args.timeout:g} giây).", file=sys.stderr)
        return 1
    except ConnectionRefusedError:
        print("Kết nối bị từ chối. Kiểm tra IP, port và server trên Pi.", file=sys.stderr)
        return 1
    except OSError as exc:
        print(f"Lỗi kết nối: {exc}", file=sys.stderr)
        return 1
    except ValueError as exc:
        print(f"Tham số không hợp lệ: {exc}", file=sys.stderr)
        return 2

    if args.output is not None:
        try:
            payload = json.dumps(result, ensure_ascii=False, allow_nan=False, indent=2)
            with args.output.open("x", encoding="utf-8") as output:
                output.write(payload + "\n")
        except (OSError, ValueError) as exc:
            print(f"Không lưu được kết quả vào {args.output}: {exc}", file=sys.stderr)
            return 1
        print(f"Đã lưu kết quả vào: {args.output}")

    if args.method == "extractFaceFeature":
        print(f"Model: {result.get('model', 'không rõ')}")
        print(f"Số chiều embedding: {result.get('dimensions', 'không rõ')}")
        if args.output is None:
            print("Dùng --output feature.json để lưu toàn bộ embedding.")
    else:
        print(json.dumps(result, ensure_ascii=False, indent=2))
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except KeyboardInterrupt:
        print("\nĐã hủy yêu cầu.", file=sys.stderr)
        sys.exit(130)
