#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
# B25 TLS test server: TLS 1.2, one cipher, fixed reply. Usage:
#   B25-tls-server.py <port> <chain.pem> <key.pem>
# Serves connections until killed; prints LISTENING when ready.
import socket
import ssl
import sys

port = int(sys.argv[1])
chain = sys.argv[2]
key = sys.argv[3]
ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
ctx.minimum_version = ssl.TLSVersion.TLSv1_2
ctx.maximum_version = ssl.TLSVersion.TLSv1_2
ctx.set_ciphers("ECDHE-RSA-AES128-GCM-SHA256")
ctx.load_cert_chain(chain, key)
srv = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
srv.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
srv.bind(("127.0.0.1", port))
srv.listen(8)
srv.settimeout(60)
print("LISTENING", flush=True)
try:
    while True:
        conn, _ = srv.accept()
        try:
            tls = ctx.wrap_socket(conn, server_side=True)
            req = b""
            while b"\r\n\r\n" not in req:
                chunk = tls.recv(4096)
                if not chunk:
                    break
                req += chunk
            tls.sendall(b"B25-TLS-OK %d\n" % len(req))
            try:
                tls.unwrap()
            except Exception:
                pass
            tls.close()
        except Exception as exc:
            print("ERR %s: %s" % (type(exc).__name__, exc), flush=True)
            try:
                conn.close()
            except Exception:
                pass
except KeyboardInterrupt:
    pass
