#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""Deterministic fixture generators and local loopback BitTorrent seeder for APP-0.

Provides zero-external-network, zero-hardcoded-path fixtures for wave-2 apps:
  - transmission: BEP 3 bencode, .torrent builder, and loopback HTTP tracker +
    BitTorrent wire-protocol seeder (127.0.0.1, optionally announcing a guest
    gateway IP such as 10.0.2.2 for QEMU SLIRP).
  - vlc: deterministic H.264/AAC .mp4 clip via dynamically discovered ffmpeg
    (with a clean ISO BMFF fallback if ffmpeg is unavailable).
"""

from __future__ import annotations

import hashlib
import http.server
import os
import shutil
import socket
import ssl
import struct
import subprocess
import sys
import tempfile
import threading
import urllib.parse
from pathlib import Path
from typing import Any, Dict, List, Optional, Tuple

TRANSMISSION_PAYLOAD_NAME = "eden-torrent-payload.bin"
TRANSMISSION_PIECE_LEN = 16384
TRANSMISSION_PAYLOAD_SIZE = 65536  # 4 pieces of 16 KiB


# ---------------------------------------------------------------------------
# Minimal BEP 3 bencode encoder / decoder
# ---------------------------------------------------------------------------

def bencode(obj: Any) -> bytes:
    if isinstance(obj, bool):
        return bencode(int(obj))
    if isinstance(obj, int):
        return f"i{obj}e".encode("ascii")
    if isinstance(obj, bytes):
        return f"{len(obj)}:".encode("ascii") + obj
    if isinstance(obj, str):
        raw = obj.encode("utf-8")
        return f"{len(raw)}:".encode("ascii") + raw
    if isinstance(obj, (list, tuple)):
        return b"l" + b"".join(bencode(x) for x in obj) + b"e"
    if isinstance(obj, dict):
        items: List[Tuple[bytes, Any]] = []
        for k, v in obj.items():
            kb = k.encode("utf-8") if isinstance(k, str) else bytes(k)
            items.append((kb, v))
        items.sort(key=lambda kv: kv[0])
        return b"d" + b"".join(bencode(k) + bencode(v) for k, v in items) + b"e"
    raise TypeError(f"Unsupported bencode type: {type(obj)!r}")


def _bdecode_at(data: bytes, idx: int) -> Tuple[Any, int]:
    if idx >= len(data):
        raise ValueError("Unexpected end of bencoded data")
    ch = data[idx : idx + 1]
    if ch == b"i":
        end = data.index(b"e", idx + 1)
        return int(data[idx + 1 : end].decode("ascii")), end + 1
    if ch == b"l":
        idx += 1
        out: List[Any] = []
        while data[idx : idx + 1] != b"e":
            val, idx = _bdecode_at(data, idx)
            out.append(val)
        return out, idx + 1
    if ch == b"d":
        idx += 1
        out_d: Dict[bytes, Any] = {}
        while data[idx : idx + 1] != b"e":
            k, idx = _bdecode_at(data, idx)
            if not isinstance(k, bytes):
                raise ValueError("Bencode dict key must be bytes")
            v, idx = _bdecode_at(data, idx)
            out_d[k] = v
        return out_d, idx + 1
    if ch.isdigit():
        colon = data.index(b":", idx)
        length = int(data[idx:colon].decode("ascii"))
        start = colon + 1
        end = start + length
        if end > len(data):
            raise ValueError("Bencode byte string truncated")
        return data[start:end], end
    raise ValueError(f"Invalid bencode token {ch!r} at offset {idx}")


def bdecode(data: bytes) -> Any:
    val, end = _bdecode_at(data, 0)
    if end != len(data):
        raise ValueError(f"Trailing bencode bytes at offset {end}")
    return val


# ---------------------------------------------------------------------------
# Deterministic BitTorrent payload, .torrent builder & loopback seeder
# ---------------------------------------------------------------------------

def make_deterministic_payload(size: int = TRANSMISSION_PAYLOAD_SIZE) -> bytes:
    """Build a deterministic non-trivial byte payload of exact length."""
    chunks: List[bytes] = []
    remaining = size
    block_idx = 0
    while remaining > 0:
        seed = f"EDENOS-APP0-TORRENT-BLOCK-{block_idx:06d}\n".encode("ascii")
        digest = hashlib.sha256(seed).digest()
        take = min(len(digest), remaining)
        chunks.append(digest[:take])
        remaining -= take
        block_idx += 1
    return b"".join(chunks)


def build_torrent_bytes(
    payload: bytes,
    filename: str,
    announce_url: str,
    piece_length: int = TRANSMISSION_PIECE_LEN,
) -> Tuple[bytes, bytes, str]:
    """Return (torrent_bytes, info_hash_20B, payload_sha256_hex)."""
    pieces: List[bytes] = []
    for off in range(0, len(payload), piece_length):
        pieces.append(hashlib.sha1(payload[off : off + piece_length]).digest())
    info: Dict[bytes, Any] = {
        b"length": len(payload),
        b"name": filename.encode("utf-8"),
        b"piece length": piece_length,
        b"pieces": b"".join(pieces),
    }
    info_hash = hashlib.sha1(bencode(info)).digest()
    meta: Dict[bytes, Any] = {
        b"announce": announce_url.encode("utf-8"),
        b"created by": b"EdenOS APP-0 Scorer",
        b"info": info,
    }
    return bencode(meta), info_hash, hashlib.sha256(payload).hexdigest()


def _recv_exact(conn: socket.socket, n: int) -> Optional[bytes]:
    buf = bytearray()
    while len(buf) < n:
        chunk = conn.recv(n - len(buf))
        if not chunk:
            return None
        buf.extend(chunk)
    return bytes(buf)


class _QuietTrackerHTTPServer(http.server.ThreadingHTTPServer):
    allow_reuse_address = True
    daemon_threads = True


class LoopbackBitTorrentSeeder:
    """Self-contained stdlib-only loopback HTTP tracker + BitTorrent seeder.

    Binds strictly to 127.0.0.1 (zero external network exposure). For QEMU
    SLIRP guests, set announce_host='10.0.2.2' so the guest connects through
    SLIRP to host 127.0.0.1:<port>.
    """

    def __init__(
        self,
        payload: Optional[bytes] = None,
        filename: str = TRANSMISSION_PAYLOAD_NAME,
        piece_length: int = TRANSMISSION_PIECE_LEN,
        bind_host: str = "127.0.0.1",
        announce_host: str = "127.0.0.1",
    ) -> None:
        self.payload = payload if payload is not None else make_deterministic_payload()
        self.filename = filename
        self.piece_length = piece_length
        self.bind_host = bind_host
        self.announce_host = announce_host
        self.peer_id = b"-ED0001-0123456789AB"
        self.num_pieces = (len(self.payload) + self.piece_length - 1) // self.piece_length

        self._stop_evt = threading.Event()
        self._lock = threading.Lock()
        self._peer_sock: Optional[socket.socket] = None
        self._peer_thread: Optional[threading.Thread] = None
        self._http_server: Optional[_QuietTrackerHTTPServer] = None
        self._http_thread: Optional[threading.Thread] = None

        self.peer_port: int = 0
        self.tracker_port: int = 0
        self.announce_url: str = ""
        self.torrent_bytes: bytes = b""
        self.info_hash: bytes = b""
        self.payload_sha256: str = ""

        # Live telemetry
        self.announces: int = 0
        self.handshakes: int = 0
        self.pieces_served: int = 0
        self.bytes_served: int = 0

    def start(self) -> "LoopbackBitTorrentSeeder":
        # 1. Start TCP BitTorrent peer wire listener on 127.0.0.1:0
        sock = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
        sock.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
        sock.bind((self.bind_host, 0))
        sock.listen(16)
        sock.settimeout(0.5)
        self._peer_sock = sock
        self.peer_port = sock.getsockname()[1]

        # 2. Start HTTP /announce tracker on 127.0.0.1:0
        seeder = self

        class TrackerHandler(http.server.BaseHTTPRequestHandler):
            def log_message(self, format: str, *args: Any) -> None:  # noqa: A002
                return

            def do_GET(self) -> None:  # noqa: N802
                parsed = urllib.parse.urlparse(self.path)
                if not parsed.path.startswith("/announce"):
                    self.send_response(404)
                    self.end_headers()
                    return
                qs = urllib.parse.parse_qs(parsed.query)
                compact = qs.get("compact", ["1"])[0] != "0"
                with seeder._lock:
                    seeder.announces += 1
                if compact:
                    peers_val: Any = socket.inet_aton(seeder.announce_host) + struct.pack(
                        "!H", seeder.peer_port
                    )
                else:
                    peers_val = [
                        {
                            b"peer id": seeder.peer_id,
                            b"ip": seeder.announce_host.encode("ascii"),
                            b"port": seeder.peer_port,
                        }
                    ]
                body = bencode(
                    {
                        b"complete": 1,
                        b"incomplete": 0,
                        b"interval": 15,
                        b"min interval": 5,
                        b"peers": peers_val,
                    }
                )
                self.send_response(200)
                self.send_header("Content-Type", "text/plain")
                self.send_header("Content-Length", str(len(body)))
                self.end_headers()
                self.wfile.write(body)

        self._http_server = _QuietTrackerHTTPServer((self.bind_host, 0), TrackerHandler)
        self.tracker_port = self._http_server.server_address[1]
        self.announce_url = f"http://{self.announce_host}:{self.tracker_port}/announce"
        self.torrent_bytes, self.info_hash, self.payload_sha256 = build_torrent_bytes(
            self.payload,
            self.filename,
            self.announce_url,
            piece_length=self.piece_length,
        )

        self._http_thread = threading.Thread(
            target=self._http_server.serve_forever,
            kwargs={"poll_interval": 0.2},
            daemon=True,
        )
        self._http_thread.start()

        self._peer_thread = threading.Thread(target=self._accept_loop, daemon=True)
        self._peer_thread.start()
        return self

    def _accept_loop(self) -> None:
        assert self._peer_sock is not None
        while not self._stop_evt.is_set():
            try:
                conn, _ = self._peer_sock.accept()
            except socket.timeout:
                continue
            except OSError:
                break
            t = threading.Thread(target=self._handle_peer, args=(conn,), daemon=True)
            t.start()

    def _make_bitfield(self) -> bytes:
        nbytes = (self.num_pieces + 7) // 8
        bf = bytearray(nbytes)
        for i in range(self.num_pieces):
            bf[i // 8] |= 1 << (7 - (i % 8))
        return bytes(bf)

    def _handle_peer(self, conn: socket.socket) -> None:
        try:
            conn.settimeout(10.0)
            hs = _recv_exact(conn, 68)
            if hs is None or hs[:20] != b"\x13BitTorrent protocol":
                return
            req_hash = hs[28:48]
            if req_hash != self.info_hash:
                return
            with self._lock:
                self.handshakes += 1

            # Send handshake + bitfield + unchoke
            conn.sendall(b"\x13BitTorrent protocol" + (b"\x00" * 8) + self.info_hash + self.peer_id)
            bf = self._make_bitfield()
            conn.sendall(struct.pack("!IB", 1 + len(bf), 5) + bf)
            conn.sendall(struct.pack("!IB", 1, 1))  # unchoke

            while not self._stop_evt.is_set():
                hdr = _recv_exact(conn, 4)
                if hdr is None:
                    break
                (msg_len,) = struct.unpack("!I", hdr)
                if msg_len == 0:
                    continue
                if msg_len > 1024 * 1024:
                    break
                body = _recv_exact(conn, msg_len)
                if body is None:
                    break
                msg_id = body[0]
                if msg_id == 2:  # interested
                    conn.sendall(struct.pack("!IB", 1, 1))  # unchoke
                elif msg_id == 6 and len(body) >= 13:  # request
                    piece_idx, begin, req_len = struct.unpack("!III", body[1:13])
                    off = piece_idx * self.piece_length + begin
                    if 0 <= off < len(self.payload) and 0 < req_len <= 131072:
                        block = self.payload[off : off + req_len]
                        resp = struct.pack("!IBII", 9 + len(block), 7, piece_idx, begin) + block
                        conn.sendall(resp)
                        with self._lock:
                            self.pieces_served += 1
                            self.bytes_served += len(block)
        except OSError:
            pass
        finally:
            try:
                conn.close()
            except OSError:
                pass

    def stop(self) -> None:
        self._stop_evt.set()
        if self._http_server is not None:
            try:
                self._http_server.shutdown()
                self._http_server.server_close()
            except OSError:
                pass
            self._http_server = None
        if self._peer_sock is not None:
            try:
                self._peer_sock.close()
            except OSError:
                pass
            self._peer_sock = None

    def __enter__(self) -> "LoopbackBitTorrentSeeder":
        return self.start()

    def __exit__(self, *_: Any) -> None:
        self.stop()


    def build_announce_reply(self, compact: bool = True) -> bytes:
        with self._lock:
            self.announces += 1
        if compact:
            peers_val: Any = socket.inet_aton(self.announce_host) + struct.pack(
                "!H", self.peer_port or 6881
            )
        else:
            peers_val = [
                {
                    b"peer id": self.peer_id,
                    b"ip": self.announce_host.encode("ascii"),
                    b"port": self.peer_port or 6881,
                }
            ]
        return bencode(
            {
                b"complete": 1,
                b"incomplete": 0,
                b"interval": 15,
                b"min interval": 5,
                b"peers": peers_val,
            }
        )

    def _run_peer_client_over_socket(
        self,
        sock: socket.socket,
        dest_path: Path,
        timeout_s: float = 5.0,
    ) -> Tuple[Path, str]:
        meta = bdecode(self.torrent_bytes)
        info = meta[b"info"]
        info_hash = hashlib.sha1(bencode(info)).digest()
        total_len = int(info[b"length"])
        piece_len = int(info[b"piece length"])
        pieces_blob = info[b"pieces"]

        out = bytearray(total_len)
        sock.settimeout(timeout_s)
        sock.sendall(
            b"\x13BitTorrent protocol" + (b"\x00" * 8) + info_hash + b"-ED9999-HOSTREFLEECH"
        )
        hs = _recv_exact(sock, 68)
        if hs is None or hs[28:48] != info_hash:
            raise RuntimeError("Peer handshake info_hash mismatch")
        sock.sendall(struct.pack("!IB", 1, 2))  # interested

        num_pieces = (total_len + piece_len - 1) // piece_len
        for idx in range(num_pieces):
            plen = min(piece_len, total_len - idx * piece_len)
            sock.sendall(struct.pack("!IBIII", 13, 6, idx, 0, plen))
            while True:
                hdr = _recv_exact(sock, 4)
                if hdr is None:
                    raise RuntimeError("Peer closed connection mid-transfer")
                (mlen,) = struct.unpack("!I", hdr)
                if mlen == 0:
                    continue
                body = _recv_exact(sock, mlen)
                if body is None:
                    raise RuntimeError("Truncated peer message")
                if body[0] == 7:
                    r_idx, r_begin = struct.unpack("!II", body[1:9])
                    block = body[9:]
                    if r_idx == idx and r_begin == 0:
                        expected_sha1 = pieces_blob[idx * 20 : (idx + 1) * 20]
                        if hashlib.sha1(block).digest() != expected_sha1:
                            raise RuntimeError(f"Piece {idx} SHA-1 verification failed")
                        out[idx * piece_len : idx * piece_len + len(block)] = block
                        break

        dest_path.parent.mkdir(parents=True, exist_ok=True)
        dest_path.write_bytes(bytes(out))
        return dest_path, hashlib.sha256(out).hexdigest()

    def self_test_socketpair(self, dest_path: Path, timeout_s: float = 5.0) -> Tuple[Path, str]:
        """Exercise full bencode tracker + BitTorrent wire protocol over AF_UNIX socketpair."""
        self._stop_evt.clear()
        self.peer_port = 6881
        self.tracker_port = 6969
        self.announce_url = f"http://{self.announce_host}:{self.tracker_port}/announce"
        self.torrent_bytes, self.info_hash, self.payload_sha256 = build_torrent_bytes(
            self.payload,
            self.filename,
            self.announce_url,
            piece_length=self.piece_length,
        )
        reply = bdecode(self.build_announce_reply(compact=True))
        if not isinstance(reply.get(b"peers"), bytes) or len(reply[b"peers"]) != 6:
            raise RuntimeError("Invalid bencoded compact peers reply")
        srv_sock, cli_sock = socket.socketpair(socket.AF_UNIX, socket.SOCK_STREAM)
        t = threading.Thread(target=self._handle_peer, args=(srv_sock,), daemon=True)
        t.start()
        try:
            return self._run_peer_client_over_socket(cli_sock, dest_path, timeout_s=timeout_s)
        finally:
            try:
                cli_sock.close()
            except OSError:
                pass
            t.join(timeout=timeout_s)


def download_from_local_seeder(
    torrent_bytes: bytes,
    dest_path: Path,
    timeout_s: float = 5.0,
) -> Tuple[Path, str]:
    """Reference loopback BitTorrent leecher for --host-ref verification."""
    import urllib.request

    meta = bdecode(torrent_bytes)
    announce = meta[b"announce"].decode("utf-8")
    info = meta[b"info"]
    info_hash = hashlib.sha1(bencode(info)).digest()
    total_len = int(info[b"length"])
    piece_len = int(info[b"piece length"])
    pieces_blob = info[b"pieces"]

    q = urllib.parse.urlencode(
        {
            "info_hash": info_hash,
            "peer_id": b"-ED9999-HOSTREFLEECH",
            "port": 6881,
            "uploaded": 0,
            "downloaded": 0,
            "left": total_len,
            "compact": 1,
        }
    )
    with urllib.request.urlopen(f"{announce}?{q}", timeout=timeout_s) as resp:
        tracker_reply = bdecode(resp.read())
    peers_raw = tracker_reply[b"peers"]
    if not isinstance(peers_raw, bytes) or len(peers_raw) < 6:
        raise RuntimeError(f"Tracker returned invalid compact peers: {peers_raw!r}")
    peer_ip = socket.inet_ntoa(peers_raw[:4])
    (peer_port,) = struct.unpack("!H", peers_raw[4:6])

    out = bytearray(total_len)
    with socket.create_connection((peer_ip, peer_port), timeout=timeout_s) as sock:
        sock.settimeout(timeout_s)
        sock.sendall(
            b"\x13BitTorrent protocol" + (b"\x00" * 8) + info_hash + b"-ED9999-HOSTREFLEECH"
        )
        hs = _recv_exact(sock, 68)
        if hs is None or hs[28:48] != info_hash:
            raise RuntimeError("Peer handshake info_hash mismatch")
        sock.sendall(struct.pack("!IB", 1, 2))  # interested

        num_pieces = (total_len + piece_len - 1) // piece_len
        for idx in range(num_pieces):
            plen = min(piece_len, total_len - idx * piece_len)
            sock.sendall(struct.pack("!IBIII", 13, 6, idx, 0, plen))
            while True:
                hdr = _recv_exact(sock, 4)
                if hdr is None:
                    raise RuntimeError("Peer closed connection mid-transfer")
                (mlen,) = struct.unpack("!I", hdr)
                if mlen == 0:
                    continue
                body = _recv_exact(sock, mlen)
                if body is None:
                    raise RuntimeError("Truncated peer message")
                if body[0] == 7:
                    r_idx, r_begin = struct.unpack("!II", body[1:9])
                    block = body[9:]
                    if r_idx == idx and r_begin == 0:
                        expected_sha1 = pieces_blob[idx * 20 : (idx + 1) * 20]
                        if hashlib.sha1(block).digest() != expected_sha1:
                            raise RuntimeError(f"Piece {idx} SHA-1 verification failed")
                        out[idx * piece_len : idx * piece_len + len(block)] = block
                        break

    dest_path.parent.mkdir(parents=True, exist_ok=True)
    dest_path.write_bytes(bytes(out))
    return dest_path, hashlib.sha256(out).hexdigest()


# ---------------------------------------------------------------------------
# Deterministic VLC H.264/AAC .mp4 clip generator (zero hardcoded paths)
# ---------------------------------------------------------------------------

def find_ffmpeg() -> Optional[str]:
    """Locate ffmpeg dynamically via env, PATH, or brew --prefix."""
    env_bin = os.environ.get("FFMPEG", "").strip()
    if env_bin and os.access(env_bin, os.X_OK):
        return env_bin
    found = shutil.which("ffmpeg")
    if found:
        return found
    hb_prefix = os.environ.get("HOMEBREW_PREFIX", "").strip()
    if hb_prefix:
        cand = Path(hb_prefix) / "bin" / "ffmpeg"
        if cand.is_file() and os.access(cand, os.X_OK):
            return str(cand)
    brew_bin = shutil.which("brew")
    if brew_bin:
        try:
            res = subprocess.run(
                [brew_bin, "--prefix"],
                stdout=subprocess.PIPE,
                stderr=subprocess.DEVNULL,
                text=True,
                timeout=5,
            )
            if res.returncode == 0:
                prefix = res.stdout.strip()
                if prefix:
                    cand = Path(prefix) / "bin" / "ffmpeg"
                    if cand.is_file() and os.access(cand, os.X_OK):
                        return str(cand)
        except (OSError, subprocess.SubprocessError):
            pass
    return None


def _minimal_mp4_fallback_bytes() -> bytes:
    """Minimal valid ISO BMFF MP4 header fallback when ffmpeg is unavailable."""
    ftyp = struct.pack(">I4s4sI4s4s", 24, b"ftyp", b"isom", 512, b"isom", b"mp41")
    free_box = struct.pack(">I4s", 16, b"free") + b"EDEN_MP4"
    mdat = struct.pack(">I4s", 16, b"mdat") + b"\x00" * 8
    return ftyp + free_box + mdat


def generate_vlc_mp4_fixture(
    out_path: Path,
    duration_s: int = 6,
    allow_fallback: bool = True,
) -> Dict[str, Any]:
    """Generate a tiny deterministic H.264/AAC .mp4 clip at out_path."""
    out_path = Path(out_path)
    out_path.parent.mkdir(parents=True, exist_ok=True)
    ffmpeg_bin = find_ffmpeg()
    if ffmpeg_bin:
        cmd = [
            ffmpeg_bin,
            "-y",
            "-hide_banner",
            "-loglevel",
            "error",
            "-f",
            "lavfi",
            "-i",
            f"testsrc2=size=320x240:rate=15:duration={duration_s}",
            "-f",
            "lavfi",
            "-i",
            f"sine=frequency=440:sample_rate=44100:duration={duration_s}",
            "-c:v",
            "libx264",
            "-pix_fmt",
            "yuv420p",
            "-profile:v",
            "baseline",
            "-level",
            "3.0",
            "-movflags",
            "+faststart",
            "-c:a",
            "aac",
            "-b:a",
            "64k",
            str(out_path),
        ]
        res = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
        if res.returncode == 0 and out_path.is_file() and out_path.stat().st_size > 1024:
            data = out_path.read_bytes()
            return {
                "path": str(out_path),
                "size": len(data),
                "sha256": hashlib.sha256(data).hexdigest(),
                "generator": "ffmpeg",
                "has_av": True,
            }
        if not allow_fallback:
            raise RuntimeError(f"ffmpeg failed (rc={res.returncode}): {res.stderr.strip()}")

    if not allow_fallback:
        raise RuntimeError("ffmpeg not found and fallback disabled")
    fb = _minimal_mp4_fallback_bytes()
    out_path.write_bytes(fb)
    return {
        "path": str(out_path),
        "size": len(fb),
        "sha256": hashlib.sha256(fb).hexdigest(),
        "generator": "fallback-mp4",
        "has_av": False,
    }


# ---------------------------------------------------------------------------
# Loopback HTTPS/HTTP web fixture server for Firefox (zero external network)
# ---------------------------------------------------------------------------

FIREFOX_FORM_TOKEN = "EDEN_FIREFOX_FORM_OK"


def find_openssl() -> Optional[str]:
    """Locate openssl dynamically via env or PATH."""
    env_bin = os.environ.get("OPENSSL", "").strip()
    if env_bin and os.access(env_bin, os.X_OK):
        return env_bin
    return shutil.which("openssl")


def generate_self_signed_cert(out_dir: Path) -> Optional[Tuple[Path, Path]]:
    """Generate a temporary self-signed cert/key pair via openssl, or None."""
    openssl_bin = find_openssl()
    if not openssl_bin:
        return None
    cert_path = out_dir / "fixture-cert.pem"
    key_path = out_dir / "fixture-key.pem"
    base_cmd = [
        openssl_bin,
        "req",
        "-x509",
        "-newkey",
        "rsa:2048",
        "-nodes",
        "-keyout",
        str(key_path),
        "-out",
        str(cert_path),
        "-days",
        "1",
        "-subj",
        "/CN=localhost",
    ]
    for extra in (["-addext", "subjectAltName=IP:127.0.0.1,IP:10.0.2.2,DNS:localhost"], []):
        try:
            res = subprocess.run(
                base_cmd + extra,
                stdout=subprocess.DEVNULL,
                stderr=subprocess.DEVNULL,
                timeout=15,
            )
            if res.returncode == 0 and cert_path.is_file() and key_path.is_file():
                return cert_path, key_path
        except (OSError, subprocess.SubprocessError):
            pass
    return None


class LoopbackWebFixtureServer:
    """Self-contained loopback HTTPS (with HTTP fallback) server for Firefox APP-0.

    Serves:
      GET  /        -> start page with link to /form
      GET  /form    -> form page with autofocus text input 'token' posting to /submit
      POST /submit  -> records submitted token value in self.submissions
    """

    def __init__(
        self,
        bind_host: str = "127.0.0.1",
        announce_host: str = "127.0.0.1",
        use_tls: bool = True,
    ) -> None:
        self.bind_host = bind_host
        self.announce_host = announce_host
        self.use_tls = use_tls

        self._lock = threading.Lock()
        self._tmpdir: Optional[tempfile.TemporaryDirectory[str]] = None
        self._http_server: Optional[_QuietTrackerHTTPServer] = None
        self._http_thread: Optional[threading.Thread] = None
        self.cert_path: Optional[Path] = None
        self.key_path: Optional[Path] = None

        self.scheme: str = "http"
        self.port: int = 0
        self.start_url: str = ""
        self.form_url: str = ""

        # Live telemetry
        self.start_loads: int = 0
        self.form_loads: int = 0
        self.submissions: List[str] = []

    def _prepare_tls(self) -> Optional[ssl.SSLContext]:
        if not self.use_tls:
            return None
        if self._tmpdir is None:
            self._tmpdir = tempfile.TemporaryDirectory(prefix="app0_web_tls_")
        pair = generate_self_signed_cert(Path(self._tmpdir.name))
        if not pair:
            return None
        self.cert_path, self.key_path = pair
        ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
        ctx.load_cert_chain(certfile=str(self.cert_path), keyfile=str(self.key_path))
        return ctx

    def _render_route(self, method: str, path: str, body: bytes = b"") -> Tuple[int, str, bytes]:
        parsed = urllib.parse.urlparse(path).path
        if method == "GET" and parsed in ("/", "/index.html"):
            with self._lock:
                self.start_loads += 1
            html = (
                "<!doctype html><html><head><meta charset='utf-8'><title>EdenOS Start</title></head>"
                "<body style='margin:0;padding:40px;font-family:sans-serif;background:#f5f7fa;'>"
                "<h1>EdenOS APP-0 Firefox Fixture</h1>"
                "<p><a id='next-link' href='/form' "
                "style='display:inline-block;padding:24px 36px;background:#0a66c2;color:#fff;"
                "font-size:28px;text-decoration:none;border-radius:8px;'>Open Form</a></p>"
                "</body></html>"
            ).encode("utf-8")
            return 200, "text/html; charset=utf-8", html

        if method == "GET" and parsed == "/form":
            with self._lock:
                self.form_loads += 1
            html = (
                "<!doctype html><html><head><meta charset='utf-8'><title>EdenOS Form</title></head>"
                "<body style='margin:0;padding:40px;font-family:sans-serif;background:#eef5ee;'>"
                "<h1>EdenOS APP-0 Form</h1>"
                "<form method='POST' action='/submit'>"
                "<input id='token' name='token' type='text' autofocus "
                "style='font-size:24px;padding:10px;width:420px;' />"
                "<button type='submit' style='font-size:24px;padding:10px 20px;'>Submit</button>"
                "</form></body></html>"
            ).encode("utf-8")
            return 200, "text/html; charset=utf-8", html

        if method == "POST" and parsed == "/submit":
            qs = urllib.parse.parse_qs(body.decode("utf-8", errors="replace"))
            token = qs.get("token", [""])[0].strip()
            with self._lock:
                self.submissions.append(token)
            html = (
                "<!doctype html><html><head><meta charset='utf-8'><title>Submitted</title></head>"
                f"<body><h1>SUBMIT_OK:{token}</h1></body></html>"
            ).encode("utf-8")
            return 200, "text/html; charset=utf-8", html

        return 404, "text/plain; charset=utf-8", b"Not Found"

    def start(self) -> "LoopbackWebFixtureServer":
        srv = self

        class WebHandler(http.server.BaseHTTPRequestHandler):
            def log_message(self, format: str, *args: Any) -> None:  # noqa: A002
                return

            def do_GET(self) -> None:  # noqa: N802
                code, ctype, data = srv._render_route("GET", self.path)
                self.send_response(code)
                self.send_header("Content-Type", ctype)
                self.send_header("Content-Length", str(len(data)))
                self.end_headers()
                self.wfile.write(data)

            def do_POST(self) -> None:  # noqa: N802
                clen = int(self.headers.get("Content-Length", "0") or "0")
                raw = self.rfile.read(max(0, min(clen, 65536)))
                code, ctype, data = srv._render_route("POST", self.path, raw)
                self.send_response(code)
                self.send_header("Content-Type", ctype)
                self.send_header("Content-Length", str(len(data)))
                self.end_headers()
                self.wfile.write(data)

        tls_ctx = self._prepare_tls()
        httpd = _QuietTrackerHTTPServer((self.bind_host, 0), WebHandler)
        if tls_ctx is not None:
            httpd.socket = tls_ctx.wrap_socket(httpd.socket, server_side=True)
            self.scheme = "https"
        else:
            self.scheme = "http"

        self._http_server = httpd
        self.port = httpd.server_address[1]
        self.start_url = f"{self.scheme}://{self.announce_host}:{self.port}/"
        self.form_url = f"{self.scheme}://{self.announce_host}:{self.port}/form"
        self._http_thread = threading.Thread(
            target=httpd.serve_forever,
            kwargs={"poll_interval": 0.2},
            daemon=True,
        )
        self._http_thread.start()
        return self

    def stop(self) -> None:
        if self._http_server is not None:
            try:
                self._http_server.shutdown()
                self._http_server.server_close()
            except OSError:
                pass
            self._http_server = None
        if self._tmpdir is not None:
            try:
                self._tmpdir.cleanup()
            except OSError:
                pass
            self._tmpdir = None

    def __enter__(self) -> "LoopbackWebFixtureServer":
        return self.start()

    def __exit__(self, *_: Any) -> None:
        self.stop()

    def self_test_socketpair(self, expected_token: str = FIREFOX_FORM_TOKEN, timeout_s: float = 5.0) -> str:
        """Exercise full HTTP/TLS request-response flow over AF_UNIX socketpair."""
        tls_ctx = self._prepare_tls()
        self.scheme = "https" if tls_ctx is not None else "http"

        def _serve_one(sock: socket.socket) -> None:
            conn: socket.socket = sock
            try:
                conn.settimeout(timeout_s)
                if tls_ctx is not None:
                    conn = tls_ctx.wrap_socket(sock, server_side=True)
                data = bytearray()
                while b"\r\n\r\n" not in data:
                    chunk = conn.recv(4096)
                    if not chunk:
                        return
                    data.extend(chunk)
                head_raw, rest = bytes(data).split(b"\r\n\r\n", 1)
                lines = head_raw.decode("iso-8859-1").split("\r\n")
                parts = lines[0].split()
                method, path = parts[0], parts[1]
                clen = 0
                for hdr in lines[1:]:
                    if hdr.lower().startswith("content-length:"):
                        clen = int(hdr.split(":", 1)[1].strip())
                body = bytearray(rest)
                while len(body) < clen:
                    chunk = conn.recv(clen - len(body))
                    if not chunk:
                        break
                    body.extend(chunk)
                code, ctype, resp_body = self._render_route(method, path, bytes(body[:clen]))
                resp = (
                    f"HTTP/1.1 {code} OK\r\n"
                    f"Content-Type: {ctype}\r\n"
                    f"Content-Length: {len(resp_body)}\r\n"
                    "Connection: close\r\n\r\n"
                ).encode("ascii") + resp_body
                conn.sendall(resp)
            finally:
                try:
                    conn.close()
                except OSError:
                    pass

        def _roundtrip(req_bytes: bytes) -> str:
            srv_sock, cli_sock = socket.socketpair(socket.AF_UNIX, socket.SOCK_STREAM)
            t = threading.Thread(target=_serve_one, args=(srv_sock,), daemon=True)
            t.start()
            conn: socket.socket = cli_sock
            try:
                conn.settimeout(timeout_s)
                if tls_ctx is not None:
                    cli_ctx = ssl._create_unverified_context()
                    conn = cli_ctx.wrap_socket(cli_sock, server_hostname="localhost")
                conn.sendall(req_bytes)
                chunks: List[bytes] = []
                while True:
                    c = conn.recv(4096)
                    if not c:
                        break
                    chunks.append(c)
                return b"".join(chunks).decode("utf-8", errors="replace")
            finally:
                try:
                    conn.close()
                except OSError:
                    pass
                t.join(timeout=timeout_s)

        r1 = _roundtrip(b"GET / HTTP/1.1\r\nHost: localhost\r\nConnection: close\r\n\r\n")
        if "href='/form'" not in r1:
            raise RuntimeError("Start page missing /form link")
        r2 = _roundtrip(b"GET /form HTTP/1.1\r\nHost: localhost\r\nConnection: close\r\n\r\n")
        if "action='/submit'" not in r2:
            raise RuntimeError("Form page missing /submit form")
        form_body = urllib.parse.urlencode({"token": expected_token}).encode("ascii")
        r3 = _roundtrip(
            (
                "POST /submit HTTP/1.1\r\n"
                "Host: localhost\r\n"
                "Content-Type: application/x-www-form-urlencoded\r\n"
                f"Content-Length: {len(form_body)}\r\n"
                "Connection: close\r\n\r\n"
            ).encode("ascii")
            + form_body
        )
        if f"SUBMIT_OK:{expected_token}" not in r3:
            raise RuntimeError(f"Submit response mismatch: {r3!r}")
        return f"socketpair-{self.scheme}"


def exercise_web_fixture(
    start_url: str,
    expected_token: str = FIREFOX_FORM_TOKEN,
    timeout_s: float = 5.0,
) -> str:
    """Reference HTTP/HTTPS client for --host-ref verification."""
    import urllib.request

    ctx = ssl._create_unverified_context() if start_url.startswith("https://") else None
    with urllib.request.urlopen(start_url, timeout=timeout_s, context=ctx) as resp:
        html1 = resp.read().decode("utf-8", errors="replace")
    if "href='/form'" not in html1:
        raise RuntimeError("Start page missing /form link")

    form_url = urllib.parse.urljoin(start_url, "/form")
    with urllib.request.urlopen(form_url, timeout=timeout_s, context=ctx) as resp:
        html2 = resp.read().decode("utf-8", errors="replace")
    if "action='/submit'" not in html2:
        raise RuntimeError("Form page missing /submit form")

    submit_url = urllib.parse.urljoin(start_url, "/submit")
    data = urllib.parse.urlencode({"token": expected_token}).encode("ascii")
    req = urllib.request.Request(
        submit_url,
        data=data,
        headers={"Content-Type": "application/x-www-form-urlencoded"},
        method="POST",
    )
    with urllib.request.urlopen(req, timeout=timeout_s, context=ctx) as resp:
        html3 = resp.read().decode("utf-8", errors="replace")
    if f"SUBMIT_OK:{expected_token}" not in html3:
        raise RuntimeError(f"Submit response mismatch: {html3!r}")
    scheme = urllib.parse.urlparse(start_url).scheme
    return f"tcp-{scheme}"


def _cli() -> int:
    if len(sys.argv) >= 3 and sys.argv[1] == "generate-vlc-mp4":
        out = Path(sys.argv[2])
        dur = int(sys.argv[3]) if len(sys.argv) >= 4 else 6
        info = generate_vlc_mp4_fixture(out, duration_s=dur, allow_fallback=True)
        print(f"VLC_FIXTURE path={info['path']} size={info['size']} generator={info['generator']} has_av={info['has_av']}")
        return 0
    print("Usage: app_score_fixtures.py generate-vlc-mp4 <out_path> [duration_s]", file=sys.stderr)
    return 2


if __name__ == "__main__":
    sys.exit(_cli())
