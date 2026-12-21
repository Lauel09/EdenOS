/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * main.cpp -- EdenOS lazy-activated local AI daemon (/System/Library/CoreServices/eden-modeld).
 *
 * Features:
 *  - Lazy Mach/XPC activation (org.edenos.modeld; RunAtLoad=false, KeepAlive=false)
 *  - Strictly opt-in by default (reads org.edenos.ai Enabled flag)
 *  - RAM-aware admission gating via sysctl(hw.memsize) + host_statistics64(HOST_VM_INFO64)
 *  - Shared libllama.dylib + dynamic /usr/lib/ggml backends
 *  - Token streaming + GBNF JSON-Schema constrained decoding
 *  - Opt-in loopback-only (127.0.0.1:11435) OpenAI-compatible HTTP API
 *  - Idle unload + clean exit(0) after IdleTimeoutSec (default 120s, env EDEN_MODELD_IDLE_TIMEOUT_SEC)
 */

#include "eden_modeld_proto.h"
#include "json_schema_gbnf.h"

#include <ggml-backend.h>
#include <llama.h>

#include <arpa/inet.h>
#include <dirent.h>
#include <dispatch/dispatch.h>
#include <errno.h>
#include <fcntl.h>
#include <mach/mach.h>
#include <mach/mach_host.h>
#include <netinet/in.h>
#include <pthread.h>
#include <signal.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/sysctl.h>
#include <time.h>
#include <unistd.h>
#include <xpc/xpc.h>

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <mutex>
#include <sstream>
#include <string>
#include <vector>

#pragma clang diagnostic ignored "-Wdeprecated-declarations"

namespace {

static double monotonic_sec(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec / 1e9;
}

struct ModelEntry {
    std::string name;
    std::string path;
    uint64_t size_bytes = 0;
};

struct MemInfo {
    uint64_t total_bytes = 0;
    uint64_t avail_bytes = 0;
    uint64_t safe_budget_bytes = 0;
};

static MemInfo query_system_memory(void) {
    MemInfo mi;
    uint64_t memsize = 0;
    size_t len = sizeof(memsize);
    if (sysctlbyname("hw.memsize", &memsize, &len, nullptr, 0) == 0 && memsize > 0) {
        mi.total_bytes = memsize;
    } else {
        mi.total_bytes = 2ULL * 1024ULL * 1024ULL * 1024ULL;
    }

    vm_size_t page_size = 4096;
    host_page_size(mach_host_self(), &page_size);

    vm_statistics64_data_t vmstat;
    mach_msg_type_number_t count = HOST_VM_INFO64_COUNT;
    if (host_statistics64(mach_host_self(), HOST_VM_INFO64, (host_info64_t)&vmstat, &count) ==
        KERN_SUCCESS) {
        uint64_t free_pages = (uint64_t)vmstat.free_count + (uint64_t)vmstat.inactive_count +
                              (uint64_t)vmstat.speculative_count;
        mi.avail_bytes = free_pages * (uint64_t)page_size;
    }
    if (mi.avail_bytes == 0 || mi.avail_bytes > mi.total_bytes) {
        mi.avail_bytes = mi.total_bytes / 2;
    }

    /* Safe budget: min(50% of physical RAM, 75% of available RAM) */
    uint64_t half_total = mi.total_bytes / 2;
    uint64_t three_quarters_avail = (mi.avail_bytes * 3) / 4;
    mi.safe_budget_bytes = std::min(half_total, three_quarters_avail);
    return mi;
}

static void scan_models_in_dir(const std::string &dir, std::vector<ModelEntry> &out) {
    DIR *dp = opendir(dir.c_str());
    if (!dp)
        return;
    struct dirent *de;
    while ((de = readdir(dp)) != nullptr) {
        if (de->d_name[0] == '.')
            continue;
        std::string fname(de->d_name);
        if (fname.size() < 5 || fname.substr(fname.size() - 5) != ".gguf")
            continue;
        std::string full = dir + "/" + fname;
        struct stat st;
        if (stat(full.c_str(), &st) != 0 || !S_ISREG(st.st_mode))
            continue;
        bool dup = false;
        for (const auto &e : out) {
            if (e.name == fname) {
                dup = true;
                break;
            }
        }
        if (!dup) {
            ModelEntry me;
            me.name = fname;
            me.path = full;
            me.size_bytes = (uint64_t)st.st_size;
            out.push_back(std::move(me));
        }
    }
    closedir(dp);
}

static std::vector<ModelEntry> discover_models(void) {
    std::vector<ModelEntry> models;
    const char *home = getenv("HOME");
    if (home && *home) {
        scan_models_in_dir(std::string(home) + "/Library/Application Support/EdenAI/models",
                           models);
    }
    scan_models_in_dir(EDEN_AI_MODELS_SYSTEM_DIR, models);
    std::sort(models.begin(), models.end(),
              [](const ModelEntry &a, const ModelEntry &b) { return a.name < b.name; });
    return models;
}

static bool resolve_model_path(const std::string &requested, std::string &out_name,
                               std::string &out_path, uint64_t &out_size) {
    /* Direct path */
    if (!requested.empty() && requested[0] == '/') {
        struct stat st;
        if (stat(requested.c_str(), &st) == 0 && S_ISREG(st.st_mode)) {
            size_t slash = requested.find_last_of('/');
            out_name = (slash != std::string::npos) ? requested.substr(slash + 1) : requested;
            out_path = requested;
            out_size = (uint64_t)st.st_size;
            return true;
        }
    }

    auto models = discover_models();
    if (models.empty())
        return false;

    if (requested.empty()) {
        eden_ai_prefs_t prefs;
        eden_ai_prefs_load(&prefs);
        if (prefs.default_model[0]) {
            for (const auto &m : models) {
                if (m.name == prefs.default_model || m.path == prefs.default_model) {
                    out_name = m.name;
                    out_path = m.path;
                    out_size = m.size_bytes;
                    return true;
                }
            }
        }
        out_name = models[0].name;
        out_path = models[0].path;
        out_size = models[0].size_bytes;
        return true;
    }

    for (const auto &m : models) {
        if (m.name == requested || m.name == requested + ".gguf" || m.path == requested) {
            out_name = m.name;
            out_path = m.path;
            out_size = m.size_bytes;
            return true;
        }
    }
    return false;
}

struct DaemonState {
    std::mutex engine_mu;
    bool backend_inited = false;
    llama_model *model = nullptr;
    llama_context *ctx = nullptr;
    std::string loaded_model_name;
    std::string loaded_model_path;
    uint32_t loaded_n_ctx = 0;

    std::atomic<int> active_requests{0};
    std::atomic<double> last_activity{0.0};
    std::atomic<int> idle_timeout_sec{EDEN_AI_DEFAULT_IDLE_TIMEOUT};
    std::atomic<bool> shutting_down{false};

    /* Loopback HTTP server state */
    std::mutex http_mu;
    bool http_running = false;
    int http_listen_fd = -1;
    int http_port = EDEN_AI_DEFAULT_HTTP_PORT;
    pthread_t http_thread{};
};

static DaemonState g_state;

static void touch_activity(void) {
    g_state.last_activity.store(monotonic_sec());
}

static void quiet_llama_log(enum ggml_log_level level, const char *text, void *user_data) {
    (void)user_data;
    if (level == GGML_LOG_LEVEL_ERROR) {
        fprintf(stderr, "eden-modeld[llama]: %s", text);
    }
}

static void ensure_backend_inited_locked(void) {
    if (g_state.backend_inited)
        return;
    llama_log_set(quiet_llama_log, nullptr);
    ggml_backend_load_all_from_path("/usr/lib/ggml");
    llama_backend_init();
    g_state.backend_inited = true;
}

static void unload_model_locked(void) {
    if (g_state.ctx) {
        llama_free(g_state.ctx);
        g_state.ctx = nullptr;
    }
    if (g_state.model) {
        llama_model_free(g_state.model);
        g_state.model = nullptr;
    }
    g_state.loaded_model_name.clear();
    g_state.loaded_model_path.clear();
    g_state.loaded_n_ctx = 0;
}

struct LoadResult {
    int err_code = EDEN_AI_OK;
    std::string err_msg;
    std::string model_name;
    uint64_t estimated_bytes = 0;
    uint64_t safe_budget_bytes = 0;
};

static LoadResult ensure_model_loaded_locked(const std::string &requested_model, uint32_t n_ctx,
                                             uint64_t budget_override_bytes) {
    LoadResult res;
    if (n_ctx == 0)
        n_ctx = 512;
    if (n_ctx > 8192)
        n_ctx = 8192;

    MemInfo mi = query_system_memory();
    res.safe_budget_bytes = mi.safe_budget_bytes;

    /* Explicit RAM budget refusal check (even before looking up model) */
    if (budget_override_bytes > 0) {
        res.estimated_bytes = budget_override_bytes;
        if (budget_override_bytes > mi.safe_budget_bytes) {
            res.err_code = EDEN_AI_ERR_INSUFFICIENT_MEMORY;
            res.err_msg = "Requested model/context budget (" +
                          std::to_string(budget_override_bytes / (1024 * 1024)) +
                          " MiB) exceeds safe available RAM budget (" +
                          std::to_string(mi.safe_budget_bytes / (1024 * 1024)) + " MiB)";
            return res;
        }
    }

    std::string mname, mpath;
    uint64_t fsize = 0;
    if (!resolve_model_path(requested_model, mname, mpath, fsize)) {
        res.err_code = EDEN_AI_ERR_MODEL_NOT_FOUND;
        res.err_msg = "No local GGUF model found matching '" + requested_model + "'";
        return res;
    }
    res.model_name = mname;

    /* RAM-aware admission gating: weights (~1.15x file size) + KV cache estimate */
    uint64_t kv_est = (uint64_t)n_ctx * 65536ULL;
    uint64_t est = (uint64_t)((double)fsize * 1.15) + kv_est;
    if (budget_override_bytes > est)
        est = budget_override_bytes;
    res.estimated_bytes = est;

    if (est > mi.safe_budget_bytes) {
        res.err_code = EDEN_AI_ERR_INSUFFICIENT_MEMORY;
        res.err_msg = "Model '" + mname + "' estimated footprint (" +
                      std::to_string(est / (1024 * 1024)) +
                      " MiB) exceeds safe available RAM budget (" +
                      std::to_string(mi.safe_budget_bytes / (1024 * 1024)) + " MiB)";
        return res;
    }

    if (g_state.model && g_state.ctx && g_state.loaded_model_path == mpath &&
        g_state.loaded_n_ctx >= n_ctx) {
        return res;
    }

    unload_model_locked();
    ensure_backend_inited_locked();

    llama_model_params mparams = llama_model_default_params();
    mparams.n_gpu_layers = 0;
    const char *env_ngl = getenv("EDEN_MODELD_GPU_LAYERS");
    if (env_ngl && *env_ngl)
        mparams.n_gpu_layers = atoi(env_ngl);

    llama_model *mdl = llama_model_load_from_file(mpath.c_str(), mparams);
    if (!mdl) {
        res.err_code = EDEN_AI_ERR_MODEL_LOAD_FAILED;
        res.err_msg = "llama_model_load_from_file failed for " + mpath;
        return res;
    }

    llama_context_params cparams = llama_context_default_params();
    cparams.n_ctx = n_ctx;
    cparams.n_batch = std::min<uint32_t>(n_ctx, 512);
    cparams.n_threads = 2;
    cparams.n_threads_batch = 2;
    cparams.no_perf = true;

    llama_context *ctx = llama_init_from_model(mdl, cparams);
    if (!ctx) {
        llama_model_free(mdl);
        res.err_code = EDEN_AI_ERR_MODEL_LOAD_FAILED;
        res.err_msg = "llama_init_from_model failed for " + mpath;
        return res;
    }

    g_state.model = mdl;
    g_state.ctx = ctx;
    g_state.loaded_model_name = mname;
    g_state.loaded_model_path = mpath;
    g_state.loaded_n_ctx = n_ctx;
    return res;
}

struct GenRequest {
    std::string model;
    std::string prompt;
    std::string system_prompt;
    std::string json_schema;
    std::string gbnf_grammar;
    int max_tokens = 64;
    float temperature = 0.0f;
    uint32_t n_ctx = 512;
    uint64_t budget_override_bytes = 0;
};

struct GenResult {
    int err_code = EDEN_AI_OK;
    std::string err_msg;
    std::string model_name;
    std::string text;
    int tokens_generated = 0;
    std::string finish_reason = "stop";
};

static GenResult run_generation(const GenRequest &req,
                                const std::function<void(const std::string &, int)> &on_token) {
    GenResult out;

    eden_ai_prefs_t prefs;
    eden_ai_prefs_load(&prefs);
    if (!prefs.enabled) {
        out.err_code = EDEN_AI_ERR_NOT_ENABLED;
        out.err_msg = "Local AI is disabled (opt-in required via 'eden-ai-ctl enable')";
        return out;
    }

    std::string compiled_gbnf;
    if (!req.json_schema.empty()) {
        std::string gerr;
        if (!eden_json_schema_to_gbnf(req.json_schema, compiled_gbnf, gerr)) {
            out.err_code = EDEN_AI_ERR_GRAMMAR_INVALID;
            out.err_msg = "JSON Schema -> GBNF compilation failed: " + gerr;
            return out;
        }
    } else if (!req.gbnf_grammar.empty()) {
        compiled_gbnf = req.gbnf_grammar;
    }

    g_state.active_requests.fetch_add(1);
    touch_activity();

    {
        std::lock_guard<std::mutex> lk(g_state.engine_mu);
        LoadResult lr = ensure_model_loaded_locked(req.model, req.n_ctx, req.budget_override_bytes);
        if (lr.err_code != EDEN_AI_OK) {
            out.err_code = lr.err_code;
            out.err_msg = lr.err_msg;
            g_state.active_requests.fetch_sub(1);
            touch_activity();
            return out;
        }
        out.model_name = lr.model_name;

        const llama_vocab *vocab = llama_model_get_vocab(g_state.model);
        std::string full_prompt = req.prompt;
        if (!req.system_prompt.empty()) {
            full_prompt = req.system_prompt + "\n\n" + req.prompt;
        }
        if (full_prompt.empty())
            full_prompt = "Hello";

        int32_t n_prompt = -llama_tokenize(vocab, full_prompt.c_str(), (int32_t)full_prompt.size(),
                                           nullptr, 0, true, true);
        if (n_prompt <= 0)
            n_prompt = 1;
        std::vector<llama_token> prompt_tokens((size_t)n_prompt);
        int32_t got = llama_tokenize(vocab, full_prompt.c_str(), (int32_t)full_prompt.size(),
                                     prompt_tokens.data(), n_prompt, true, true);
        if (got <= 0) {
            prompt_tokens.resize(1);
            prompt_tokens[0] = llama_vocab_bos(vocab);
            if (prompt_tokens[0] < 0)
                prompt_tokens[0] = 0;
        } else {
            prompt_tokens.resize((size_t)got);
        }

        uint32_t max_prompt = (g_state.loaded_n_ctx > 32) ? (g_state.loaded_n_ctx - 32) : 16;
        if (prompt_tokens.size() > max_prompt) {
            prompt_tokens.resize(max_prompt);
        }

        llama_memory_clear(llama_get_memory(g_state.ctx), true);

        llama_batch batch =
            llama_batch_get_one(prompt_tokens.data(), (int32_t)prompt_tokens.size());
        if (llama_decode(g_state.ctx, batch) != 0) {
            out.err_code = EDEN_AI_ERR_INFERENCE_FAILED;
            out.err_msg = "llama_decode failed on prompt";
            g_state.active_requests.fetch_sub(1);
            touch_activity();
            return out;
        }

        llama_sampler_chain_params sparams = llama_sampler_chain_default_params();
        sparams.no_perf = true;
        llama_sampler *smpl = llama_sampler_chain_init(sparams);

        if (!compiled_gbnf.empty()) {
            llama_sampler *gsmpl = llama_sampler_init_grammar(vocab, compiled_gbnf.c_str(), "root");
            if (!gsmpl) {
                llama_sampler_free(smpl);
                out.err_code = EDEN_AI_ERR_GRAMMAR_INVALID;
                out.err_msg = "llama_sampler_init_grammar rejected compiled GBNF";
                g_state.active_requests.fetch_sub(1);
                touch_activity();
                return out;
            }
            llama_sampler_chain_add(smpl, gsmpl);
        }

        if (req.temperature <= 0.01f) {
            llama_sampler_chain_add(smpl, llama_sampler_init_greedy());
        } else {
            llama_sampler_chain_add(smpl, llama_sampler_init_top_k(40));
            llama_sampler_chain_add(smpl, llama_sampler_init_temp(req.temperature));
            llama_sampler_chain_add(smpl, llama_sampler_init_dist(42));
        }

        int max_toks = req.max_tokens > 0 ? req.max_tokens : 64;
        if (max_toks > 512)
            max_toks = 512;

        out.finish_reason = "length";
        for (int i = 0; i < max_toks; i++) {
            llama_token tok = llama_sampler_sample(smpl, g_state.ctx, -1);
            if (tok == LLAMA_TOKEN_NULL || llama_vocab_is_eog(vocab, tok)) {
                out.finish_reason = "stop";
                break;
            }

            char piece[256];
            int32_t n = llama_token_to_piece(vocab, tok, piece, (int32_t)sizeof(piece), 0, true);
            if (n > 0) {
                std::string s(piece, (size_t)n);
                out.text += s;
                out.tokens_generated++;
                if (on_token)
                    on_token(s, out.tokens_generated - 1);
            } else {
                out.tokens_generated++;
            }

            llama_batch next_batch = llama_batch_get_one(&tok, 1);
            if (llama_decode(g_state.ctx, next_batch) != 0) {
                out.finish_reason = "error";
                break;
            }
        }

        llama_sampler_free(smpl);
    }

    g_state.active_requests.fetch_sub(1);
    touch_activity();
    return out;
}

/* ==================== Opt-In Loopback-Only HTTP Server ==================== */

static void send_http_response(int fd, int status, const char *status_text,
                               const std::string &body) {
    std::ostringstream oss;
    oss << "HTTP/1.1 " << status << " " << status_text << "\r\n"
        << "Content-Type: application/json\r\n"
        << "Content-Length: " << body.size() << "\r\n"
        << "Connection: close\r\n\r\n"
        << body;
    std::string raw = oss.str();
    size_t sent = 0;
    while (sent < raw.size()) {
        ssize_t n = send(fd, raw.data() + sent, raw.size() - sent, 0);
        if (n <= 0)
            break;
        sent += (size_t)n;
    }
}

static void handle_http_client(int cfd) {
    struct timeval tv;
    tv.tv_sec = 5;
    tv.tv_usec = 0;
    setsockopt(cfd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));

    std::string req_buf;
    char tmp[4096];
    size_t header_end = std::string::npos;
    size_t content_len = 0;

    while (req_buf.size() < 65536) {
        ssize_t n = recv(cfd, tmp, sizeof(tmp), 0);
        if (n <= 0)
            break;
        req_buf.append(tmp, (size_t)n);
        if (header_end == std::string::npos) {
            header_end = req_buf.find("\r\n\r\n");
            if (header_end != std::string::npos) {
                std::string hdrs = req_buf.substr(0, header_end);
                size_t cl = hdrs.find("Content-Length:");
                if (cl == std::string::npos)
                    cl = hdrs.find("content-length:");
                if (cl != std::string::npos) {
                    content_len = (size_t)strtoul(hdrs.c_str() + cl + 15, nullptr, 10);
                }
            }
        }
        if (header_end != std::string::npos && req_buf.size() >= header_end + 4 + content_len) {
            break;
        }
    }

    if (req_buf.empty()) {
        close(cfd);
        return;
    }

    touch_activity();

    size_t line_end = req_buf.find("\r\n");
    std::string req_line = (line_end != std::string::npos) ? req_buf.substr(0, line_end) : req_buf;
    std::string method, path;
    {
        std::istringstream iss(req_line);
        iss >> method >> path;
    }

    std::string body = (header_end != std::string::npos && req_buf.size() > header_end + 4)
                           ? req_buf.substr(header_end + 4)
                           : "";

    if (method == "GET" && (path == "/v1/models" || path == "/v1/models/")) {
        auto models = discover_models();
        std::ostringstream oss;
        oss << "{\"object\":\"list\",\"data\":[";
        for (size_t i = 0; i < models.size(); i++) {
            if (i > 0)
                oss << ",";
            oss << "{\"id\":\"" << eden_json_escape(models[i].name)
                << "\",\"object\":\"model\",\"owned_by\":\"local\","
                << "\"size_bytes\":" << models[i].size_bytes << "}";
        }
        oss << "]}";
        send_http_response(cfd, 200, "OK", oss.str());
    } else if (method == "POST" && path == "/v1/chat/completions") {
        GenRequest greq;
        eden_json_get_string(body, "model", greq.model);
        eden_json_get_int(body, "max_tokens", greq.max_tokens);
        if (greq.max_tokens <= 0)
            greq.max_tokens = 64;

        /* Extract prompt from messages[].content or top-level prompt */
        if (!eden_json_get_string(body, "prompt", greq.prompt)) {
            size_t cpos = body.rfind("\"content\"");
            if (cpos != std::string::npos) {
                std::string sub = "{" + body.substr(cpos);
                eden_json_get_string(sub, "content", greq.prompt);
            }
        }
        std::string rfmt;
        if (eden_json_get_raw_value(body, "response_format", rfmt)) {
            std::string js;
            if (eden_json_get_raw_value(rfmt, "schema", js)) {
                greq.json_schema = js;
            }
        }

        GenResult gres = run_generation(greq, nullptr);
        if (gres.err_code != EDEN_AI_OK) {
            std::ostringstream err;
            err << "{\"error\":{\"code\":\"" << eden_ai_error_name(gres.err_code)
                << "\",\"message\":\"" << eden_json_escape(gres.err_msg) << "\"}}";
            send_http_response(cfd, 400, "Bad Request", err.str());
        } else {
            std::ostringstream oss;
            oss << "{\"id\":\"chatcmpl-eden\",\"object\":\"chat.completion\","
                << "\"model\":\"" << eden_json_escape(gres.model_name) << "\","
                << "\"choices\":[{\"index\":0,\"message\":{\"role\":\"assistant\","
                << "\"content\":\"" << eden_json_escape(gres.text) << "\"},"
                << "\"finish_reason\":\"" << gres.finish_reason << "\"}],"
                << "\"usage\":{\"completion_tokens\":" << gres.tokens_generated << "}}";
            send_http_response(cfd, 200, "OK", oss.str());
        }
    } else {
        send_http_response(cfd, 404, "Not Found", "{\"error\":\"not_found\"}");
    }

    close(cfd);
}

static void *http_server_thread(void *arg) {
    (void)arg;
    for (;;) {
        int lfd = -1;
        {
            std::lock_guard<std::mutex> lk(g_state.http_mu);
            if (!g_state.http_running || g_state.http_listen_fd < 0)
                break;
            lfd = g_state.http_listen_fd;
        }
        struct sockaddr_in caddr;
        socklen_t clen = sizeof(caddr);
        int cfd = accept(lfd, (struct sockaddr *)&caddr, &clen);
        if (cfd < 0) {
            if (errno == EINTR)
                continue;
            break;
        }
        /* Double-check loopback peer address */
        if (ntohl(caddr.sin_addr.s_addr) != INADDR_LOOPBACK) {
            close(cfd);
            continue;
        }
        handle_http_client(cfd);
    }
    return nullptr;
}

static void stop_http_server(void) {
    pthread_t th{};
    bool join = false;
    {
        std::lock_guard<std::mutex> lk(g_state.http_mu);
        if (!g_state.http_running)
            return;
        g_state.http_running = false;
        if (g_state.http_listen_fd >= 0) {
            shutdown(g_state.http_listen_fd, SHUT_RDWR);
            close(g_state.http_listen_fd);
            g_state.http_listen_fd = -1;
        }
        th = g_state.http_thread;
        join = true;
    }
    if (join)
        pthread_join(th, nullptr);
}

static bool start_http_server(int port) {
    std::lock_guard<std::mutex> lk(g_state.http_mu);
    if (g_state.http_running)
        return true;

    int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0)
        return false;

    int yes = 1;
    setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof(yes));

    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    /* STRICTLY LOOPBACK ONLY (127.0.0.1) -- NEVER 0.0.0.0 */
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    addr.sin_port = htons((uint16_t)port);

    if (bind(fd, (struct sockaddr *)&addr, sizeof(addr)) != 0 || listen(fd, 16) != 0) {
        close(fd);
        return false;
    }

    g_state.http_listen_fd = fd;
    g_state.http_port = port;
    g_state.http_running = true;
    if (pthread_create(&g_state.http_thread, nullptr, http_server_thread, nullptr) != 0) {
        close(fd);
        g_state.http_listen_fd = -1;
        g_state.http_running = false;
        return false;
    }
    return true;
}

static bool is_http_running(void) {
    std::lock_guard<std::mutex> lk(g_state.http_mu);
    return g_state.http_running;
}

/* ==================== XPC Request Handler ==================== */

static void handle_xpc_message(xpc_connection_t peer, xpc_object_t msg) {
    touch_activity();
    const char *op = xpc_dictionary_get_string(msg, "op");
    xpc_object_t reply = xpc_dictionary_create_reply(msg);
    if (!op) {
        if (reply) {
            xpc_dictionary_set_bool(reply, "ok", false);
            xpc_dictionary_set_int64(reply, "error_code", EDEN_AI_ERR_INVALID_REQUEST);
            xpc_dictionary_set_string(reply, "error", "missing op");
            xpc_connection_send_message(peer, reply);
            xpc_release(reply);
        }
        return;
    }

    eden_ai_prefs_t prefs;
    eden_ai_prefs_load(&prefs);
    g_state.idle_timeout_sec.store(prefs.idle_timeout_sec);

    if (strcmp(op, "status") == 0) {
        MemInfo mi = query_system_memory();
        if (reply) {
            xpc_dictionary_set_bool(reply, "ok", true);
            xpc_dictionary_set_int64(reply, "pid", (int64_t)getpid());
            xpc_dictionary_set_bool(reply, "enabled", prefs.enabled);
            xpc_dictionary_set_bool(reply, "http_enabled", prefs.http_enabled);
            xpc_dictionary_set_bool(reply, "http_listening", is_http_running());
            xpc_dictionary_set_int64(reply, "http_port", (int64_t)prefs.http_port);
            xpc_dictionary_set_int64(reply, "idle_timeout_sec", (int64_t)prefs.idle_timeout_sec);
            xpc_dictionary_set_uint64(reply, "mem_total_bytes", mi.total_bytes);
            xpc_dictionary_set_uint64(reply, "mem_avail_bytes", mi.avail_bytes);
            xpc_dictionary_set_uint64(reply, "mem_safe_budget_bytes", mi.safe_budget_bytes);
            std::lock_guard<std::mutex> lk(g_state.engine_mu);
            xpc_dictionary_set_string(reply, "loaded_model", g_state.loaded_model_name.c_str());
        }
    } else if (strcmp(op, "list_models") == 0) {
        auto models = discover_models();
        std::string loaded;
        {
            std::lock_guard<std::mutex> lk(g_state.engine_mu);
            loaded = g_state.loaded_model_name;
        }
        if (reply) {
            xpc_dictionary_set_bool(reply, "ok", true);
            xpc_object_t arr = xpc_array_create(NULL, 0);
            for (const auto &m : models) {
                xpc_object_t d = xpc_dictionary_create(NULL, NULL, 0);
                xpc_dictionary_set_string(d, "name", m.name.c_str());
                xpc_dictionary_set_string(d, "path", m.path.c_str());
                xpc_dictionary_set_uint64(d, "size_bytes", m.size_bytes);
                xpc_dictionary_set_bool(d, "loaded", !loaded.empty() && loaded == m.name);
                xpc_array_append_value(arr, d);
                xpc_release(d);
            }
            xpc_dictionary_set_value(reply, "models", arr);
            xpc_release(arr);
        }
    } else if (strcmp(op, "load_model") == 0) {
        if (!prefs.enabled) {
            if (reply) {
                xpc_dictionary_set_bool(reply, "ok", false);
                xpc_dictionary_set_int64(reply, "error_code", EDEN_AI_ERR_NOT_ENABLED);
                xpc_dictionary_set_string(reply, "error_name",
                                          eden_ai_error_name(EDEN_AI_ERR_NOT_ENABLED));
                xpc_dictionary_set_string(reply, "error", "Local AI is disabled");
            }
        } else {
            const char *mdl = xpc_dictionary_get_string(msg, "model");
            uint32_t n_ctx = (uint32_t)xpc_dictionary_get_uint64(msg, "n_ctx");
            uint64_t budget = xpc_dictionary_get_uint64(msg, "budget_override_bytes");
            std::lock_guard<std::mutex> lk(g_state.engine_mu);
            LoadResult lr = ensure_model_loaded_locked(mdl ? mdl : "", n_ctx, budget);
            if (reply) {
                xpc_dictionary_set_bool(reply, "ok", lr.err_code == EDEN_AI_OK);
                xpc_dictionary_set_int64(reply, "error_code", lr.err_code);
                xpc_dictionary_set_string(reply, "error_name", eden_ai_error_name(lr.err_code));
                xpc_dictionary_set_string(reply, "error", lr.err_msg.c_str());
                xpc_dictionary_set_string(reply, "model", lr.model_name.c_str());
                xpc_dictionary_set_uint64(reply, "estimated_bytes", lr.estimated_bytes);
                xpc_dictionary_set_uint64(reply, "safe_budget_bytes", lr.safe_budget_bytes);
            }
        }
    } else if (strcmp(op, "unload_model") == 0) {
        std::lock_guard<std::mutex> lk(g_state.engine_mu);
        unload_model_locked();
        if (reply)
            xpc_dictionary_set_bool(reply, "ok", true);
    } else if (strcmp(op, "set_http") == 0) {
        bool want_http = xpc_dictionary_get_bool(msg, "enabled");
        bool ok = true;
        if (want_http) {
            if (!prefs.enabled) {
                ok = false;
            } else {
                ok = start_http_server(prefs.http_port);
            }
        } else {
            stop_http_server();
        }
        if (reply) {
            xpc_dictionary_set_bool(reply, "ok", ok);
            xpc_dictionary_set_bool(reply, "http_listening", is_http_running());
            xpc_dictionary_set_int64(reply, "http_port", (int64_t)prefs.http_port);
        }
    } else if (strcmp(op, "generate") == 0) {
        GenRequest greq;
        const char *mdl = xpc_dictionary_get_string(msg, "model");
        const char *prm = xpc_dictionary_get_string(msg, "prompt");
        const char *sysp = xpc_dictionary_get_string(msg, "system_prompt");
        const char *jschema = xpc_dictionary_get_string(msg, "json_schema");
        const char *gbnf = xpc_dictionary_get_string(msg, "gbnf_grammar");
        if (mdl)
            greq.model = mdl;
        if (prm)
            greq.prompt = prm;
        if (sysp)
            greq.system_prompt = sysp;
        if (jschema)
            greq.json_schema = jschema;
        if (gbnf)
            greq.gbnf_grammar = gbnf;
        int64_t mt = xpc_dictionary_get_int64(msg, "max_tokens");
        if (mt > 0)
            greq.max_tokens = (int)mt;
        double temp = xpc_dictionary_get_double(msg, "temperature");
        if (temp > 0.0)
            greq.temperature = (float)temp;
        uint64_t nctx = xpc_dictionary_get_uint64(msg, "n_ctx");
        if (nctx > 0)
            greq.n_ctx = (uint32_t)nctx;
        greq.budget_override_bytes = xpc_dictionary_get_uint64(msg, "budget_override_bytes");
        bool stream = xpc_dictionary_get_bool(msg, "stream");

        std::function<void(const std::string &, int)> cb = nullptr;
        if (stream) {
            cb = [peer](const std::string &tok, int idx) {
                xpc_object_t ev = xpc_dictionary_create(NULL, NULL, 0);
                xpc_dictionary_set_string(ev, "type", "token");
                xpc_dictionary_set_string(ev, "token", tok.c_str());
                xpc_dictionary_set_int64(ev, "index", (int64_t)idx);
                xpc_connection_send_message(peer, ev);
                xpc_release(ev);
            };
        }

        GenResult gres = run_generation(greq, cb);
        if (stream) {
            xpc_object_t done = xpc_dictionary_create(NULL, NULL, 0);
            xpc_dictionary_set_string(done, "type", "done");
            xpc_dictionary_set_bool(done, "ok", gres.err_code == EDEN_AI_OK);
            xpc_dictionary_set_int64(done, "error_code", gres.err_code);
            xpc_dictionary_set_string(done, "error_name", eden_ai_error_name(gres.err_code));
            xpc_dictionary_set_string(done, "error", gres.err_msg.c_str());
            xpc_dictionary_set_string(done, "model", gres.model_name.c_str());
            xpc_dictionary_set_string(done, "text", gres.text.c_str());
            xpc_dictionary_set_int64(done, "tokens_generated", (int64_t)gres.tokens_generated);
            xpc_dictionary_set_string(done, "finish_reason", gres.finish_reason.c_str());
            xpc_connection_send_message(peer, done);
            xpc_release(done);
            if (reply) {
                xpc_release(reply);
                reply = NULL;
            }
        } else if (reply) {
            xpc_dictionary_set_bool(reply, "ok", gres.err_code == EDEN_AI_OK);
            xpc_dictionary_set_int64(reply, "error_code", gres.err_code);
            xpc_dictionary_set_string(reply, "error_name", eden_ai_error_name(gres.err_code));
            xpc_dictionary_set_string(reply, "error", gres.err_msg.c_str());
            xpc_dictionary_set_string(reply, "model", gres.model_name.c_str());
            xpc_dictionary_set_string(reply, "text", gres.text.c_str());
            xpc_dictionary_set_int64(reply, "tokens_generated", (int64_t)gres.tokens_generated);
            xpc_dictionary_set_string(reply, "finish_reason", gres.finish_reason.c_str());
        }
    } else if (strcmp(op, "shutdown") == 0) {
        if (reply) {
            xpc_dictionary_set_bool(reply, "ok", true);
            xpc_connection_send_message(peer, reply);
            xpc_release(reply);
            reply = NULL;
        }
        stop_http_server();
        {
            std::lock_guard<std::mutex> lk(g_state.engine_mu);
            unload_model_locked();
            if (g_state.backend_inited) {
                llama_backend_free();
                g_state.backend_inited = false;
            }
        }
        exit(0);
    } else {
        if (reply) {
            xpc_dictionary_set_bool(reply, "ok", false);
            xpc_dictionary_set_int64(reply, "error_code", EDEN_AI_ERR_INVALID_REQUEST);
            xpc_dictionary_set_string(reply, "error", "unknown op");
        }
    }

    if (reply) {
        xpc_connection_send_message(peer, reply);
        xpc_release(reply);
    }
}

} // namespace

int main(int argc, char **argv) {
    (void)argc;
    (void)argv;

    signal(SIGPIPE, SIG_IGN);

    eden_ai_prefs_t prefs;
    eden_ai_prefs_load(&prefs);
    g_state.idle_timeout_sec.store(prefs.idle_timeout_sec);
    touch_activity();

    /* Start loopback HTTP server ONLY if explicitly opted in AND AI is enabled */
    if (prefs.enabled && prefs.http_enabled) {
        if (!start_http_server(prefs.http_port)) {
            fprintf(stderr, "eden-modeld: warning: failed to bind 127.0.0.1:%d\n", prefs.http_port);
        }
    }

    dispatch_queue_t q =
        dispatch_queue_create("org.edenos.modeld.service", DISPATCH_QUEUE_CONCURRENT);
    xpc_connection_t listener = xpc_connection_create_mach_service(
        EDEN_MODELD_MACH_SERVICE, q, XPC_CONNECTION_MACH_SERVICE_LISTENER);
    if (!listener) {
        fprintf(stderr, "eden-modeld: failed to bind Mach service %s\n", EDEN_MODELD_MACH_SERVICE);
        stop_http_server();
        return 1;
    }

    xpc_connection_set_event_handler(listener, ^(xpc_object_t event) {
        if (xpc_get_type(event) != XPC_TYPE_CONNECTION)
            return;
        xpc_connection_t peer = (xpc_connection_t)event;
        xpc_connection_set_target_queue(peer, q);
        xpc_connection_set_event_handler(peer, ^(xpc_object_t msg) {
            if (xpc_get_type(msg) == XPC_TYPE_DICTIONARY) {
                handle_xpc_message(peer, msg);
            }
        });
        xpc_connection_resume(peer);
    });

    /* Idle unload + clean auto-exit watchdog (1s tick) */
    dispatch_source_t idle_timer = dispatch_source_create(DISPATCH_SOURCE_TYPE_TIMER, 0, 0, q);
    dispatch_source_set_timer(idle_timer, dispatch_time(DISPATCH_TIME_NOW, 1 * NSEC_PER_SEC),
                              1 * NSEC_PER_SEC, 200 * NSEC_PER_MSEC);
    dispatch_source_set_event_handler(idle_timer, ^{
        if (g_state.active_requests.load() > 0)
            return;
        double elapsed = monotonic_sec() - g_state.last_activity.load();
        int timeout_s = g_state.idle_timeout_sec.load();
        if (timeout_s <= 0)
            timeout_s = EDEN_AI_DEFAULT_IDLE_TIMEOUT;
        if (elapsed >= (double)timeout_s) {
            bool expected = false;
            if (!g_state.shutting_down.compare_exchange_strong(expected, true))
                return;
            fprintf(
                stderr,
                "eden-modeld: idle for %.1fs (limit %ds); unloading weights and exiting cleanly\n",
                elapsed, timeout_s);
            stop_http_server();
            {
                std::lock_guard<std::mutex> lk(g_state.engine_mu);
                unload_model_locked();
                if (g_state.backend_inited) {
                    llama_backend_free();
                    g_state.backend_inited = false;
                }
            }
            xpc_connection_cancel(listener);
            exit(0);
        }
    });
    dispatch_resume(idle_timer);

    signal(SIGTERM, SIG_IGN);
    dispatch_source_t term =
        dispatch_source_create(DISPATCH_SOURCE_TYPE_SIGNAL, SIGTERM, 0, dispatch_get_main_queue());
    dispatch_source_set_event_handler(term, ^{
        stop_http_server();
        {
            std::lock_guard<std::mutex> lk(g_state.engine_mu);
            unload_model_locked();
            if (g_state.backend_inited) {
                llama_backend_free();
                g_state.backend_inited = false;
            }
        }
        xpc_connection_cancel(listener);
        exit(0);
    });
    dispatch_resume(term);

    xpc_connection_resume(listener);
    fprintf(stderr, "eden-modeld: listening on %s (enabled=%d http=%d idle_timeout=%ds)\n",
            EDEN_MODELD_MACH_SERVICE, prefs.enabled ? 1 : 0, is_http_running() ? 1 : 0,
            g_state.idle_timeout_sec.load());
    dispatch_main();
    return 0;
}
