#include "llama.h"
#include "llama-cpp.h"
#include "gguf.h"
#include "ggml-backend.h"
#include "chat.h"
#include "nlohmann/json.hpp"
#include "mtmd.h"
#include "mtmd-helper.h"
#include <algorithm>
#include <atomic>
#include <codecvt>
#include <locale>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <unordered_map>

namespace {
std::string metadata_string(const gguf_context * ctx, const char * key) {
    auto index = gguf_find_key(ctx, key);
    return index >= 0 && gguf_get_kv_type(ctx, index) == GGUF_TYPE_STRING ? gguf_get_val_str(ctx, index) : "";
}
bool metadata_bool(const gguf_context * ctx, const char * key) {
    auto index = gguf_find_key(ctx, key);
    return index >= 0 && gguf_get_kv_type(ctx, index) == GGUF_TYPE_BOOL && gguf_get_val_bool(ctx, index);
}
struct Engine {
    llama_model * model = nullptr;
    llama_context * context = nullptr;
    mtmd_context * media = nullptr;
    common_chat_templates_ptr templates;
    bool pfml_translation = false;
    std::atomic<bool> cancelled{false};
    int flags = 0;
    ~Engine() {
        templates.reset();
        if (media) mtmd_free(media);
        if (context) llama_free(context);
        if (model) llama_model_free(model);
    }
};
void check_cancelled(const Engine & engine) {
    if (engine.cancelled.load()) throw std::runtime_error("AI request was cancelled.");
}

std::string generate(Engine & engine, const std::string & input, const std::string & media_path, int media_type, const std::string & instruction, const std::string & target_language) {
    check_cancelled(engine);
    llama_memory_clear(llama_get_memory(engine.context), true);
    auto * vocab = llama_model_get_vocab(engine.model);
    const auto context_size = llama_n_ctx(engine.context);
    const int max_output = 512;
    std::string user_input = input;
    if (media_type != 0) {
        const int needed = media_type == 1 ? 1 : 2;
        if (!engine.media || !(engine.flags & needed)) throw std::runtime_error("The selected model does not support this media input.");
        const std::string marker = mtmd_get_marker(engine.media);
        user_input = media_type == 2 ? input + "\n" + marker : marker + "\n" + input;
    }
    std::unique_ptr<common_chat_session> session;
    const bool structured_translation = engine.pfml_translation && !target_language.empty();
    std::string prompt = instruction.empty() ? user_input :
        "Instruction:\n" + instruction + "\n\nInput:\n" + user_input + "\n\nOutput:";
    if (engine.templates) {
        common_chat_templates_inputs inputs;
        // PFML3 carries the task and target language in the template. A system instruction
        // would be folded into the source text by common_chat_session and translated literally.
        if (!instruction.empty() && !structured_translation) {
            common_chat_msg system;
            system.role = "system";
            system.content = instruction;
            inputs.messages.push_back(system);
        }
        common_chat_msg message;
        message.role = "user";
        message.content = user_input;
        inputs.messages.push_back(message);
        inputs.enable_thinking = false;
        if (!target_language.empty()) inputs.chat_template_kwargs["target_lang"] = nlohmann::json(target_language).dump();
        inputs.reasoning_format = COMMON_REASONING_FORMAT_DEEPSEEK;
        session = std::make_unique<common_chat_session>(engine.templates.get(), vocab, inputs);
        prompt = session->prompt().str();
    }
    llama_pos position = 0;
    if (media_type != 0) {
        const auto bitmap_wrapper = mtmd_helper_bitmap_init_from_file(engine.media, media_path.c_str(), false, mtmd_helper_init_opt_default());
        std::unique_ptr<mtmd_bitmap, decltype(&mtmd_bitmap_free)> bitmap(bitmap_wrapper.bitmap, mtmd_bitmap_free);
        if (!bitmap) throw std::runtime_error("Could not decode the selected image or audio.");
        if (mtmd_bitmap_is_audio(bitmap.get()) != (media_type == 2)) throw std::runtime_error("Media content does not match the requested input type.");
        std::unique_ptr<mtmd_input_chunks, decltype(&mtmd_input_chunks_free)> chunks(mtmd_input_chunks_init(), mtmd_input_chunks_free);
        mtmd_input_text text{prompt.c_str(), prompt.size(), true, true};
        const mtmd_bitmap * bitmaps[] = {bitmap.get()};
        if (mtmd_tokenize(engine.media, chunks.get(), &text, bitmaps, 1) != 0) throw std::runtime_error("Could not prepare media for this model.");
        if (mtmd_helper_get_n_pos(chunks.get()) + max_output > context_size) throw std::runtime_error("Media input exceeds the AI context limit.");
        check_cancelled(engine);
        if (mtmd_helper_eval_chunks(engine.media, engine.context, chunks.get(), 0, 0, 512, true, &position) != 0) throw std::runtime_error("AI media evaluation failed or was cancelled.");
    } else {
        const int count = -llama_tokenize(vocab, prompt.data(), prompt.size(), nullptr, 0, true, true);
        if (count <= 0 || count + max_output > context_size) throw std::runtime_error("Text input exceeds the AI context limit.");
        std::vector<llama_token> tokens(count);
        if (llama_tokenize(vocab, prompt.data(), prompt.size(), tokens.data(), tokens.size(), true, true) < 0) throw std::runtime_error("AI tokenization failed.");
        for (size_t offset = 0; offset < tokens.size(); offset += 512) {
            check_cancelled(engine);
            const auto count_in_batch = static_cast<int32_t>(std::min<size_t>(512, tokens.size() - offset));
            llama_batch_ext_ptr batch(llama_batch_ext_init(engine.context));
            for (int32_t i = 0; i < count_in_batch; ++i) {
                const auto index = llama_batch_ext_add_token(batch.get(), 0, tokens[offset + i]);
                if (index < 0) throw std::runtime_error("Could not allocate the AI token batch.");
                llama_pos token_position = static_cast<llama_pos>(offset + i);
                llama_batch_ext_set_pos(batch.get(), index, &token_position);
                if (offset + i + 1 == tokens.size()) llama_batch_ext_set_output_logits(batch.get(), index, true);
            }
            if (llama_process(engine.context, LLAMA_PROCESS_TYPE_DECODE, batch.get()) != 0) throw std::runtime_error("AI text evaluation failed or was cancelled.");
        }
        position = tokens.size();
    }
    std::unique_ptr<llama_sampler, decltype(&llama_sampler_free)> sampler(llama_sampler_init_greedy(), llama_sampler_free);
    common_chat_input generated;
    std::vector<std::string> stops = session ? session->additional_stops() : std::vector<std::string>{};
    if (engine.pfml_translation) {
        stops.emplace_back("<|plamo:tag|>");
        stops.emplace_back("<|plamo:bos|>");
    }
    for (int i = 0; i < max_output && position < static_cast<llama_pos>(context_size); ++i) {
        check_cancelled(engine);
        auto token = llama_sampler_sample(sampler.get(), engine.context, -1);
        if (llama_vocab_is_eog(vocab, token)) break;
        std::vector<char> piece(256);
        auto length = llama_token_to_piece(vocab, token, piece.data(), piece.size(), 0, true);
        if (length < 0) {
            piece.resize(-length);
            length = llama_token_to_piece(vocab, token, piece.data(), piece.size(), 0, true);
        }
        if (length < 0) throw std::runtime_error("Could not decode AI output.");
        generated.append(std::string(piece.data(), length), token);
        bool stop = false;
        for (const auto & marker : stops) {
            if (!marker.empty() && generated.text.size() >= marker.size() &&
                generated.text.compare(generated.text.size() - marker.size(), marker.size(), marker) == 0) {
                generated.truncate(generated.text.size() - marker.size());
                stop = true;
                break;
            }
        }
        if (stop) break;
        llama_batch_ext_ptr batch(llama_batch_ext_init(engine.context));
        const auto index = llama_batch_ext_add_token(batch.get(), 0, token);
        if (index < 0) throw std::runtime_error("Could not allocate the AI output batch.");
        llama_batch_ext_set_pos(batch.get(), index, &position);
        llama_batch_ext_set_output_logits(batch.get(), index, true);
        if (llama_process(engine.context, LLAMA_PROCESS_TYPE_DECODE, batch.get()) != 0) throw std::runtime_error("AI generation failed or was cancelled.");
        ++position;
    }
    check_cancelled(engine);
    return session ? session->finish(generated).content : generated.text;
}
} // namespace
#include "reranker.hpp"
#include <cstdio>
#include <iostream>
#include <iomanip>
#include <sstream>
#include <limits>
#include <cmath>
#ifdef _WIN32
#include <windows.h>
#include <io.h>
#include <fcntl.h>
#endif
std::shared_ptr<Engine> load_engine(const std::string& path,int threads,bool use_gpu){
        static std::once_flag once;
        std::call_once(once, [] { llama_backend_init(); });
        auto engine = std::make_shared<Engine>();
        auto device = use_gpu ? ggml_backend_dev_by_type(GGML_BACKEND_DEVICE_TYPE_GPU) : nullptr;
        if (use_gpu && !device) device = ggml_backend_dev_by_type(GGML_BACKEND_DEVICE_TYPE_IGPU);
        if (use_gpu && !device) throw std::runtime_error("No compatible GPU is available.");
        ggml_backend_dev_t devices[] = {device, nullptr};
        auto model_params = llama_model_default_params();
        // An empty device list prevents opportunistic GPU offload in CPU-only mode.
        model_params.devices = devices;
        model_params.n_gpu_layers = use_gpu ? -1 : 0;
        engine->model = llama_model_load_from_file(path.c_str(), model_params);
        if (!engine->model) throw std::runtime_error("Could not load this GGUF model. Its architecture, quantization, or memory requirements may be unsupported.");
        auto context_params = llama_context_default_params();
        context_params.n_ctx = std::min<uint32_t>(4096, llama_model_n_ctx_train(engine->model));
        context_params.n_batch = 512;
        context_params.n_ubatch = 256;
        context_params.n_threads = std::clamp<int>(threads, 1, 4);
        context_params.n_threads_batch = context_params.n_threads;
        context_params.offload_kqv = use_gpu;
        context_params.op_offload = use_gpu;
        context_params.abort_callback = [](void * data) { return static_cast<Engine *>(data)->cancelled.load(); };
        context_params.abort_callback_data = engine.get();
        engine->context = llama_init_from_model(engine->model, context_params);
        if (!engine->context) throw std::runtime_error("Could not allocate the AI context.");
        const auto projector_path = std::string();
        if (!projector_path.empty()) {
            gguf_init_params info_params{true, nullptr};
            std::unique_ptr<gguf_context, decltype(&gguf_free)> info(
                gguf_init_from_file(projector_path.c_str(), info_params), gguf_free);
            if (!info) throw std::runtime_error("Could not inspect the multimodal projector.");
            auto params = mtmd_context_params_default();
            // Like LiteRT-LM, keep audio encoding on CPU while language generation
            // uses the selected backend.
            params.use_gpu = use_gpu && !metadata_bool(info.get(), "clip.has_audio_encoder");
            params.device = params.use_gpu ? device : nullptr;
            params.n_threads = context_params.n_threads;
            engine->media = mtmd_init_from_file(projector_path.c_str(), engine->model, params);
            if (!engine->media) throw std::runtime_error("The projector could not be loaded with this GGUF model.");
            engine->flags = (mtmd_support_vision(engine->media) ? 1 : 0) | (mtmd_support_audio(engine->media) ? 2 : 0);
        }
        if (!mtmd_helper_get_capabilities(engine->model, engine->media).text_gen) throw std::runtime_error("This model does not generate text.");
        const char * chat_template = llama_model_chat_template(engine->model, nullptr);
        if (chat_template && *chat_template) {
            engine->templates = common_chat_templates_init(engine->model, "");
            engine->pfml_translation = std::string(chat_template).find("<|plamo:tag|>dataset<|plamo:msg|>translation") != std::string::npos;
        }
        return engine;
}
static std::string unhex(const std::string& h){if(h.size()%2||h.size()>65536)throw std::runtime_error("invalid request");std::string r;auto d=[](char c){if(c>='0'&&c<='9')return c-'0';if(c>='a'&&c<='f')return c-'a'+10;throw std::runtime_error("invalid hex");};for(size_t i=0;i<h.size();i+=2)r.push_back(char(d(h[i])*16+d(h[i+1])));return r;}
static std::string hex(const std::string& v){const char* d="0123456789abcdef";std::string r;for(unsigned char c:v){r+=d[c>>4];r+=d[c&15];}return r;}
static std::string read_field(std::istream& input){std::string line;if(!std::getline(input,line))throw std::runtime_error("missing field");if(!line.empty()&&line.back()=='\r')line.pop_back();return unhex(line);}
// One model at a time per worker: changing operation family, path or GPU mode releases it.
struct ResidentModel {
    std::shared_ptr<Engine> generator;
    std::unique_ptr<ime::FimReranker> ranker;
    std::string model, gpu;
    bool ranking=false;
    void reset(){generator.reset();ranker.reset();model.clear();gpu.clear();}
    void prepare(const std::string& path,const std::string& device,bool rank){
        if(path==model&&device==gpu&&rank==ranking&&(generator||ranker))return;
        reset();
        if(rank){auto r=std::make_unique<ime::FimReranker>();if(!r->load(path,4,device=="1"?-1:0))throw std::runtime_error("reranker model unavailable");ranker=std::move(r);}
        else generator=load_engine(path,4,device=="1");
        model=path;gpu=device;ranking=rank;
    }
};
int run(std::istream& input,std::ostream& out,ResidentModel& cache){try{
    auto field=[&]{return read_field(input);};
    std::string mode=field(),model=field(),gpu=field();
    if(mode=="probe"){out<<"OK\n";return 0;}
    if(gpu!="0"&&gpu!="1"&&!gpu.empty())throw std::runtime_error("invalid GPU flag");
    if(mode=="rerank"){
       auto left=field(),right=field(),reading=field();auto count=field();size_t used=0;auto n=std::stoi(count,&used);if(used!=count.size()||n<2||n>16)throw std::runtime_error("candidate count");std::vector<std::string> c;for(int i=0;i<n;i++)c.push_back(field());
       cache.prepare(model,gpu,true);auto scores=cache.ranker->score_with_metrics(left,right,reading,c,0.0f,4000,"standard");if(scores.timed_out||scores.scores.size()!=c.size())throw std::runtime_error("rerank timed out");
       for(float x:scores.scores)if(!std::isfinite(x))throw std::runtime_error("invalid score");
       out<<"OK\n";for(float x:scores.scores)out<<std::setprecision(9)<<x<<"\n";return 0;
    }
    if(mode!="translate"&&mode!="grammar"&&mode!="generate")throw std::runtime_error("unknown mode");
    auto text=field(),instruction=field(),target=field();cache.prepare(model,gpu,false);cache.generator->cancelled.store(false);auto output=generate(*cache.generator,text,"",0,instruction,target);if(output.empty()||output.size()>16384)throw std::runtime_error("invalid output");out<<"OK\n"<<hex(output)<<"\n";return 0;
}catch(const std::exception& e){cache.reset();std::cerr<<e.what()<<"\n";return 1;}}
// Private inherited-pipe protocol. Frame length is bytes, followed by exactly that many bytes.
static bool wait_input(){
#ifdef _WIN32
    auto pipe=GetStdHandle(STD_INPUT_HANDLE);auto start=GetTickCount64();
    while(GetTickCount64()-start<15000){DWORD n=0;if(!PeekNamedPipe(pipe,nullptr,0,nullptr,&n,nullptr))return false;if(n)return true;Sleep(25);}return false;
#else
    return true;
#endif
}
int main(int argc,char** argv){ResidentModel cache;if(argc!=2||std::string(argv[1])!="--worker")return run(std::cin,std::cout,cache);
#ifdef _WIN32
    if(std::setvbuf(stdin,nullptr,_IONBF,0)!=0)return 1;
    _setmode(_fileno(stdin),_O_BINARY);_setmode(_fileno(stdout),_O_BINARY);
    // A single resident worker per logon session. Other hosts fall back to dictionary conversion.
    HANDLE mutex=CreateMutexW(nullptr,FALSE,L"Local\\SumireDesktopAi-Resident-v1");if(!mutex)return 1;
    DWORD lock=WaitForSingleObject(mutex,4000);if(lock!=WAIT_OBJECT_0&&lock!=WAIT_ABANDONED){CloseHandle(mutex);return 1;}
#endif
    for(unsigned requests=0;requests<128&&wait_input();++requests){std::string header;if(!std::getline(std::cin,header))break;if(header.empty()||header.size()>6||header.find_first_not_of("0123456789")!=std::string::npos)break;auto n=std::stoul(header);if(!n||n>48000)break;std::string payload(n,'\0');if(!std::cin.read(payload.data(),n))break;std::istringstream in(payload);std::ostringstream out;if(run(in,out,cache)!=0){out.str("");out.clear();out<<"ERR\n";}auto response=out.str();if(response.size()>65536)break;std::cout<<response.size()<<"\n"<<response<<std::flush;if(!std::cout)break;}
    cache.reset();
#ifdef _WIN32
    ReleaseMutex(mutex);CloseHandle(mutex);
#endif
    return 0;
}
