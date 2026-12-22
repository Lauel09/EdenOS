#!/usr/bin/env python3
import os, shutil, socket, ssl, subprocess, sys, threading
port = int(sys.argv[1])
chain = sys.argv[2]
repos = os.path.abspath(sys.argv[3]) if len(sys.argv) > 3 else ""
BACKEND = None
for cand in (shutil.which("git-http-backend"),
             "/Library/Developer/CommandLineTools/usr/libexec/git-core/git-http-backend",
             "/opt/homebrew/libexec/git-core/git-http-backend",
             "/usr/libexec/git-core/git-http-backend"):
    if cand and os.path.isfile(cand) and os.access(cand, os.X_OK):
        BACKEND = cand
        break
ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
ctx.minimum_version = ssl.TLSVersion.TLSv1_2
ctx.maximum_version = ssl.TLSVersion.TLSv1_2
ctx.load_cert_chain(chain)
def read_request(tls):
    buf = b""
    while b"\r\n\r\n" not in buf:
        chunk = tls.recv(65536)
        if not chunk:
            return None, b"", b""
        buf += chunk
    head, rest = buf.split(b"\r\n\r\n", 1)
    lines = head.decode("iso-8859-1").split("\r\n")
    reqline = lines[0]
    hdrs = {}
    for ln in lines[1:]:
        if ":" in ln:
            k, v = ln.split(":", 1)
            hdrs[k.strip().lower()] = v.strip()
    body = rest
    if "chunked" in hdrs.get("transfer-encoding", ""):
        out = b""
        data = body
        while True:
            while b"\r\n" not in data:
                chunk = tls.recv(65536)
                if not chunk:
                    break
                data += chunk
            ln, data = data.split(b"\r\n", 1)
            n = int(ln.split(b";")[0].strip(), 16)
            if n == 0:
                break
            while len(data) < n + 2:
                chunk = tls.recv(65536)
                if not chunk:
                    break
                data += chunk
            out += data[:n]
            data = data[n + 2:]
        body = out
    else:
        want = int(hdrs.get("content-length", "0") or 0)
        while len(body) < want:
            chunk = tls.recv(65536)
            if not chunk:
                break
            body += chunk
        body = body[:want]
    return reqline, hdrs, body
def handle(conn):
    try:
        tls = ctx.wrap_socket(conn, server_side=True)
    except Exception as e:
        print("CONNERR", e, flush=True)
        try:
            conn.close()
        except OSError:
            pass
        return
    try:
        reqline, hdrs, body = read_request(tls)
        if reqline is None:
            tls.close()
            return
        parts = reqline.split(" ")
        method = parts[0] if parts else "GET"
        target = parts[1] if len(parts) > 1 else "/"
        path, _, query = target.partition("?")
        if path.startswith("/repo.git/") and BACKEND and repos:
            env = dict(os.environ)
            env.update({
                "GIT_PROJECT_ROOT": repos,
                "GIT_HTTP_EXPORT_ALL": "1",
                "REQUEST_METHOD": method,
                "PATH_INFO": path,
                "QUERY_STRING": query,
                "CONTENT_TYPE": hdrs.get("content-type", ""),
                "CONTENT_LENGTH": str(len(body)),
                "REMOTE_ADDR": "127.0.0.1",
            })
            p = subprocess.run([BACKEND], input=body, capture_output=True, env=env, timeout=60)
            out = p.stdout
            sep = b"\r\n\r\n" if b"\r\n\r\n" in out else b"\n\n"
            cgi_head, _, cgi_body = out.partition(sep)
            status = "200 OK"
            ctype = "application/octet-stream"
            for ln in cgi_head.decode("iso-8859-1", "replace").replace("\r\n", "\n").split("\n"):
                if ln.lower().startswith("status:"):
                    status = ln.split(":", 1)[1].strip()
                elif ln.lower().startswith("content-type:"):
                    ctype = ln.split(":", 1)[1].strip()
            status_word = status if status and status[0].isdigit() else "200 OK"
            resp = ("HTTP/1.1 %s\r\nContent-Type: %s\r\nContent-Length: %d\r\nConnection: close\r\n\r\n" % (status_word, ctype, len(cgi_body))).encode() + cgi_body
            print("REQ", method, target, "->", status_word, flush=True)
        else:
            body_out = b"B13OK\n"
            resp = b"HTTP/1.1 200 OK\r\nContent-Type: text/plain\r\nContent-Length: %d\r\nConnection: close\r\n\r\n%s" % (len(body_out), body_out)
            print("REQ", method, target, "-> 200 (static)", flush=True)
        try:
            tls.sendall(resp)
        except (ssl.SSLError, OSError):
            pass
        try:
            tls.unwrap()
        except Exception:
            pass
    except Exception as e:
        print("REQERR", e, flush=True)
    try:
        tls.close()
    except Exception:
        pass
srv = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
srv.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
srv.bind(("0.0.0.0", port))
srv.listen(16)
print("LISTENING", port, flush=True)
while True:
    conn, _ = srv.accept()
    threading.Thread(target=handle, args=(conn,), daemon=True).start()
