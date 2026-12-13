#include <algorithm>
#include <string>
#include <string_view>
#include <vector>
#include <mutex>
#include <atomic>
#include <cstdint>
#include <cmath>
#include <cstdio>
#include <chrono>
#include <functional>
#include "DesktopZenz.h"
#include "llama.h"

#define LOGI(...) ((void)0)
#define LOGE(...) ((void)0)

// モデルと語彙のみグローバルで保持する。
// コンテキストはセッションで使い回す。
static llama_model *g_model = nullptr;
static const llama_vocab *g_vocab = nullptr;

// ランタイム設定用パラメータ（Kotlin から変更可能）
static int g_param_n_ctx = 512;
static int g_param_n_threads = 4;
static int g_param_n_threads_batch = 4;
static int g_param_n_batch = 512;
static std::mutex g_param_mutex;   // 設定値の読み書き用
static std::atomic<uint64_t> g_request_seq{0};
static std::atomic<uint64_t> g_draft_review_generation{0};
static bool g_backend_initialized = false;

struct RuntimeConfig {
    int n_ctx;
    int n_threads;
    int n_threads_batch;
    int n_batch;
};

struct DraftPrediction {
    llama_token token;
    float log_prob;
    float prefix_score;
};

struct DraftReviewCache {
    std::string id;
    uint64_t generation = 0;
    std::vector<llama_token> prompt;
    // One prediction per matched token, followed by the prediction at the mismatch.
    std::vector<DraftPrediction> predictions;
};

struct ZenzSession {
    llama_context *ctx = nullptr;
    RuntimeConfig config{0, 0, 0, 0};
    DraftReviewCache draft_review;
    std::mutex mutex;
};

static ZenzSession g_session;

// 候補評価の結果タイプ
enum class CandidateEvaluationResultType {
    ERROR,
    PASS,
    FIX_REQUIRED,
    WHOLE_RESULT
};

// 候補評価の結果
struct CandidateEvaluationResult {
    CandidateEvaluationResultType type;
    float score;                // PASS の場合のスコア
    std::string prefix;         // FIX_REQUIRED の場合の接頭辞
    std::string whole_result;   // WHOLE_RESULT の場合の結果
};

// Zenz v3.x reserves the private-use range U+EE00..U+EE0F for prompt,
// alignment, and future protocol markers.  These code points are not
// necessarily classified as llama control tokens, so they must be handled by
// the Zenz decoder itself.
constexpr uint32_t kZenzProtocolMarkerFirst = 0xEE00;
constexpr uint32_t kZenzProtocolMarkerLast = 0xEE0F;

enum class ZenzGenerationTermination {
    EOG,
    PROTOCOL_MARKER,
    EMPTY_OUTPUT,
    TOKEN_LIMIT,
    CONTEXT_LIMIT,
    INVALID_UTF8,
    DECODE_ERROR,
    CANCELLED,
    MODEL_UNAVAILABLE,
    INVALID_REQUEST,
};

struct ZenzGenerationResult {
    std::string text;
    ZenzGenerationTermination termination = ZenzGenerationTermination::INVALID_REQUEST;

    bool accepted() const {
        return !text.empty() &&
               (termination == ZenzGenerationTermination::EOG ||
                termination == ZenzGenerationTermination::PROTOCOL_MARKER);
    }
};

enum class Utf8DecodeResult {
    OK,
    INCOMPLETE,
    INVALID,
};

static Utf8DecodeResult decode_utf8_codepoint(
        std::string_view text,
        size_t offset,
        uint32_t *codepoint,
        size_t *width
) {
    if (!codepoint || !width || offset >= text.size()) {
        return Utf8DecodeResult::INVALID;
    }

    const auto byte = [&](size_t index) -> uint8_t {
        return static_cast<uint8_t>(text[index]);
    };

    const uint8_t first = byte(offset);
    size_t sequence_width = 0;
    if (first <= 0x7F) {
        *codepoint = first;
        *width = 1;
        return Utf8DecodeResult::OK;
    } else if (first >= 0xC2 && first <= 0xDF) {
        sequence_width = 2;
    } else if (first >= 0xE0 && first <= 0xEF) {
        sequence_width = 3;
    } else if (first >= 0xF0 && first <= 0xF4) {
        sequence_width = 4;
    } else {
        return Utf8DecodeResult::INVALID;
    }

    if (offset + sequence_width > text.size()) {
        return Utf8DecodeResult::INCOMPLETE;
    }

    for (size_t i = 1; i < sequence_width; ++i) {
        if ((byte(offset + i) & 0xC0) != 0x80) {
            return Utf8DecodeResult::INVALID;
        }
    }

    uint32_t value = first & ((1u << (8 - sequence_width - 1)) - 1u);
    for (size_t i = 1; i < sequence_width; ++i) {
        value = (value << 6) | (byte(offset + i) & 0x3F);
    }

    // Reject overlong encodings, UTF-16 surrogates, and values outside
    // Unicode.  The first-byte constraints above already reject most of
    // these, but keeping the checks here makes the helper self-contained.
    if ((sequence_width == 2 && value < 0x80) ||
        (sequence_width == 3 && value < 0x800) ||
        (sequence_width == 4 && value < 0x10000) ||
        (value >= 0xD800 && value <= 0xDFFF) ||
        value > 0x10FFFF) {
        return Utf8DecodeResult::INVALID;
    }

    *codepoint = value;
    *width = sequence_width;
    return Utf8DecodeResult::OK;
}

static bool is_zenz_protocol_marker(uint32_t codepoint) {
    return codepoint >= kZenzProtocolMarkerFirst &&
           codepoint <= kZenzProtocolMarkerLast;
}

// ------- JNI文字列変換（重要） -------
// llama_token_to_piece() が返すバイト列は不正UTF-8になり得るため、NewStringUTFは禁止。
// UTF-8(不正あり得る) -> UTF-16(不正は U+FFFD 置換) -> NewString で返す。

static inline void append_u16(std::u16string &out, uint32_t cp) {
    if (cp <= 0xFFFF) {
        out.push_back(static_cast<char16_t>(cp));
    } else {
        cp -= 0x10000;
        out.push_back(static_cast<char16_t>(0xD800 + (cp >> 10)));
        out.push_back(static_cast<char16_t>(0xDC00 + (cp & 0x3FF)));
    }
}

static std::u16string utf8_to_utf16_lossy(const uint8_t *s, size_t n) {
    std::u16string out;
    out.reserve(n);

    size_t i = 0;
    while (i < n) {
        uint8_t b0 = s[i];

        // ASCII
        if (b0 <= 0x7F) {
            out.push_back(static_cast<char16_t>(b0));
            i += 1;
            continue;
        }

        int len = 0;
        uint32_t cp = 0;
        if ((b0 & 0xE0) == 0xC0) { len = 2; cp = b0 & 0x1F; }
        else if ((b0 & 0xF0) == 0xE0) { len = 3; cp = b0 & 0x0F; }
        else if ((b0 & 0xF8) == 0xF0) { len = 4; cp = b0 & 0x07; }
        else {
            out.push_back(u'\uFFFD');
            i += 1;
            continue;
        }

        if (i + static_cast<size_t>(len) > n) {
            out.push_back(u'\uFFFD');
            break;
        }

        bool ok = true;
        for (int k = 1; k < len; ++k) {
            uint8_t bx = s[i + k];
            if ((bx & 0xC0) != 0x80) { ok = false; break; }
            cp = (cp << 6) | (bx & 0x3F);
        }

        if (ok) {
            // overlong
            if (len == 2 && cp < 0x80) ok = false;
            if (len == 3 && cp < 0x800) ok = false;
            if (len == 4 && cp < 0x10000) ok = false;

            // surrogate / range
            if (cp >= 0xD800 && cp <= 0xDFFF) ok = false;
            if (cp > 0x10FFFF) ok = false;
        }

        if (!ok) {
            out.push_back(u'\uFFFD');
            i += 1; // resync
            continue;
        }

        append_u16(out, cp);
        i += static_cast<size_t>(len);
    }

    return out;
}



// ------- 共通ヘルパー -------

// Swift の preprocessText とほぼ同じ:
// - 半角スペース -> 全角スペース (\u3000)
// - 改行は削除
static std::string preprocess_text(const std::string &text) {
    std::string out;
    out.reserve(text.size());

    for (unsigned char c: text) {
        if (c == ' ') {
            out.append(u8"\u3000");
        } else if (c == '\n' || c == '\r') {
            continue;
        } else {
            out.push_back(static_cast<char>(c));
        }
    }
    return out;
}

static const char inputTag[] = u8"\uEE00";
static const char outputTag[] = u8"\uEE01";
static const char leftContextTag[] = u8"\uEE02";
static const char profileTag[] = u8"\uEE03";
static const char topicTag[] = u8"\uEE04";
static const char styleTag[] = u8"\uEE05";
static const char preferenceTag[] = u8"\uEE06";
static const char rightContextTag[] = u8"\uEE07";

static std::string sanitize_prompt_field(std::string_view text);


static std::string build_conditions(
        const std::string &profile,
        const std::string &topic,
        const std::string &style,
        const std::string &preference
) {
    std::string conditions;
    if (!profile.empty()) {
        conditions += profileTag;
        conditions += profile;
    }
    if (!topic.empty()) {
        conditions += topicTag;
        conditions += topic;
    }
    if (!style.empty()) {
        conditions += styleTag;
        conditions += style;
    }
    if (!preference.empty()) {
        conditions += preferenceTag;
        conditions += preference;
    }
    return conditions;
}

static std::string build_zenz_prompt(
        const std::string &profile,
        const std::string &topic,
        const std::string &style,
        const std::string &preference,
        const std::string &leftContext,
        const std::string &rightContext,
        const std::string &input
) {
    const std::string safeProfile = sanitize_prompt_field(profile);
    const std::string safeTopic = sanitize_prompt_field(topic);
    const std::string safeStyle = sanitize_prompt_field(style);
    const std::string safePreference = sanitize_prompt_field(preference);
    const std::string safeLeftContext = sanitize_prompt_field(leftContext);
    const std::string safeRightContext = sanitize_prompt_field(rightContext);
    const std::string safeInput = sanitize_prompt_field(input);

    std::string prompt = build_conditions(
            safeProfile,
            safeTopic,
            safeStyle,
            safePreference);
    if (!safeLeftContext.empty()) {
        prompt += leftContextTag;
        prompt += safeLeftContext;
    }
    if (!safeRightContext.empty()) {
        prompt += rightContextTag;
        prompt += safeRightContext;
    }
    prompt += inputTag;
    prompt += safeInput;
    prompt += outputTag;
    return prompt;
}

// text を tokenize して llama_token の配列にする
static std::vector<llama_token> tokenize_text(const std::string &text, bool add_bos, bool add_eos) {
    std::vector<llama_token> tokens;

    if (!g_vocab) {
        return tokens;
    }

    const int32_t text_len = (int32_t) text.size();

    // 最初は適当に大きめ
    int32_t n_max = text_len + (add_bos ? 2 : 1);
    tokens.resize(n_max);

    int32_t n_tokens = llama_tokenize(
            g_vocab,
            text.c_str(),
            text_len,
            tokens.data(),
            n_max,
            add_bos,
            /*parse_special=*/false);

    if (n_tokens < 0) {
        n_max = -n_tokens;
        tokens.resize(n_max);
        n_tokens = llama_tokenize(
                g_vocab,
                text.c_str(),
                text_len,
                tokens.data(),
                n_max,
                add_bos,
                /*parse_special=*/false);
    }

    if (n_tokens <= 0) {
        tokens.clear();
        return tokens;
    }

    tokens.resize(n_tokens);

    if (add_eos) {
        tokens.push_back(llama_vocab_eos(g_vocab));
    }

    return tokens;
}

// 1トークン -> UTF-8 文字列（不正UTF-8が混ざり得る）
static std::string token_to_piece_str(llama_token token) {
    std::string out;
    if (!g_vocab) return out;

    int32_t buf_size = 8;
    std::vector<char> buf(buf_size);

    int32_t n = llama_token_to_piece(
            g_vocab,
            token,
            buf.data(),
            buf_size,
            /*lstrip=*/0,
            /*special=*/false);

    if (n < 0) {
        buf_size = -n;
        buf.resize(buf_size);
        n = llama_token_to_piece(
                g_vocab,
                token,
                buf.data(),
                buf_size,
                0,
                false);
    }

    if (n > 0) {
        out.assign(buf.data(), buf.data() + n);
    }
    return out;
}

class ZenzOutputDecoder {
public:
    enum class AppendResult {
        CONTINUE,
        PROTOCOL_MARKER,
        INVALID_UTF8,
    };

    AppendResult append_piece(std::string_view piece) {
        pending_utf8_.append(piece.data(), piece.size());

        size_t offset = 0;
        while (offset < pending_utf8_.size()) {
            uint32_t codepoint = 0;
            size_t width = 0;
            const Utf8DecodeResult status = decode_utf8_codepoint(
                    pending_utf8_, offset, &codepoint, &width);
            if (status == Utf8DecodeResult::INCOMPLETE) {
                break;
            }
            if (status == Utf8DecodeResult::INVALID) {
                return AppendResult::INVALID_UTF8;
            }

            if (is_zenz_protocol_marker(codepoint)) {
                pending_utf8_.clear();
                return AppendResult::PROTOCOL_MARKER;
            }

            // A conversion candidate is user-visible text.  Prompt/control
            // bytes, replacement characters, and C0/DEL controls must never
            // cross the native boundary as candidate text.
            if (codepoint == 0xFFFD || codepoint < 0x20 || codepoint == 0x7F) {
                return AppendResult::INVALID_UTF8;
            }

            output_.append(pending_utf8_, offset, width);
            offset += width;
        }

        if (offset > 0) {
            pending_utf8_.erase(0, offset);
        }
        return AppendResult::CONTINUE;
    }

    bool finish() const {
        return pending_utf8_.empty();
    }

    bool has_text() const {
        return !output_.empty();
    }

    const std::string &text() const {
        return output_;
    }

private:
    std::string output_;
    std::string pending_utf8_;
};

static bool is_safe_user_text(std::string_view text) {
    ZenzOutputDecoder decoder;
    return decoder.append_piece(text) == ZenzOutputDecoder::AppendResult::CONTINUE &&
           decoder.finish();
}

// Structured prompt fields are user-controlled, while the private-use range
// is the model protocol itself.  Strip protocol/control code points before
// attaching field tags so context/profile text cannot alter the prompt
// grammar. Invalid UTF-8 is dropped from the field; the generated output is
// handled fail-closed instead.
static std::string sanitize_prompt_field(std::string_view text) {
    std::string sanitized;
    sanitized.reserve(text.size());

    size_t offset = 0;
    while (offset < text.size()) {
        uint32_t codepoint = 0;
        size_t width = 0;
        const Utf8DecodeResult status = decode_utf8_codepoint(
                text, offset, &codepoint, &width);
        if (status != Utf8DecodeResult::OK) {
            break;
        }

        if (!is_zenz_protocol_marker(codepoint) &&
            codepoint >= 0x20 && codepoint != 0x7F) {
            sanitized.append(text, offset, width);
        }
        offset += width;
    }
    return sanitized;
}

static std::string decode_token_range(
        const std::vector<llama_token> &tokens,
        size_t begin,
        size_t end,
        bool *valid
) {
    ZenzOutputDecoder decoder;
    if (begin > end || end > tokens.size()) {
        if (valid) *valid = false;
        return "";
    }

    for (size_t index = begin; index < end; ++index) {
        const llama_token token = tokens[index];
        if (g_vocab && llama_vocab_is_eog(g_vocab, token)) {
            if (valid) *valid = false;
            return "";
        }

        const std::string piece = token_to_piece_str(token);
        const ZenzOutputDecoder::AppendResult append_result =
                decoder.append_piece(piece);
        if (append_result != ZenzOutputDecoder::AppendResult::CONTINUE) {
            if (valid) *valid = false;
            return "";
        }
    }

    const bool complete = decoder.finish();
    if (valid) *valid = complete;
    return complete ? decoder.text() : "";
}

static RuntimeConfig get_runtime_config() {
    std::lock_guard<std::mutex> lock(g_param_mutex);
    return RuntimeConfig{
            g_param_n_ctx,
            g_param_n_threads,
            g_param_n_threads_batch,
            g_param_n_batch
    };
}

static bool same_runtime_config(const RuntimeConfig &lhs, const RuntimeConfig &rhs) {
    return lhs.n_ctx == rhs.n_ctx &&
           lhs.n_threads == rhs.n_threads &&
           lhs.n_threads_batch == rhs.n_threads_batch &&
           lhs.n_batch == rhs.n_batch;
}

static thread_local std::function<bool()> desktop_cancel;
static bool is_request_stale(uint64_t request_seq) {
    if (desktop_cancel && desktop_cancel()) return true;
    return request_seq != g_request_seq.load(std::memory_order_relaxed);
}

struct AbortRequestState {
    uint64_t request_seq;
    const std::function<bool()>* cancelled = &desktop_cancel;
};

static bool abort_if_stale(void *data) {
    auto *state = static_cast<AbortRequestState *>(data);
    return state && ((state->cancelled && *state->cancelled && (*state->cancelled)()) || state->request_seq!=g_request_seq.load(std::memory_order_relaxed));
}

static bool never_abort(void * /*data*/) {
    return false;
}

static void clear_session_kv_locked(llama_context *ctx) {
    g_session.draft_review = {};
    llama_kv_cache_clear(ctx);
}

static void destroy_session_context_locked() {
    g_session.draft_review = {};
    if (!g_session.ctx) {
        return;
    }
    llama_set_abort_callback(g_session.ctx, never_abort, nullptr);
    llama_synchronize(g_session.ctx);
    llama_free(g_session.ctx);
    g_session.ctx = nullptr;
    g_session.config = RuntimeConfig{0, 0, 0, 0};
}

static llama_context *ensure_session_context_locked() {
    if (!g_model) {
        return nullptr;
    }

    const RuntimeConfig config = get_runtime_config();
    if (g_session.ctx && same_runtime_config(g_session.config, config)) {
        return g_session.ctx;
    }

    destroy_session_context_locked();

    llama_context_params cparams = llama_context_default_params();
    cparams.n_ctx = config.n_ctx;
    cparams.n_threads = config.n_threads;
    cparams.n_threads_batch = config.n_threads_batch;
    cparams.n_batch = config.n_batch;

    g_session.ctx = llama_init_from_model(g_model, cparams);
    if (!g_session.ctx) {
        LOGE("Failed to create llama_context");
        return nullptr;
    }

    g_session.config = config;
    LOGI("llama_context created: n_ctx=%d, n_threads=%d, n_batch=%d",
         cparams.n_ctx, cparams.n_threads, cparams.n_batch);
    return g_session.ctx;
}

static ZenzGenerationResult no_zenz_result(ZenzGenerationTermination termination) {
    return ZenzGenerationResult{"", termination};
}

static ZenzGenerationResult finish_zenz_generation(
        const ZenzOutputDecoder &decoder,
        ZenzGenerationTermination termination
) {
    if (!decoder.finish()) {
        return no_zenz_result(ZenzGenerationTermination::INVALID_UTF8);
    }
    if (!decoder.has_text()) {
        return no_zenz_result(ZenzGenerationTermination::EMPTY_OUTPUT);
    }
    return ZenzGenerationResult{decoder.text(), termination};
}

static const char *zenz_generation_termination_name(
        ZenzGenerationTermination termination
) {
    switch (termination) {
        case ZenzGenerationTermination::EOG: return "eog";
        case ZenzGenerationTermination::PROTOCOL_MARKER: return "protocol_marker";
        case ZenzGenerationTermination::EMPTY_OUTPUT: return "empty_output";
        case ZenzGenerationTermination::TOKEN_LIMIT: return "token_limit";
        case ZenzGenerationTermination::CONTEXT_LIMIT: return "context_limit";
        case ZenzGenerationTermination::INVALID_UTF8: return "invalid_utf8";
        case ZenzGenerationTermination::DECODE_ERROR: return "decode_error";
        case ZenzGenerationTermination::CANCELLED: return "cancelled";
        case ZenzGenerationTermination::MODEL_UNAVAILABLE: return "model_unavailable";
        case ZenzGenerationTermination::INVALID_REQUEST: return "invalid_request";
    }
    return "unknown";
}

static std::string accepted_zenz_text(const ZenzGenerationResult &result) {
    LOGI("Zenz generation termination=%s accepted=%s bytes=%zu",
         zenz_generation_termination_name(result.termination),
         result.accepted() ? "true" : "false",
         result.text.size());
    return result.accepted() ? result.text : "";
}

// Swift の pure_greedy_decoding 相当。ただし、候補として返せるのは
// EOG または Zenz プロトコルマーカーで正常終了した完全な出力だけにする。
static ZenzGenerationResult pure_greedy_decoding(
        const std::string &leftSideContext,
        int maxCount,
        uint64_t request_seq
) {
    std::unique_lock<std::mutex> session_lock(g_session.mutex);
    if (is_request_stale(request_seq)) {
        return no_zenz_result(ZenzGenerationTermination::CANCELLED);
    }
    if (!g_model || !g_vocab) {
        return no_zenz_result(ZenzGenerationTermination::MODEL_UNAVAILABLE);
    }

    llama_context *ctx = ensure_session_context_locked();
    if (!ctx) {
        return no_zenz_result(ZenzGenerationTermination::DECODE_ERROR);
    }
    clear_session_kv_locked(ctx);

    AbortRequestState abort_state{request_seq};
    llama_set_abort_callback(ctx, abort_if_stale, &abort_state);
    const auto clear_abort_callback = [&]() {
        llama_set_abort_callback(ctx, never_abort, nullptr);
    };

    std::string pre = preprocess_text(leftSideContext);
    auto prompt_tokens = tokenize_text(pre, /*add_bos=*/false, /*add_eos=*/false);
    if (prompt_tokens.empty()) {
        clear_abort_callback();
        return no_zenz_result(ZenzGenerationTermination::INVALID_REQUEST);
    }

    const RuntimeConfig config = get_runtime_config();
    if (config.n_ctx <= 0 || prompt_tokens.size() >= static_cast<size_t>(config.n_ctx)) {
        clear_abort_callback();
        LOGE("pure_greedy_decoding: prompt exceeds context window: prompt=%zu n_ctx=%d",
             prompt_tokens.size(), config.n_ctx);
        return no_zenz_result(ZenzGenerationTermination::CONTEXT_LIMIT);
    }

    const int requested_count = std::max(maxCount, 0);
    const int available_count = config.n_ctx - static_cast<int>(prompt_tokens.size());
    const int generation_limit = std::min(requested_count, available_count);
    if (generation_limit <= 0) {
        clear_abort_callback();
        return no_zenz_result(
                requested_count <= 0
                        ? ZenzGenerationTermination::INVALID_REQUEST
                        : ZenzGenerationTermination::CONTEXT_LIMIT);
    }

    {
        llama_batch batch = llama_batch_get_one(
                prompt_tokens.data(),
                (int32_t) prompt_tokens.size()
        );
        int rc = llama_decode(ctx, batch);
        if (rc != 0) {
            LOGE("llama_decode(prompt) failed: %d", rc);
            if (is_request_stale(request_seq)) {
                LOGI("pure_greedy_decoding aborted while decoding prompt");
            }
            clear_abort_callback();
            return no_zenz_result(
                    is_request_stale(request_seq)
                            ? ZenzGenerationTermination::CANCELLED
                            : ZenzGenerationTermination::DECODE_ERROR);
        }
    }

    const int32_t n_vocab = llama_vocab_n_tokens(g_vocab);
    ZenzOutputDecoder decoder;

    for (int i = 0; i < generation_limit; ++i) {
        if (is_request_stale(request_seq)) {
            clear_abort_callback();
            return no_zenz_result(ZenzGenerationTermination::CANCELLED);
        }

        float *logits = llama_get_logits_ith(ctx, -1);
        if (!logits) {
            LOGE("logits is null");
            clear_abort_callback();
            return no_zenz_result(ZenzGenerationTermination::DECODE_ERROR);
        }

        int best_id = 0;
        float best_logit = logits[0];
        for (int32_t tid = 1; tid < n_vocab; ++tid) {
            if (logits[tid] > best_logit) {
                best_logit = logits[tid];
                best_id = tid;
            }
        }

        llama_token next = (llama_token) best_id;
        if (llama_vocab_is_eog(g_vocab, next)) {
            const ZenzGenerationResult result = finish_zenz_generation(
                    decoder,
                    ZenzGenerationTermination::EOG);
            clear_abort_callback();
            return result;
        }

        const std::string piece = token_to_piece_str(next);
        const ZenzOutputDecoder::AppendResult append_result =
                decoder.append_piece(piece);
        if (append_result == ZenzOutputDecoder::AppendResult::PROTOCOL_MARKER) {
            const ZenzGenerationResult result = finish_zenz_generation(
                    decoder,
                    ZenzGenerationTermination::PROTOCOL_MARKER);
            clear_abort_callback();
            return result;
        }
        if (append_result == ZenzOutputDecoder::AppendResult::INVALID_UTF8) {
            clear_abort_callback();
            return no_zenz_result(ZenzGenerationTermination::INVALID_UTF8);
        }

        // The last allowed token does not need to be decoded again.  Reaching
        // this branch means the model did not provide a clean terminator.
        if (i + 1 >= generation_limit) {
            break;
        }

        llama_batch next_batch = llama_batch_get_one(&next, 1);
        int rc = llama_decode(ctx, next_batch);
        if (rc != 0) {
            if (is_request_stale(request_seq)) {
                LOGI("pure_greedy_decoding aborted during token generation");
                clear_abort_callback();
                return no_zenz_result(ZenzGenerationTermination::CANCELLED);
            } else {
                LOGE("llama_decode(step) failed: %d", rc);
            }
            clear_abort_callback();
            return no_zenz_result(ZenzGenerationTermination::DECODE_ERROR);
        }
    }

    clear_abort_callback();
    return no_zenz_result(ZenzGenerationTermination::TOKEN_LIMIT);
}

static CandidateEvaluationResult draft_mismatch(
        const std::vector<llama_token> &tokens,
        size_t start,
        size_t mismatch,
        llama_token predicted
) {
    const CandidateEvaluationResult error{CandidateEvaluationResultType::ERROR, 0.0f};
    bool valid = false;
    const auto prefix = decode_token_range(tokens, start, mismatch, &valid);
    if (!valid) return error;

    const auto piece = token_to_piece_str(predicted);
    ZenzOutputDecoder piece_decoder;
    const auto piece_result = piece_decoder.append_piece(piece);
    if (llama_vocab_is_eog(g_vocab, predicted) ||
        piece_result == ZenzOutputDecoder::AppendResult::PROTOCOL_MARKER) {
        if (prefix.empty()) return error;
        return {CandidateEvaluationResultType::WHOLE_RESULT, 0.0f, "", prefix};
    }

    ZenzOutputDecoder decoder;
    if (decoder.append_piece(prefix) != ZenzOutputDecoder::AppendResult::CONTINUE) {
        return error;
    }
    if (!llama_vocab_is_control(g_vocab, predicted) || !piece.empty()) {
        if (piece_result != ZenzOutputDecoder::AppendResult::CONTINUE ||
            decoder.append_piece(piece) != ZenzOutputDecoder::AppendResult::CONTINUE) {
            return error;
        }
    }
    if (!decoder.finish() || !decoder.has_text()) return error;
    return {CandidateEvaluationResultType::FIX_REQUIRED, 0.0f, decoder.text()};
}

// Swift の evaluate_candidate 相当
static CandidateEvaluationResult candidate_evaluate(
        const std::string &prompt,
        const std::string &candidate_text,
        uint64_t request_seq,
        const std::string &draft_review_id
) {
    const CandidateEvaluationResult error{CandidateEvaluationResultType::ERROR, 0.0f};
    std::unique_lock<std::mutex> session_lock(g_session.mutex);
    if (is_request_stale(request_seq) || !g_model || !g_vocab) return error;

    auto *ctx = ensure_session_context_locked();
    if (!ctx) return error;

    auto &cache = g_session.draft_review;
    const auto fail = [&] {
        cache = {};
        return error;
    };
    const auto pre_candidate = preprocess_text(candidate_text);
    const auto prompt_tokens = tokenize_text(preprocess_text(prompt), false, false);
    const auto candidate_tokens = tokenize_text(pre_candidate, false, false);
    const auto config = get_runtime_config();
    if (prompt_tokens.empty() || candidate_tokens.empty() || pre_candidate.empty() ||
        !is_safe_user_text(pre_candidate) || config.n_ctx <= 0 ||
        prompt_tokens.size() + candidate_tokens.size() > static_cast<size_t>(config.n_ctx)) {
        return fail();
    }

    // GPT-2 uses causal attention and supports trimming the KV sequence at a token boundary.
    char architecture[16];
    const bool scoped = !draft_review_id.empty() &&
                        llama_model_meta_val_str(g_model, "general.architecture",
                                                 architecture, sizeof(architecture)) >= 0 &&
                        std::string_view(architecture) == "gpt2";
    const auto generation = g_draft_review_generation.load(std::memory_order_relaxed);
    const bool reuse = scoped && cache.id == draft_review_id &&
                       cache.generation == generation && cache.prompt == prompt_tokens;
    if (!reuse) clear_session_kv_locked(ctx);

    std::vector<llama_token> all_tokens = prompt_tokens;
    all_tokens.insert(all_tokens.end(), candidate_tokens.begin(), candidate_tokens.end());
    const size_t start = prompt_tokens.size();
    const auto pass = [&](float score) -> CandidateEvaluationResult {
        if (is_request_stale(request_seq)) return fail();
        cache = {};
        LOGI("candidate_evaluate: PASS, score=%f", score);
        return {CandidateEvaluationResultType::PASS, score};
    };
    const auto mismatch = [&](size_t j, llama_token token) {
        if (is_request_stale(request_seq)) return fail();
        auto result = draft_mismatch(all_tokens, start, start + j, token);
        if (scoped && result.type == CandidateEvaluationResultType::FIX_REQUIRED &&
            llama_kv_cache_seq_rm(ctx, 0, static_cast<llama_pos>(start + j), -1)) {
            // Keep the verified KV prefix and the prediction that produced the repair.
            cache.predictions.resize(j + 1);
            cache.prompt = prompt_tokens;
            cache.generation = generation;
            cache.id = draft_review_id;
        } else {
            cache = {};
        }
        if (result.type == CandidateEvaluationResultType::FIX_REQUIRED) {
            LOGI("candidate_evaluate: FIX_REQUIRED at pos %zu, prefix=%s", start + j, result.prefix.c_str());
        } else if (result.type == CandidateEvaluationResultType::WHOLE_RESULT) {
            LOGI("candidate_evaluate: WHOLE_RESULT at pos %zu, result=%s", start + j, result.whole_result.c_str());
        }
        return result;
    };

    size_t checked = 0;
    size_t decode_from = 0;
    float total_score = 0.0f;
    if (reuse) {
        // The last saved prediction is at the boundary and may differ from the old draft.
        const size_t verified = cache.predictions.size() - 1;
        while (checked < verified && checked < candidate_tokens.size() &&
               cache.predictions[checked].token == candidate_tokens[checked]) {
            ++checked;
        }
        const auto prediction = cache.predictions[checked];
        if (checked == candidate_tokens.size()) return pass(prediction.prefix_score);
        if (prediction.token != candidate_tokens[checked]) return mismatch(checked, prediction.token);
        total_score = prediction.prefix_score + prediction.log_prob;
        decode_from = start + checked;
        if (++checked == candidate_tokens.size()) return pass(total_score);
    }

    const size_t logits_start = start + checked - 1;
    auto batch = llama_batch_init(static_cast<int32_t>(all_tokens.size() - decode_from), 0, 1);
    for (size_t pos = decode_from; pos < all_tokens.size(); ++pos) {
        const int i = batch.n_tokens++;
        batch.token[i] = all_tokens[pos];
        batch.pos[i] = static_cast<llama_pos>(pos);
        batch.n_seq_id[i] = 1;
        batch.seq_id[i][0] = 0;
        batch.logits[i] = pos >= logits_start;
    }
    AbortRequestState abort_state{request_seq};
    llama_set_abort_callback(ctx, abort_if_stale, &abort_state);
    const int rc = llama_decode(ctx, batch);
    llama_set_abort_callback(ctx, never_abort, nullptr);
    llama_batch_free(batch);
    if (is_request_stale(request_seq)) return fail();
    if (rc != 0) {
        LOGE("candidate_evaluate: llama_decode failed: %d", rc);
        return fail();
    }

    const int32_t n_vocab = llama_vocab_n_tokens(g_vocab);
    const float *all_logits = llama_get_logits(ctx);
    if (!all_logits) return fail();
    for (size_t j = checked; j < candidate_tokens.size(); ++j) {
        const float *logits = all_logits + (j - checked) * static_cast<size_t>(n_vocab);
        llama_token max_id = 0;
        float max_logit = logits[0];
        for (int32_t tid = 1; tid < n_vocab; ++tid) {
            if (logits[tid] > max_logit) {
                max_logit = logits[tid];
                max_id = tid;
            }
        }
        float sum_exp = 0.0f;
        for (int32_t tid = 0; tid < n_vocab; ++tid) {
            sum_exp += expf(logits[tid] - max_logit);
        }
        const float log_sum_exp = logf(sum_exp);
        if (scoped) cache.predictions.push_back({max_id, -log_sum_exp, total_score});
        if (max_id != candidate_tokens[j]) return mismatch(j, max_id);
        total_score += logits[candidate_tokens[j]] - max_logit - log_sum_exp;
    }
    return pass(total_score);
}

static bool prefill_prompt_prefix_locked(
        llama_context *ctx,
        const std::vector<llama_token> &prompt_tokens
) {
    clear_session_kv_locked(ctx);

    if (prompt_tokens.size() <= 1) {
        return true;
    }

    const int32_t cap = (int32_t) (prompt_tokens.size() - 1);
    llama_batch batch = llama_batch_init(cap, 0, 1);
    for (size_t i = 0; i + 1 < prompt_tokens.size(); ++i) {
        batch.token[batch.n_tokens] = prompt_tokens[i];
        batch.pos[batch.n_tokens] = (llama_pos) i;
        batch.n_seq_id[batch.n_tokens] = 1;
        batch.seq_id[batch.n_tokens][0] = 0;
        batch.logits[batch.n_tokens] = 0;
        batch.n_tokens++;
    }

    const int rc = llama_decode(ctx, batch);
    llama_batch_free(batch);
    return rc == 0;
}

static bool extend_candidate_logprobs_locked(
        llama_context *ctx,
        const std::vector<llama_token> &prompt_tokens,
        const std::vector<llama_token> &candidate_tokens,
        size_t shared_tokens,
        uint64_t request_seq,
        std::vector<float> &prefix_logprobs
) {
    // The first unscored token is predicted by the last shared token, or by the
    // last prompt token when the candidates have no common prefix.
    const auto suffix_start = static_cast<llama_pos>(prompt_tokens.size() + shared_tokens - 1);
    if (!llama_kv_cache_seq_rm(ctx, 0, suffix_start, -1)) {
        return false;
    }

    // Keep the final token in the decode batch even though its logits are
    // unused. A single-row batch can select a different quantized CPU kernel.
    llama_batch batch = llama_batch_init(static_cast<int32_t>(candidate_tokens.size() - shared_tokens + 1), 0, 1);
    for (size_t i = shared_tokens; i <= candidate_tokens.size(); ++i) {
        batch.token[batch.n_tokens] = i == 0 ? prompt_tokens.back() : candidate_tokens[i - 1];
        batch.pos[batch.n_tokens] = suffix_start + batch.n_tokens;
        batch.n_seq_id[batch.n_tokens] = 1;
        batch.seq_id[batch.n_tokens][0] = 0;
        batch.logits[batch.n_tokens] = 1;
        batch.n_tokens++;
    }

    const int rc = llama_decode(ctx, batch);
    if (rc != 0) {
        if (!is_request_stale(request_seq)) {
            LOGE("extend_candidate_logprobs_locked: llama_decode failed: %d", rc);
        }
        llama_batch_free(batch);
        return false;
    }

    const int32_t n_vocab = llama_vocab_n_tokens(g_vocab);
    float *all_logits = llama_get_logits(ctx);
    if (!all_logits) {
        LOGE("extend_candidate_logprobs_locked: all_logits is null");
        llama_batch_free(batch);
        return false;
    }

    prefix_logprobs.resize(candidate_tokens.size() + 1);
    for (size_t i = shared_tokens; i < candidate_tokens.size(); ++i) {
        llama_token expected_token = candidate_tokens[i];
        const float *logits = all_logits + (i - shared_tokens) * static_cast<size_t>(n_vocab);

        float max_logit = logits[0];
        for (int32_t tid = 1; tid < n_vocab; ++tid) {
            if (logits[tid] > max_logit) {
                max_logit = logits[tid];
            }
        }

        double sum_exp = 0.0;
        for (int32_t tid = 0; tid < n_vocab; ++tid) {
            sum_exp += exp((double) logits[tid] - (double) max_logit);
        }
        const float logprob = logits[expected_token] - max_logit - static_cast<float>(log(sum_exp));
        prefix_logprobs[i + 1] = prefix_logprobs[i] + logprob;
    }

    llama_batch_free(batch);
    return true;
}


namespace desktop_zenz {
bool load(const std::string& path, int threads, int gpu_layers) {
    g_request_seq.fetch_add(1); std::lock_guard<std::mutex> guard(g_session.mutex);
    destroy_session_context_locked();
    if (g_model) llama_model_free(g_model);
    g_model=nullptr; g_vocab=nullptr;
    if (!g_backend_initialized) { llama_backend_init(); g_backend_initialized=true; }
    auto p=llama_model_default_params(); p.n_gpu_layers=gpu_layers; p.use_mmap=true;
    g_model=llama_model_load_from_file(path.c_str(),p);
    if (!g_model) return false;
    g_vocab=llama_model_get_vocab(g_model);
    { std::lock_guard<std::mutex> lock(g_param_mutex); g_param_n_threads=g_param_n_threads_batch=std::clamp(threads,1,16); }
    return g_vocab!=nullptr;
}
void close() {
    g_request_seq.fetch_add(1); std::lock_guard<std::mutex> guard(g_session.mutex);
    destroy_session_context_locked(); if(g_model) llama_model_free(g_model); g_model=nullptr; g_vocab=nullptr;
}
std::string generate(const std::string& left,const std::string& right,const std::string& reading,
                     const std::string& profile,const std::string& topic,const std::string& style,const std::string& preference,
                     const std::function<bool()>& cancelled) {
    struct Reset { ~Reset(){ desktop_cancel={}; } } reset;
    desktop_cancel=cancelled;
    auto seq=g_request_seq.fetch_add(1)+1;
    return accepted_zenz_text(pure_greedy_decoding(build_zenz_prompt(profile,topic,style,preference,left,right,reading),128,seq));
}
std::string evaluate(const std::string& left,const std::string& right,const std::string& reading,const std::string& draft) {
    auto seq=g_request_seq.fetch_add(1)+1;
    auto r=candidate_evaluate(build_zenz_prompt("","","","",left,right,reading),draft,seq,"");
    switch(r.type) {case CandidateEvaluationResultType::PASS:return "PASS:"+std::to_string(r.score);case CandidateEvaluationResultType::FIX_REQUIRED:return "FIX:"+r.prefix;case CandidateEvaluationResultType::WHOLE_RESULT:return "WHOLE:"+r.whole_result;default:return "ERROR";}
}
std::string prompt_for_test(const std::string& left,const std::string& right,const std::string& reading){return build_zenz_prompt("","","","",left,right,reading);}
}
