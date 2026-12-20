/* SPDX-License-Identifier: MPL-2.0 */
#include "nw_internal.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <ctype.h>
#include <openssl/rand.h>
#include <openssl/sha.h>
#include <openssl/evp.h>

#define WS_GUID "258EAFA5-E914-47DA-95CA-C5AB0DC85B11"

struct nw_ws_session {
    bool is_server;
    bool auto_reply_ping;
    size_t max_msg_size;

    /* Handshake state */
    int hs_stage; /* 0 = build/send (client) or recv (server), 1 = recv (client) or send (server), 2 = done */
    char expected_accept[64];
    uint8_t *hs_tx;
    size_t hs_tx_len;
    size_t hs_tx_off;
    uint8_t *hs_rx;
    size_t hs_rx_len;
    size_t hs_rx_cap;

    /* Framing receive buffer */
    uint8_t *rx_buf;
    size_t rx_len;
    size_t rx_cap;

    /* Fragment assembly */
    uint8_t *frag_buf;
    size_t frag_len;
    size_t frag_cap;
    nw_ws_opcode_t frag_opcode;
    bool in_frag;
};

static void _ws_compute_accept(const char *key, char out_b64[64]) {
    char concat[160];
    snprintf(concat, sizeof(concat), "%s%s", key, WS_GUID);
    unsigned char digest[SHA_DIGEST_LENGTH];
    SHA1((const unsigned char *)concat, strlen(concat), digest);
    unsigned char b64[64];
    int n = EVP_EncodeBlock(b64, digest, SHA_DIGEST_LENGTH);
    if (n > 0 && n < 64) {
        memcpy(out_b64, b64, (size_t)n);
        out_b64[n] = '\0';
    } else {
        out_b64[0] = '\0';
    }
}

static bool _ws_rx_append(nw_ws_session_t *ws, const uint8_t *data, size_t len) {
    if (!data || len == 0) return true;
    if (ws->rx_len + len > ws->rx_cap) {
        size_t ncap = (ws->rx_len + len) * 2;
        if (ncap < 4096) ncap = 4096;
        uint8_t *nb = realloc(ws->rx_buf, ncap);
        if (!nb) return false;
        ws->rx_buf = nb;
        ws->rx_cap = ncap;
    }
    memcpy(ws->rx_buf + ws->rx_len, data, len);
    ws->rx_len += len;
    return true;
}

nw_ws_session_t *_nw_ws_create(bool is_server, nw_protocol_options_t ws_opts,
    const char *host, const char *path) {
    nw_ws_session_t *ws = calloc(1, sizeof(*ws));
    if (!ws) return NULL;
    ws->is_server = is_server;
    ws->auto_reply_ping = ws_opts ? ws_opts->ws_auto_reply_ping : true;
    ws->max_msg_size = (ws_opts && ws_opts->ws_max_message_size) ? ws_opts->ws_max_message_size : (16 * 1024 * 1024);

    if (!is_server) {
        unsigned char raw_key[16];
        if (RAND_bytes(raw_key, sizeof(raw_key)) != 1) {
            for (int i = 0; i < 16; i++) raw_key[i] = (unsigned char)(i * 17 + 3);
        }
        unsigned char key_b64[64];
        int klen = EVP_EncodeBlock(key_b64, raw_key, sizeof(raw_key));
        key_b64[klen] = '\0';
        _ws_compute_accept((const char *)key_b64, ws->expected_accept);

        const char *h = (host && host[0]) ? host : "localhost";
        const char *p = (path && path[0]) ? path : "/";

        size_t cap = 1024;
        if (ws_opts) {
            cap += ws_opts->ws_header_count * 256 + ws_opts->ws_subprotocol_count * 64;
        }
        char *req = malloc(cap);
        if (!req) { free(ws); return NULL; }
        int n = snprintf(req, cap,
            "GET %s HTTP/1.1\r\n"
            "Host: %s\r\n"
            "Upgrade: websocket\r\n"
            "Connection: Upgrade\r\n"
            "Sec-WebSocket-Key: %s\r\n"
            "Sec-WebSocket-Version: 13\r\n",
            p, h, (const char *)key_b64);
        if (ws_opts && ws_opts->ws_subprotocol_count > 0) {
            n += snprintf(req + n, cap - (size_t)n, "Sec-WebSocket-Protocol: ");
            for (size_t i = 0; i < ws_opts->ws_subprotocol_count; i++) {
                n += snprintf(req + n, cap - (size_t)n, "%s%s",
                              i > 0 ? ", " : "", ws_opts->ws_subprotocols[i]);
            }
            n += snprintf(req + n, cap - (size_t)n, "\r\n");
        }
        if (ws_opts) {
            for (size_t i = 0; i < ws_opts->ws_header_count; i++) {
                n += snprintf(req + n, cap - (size_t)n, "%s: %s\r\n",
                              ws_opts->ws_header_names[i], ws_opts->ws_header_values[i]);
            }
        }
        n += snprintf(req + n, cap - (size_t)n, "\r\n");
        ws->hs_tx = (uint8_t *)req;
        ws->hs_tx_len = (size_t)n;
        ws->hs_tx_off = 0;
    }
    return ws;
}

void _nw_ws_destroy(nw_ws_session_t *ws) {
    if (!ws) return;
    free(ws->hs_tx);
    free(ws->hs_rx);
    free(ws->rx_buf);
    free(ws->frag_buf);
    free(ws);
}

static const char *_find_header_value(const char *headers, const char *name, char *out, size_t out_cap) {
    size_t nlen = strlen(name);
    const char *p = headers;
    while (p && *p) {
        const char *eol = strstr(p, "\r\n");
        size_t line_len = eol ? (size_t)(eol - p) : strlen(p);
        if (line_len > nlen && strncasecmp(p, name, nlen) == 0 && p[nlen] == ':') {
            const char *v = p + nlen + 1;
            const char *end = p + line_len;
            while (v < end && (*v == ' ' || *v == '\t')) v++;
            while (end > v && (end[-1] == ' ' || end[-1] == '\t')) end--;
            size_t vlen = (size_t)(end - v);
            if (vlen >= out_cap) vlen = out_cap - 1;
            memcpy(out, v, vlen);
            out[vlen] = '\0';
            return out;
        }
        if (!eol) break;
        p = eol + 2;
    }
    return NULL;
}

static int _ws_read_headers(nw_ws_session_t *ws, nw_io_read_fn rfn, void *io_ctx, size_t *out_hdr_end) {
    for (;;) {
        for (size_t i = 0; i + 3 < ws->hs_rx_len; i++) {
            if (ws->hs_rx[i] == '\r' && ws->hs_rx[i+1] == '\n' &&
                ws->hs_rx[i+2] == '\r' && ws->hs_rx[i+3] == '\n') {
                *out_hdr_end = i + 4;
                return 0;
            }
        }
        if (ws->hs_rx_len >= 16384) return -1;
        if (ws->hs_rx_len + 2048 > ws->hs_rx_cap) {
            size_t ncap = ws->hs_rx_cap ? ws->hs_rx_cap * 2 : 4096;
            uint8_t *nb = realloc(ws->hs_rx, ncap);
            if (!nb) return -1;
            ws->hs_rx = nb;
            ws->hs_rx_cap = ncap;
        }
        ssize_t n = rfn(io_ctx, ws->hs_rx + ws->hs_rx_len, 2048);
        if (n == -2) return 1; /* want read */
        if (n == -3) return 2; /* want write */
        if (n <= 0) return -1;
        ws->hs_rx_len += (size_t)n;
    }
}

static int _ws_flush_tx(nw_ws_session_t *ws, nw_io_write_fn wfn, void *io_ctx) {
    while (ws->hs_tx_off < ws->hs_tx_len) {
        ssize_t n = wfn(io_ctx, ws->hs_tx + ws->hs_tx_off, ws->hs_tx_len - ws->hs_tx_off);
        if (n == -2) return 1; /* want read */
        if (n == -3) return 2; /* want write */
        if (n <= 0) return -1;
        ws->hs_tx_off += (size_t)n;
    }
    return 0;
}

int _nw_ws_handshake_step(nw_ws_session_t *ws, nw_io_read_fn rfn, nw_io_write_fn wfn, void *io_ctx) {
    if (!ws) return -1;
    if (ws->hs_stage == 2) return 0;

    if (!ws->is_server) {
        /* Client: stage 0 = send HTTP Upgrade request */
        if (ws->hs_stage == 0) {
            int rc = _ws_flush_tx(ws, wfn, io_ctx);
            if (rc != 0) return rc;
            ws->hs_stage = 1;
        }
        /* Client: stage 1 = read 101 Switching Protocols */
        if (ws->hs_stage == 1) {
            size_t hdr_end = 0;
            int rc = _ws_read_headers(ws, rfn, io_ctx, &hdr_end);
            if (rc != 0) return rc;

            char *hstr = strndup((const char *)ws->hs_rx, hdr_end);
            if (!hstr) return -1;
            bool ok = (strstr(hstr, " 101 ") != NULL || strstr(hstr, " 101\r\n") != NULL);
            char acc[128] = {0};
            if (ok && _find_header_value(hstr, "Sec-WebSocket-Accept", acc, sizeof(acc))) {
                ok = (strcmp(acc, ws->expected_accept) == 0);
            } else {
                ok = false;
            }
            free(hstr);
            if (!ok) return -1;

            /* Preserve any trailing bytes after HTTP headers into frame rx buffer */
            if (ws->hs_rx_len > hdr_end) {
                _ws_rx_append(ws, ws->hs_rx + hdr_end, ws->hs_rx_len - hdr_end);
            }
            ws->hs_stage = 2;
            return 0;
        }
    } else {
        /* Server: stage 0 = read client Upgrade request */
        if (ws->hs_stage == 0) {
            size_t hdr_end = 0;
            int rc = _ws_read_headers(ws, rfn, io_ctx, &hdr_end);
            if (rc != 0) return rc;

            char *hstr = strndup((const char *)ws->hs_rx, hdr_end);
            if (!hstr) return -1;
            char key[128] = {0};
            if (!_find_header_value(hstr, "Sec-WebSocket-Key", key, sizeof(key))) {
                free(hstr);
                return -1;
            }
            char proto[128] = {0};
            bool has_proto = (_find_header_value(hstr, "Sec-WebSocket-Protocol", proto, sizeof(proto)) != NULL);
            free(hstr);

            char accept[64] = {0};
            _ws_compute_accept(key, accept);

            char *resp = malloc(512);
            if (!resp) return -1;
            int n = snprintf(resp, 512,
                "HTTP/1.1 101 Switching Protocols\r\n"
                "Upgrade: websocket\r\n"
                "Connection: Upgrade\r\n"
                "Sec-WebSocket-Accept: %s\r\n",
                accept);
            if (has_proto && proto[0]) {
                char *comma = strchr(proto, ',');
                if (comma) *comma = '\0';
                n += snprintf(resp + n, 512 - (size_t)n, "Sec-WebSocket-Protocol: %s\r\n", proto);
            }
            n += snprintf(resp + n, 512 - (size_t)n, "\r\n");

            if (ws->hs_rx_len > hdr_end) {
                _ws_rx_append(ws, ws->hs_rx + hdr_end, ws->hs_rx_len - hdr_end);
            }
            ws->hs_tx = (uint8_t *)resp;
            ws->hs_tx_len = (size_t)n;
            ws->hs_tx_off = 0;
            ws->hs_stage = 1;
        }
        /* Server: stage 1 = send 101 Switching Protocols */
        if (ws->hs_stage == 1) {
            int rc = _ws_flush_tx(ws, wfn, io_ctx);
            if (rc != 0) return rc;
            ws->hs_stage = 2;
            return 0;
        }
    }
    return -1;
}

uint8_t *_nw_ws_encode_frame(nw_ws_session_t *ws, nw_ws_opcode_t opcode,
    const uint8_t *payload, size_t payload_len, size_t *out_wire_len) {
    if (!ws || !out_wire_len) return NULL;
    bool mask = !ws->is_server;
    size_t hdr_len = 2;
    if (payload_len <= 125) {
        hdr_len += 0;
    } else if (payload_len <= 65535) {
        hdr_len += 2;
    } else {
        hdr_len += 8;
    }
    if (mask) hdr_len += 4;

    uint8_t *wire = malloc(hdr_len + payload_len);
    if (!wire) return NULL;

    size_t pos = 0;
    wire[pos++] = (uint8_t)(0x80u | ((uint8_t)opcode & 0x0Fu)); /* FIN=1 */
    uint8_t mask_bit = mask ? 0x80u : 0x00u;
    if (payload_len <= 125) {
        wire[pos++] = (uint8_t)(mask_bit | (uint8_t)payload_len);
    } else if (payload_len <= 65535) {
        wire[pos++] = (uint8_t)(mask_bit | 126u);
        wire[pos++] = (uint8_t)((payload_len >> 8) & 0xFFu);
        wire[pos++] = (uint8_t)(payload_len & 0xFFu);
    } else {
        wire[pos++] = (uint8_t)(mask_bit | 127u);
        uint64_t l64 = (uint64_t)payload_len;
        for (int i = 7; i >= 0; i--) {
            wire[pos++] = (uint8_t)((l64 >> (i * 8)) & 0xFFu);
        }
    }

    uint8_t mkey[4] = {0, 0, 0, 0};
    if (mask) {
        if (RAND_bytes(mkey, 4) != 1) {
            mkey[0] = 0x37; mkey[1] = 0xFA; mkey[2] = 0x21; mkey[3] = 0x3D;
        }
        memcpy(wire + pos, mkey, 4);
        pos += 4;
    }
    if (payload && payload_len > 0) {
        if (mask) {
            for (size_t i = 0; i < payload_len; i++) {
                wire[pos + i] = payload[i] ^ mkey[i & 3u];
            }
        } else {
            memcpy(wire + pos, payload, payload_len);
        }
        pos += payload_len;
    }
    *out_wire_len = pos;
    return wire;
}

bool _nw_ws_has_buffered_frame(nw_ws_session_t *ws) {
    return ws && ws->rx_len >= 2;
}

int _nw_ws_feed(nw_ws_session_t *ws, const uint8_t *data, size_t len,
    uint8_t **out_payload, size_t *out_len, nw_ws_opcode_t *out_opcode,
    nw_ws_close_code_t *out_close_code, uint8_t **out_pong, size_t *out_pong_len) {
    if (!ws) return -1;
    if (out_payload) *out_payload = NULL;
    if (out_len) *out_len = 0;
    if (out_opcode) *out_opcode = nw_ws_opcode_invalid;
    if (out_close_code) *out_close_code = nw_ws_close_code_no_status_received;
    if (out_pong) *out_pong = NULL;
    if (out_pong_len) *out_pong_len = 0;

    if (data && len > 0) {
        if (!_ws_rx_append(ws, data, len)) return -1;
    }

    for (;;) {
        if (ws->rx_len < 2) return 0;
        uint8_t b0 = ws->rx_buf[0];
        uint8_t b1 = ws->rx_buf[1];
        bool fin = (b0 & 0x80u) != 0;
        nw_ws_opcode_t op = (nw_ws_opcode_t)(b0 & 0x0Fu);
        bool masked = (b1 & 0x80u) != 0;
        uint64_t plen = (uint64_t)(b1 & 0x7Fu);
        size_t hdr_len = 2;

        if (plen == 126) {
            if (ws->rx_len < 4) return 0;
            plen = ((uint64_t)ws->rx_buf[2] << 8) | (uint64_t)ws->rx_buf[3];
            hdr_len = 4;
        } else if (plen == 127) {
            if (ws->rx_len < 10) return 0;
            plen = 0;
            for (int i = 0; i < 8; i++) {
                plen = (plen << 8) | (uint64_t)ws->rx_buf[2 + i];
            }
            hdr_len = 10;
        }
        if (plen > ws->max_msg_size) return -1;

        uint8_t mkey[4] = {0};
        if (masked) {
            if (ws->rx_len < hdr_len + 4) return 0;
            memcpy(mkey, ws->rx_buf + hdr_len, 4);
            hdr_len += 4;
        }

        if (ws->rx_len < hdr_len + (size_t)plen) return 0;

        /* Extract and unmask frame payload */
        size_t flen = (size_t)plen;
        uint8_t *fbuf = malloc(flen + 1);
        if (!fbuf) return -1;
        if (flen > 0) {
            memcpy(fbuf, ws->rx_buf + hdr_len, flen);
            if (masked) {
                for (size_t i = 0; i < flen; i++) fbuf[i] ^= mkey[i & 3u];
            }
        }
        fbuf[flen] = 0;

        /* Consume frame from rx_buf */
        size_t consumed = hdr_len + flen;
        size_t remain = ws->rx_len - consumed;
        if (remain > 0) memmove(ws->rx_buf, ws->rx_buf + consumed, remain);
        ws->rx_len = remain;

        /* Control frames */
        if (op == nw_ws_opcode_ping) {
            if (ws->auto_reply_ping && out_pong && out_pong_len) {
                *out_pong = _nw_ws_encode_frame(ws, nw_ws_opcode_pong, fbuf, flen, out_pong_len);
                free(fbuf);
                /* Continue checking if another data frame is already buffered */
                if (*out_pong) {
                    /* Return 0 with out_pong populated so caller flushes pong */
                    return 0;
                }
                continue;
            }
            if (out_payload) *out_payload = fbuf; else free(fbuf);
            if (out_len) *out_len = flen;
            if (out_opcode) *out_opcode = op;
            return 1;
        }
        if (op == nw_ws_opcode_pong) {
            free(fbuf);
            continue;
        }
        if (op == nw_ws_opcode_close) {
            nw_ws_close_code_t cc = nw_ws_close_code_no_status_received;
            if (flen >= 2) {
                cc = (nw_ws_close_code_t)(((uint16_t)fbuf[0] << 8) | (uint16_t)fbuf[1]);
            }
            if (out_close_code) *out_close_code = cc;
            if (out_payload) *out_payload = fbuf; else free(fbuf);
            if (out_len) *out_len = flen;
            if (out_opcode) *out_opcode = op;
            return 1;
        }

        /* Data frames (text / binary / continuation) */
        if (!fin || op == nw_ws_opcode_cont) {
            if (op != nw_ws_opcode_cont) {
                ws->frag_opcode = op;
                ws->frag_len = 0;
                ws->in_frag = true;
            }
            if (!ws->in_frag) { free(fbuf); return -1; }
            if (ws->frag_len + flen > ws->max_msg_size) { free(fbuf); return -1; }
            if (ws->frag_len + flen + 1 > ws->frag_cap) {
                size_t ncap = (ws->frag_len + flen + 1) * 2;
                uint8_t *nb = realloc(ws->frag_buf, ncap);
                if (!nb) { free(fbuf); return -1; }
                ws->frag_buf = nb;
                ws->frag_cap = ncap;
            }
            if (flen > 0) memcpy(ws->frag_buf + ws->frag_len, fbuf, flen);
            ws->frag_len += flen;
            ws->frag_buf[ws->frag_len] = 0;
            free(fbuf);
            if (!fin) continue;

            /* Reassembled complete message */
            uint8_t *msg = malloc(ws->frag_len + 1);
            if (!msg) return -1;
            memcpy(msg, ws->frag_buf, ws->frag_len + 1);
            if (out_payload) *out_payload = msg; else free(msg);
            if (out_len) *out_len = ws->frag_len;
            if (out_opcode) *out_opcode = ws->frag_opcode;
            ws->frag_len = 0;
            ws->in_frag = false;
            return 1;
        }

        /* Single-frame complete message */
        if (out_payload) *out_payload = fbuf; else free(fbuf);
        if (out_len) *out_len = flen;
        if (out_opcode) *out_opcode = op;
        return 1;
    }
}
