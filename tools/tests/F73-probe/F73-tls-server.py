# SPDX-License-Identifier: MPL-2.0
# F73 TLS test server: a wss echo endpoint and a stream endpoint that speaks
# TLS, then reverts to plaintext (for stopSecureConnection).
# Usage: F73-tls-server.py <cert> <key> <wss-port> <stream-port>

import base64
import hashlib
import socket
import ssl
import struct
import sys
import threading

GUID = "258EAFA5-E914-47DA-95CA-C5AB0DC85B11"


def read_exact(conn, n):
    data = b""
    while len(data) < n:
        chunk = conn.recv(n - len(data))
        if not chunk:
            return data
        data += chunk
    return data


def send_frame(conn, opcode, payload):
    header = bytes([0x80 | opcode])
    if len(payload) < 126:
        header += bytes([len(payload)])
    elif len(payload) < 65536:
        header += bytes([126]) + struct.pack(">H", len(payload))
    else:
        header += bytes([127]) + struct.pack(">Q", len(payload))
    conn.sendall(header + payload)


def read_frame(conn):
    header = read_exact(conn, 2)
    if len(header) < 2:
        return None, None
    opcode = header[0] & 0x0F
    length = header[1] & 0x7F
    masked = header[1] & 0x80
    if length == 126:
        length = struct.unpack(">H", read_exact(conn, 2))[0]
    elif length == 127:
        length = struct.unpack(">Q", read_exact(conn, 8))[0]
    mask = read_exact(conn, 4) if masked else None
    payload = read_exact(conn, length) if length else b""
    if mask:
        payload = bytes(b ^ mask[i & 3] for i, b in enumerate(payload))
    return opcode, payload


def wss_connection(conn, context):
    conn = context.wrap_socket(conn, server_side=True)
    request = b""
    while b"\r\n\r\n" not in request:
        chunk = conn.recv(4096)
        if not chunk:
            return
        request += chunk
    key = None
    for line in request.split(b"\r\n"):
        if line.lower().startswith(b"sec-websocket-key:"):
            key = line.split(b":", 1)[1].strip()
    if key is None:
        return
    accept = base64.b64encode(hashlib.sha1(key + GUID.encode()).digest()).decode()
    conn.sendall(("HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\n"
                  "Connection: Upgrade\r\nSec-WebSocket-Accept: %s\r\n\r\n" % accept).encode())
    send_frame(conn, 1, b"hello")
    opcode, payload = read_frame(conn)
    if opcode is not None:
        send_frame(conn, opcode, payload)
    send_frame(conn, 8, struct.pack(">H", 1000) + b"bye")
    read_frame(conn)
    try:
        conn.close()
    except OSError:
        pass


def stream_connection(conn, context):
    conn = context.wrap_socket(conn, server_side=True)
    data = read_exact(conn, 5)
    if data != b"hello":
        return
    conn.sendall(b"world")
    while True:
        try:
            if not conn.recv(4096):
                break
        except Exception:
            break
    try:
        conn.close()
    except OSError:
        pass


def serve(sock, context, handler):
    while True:
        try:
            conn, _ = sock.accept()
        except OSError:
            return
        def run(conn=conn):
            try:
                handler(conn, context)
            except Exception as exc:
                import traceback
                traceback.print_exc()
                try:
                    conn.close()
                except OSError:
                    pass
        threading.Thread(target=run, daemon=True).start()


def main():
    cert, key, wss_port, stream_port = sys.argv[1], sys.argv[2], int(sys.argv[3]), int(sys.argv[4])
    context = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    context.load_cert_chain(cert, key)
    context.set_ciphers("ECDHE-RSA-AES128-GCM-SHA256:ECDHE-RSA-AES256-GCM-SHA384:ECDHE-ECDSA-AES128-GCM-SHA256:AES128-GCM-SHA256")
    listeners = []
    for port, handler in ((wss_port, wss_connection), (stream_port, stream_connection)):
        sock = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
        sock.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
        sock.bind(("127.0.0.1", port))
        sock.listen(16)
        threading.Thread(target=serve, args=(sock, context, handler), daemon=True).start()
        listeners.append(sock)
    sys.stderr.write("F73 server ready\n")
    sys.stderr.flush()
    threading.Event().wait()


if __name__ == "__main__":
    main()
