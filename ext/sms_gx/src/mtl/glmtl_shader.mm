// glmtl: GLSL programs on Metal.
//
// The renderer's GLSL 3.30 goes the way it goes for Vulkan: glslang's "Vulkan
// rules relaxed" mode (loose uniforms into one uniform block,
// gl_DefaultUniformBlock, laid out std140; bindings and locations assigned
// automatically), the SPIR-V's bindings patched to the one layout every program
// shares (glmtl_impl.h) and its vertex inputs to the glBindAttribLocation
// locations. SPIRV-Cross then writes it as Metal's language, the bindings mapped
// to Metal's slots, and Metal compiles that. A program binary (the renderer's
// shader cache) holds that source and what the renderer asks about the program:
// it starts with Metal's compile, on a compile thread like a link.
//
// Three things GL does without being asked are added to the vertex shader: the
// point size (glPointSize; Metal reads gl_PointSize), GL's [-w, w] clip depth
// mapped to Metal's [0, w], and y turned over for Metal's clip space
// (SPIRV-Cross's flip_vert_y), which keeps image rows as GL has them.
#include "glmtl_impl.h"

#include <glslang/Public/ResourceLimits.h>
#include <glslang/Public/ShaderLang.h>
#include <SPIRV/GlslangToSpv.h>
#include <spirv_msl.hpp>

#include <stdlib.h>
#include <string.h>
#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <deque>
#include <map>
#include <memory>
#include <mutex>
#include <thread>

namespace glmtl {

namespace {

std::atomic<bool> s_glslangReady{false};
std::mutex s_glslangMu;
uint32_t s_nextProgramId = 1;
const uint32_t kBinaryVersion = 1;
const char kBinaryMagic[8] = {'G', 'L', 'M', 'T', 'L', 'P', 'B', '1'};

void glslangReady() {
    std::lock_guard<std::mutex> lk(s_glslangMu);
    if (!s_glslangReady.exchange(true)) glslang::InitializeProcess();
}

// Inserts `text` after the #version line (or at the start).
std::string afterVersion(const std::string& src, const std::string& text) {
    size_t at = 0;
    size_t v = src.find("#version");
    if (v != std::string::npos) {
        at = src.find('\n', v);
        at = at == std::string::npos ? src.size() : at + 1;
    }
    std::string s = src;
    s.insert(at, text);
    return s;
}

// Without sampler LOD bias (Metal), each texture(u_tex[N], coord) call gets
// the bias as its third argument, from push constants the draw sets.
std::string biasTextureCalls(const std::string& src) {
    std::string s = src;
    const std::string call = "texture(u_tex[";
    for (size_t at = s.find(call); at != std::string::npos; at = s.find(call, at + 1)) {
        const size_t idx = at + call.size();
        const size_t close = s.find(']', idx);
        if (close == std::string::npos) break;
        const std::string n = s.substr(idx, close - idx);
        int depth = 0;
        size_t end = at + call.size() - 1;  // the call's opening parenthesis
        for (size_t i = at + 7; i < s.size(); i++) {
            if (s[i] == '(') depth++;
            else if (s[i] == ')' && --depth == 0) {
                end = i;
                break;
            }
        }
        if (depth != 0) break;
        const std::string arg = ", glvk_bias[(" + n + ") >> 2][(" + n + ") & 3]";
        s.insert(end, arg);
    }
    return s;
}

std::string prepare(const std::string& src, EShLanguage stage, bool lineFallback) {
    if (stage == EShLangVertex) {
        std::string body = src;
        if (lineFallback) {
            // a line program without its geometry shader: the vertex shader's
            // outputs keep their names (genLineVS renames v_ to vl_ for it)
            size_t at = 0;
            while ((at = body.find("#define v_", at)) != std::string::npos) {
                size_t eol = body.find('\n', at);
                if (eol == std::string::npos) eol = body.size();
                if (body.substr(at, eol - at).find(" vl_") != std::string::npos)
                    body.erase(at, eol - at + (eol < body.size() ? 1 : 0));
                else
                    at = eol;
            }
        }
        std::string s = afterVersion(body, "#define main glvk_user_main\n");
        s += "\n#undef main\n";
        s += "layout(push_constant) uniform GlmtlVertexPC { vec4 glvk_pc; };\n";
        s += "void main() {\n  glvk_user_main();\n  gl_PointSize = glvk_pc.x;\n";
        s += "  gl_Position.z = (gl_Position.z + gl_Position.w) * 0.5;\n}\n";
        return s;
    }
    if (stage == EShLangFragment && src.find("texture(u_tex[") != std::string::npos)
        return afterVersion(biasTextureCalls(src), "layout(push_constant) uniform GlmtlFragmentPC { vec4 glvk_bias[2]; };\n");
    return src;
}

bool isSamplerType(int t) {
    return t == GL_SAMPLER_2D || t == GL_SAMPLER_2D_SHADOW || t == GL_SAMPLER_3D || t == GL_SAMPLER_CUBE ||
           t == GL_INT_SAMPLER_2D || t == GL_UNSIGNED_INT_SAMPLER_2D || t == GL_SAMPLER_2D_ARRAY;
}

std::string stripIndex(const std::string& n) {
    size_t b = n.find('[');
    return b == std::string::npos ? n : n.substr(0, b);
}

// What a module declares: its samplers, uniform blocks and vertex inputs,
// and where their decorations' literals are (patchSpirv rewrites them).
struct SpvInfo {
    std::unordered_map<uint32_t, std::string> names;
    std::unordered_map<uint32_t, size_t> decBinding, decSet, decLocation;  // id -> word index of the literal
    struct Sampler {
        uint32_t var;
        std::string name;
        uint32_t count;  // elements (1 for a scalar)
        bool array;
    };
    struct Block {
        uint32_t var;
        std::string type;
    };
    struct Input {
        uint32_t var;
        std::string name;
        bool integer;
    };
    std::vector<Sampler> samplers;
    std::vector<Block> blocks;
    std::vector<Input> inputs;  // with a Location (not built-ins)
};

bool scanSpirv(const std::vector<uint32_t>& spv, SpvInfo& out) {
    enum {
        OpName = 5, OpTypeInt = 21, OpTypeVector = 23, OpTypeSampledImage = 27, OpTypeArray = 28, OpTypePointer = 32,
        OpConstant = 43, OpVariable = 59, OpDecorate = 71,
        DecLocation = 30, DecBinding = 33, DecDescriptorSet = 34,
        SCUniformConstant = 0, SCInput = 1, SCUniform = 2,
    };
    if (spv.size() < 5 || spv[0] != 0x07230203) return false;
    std::unordered_map<uint32_t, std::pair<uint32_t, uint32_t>> pointers;  // id -> (storage class, pointee)
    std::unordered_map<uint32_t, std::pair<uint32_t, uint32_t>> arrays;    // id -> (element type, length id)
    std::unordered_map<uint32_t, uint32_t> vectors, constants;             // vector -> component; constant -> value
    std::vector<uint32_t> ints, sampledImages;
    struct Var {
        uint32_t id, type, sc;
    };
    std::vector<Var> vars;
    for (size_t i = 5; i < spv.size();) {
        const uint32_t w0 = spv[i], op = w0 & 0xFFFF, n = w0 >> 16;
        if (n == 0 || i + n > spv.size()) return false;
        switch (op) {
        case OpName: out.names[spv[i + 1]] = reinterpret_cast<const char*>(&spv[i + 2]); break;
        case OpDecorate:
            if (n >= 4 && spv[i + 2] == DecBinding) out.decBinding[spv[i + 1]] = i + 3;
            if (n >= 4 && spv[i + 2] == DecDescriptorSet) out.decSet[spv[i + 1]] = i + 3;
            if (n >= 4 && spv[i + 2] == DecLocation) out.decLocation[spv[i + 1]] = i + 3;
            break;
        case OpTypeInt: ints.push_back(spv[i + 1]); break;
        case OpTypeVector: vectors[spv[i + 1]] = spv[i + 2]; break;
        case OpTypeSampledImage: sampledImages.push_back(spv[i + 1]); break;
        case OpTypeArray: arrays[spv[i + 1]] = {spv[i + 2], spv[i + 3]}; break;
        case OpTypePointer: pointers[spv[i + 1]] = {spv[i + 2], spv[i + 3]}; break;
        case OpConstant:
            if (n >= 4) constants[spv[i + 2]] = spv[i + 3];
            break;
        case OpVariable:
            if (n >= 4) vars.push_back(Var{spv[i + 2], spv[i + 1], spv[i + 3]});
            break;
        default: break;
        }
        i += n;
    }
    auto has = [](const std::vector<uint32_t>& v, uint32_t x) { return std::find(v.begin(), v.end(), x) != v.end(); };
    for (const Var& v : vars) {
        auto pt = pointers.find(v.type);
        if (pt == pointers.end()) continue;
        const uint32_t pointee = pt->second.second;
        const std::string& name = out.names[v.id];
        if (v.sc == SCUniformConstant) {
            auto ar = arrays.find(pointee);
            const uint32_t elem = ar != arrays.end() ? ar->second.first : pointee;
            if (!has(sampledImages, elem)) continue;
            uint32_t count = 1;
            if (ar != arrays.end()) {
                auto c = constants.find(ar->second.second);
                count = c != constants.end() ? c->second : 1;
            }
            out.samplers.push_back(SpvInfo::Sampler{v.id, name, count, ar != arrays.end()});
        } else if (v.sc == SCUniform) {
            out.blocks.push_back(SpvInfo::Block{v.id, out.names[pointee]});
        } else if (v.sc == SCInput && out.decLocation.count(v.id)) {
            auto vec = vectors.find(pointee);
            const uint32_t comp = vec != vectors.end() ? vec->second : pointee;
            out.inputs.push_back(SpvInfo::Input{v.id, name, has(ints, comp)});
        }
    }
    return true;
}

// The program's bindings, the same in every stage.
struct BindingPlan {
    std::map<std::string, int> samplers;  // sampler uniform -> binding
    std::vector<std::string> blocks;      // named blocks -> B_UBO0 + index
    const std::unordered_map<std::string, int>* attribs = nullptr;
};

// Rewrites a module's DescriptorSet/Binding decorations to the shared
// layout, and (vertex stage) its input locations to the bound ones.
bool patchSpirv(std::vector<uint32_t>& spv, const SpvInfo& info, EShLanguage stage, const BindingPlan& plan, std::string& log) {
    auto setBinding = [&](uint32_t var, int binding, const std::string& what) {
        auto b = info.decBinding.find(var);
        auto s = info.decSet.find(var);
        if (b == info.decBinding.end() || s == info.decSet.end()) {
            log += "glmtl: '" + what + "' has no binding decoration\n";
            return false;
        }
        spv[b->second] = uint32_t(binding);
        spv[s->second] = 0;
        return true;
    };
    for (const SpvInfo::Sampler& smp : info.samplers) {
        auto it = plan.samplers.find(smp.name);
        if (it == plan.samplers.end() || !setBinding(smp.var, it->second, smp.name)) return false;
    }
    for (const SpvInfo::Block& blk : info.blocks) {
        int binding = B_DEFAULT_UBO;
        if (blk.type != "gl_DefaultUniformBlock") {
            auto it = std::find(plan.blocks.begin(), plan.blocks.end(), blk.type);
            if (it == plan.blocks.end()) {
                log += "glmtl: uniform block '" + blk.type + "' has no binding\n";
                return false;
            }
            binding = B_UBO0 + int(it - plan.blocks.begin());
        }
        if (!setBinding(blk.var, binding, blk.type)) return false;
    }
    if (stage == EShLangVertex && plan.attribs)
        for (const SpvInfo::Input& in : info.inputs) {
            auto it = plan.attribs->find(in.name);
            if (it == plan.attribs->end()) {
                log += "glmtl: vertex input '" + in.name + "' has no glBindAttribLocation\n";
                return false;
            }
            spv[info.decLocation.at(in.var)] = uint32_t(it->second);
        }
    return true;
}

// SPIR-V as Metal's language, the bindings at their slots.
bool toMsl(const std::vector<uint32_t>& spv, spv::ExecutionModel model, std::string& out, std::string& log) {
    try {
        spirv_cross::CompilerMSL msl(spv);
        spirv_cross::CompilerMSL::Options o = msl.get_msl_options();
#if TARGET_OS_IPHONE
        o.platform = spirv_cross::CompilerMSL::Options::iOS;
        o.ios_support_base_vertex_instance = true;  // (A9 and later)
#else
        o.platform = spirv_cross::CompilerMSL::Options::macOS;
#endif
        o.set_msl_version(2, 3);
        o.enable_point_size_builtin = true;
        msl.set_msl_options(o);
        spirv_cross::CompilerGLSL::Options c = msl.get_common_options();
        c.vertex.flip_vert_y = model == spv::ExecutionModelVertex;
        msl.set_common_options(c);
        auto bind = [&](uint32_t set, uint32_t binding, uint32_t count, uint32_t buffer, uint32_t texture) {
            spirv_cross::MSLResourceBinding b;
            b.stage = model;
            b.desc_set = set;
            b.binding = binding;
            b.count = count;
            b.msl_buffer = buffer;
            b.msl_texture = texture;
            b.msl_sampler = texture;
            msl.add_msl_resource_binding(b);
        };
        for (uint32_t i = 0; i < B_SAMPLER_ARRAY; i++) bind(0, i, 1, i, 0);
        bind(0, B_SAMPLER_ARRAY, kSamplerArrayMax, 0, 0);
        for (uint32_t i = 0; i < B_SAMPLER_COUNT; i++) bind(0, B_SAMPLERS + i, 1, 0, kSamplerArrayMax + i);
        bind(spirv_cross::kPushConstDescSet, spirv_cross::kPushConstBinding, 1, kSlotPush, 0);
        out = msl.compile();
        return true;
    } catch (const std::exception& e) {
        log += std::string("SPIRV-Cross: ") + e.what() + "\n";
        return false;
    }
}

// Metal's compile of a stage's source. Any thread: Metal's compiler runs in
// services of its own, as many at once as there are threads asking.
id<MTLFunction> makeFunction(const std::string& src, std::string& log) {
    @autoreleasepool {
        MTLCompileOptions* opt = [[MTLCompileOptions alloc] init];
        opt.languageVersion = MTLLanguageVersion2_3;
        // the TEV's arithmetic is exact in GL and Vulkan's shaders: no reassociation here either
        opt.fastMathEnabled = NO;
        NSError* err = nil;
        id<MTLLibrary> lib = [D.dev newLibraryWithSource:[NSString stringWithUTF8String:src.c_str()] options:opt error:&err];
        if (!lib) {
            log += std::string("Metal: ") + (err ? err.localizedDescription.UTF8String : "no library") + "\n--- source ---\n" + src;
            return nil;
        }
        return [lib newFunctionWithName:@"main0"];
    }
}

}  // namespace

void destroyProgramObjects(Program* p) {
    p->pipelines.clear();
    p->functions[0] = p->functions[1] = nil;
}

// ------------------------------------------------------------------ linking
// A program's GLSL, taken at glLinkProgram (its shaders may be deleted right
// after), and what compiling it makes. Compiling touches nothing of the GL
// state, so it can run on a worker thread (GL_KHR_parallel_shader_compile).
// A job from a program binary has the Metal source already (`msl`).
struct LinkInputs {
    std::string src[3];  // vertex, geometry, fragment; empty if missing
    std::unordered_map<std::string, int> attribs;
    std::string msl[2];
};
struct LinkOutput {
    bool ok = false;
    std::string log;
    std::string msl[2];
    id<MTLFunction> functions[2] = {nil, nil};
    std::vector<UniformInfo> uniforms;
    std::vector<std::string> blockNames;
    std::vector<int> blockSizes;
    int defaultSize = 0;
    uint32_t inputMask = 0, inputInteger = 0;
    bool vertexSamplers = false;
};
struct LinkJob {
    LinkInputs in;
    LinkOutput out;
    bool binary = false;        // only Metal's compile to do; what else the program has, it has
    std::atomic<int> state{0};  // 0 waiting, 1 compiling, 2 compiled
    std::mutex m;
    std::condition_variable cv;
};

namespace {

std::atomic<bool> s_toldLines{false};

void compileLink(const LinkInputs& in, LinkOutput& o) {
    bool present[3] = {!in.src[0].empty(), !in.src[1].empty(), !in.src[2].empty()};
    if (!present[0] || !present[2]) {
        o.log = "glmtl: a program needs a vertex and a fragment shader";
        return;
    }
    bool lineFallback = false;
    if (present[1]) {
        // Metal has no geometry shaders: wide lines are drawn as plain 1-pixel
        // lines, by the vertex and fragment shaders alone, as with MoltenVK
        if (!s_toldLines.exchange(true)) logmsg("glmtl: no geometry shaders: wide lines are drawn 1 pixel wide");
        present[1] = false;
        lineFallback = true;
    }
    glslangReady();
    static const EShLanguage kLang[3] = {EShLangVertex, EShLangGeometry, EShLangFragment};
    const EShMessages msgs = EShMessages(EShMsgSpvRules | EShMsgVulkanRules);
    glslang::TShader* shaders[3] = {nullptr, nullptr, nullptr};
    std::string srcs[3];
    std::vector<uint32_t> spirv[3];
    glslang::TProgram program;
    bool ok = true;
    for (int s = 0; s < 3 && ok; s++) {
        if (!present[s]) continue;
        srcs[s] = prepare(in.src[s], kLang[s], lineFallback);
        shaders[s] = new glslang::TShader(kLang[s]);
        const char* str = srcs[s].c_str();
        shaders[s]->setStrings(&str, 1);
        shaders[s]->setEnvInput(glslang::EShSourceGlsl, kLang[s], glslang::EShClientVulkan, 100);
        shaders[s]->setEnvClient(glslang::EShClientVulkan, glslang::EShTargetVulkan_1_1);
        shaders[s]->setEnvTarget(glslang::EShTargetSpv, glslang::EShTargetSpv_1_3);
        shaders[s]->setEnvInputVulkanRulesRelaxed();
        shaders[s]->setAutoMapBindings(true);
        shaders[s]->setAutoMapLocations(true);
        shaders[s]->setGlobalUniformBlockName("gl_DefaultUniformBlock");
        shaders[s]->setGlobalUniformSet(0);
        shaders[s]->setGlobalUniformBinding(B_DEFAULT_UBO);
        if (!shaders[s]->parse(GetDefaultResources(), 330, ECoreProfile, false, false, msgs)) {
            o.log += std::string("compile: ") + shaders[s]->getInfoLog() + "\n--- source ---\n" + srcs[s];
            ok = false;
            break;
        }
        program.addShader(shaders[s]);
    }
    if (ok && !program.link(msgs)) {
        o.log += std::string("link: ") + program.getInfoLog();
        ok = false;
    }
    if (ok && !program.mapIO()) {
        o.log += std::string("mapIO: ") + program.getInfoLog();
        ok = false;
    }
    if (ok) program.buildReflection(EShReflectionDefault);

    // SPIR-V first: it declares every sampler, block and input (reflection
    // lists only the live ones), and the bindings are planned from it
    SpvInfo infos[3];
    for (int s = 0; ok && s < 3; s++) {
        if (!present[s]) continue;
        glslang::SpvOptions opt;
        opt.generateDebugInfo = false;
        opt.disableOptimizer = true;
        opt.validate = false;
        glslang::GlslangToSpv(*program.getIntermediate(kLang[s]), spirv[s], &opt);
        if (!scanSpirv(spirv[s], infos[s])) {
            o.log += "glmtl: unreadable SPIR-V\n";
            ok = false;
        }
    }
    BindingPlan plan;
    plan.attribs = &in.attribs;
    if (ok) {
        int nextSampler = 0;
        std::string arrayName;
        for (int s = 0; ok && s < 3; s++) {
            if (s == 0 && !infos[0].samplers.empty()) o.vertexSamplers = true;
            for (const SpvInfo::Sampler& smp : infos[s].samplers) {
                if (plan.samplers.count(smp.name)) continue;
                UniformInfo u;
                u.name = smp.name;
                u.block = -2;
                u.glType = GL_SAMPLER_2D;
                u.arraySize = int(std::max(1u, smp.count));
                if (smp.array) {
                    if (!arrayName.empty() || smp.count > kSamplerArrayMax) {
                        o.log += "glmtl: more than one sampler array, or one of more than 8\n";
                        ok = false;
                        break;
                    }
                    arrayName = smp.name;
                    u.binding = B_SAMPLER_ARRAY;
                } else {
                    if (nextSampler >= B_SAMPLER_COUNT) {
                        o.log += "glmtl: too many samplers\n";
                        ok = false;
                        break;
                    }
                    u.binding = B_SAMPLERS + nextSampler++;
                }
                u.units.assign(size_t(u.arraySize), 0);
                plan.samplers[u.name] = u.binding;
                o.uniforms.push_back(u);
            }
            for (const SpvInfo::Block& blk : infos[s].blocks) {
                if (blk.type == "gl_DefaultUniformBlock" ||
                    std::find(plan.blocks.begin(), plan.blocks.end(), blk.type) != plan.blocks.end())
                    continue;
                if (int(plan.blocks.size()) >= B_UBO_COUNT) {
                    o.log += "glmtl: too many uniform blocks\n";
                    ok = false;
                    break;
                }
                plan.blocks.push_back(blk.type);
            }
        }
        o.blockNames = plan.blocks;
        o.blockSizes.assign(plan.blocks.size(), 0);
        for (int b = 0; b < program.getNumUniformBlocks(); b++) {
            const glslang::TObjectReflection& blk = program.getUniformBlock(b);
            if (blk.name == "gl_DefaultUniformBlock") o.defaultSize = blk.size;
            for (size_t i = 0; i < plan.blocks.size(); i++)
                if (plan.blocks[i] == blk.name) o.blockSizes[i] = blk.size;
        }
        for (size_t i = 0; i < o.blockSizes.size(); i++)
            if (o.blockSizes[i] <= 0) o.blockSizes[i] = 65536;  // not live in any stage: never read
        for (int i = 0; ok && i < program.getNumUniformVariables(); i++) {
            const glslang::TObjectReflection& r = program.getUniform(i);
            if (isSamplerType(r.glDefineType)) continue;  // from the SPIR-V above
            if (r.index < 0 || r.index >= program.getNumUniformBlocks()) continue;
            if (program.getUniformBlock(r.index).name != "gl_DefaultUniformBlock") continue;  // a named block's member
            UniformInfo u;
            u.name = stripIndex(r.name);
            u.glType = r.glDefineType;
            u.block = -1;
            u.offset = r.offset;
            u.arraySize = std::max(1, r.size);
            u.arrayStride = r.arrayStride;
            if (u.arraySize > 1 && u.arrayStride <= 0) u.arrayStride = 16;
            o.uniforms.push_back(u);
        }
        for (const SpvInfo::Input& inp : infos[0].inputs) {
            auto it = in.attribs.find(inp.name);
            if (it == in.attribs.end()) continue;  // reported by patchSpirv
            o.inputMask |= 1u << it->second;
            if (inp.integer) o.inputInteger |= 1u << it->second;
        }
    }
    for (int s = 0; ok && s < 3; s++)
        if (present[s] && !patchSpirv(spirv[s], infos[s], kLang[s], plan, o.log)) ok = false;
    for (glslang::TShader* sh : shaders) delete sh;
    if (ok && (!toMsl(spirv[0], spv::ExecutionModelVertex, o.msl[0], o.log) || !toMsl(spirv[2], spv::ExecutionModelFragment, o.msl[1], o.log)))
        ok = false;
    o.ok = ok;
}

// What every job ends with: Metal's compile of the source it has by now.
void compileMetal(LinkOutput& o) {
    for (int s = 0; s < 2 && o.ok; s++) {
        o.functions[s] = makeFunction(o.msl[s], o.log);
        if (!o.functions[s]) o.ok = false;
    }
}

// ------------------------------------------------------------------ compile threads
std::mutex s_queueMu;
std::condition_variable s_queueCv;
std::deque<std::shared_ptr<LinkJob>> s_queue;
std::vector<std::thread> s_workers;
bool s_quit = false;
int s_threads = -1;  // compile threads; -1: not chosen yet, 0: compile at glLinkProgram

void runJob(LinkJob& j) {
    @autoreleasepool {
        if (!j.binary) compileLink(j.in, j.out);
        compileMetal(j.out);
    }
    {
        std::lock_guard<std::mutex> lk(j.m);
        j.state.store(2);
    }
    j.cv.notify_all();
}

void worker() {
    for (;;) {
        std::shared_ptr<LinkJob> j;
        {
            std::unique_lock<std::mutex> lk(s_queueMu);
            s_queueCv.wait(lk, [] { return s_quit || !s_queue.empty(); });
            if (s_quit) return;
            j = s_queue.front();
            s_queue.pop_front();
        }
        int waiting = 0;
        if (j->state.compare_exchange_strong(waiting, 1)) runJob(*j);
    }
}

void startWorkers(int n) {
    while (int(s_workers.size()) < n) s_workers.emplace_back(worker);
}

int defaultThreads() {
    if (const char* e = getenv("SMS_VK_COMPILE_THREADS")) return std::max(0, std::min(16, atoi(e)));
    const unsigned hw = std::thread::hardware_concurrency();
    return int(std::max(1u, std::min(4u, hw > 1 ? hw - 1 : 1u)));
}

void apply(Program* p, LinkJob& j) {
    LinkOutput& o = j.out;
    p->linked = o.ok;
    p->log = std::move(o.log);
    for (int s = 0; s < 2; s++) p->functions[s] = o.functions[s];
    if (j.binary) return;
    for (int s = 0; s < 2; s++) p->msl[s] = std::move(o.msl[s]);
    p->uniforms = std::move(o.uniforms);
    p->blockNames = std::move(o.blockNames);
    p->blockSizes = std::move(o.blockSizes);
    p->inputMask = o.inputMask;
    p->inputInteger = o.inputInteger;
    p->vertexSamplers = o.vertexSamplers;
    if (o.ok) {
        p->defaultBlock.assign(size_t(std::max(o.defaultSize, 16)), 0);
        p->defaultDirty = true;
    }
}

void enqueue(Program* p, const std::shared_ptr<LinkJob>& job) {
    p->job = job;
    {
        std::lock_guard<std::mutex> lk(s_queueMu);
        s_queue.push_back(job);
    }
    s_queueCv.notify_one();
}

}  // namespace

void setCompileThreads(GLuint n) {
    s_threads = n == 0xFFFFFFFFu ? defaultThreads() : int(std::min<GLuint>(n, 16));
    startWorkers(s_threads);
}

bool linkProgram(Program* p) {
    finishLink(p);
    destroyProgramObjects(p);
    p->linked = false;
    p->log.clear();
    p->uniforms.clear();
    p->blockNames.clear();
    p->blockSizes.clear();
    p->defaultBlock.clear();
    p->inputMask = p->inputInteger = 0;
    p->vertexSamplers = false;
    p->msl[0].clear();
    p->msl[1].clear();
    if (!p->id) p->id = s_nextProgramId++;
    auto job = std::make_shared<LinkJob>();
    for (GLuint n : p->shaders) {
        const Shader* sh = g_shaders.get(n);
        if (!sh) continue;
        const int s = sh->type == GL_VERTEX_SHADER ? 0 : sh->type == GL_GEOMETRY_SHADER ? 1 : sh->type == GL_FRAGMENT_SHADER ? 2 : -1;
        if (s >= 0) job->in.src[s] = sh->source;
    }
    job->in.attribs = p->attribLocations;
    if (s_threads < 0) setCompileThreads(0xFFFFFFFFu);
    if (s_threads > 0) {
        enqueue(p, job);
        return true;
    }
    runJob(*job);
    apply(p, *job);
    return p->linked;
}

bool linkDone(const Program* p) { return !p->job || p->job->state.load() == 2; }

void finishLink(Program* p) {
    if (!p->job) return;
    std::shared_ptr<LinkJob> j = std::move(p->job);
    int waiting = 0;
    if (j->state.compare_exchange_strong(waiting, 1)) {
        runJob(*j);  // not started yet: compile it here rather than wait for a thread
    } else {
        std::unique_lock<std::mutex> lk(j->m);
        j->cv.wait(lk, [&] { return j->state.load() == 2; });
    }
    apply(p, *j);
    if (!p->linked) logmsg("glmtl: program link failed: %s", p->log.c_str());
}

void programUniform(Program* p, GLint loc, int comps, GLsizei count, const void* data, bool integer) {
    (void)integer;
    if (!p || loc < 0) return;
    finishLink(p);
    const size_t idx = size_t(loc) >> 8;
    int elem = loc & 0xFF;
    if (idx >= p->uniforms.size()) return;
    UniformInfo& u = p->uniforms[idx];
    if (u.block == -2) {
        const GLint* v = static_cast<const GLint*>(data);
        for (GLsizei k = 0; k < count && elem + k < u.arraySize; k++) u.units[size_t(elem + k)] = v[k];
        return;
    }
    const uint8_t* src = static_cast<const uint8_t*>(data);
    for (GLsizei k = 0; k < count && elem + k < u.arraySize; k++) {
        const size_t at = size_t(u.offset) + size_t(elem + k) * size_t(u.arrayStride);
        if (at + size_t(comps) * 4 > p->defaultBlock.size()) break;
        memcpy(p->defaultBlock.data() + at, src + size_t(k) * size_t(comps) * 4, size_t(comps) * 4);
    }
    p->defaultDirty = true;
}

// ------------------------------------------------------------------ program binaries
namespace {
void putU32(std::vector<uint8_t>& o, uint32_t v) {
    const uint8_t* b = reinterpret_cast<const uint8_t*>(&v);
    o.insert(o.end(), b, b + 4);
}
void putStr(std::vector<uint8_t>& o, const std::string& s) {
    putU32(o, uint32_t(s.size()));
    o.insert(o.end(), s.begin(), s.end());
}
struct Reader {
    const uint8_t* p;
    const uint8_t* end;
    bool ok = true;
    uint32_t u32() {
        if (end - p < 4) {
            ok = false;
            return 0;
        }
        uint32_t v;
        memcpy(&v, p, 4);
        p += 4;
        return v;
    }
    std::string str() {
        uint32_t n = u32();
        if (!ok || uint32_t(end - p) < n) {
            ok = false;
            return std::string();
        }
        std::string s(reinterpret_cast<const char*>(p), n);
        p += n;
        return s;
    }
};
}  // namespace

bool programBinary(Program* p, std::vector<uint8_t>& out) {
    finishLink(p);
    if (!p->linked) return false;
    out.assign(kBinaryMagic, kBinaryMagic + 8);
    putU32(out, kBinaryVersion);
    putStr(out, p->msl[0]);
    putStr(out, p->msl[1]);
    putU32(out, p->vertexSamplers ? 1 : 0);
    putU32(out, uint32_t(p->uniforms.size()));
    for (const UniformInfo& u : p->uniforms) {
        putStr(out, u.name);
        putU32(out, uint32_t(u.block));
        putU32(out, uint32_t(u.offset));
        putU32(out, uint32_t(u.arrayStride));
        putU32(out, uint32_t(u.arraySize));
        putU32(out, uint32_t(u.glType));
        putU32(out, uint32_t(u.binding));
    }
    putU32(out, uint32_t(p->blockNames.size()));
    for (size_t i = 0; i < p->blockNames.size(); i++) {
        putStr(out, p->blockNames[i]);
        putU32(out, uint32_t(p->blockSizes[i]));
    }
    putU32(out, uint32_t(p->defaultBlock.size()));
    putU32(out, p->inputMask);
    putU32(out, p->inputInteger);
    return true;
}

// What the renderer asks of a program it has from its cache is answered from
// here at once; Metal's compile runs on a compile thread, and the first draw
// waits for it if it has to.
bool loadProgramBinary(Program* p, const void* data, size_t len) {
    finishLink(p);
    destroyProgramObjects(p);
    p->linked = false;
    Reader r{static_cast<const uint8_t*>(data), static_cast<const uint8_t*>(data) + len};
    if (len < 16 || memcmp(data, kBinaryMagic, 8) != 0) return false;
    r.p += 8;
    if (r.u32() != kBinaryVersion) return false;
    p->msl[0] = r.str();
    p->msl[1] = r.str();
    p->vertexSamplers = r.u32() != 0;
    p->uniforms.clear();
    const uint32_t nu = r.u32();
    for (uint32_t i = 0; i < nu && r.ok; i++) {
        UniformInfo u;
        u.name = r.str();
        u.block = int(r.u32());
        u.offset = int(r.u32());
        u.arrayStride = int(r.u32());
        u.arraySize = int(r.u32());
        u.glType = int(r.u32());
        u.binding = int(r.u32());
        if (u.block == -2) u.units.assign(size_t(std::max(1, u.arraySize)), 0);
        p->uniforms.push_back(u);
    }
    p->blockNames.clear();
    p->blockSizes.clear();
    const uint32_t nb = r.u32();
    for (uint32_t i = 0; i < nb && r.ok; i++) {
        p->blockNames.push_back(r.str());
        p->blockSizes.push_back(int(r.u32()));
    }
    const uint32_t defSize = r.u32();
    p->inputMask = r.u32();
    p->inputInteger = r.u32();
    if (!r.ok || defSize > (1u << 20) || p->msl[0].empty() || p->msl[1].empty()) return false;
    p->defaultBlock.assign(defSize, 0);
    p->defaultDirty = true;
    if (!p->id) p->id = s_nextProgramId++;
    p->linked = true;
    auto job = std::make_shared<LinkJob>();
    job->binary = true;
    job->out.ok = true;
    job->out.msl[0] = p->msl[0];
    job->out.msl[1] = p->msl[1];
    if (s_threads < 0) setCompileThreads(0xFFFFFFFFu);
    if (s_threads > 0) {
        enqueue(p, job);
        return true;
    }
    runJob(*job);
    apply(p, *job);
    return p->linked;
}

void shaderShutdown() {
    {
        std::lock_guard<std::mutex> lk(s_queueMu);
        s_quit = true;
        s_queue.clear();
    }
    s_queueCv.notify_all();
    for (std::thread& t : s_workers) t.join();
    s_workers.clear();
    s_quit = false;
    s_threads = -1;
    if (s_glslangReady.exchange(false)) glslang::FinalizeProcess();
}

}  // namespace glmtl
