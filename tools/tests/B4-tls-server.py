#!/usr/bin/env python3
import socket, ssl, sys, os
port = int(sys.argv[1])
certbase = sys.argv[2] if len(sys.argv) > 2 else "rsaleaf"
root = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "out", "B4", "certs")
ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
ctx.minimum_version = ssl.TLSVersion.TLSv1_2
ctx.maximum_version = ssl.TLSVersion.TLSv1_2
ctx.load_cert_chain(os.path.join(root, certbase + ".pem"), os.path.join(root, certbase + ".key"))
if hasattr(ctx, "set_alpn_protocols"):
    ctx.set_alpn_protocols(["http/1.1"])
ctx.keylog_filename = os.environ.get("B4_KEYLOG", "out/B4/keylog.txt")
srv = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
srv.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
srv.bind(("0.0.0.0", port))
srv.listen(4)
srv.settimeout(3600)
print("LISTENING", flush=True)
try:
    while True:
        conn, _ = srv.accept()
        try:
            tls = ctx.wrap_socket(conn, server_side=True)
            data = b""
            try:
                while b"\r\n\r\n" not in data:
                    chunk = tls.recv(4096)
                    if not chunk:
                        break
                    data += chunk
            except ssl.SSLError:
                pass
            body = b"B4TLSOK\n"
            resp = b"HTTP/1.0 200 OK\r\nContent-Length: %d\r\n\r\n%s" % (len(body), body)
            try:
                tls.sendall(resp)
            except ssl.SSLError:
                pass
            try:
                tls.unwrap()
            except Exception:
                pass
            tls.close()
        except Exception as e:
            print("CONNERR", e, flush=True)
            try:
                conn.close()
            except Exception:
                pass
except socket.timeout:
    pass
