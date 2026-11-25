import argparse
import json
import socket
import uuid

from protocol.protocol import receive_message, send_message


class RPCError(RuntimeError):
    pass


class RPCClient:
    def __init__(self, host="127.0.0.1", port=5000, timeout=10):
        self.host = host
        self.port = port
        self.timeout = timeout

    def call(self, method, params=None):
        request_id = uuid.uuid4().hex
        request = {
            "id": request_id,
            "method": method,
            "params": {} if params is None else params,
        }

        with socket.create_connection((self.host, self.port), self.timeout) as sock:
            send_message(sock, request)
            response = receive_message(sock)

        if response.get("id") != request_id:
            raise RPCError("ID response khong khop request")

        if "error" in response:
            raise RPCError(json.dumps(response["error"], ensure_ascii=False))

        if not isinstance(response.get("result"), dict):
            raise RPCError("Result phai la JSON object")

        return response["result"]

    def getDeviceStatus(self):
        return self.call("getDeviceStatus")

    def extractFaceFeature(self):
        return self.call("extractFaceFeature")


def main():
    parser = argparse.ArgumentParser(description="Goi RPC toi camera tren Pi")
    parser.add_argument("--host", default="127.0.0.1", help="IP cua Pi")
    parser.add_argument("--port", type=int, default=5000)
    parser.add_argument("--timeout", type=float, default=10)
    parser.add_argument(
        "--method",
        choices=["getDeviceStatus", "extractFaceFeature"],
        default="getDeviceStatus",
    )
    args = parser.parse_args()

    if not 1 <= args.port <= 65535:
        parser.error("Port phai nam trong 1..65535")
    if not 0 < args.timeout < float("inf"):
        parser.error("Timeout phai la so duong huu han")

    try:
        client = RPCClient(args.host, args.port, args.timeout)
        result = client.call(args.method)
    except (OSError, ValueError, ConnectionError, RPCError) as error:
        parser.exit(1, f"RPC failed: {error}\n")

    print(json.dumps(result, indent=2, ensure_ascii=False))


if __name__ == "__main__":
    main()
