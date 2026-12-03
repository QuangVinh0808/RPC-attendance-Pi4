"""JSON RPC client. One TCP connection per call; no automatic retries."""
import socket
import uuid

from protocol.protocol import receive_message, send_message


class RPCError(RuntimeError):
    def __init__(self, message, response=None):
        super().__init__(message)
        self.response = response


class RPCClient:
    def __init__(self, host, port=5000, timeout=20):
        self.host = host
        self.port = port
        self.timeout = timeout

    def call(self, method, params=None):
        request_id = uuid.uuid4().hex
        request = {"id": request_id, "method": method,
                   "params": {} if params is None else params}
        with socket.create_connection((self.host, self.port), self.timeout) as sock:
            sock.settimeout(self.timeout)
            send_message(sock, request)
            response = receive_message(sock)
        if response.get("id") != request_id:
            raise RPCError("Response ID does not match request ID.", response)
        if "error" in response:
            error = response["error"]
            if isinstance(error, dict):
                detail = error.get("message", str(error))
                message = f"{error.get('code', 'RPC_ERROR')}: {detail}"
            else:
                message = str(error)
            raise RPCError(message, response)
        if not isinstance(response.get("result"), dict):
            raise RPCError("Response result must be a JSON object.", response)
        return response
