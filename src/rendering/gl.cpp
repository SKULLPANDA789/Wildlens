#include "rendering/gl.hpp"

#include <fstream>
#include <sstream>

#include "core/log.hpp"
#include "core/platform.hpp"

namespace wl::gl {

size_t Texture::totalBytes = 0;

static size_t bytesPerPixel(GLenum f) {
    switch (f) {
        case GL_RGBA16F: case GL_RG32F: case GL_DEPTH32F_STENCIL8: return 8;
        case GL_RGBA32F: return 16;
        case GL_R11F_G11F_B10F: case GL_R32F: case GL_DEPTH_COMPONENT32F: case GL_RGBA8: case GL_SRGB8_ALPHA8: case GL_RG16F: return 4;
        case GL_R8: return 1;
        case GL_R16F: case GL_RG8: return 2;
        default: return 4;
    }
}
static size_t mipChainBytes(GLenum f, int w, int h, int layers, int mips) {
    bool bc1 = f == 0x83F0 || f == 0x8C4C, bc35 = f == 0x83F3 || f == 0x8C4F || f == 0x8DBD;
    size_t total = 0;
    for (int m = 0; m < mips; m++) {
        int mw = std::max(1, w >> m), mh = std::max(1, h >> m);
        if (bc1 || bc35) total += size_t((mw + 3) / 4) * ((mh + 3) / 4) * (bc1 ? 8 : 16);
        else total += size_t(mw) * mh * bytesPerPixel(f);
    }
    return total * layers;
}

void Texture::destroy() {
    if (id) { glDeleteTextures(1, &id); id = 0; totalBytes -= bytes; bytes = 0; }
}
void Texture::create2D(GLenum internal, int w_, int h_, int mips_) {
    destroy();
    w = w_; h = h_; mips = mips_; layers = 1; internalFormat = internal;
    glCreateTextures(GL_TEXTURE_2D, 1, &id);
    glTextureStorage2D(id, mips, internal, w, h);
    bytes = mipChainBytes(internal, w, h, 1, mips);
    totalBytes += bytes;
}
void Texture::create2DArray(GLenum internal, int w_, int h_, int layers_, int mips_) {
    destroy();
    w = w_; h = h_; mips = mips_; layers = layers_; internalFormat = internal;
    glCreateTextures(GL_TEXTURE_2D_ARRAY, 1, &id);
    glTextureStorage3D(id, mips, internal, w, h, layers);
    bytes = mipChainBytes(internal, w, h, layers, mips);
    totalBytes += bytes;
}
void Texture::createCube(GLenum internal, int size, int mips_) {
    destroy();
    w = h = size; mips = mips_; layers = 6; internalFormat = internal;
    glCreateTextures(GL_TEXTURE_CUBE_MAP, 1, &id);
    glTextureStorage2D(id, mips, internal, size, size);
    bytes = mipChainBytes(internal, size, size, 6, mips);
    totalBytes += bytes;
}
void Texture::params(GLenum minF, GLenum magF, GLenum wrap) const {
    glTextureParameteri(id, GL_TEXTURE_MIN_FILTER, minF);
    glTextureParameteri(id, GL_TEXTURE_MAG_FILTER, magF);
    glTextureParameteri(id, GL_TEXTURE_WRAP_S, wrap);
    glTextureParameteri(id, GL_TEXTURE_WRAP_T, wrap);
    glTextureParameteri(id, GL_TEXTURE_WRAP_R, wrap);
}
void Texture::anisotropy(float a) const {
    if (GLAD_GL_EXT_texture_filter_anisotropic) glTextureParameterf(id, GL_TEXTURE_MAX_ANISOTROPY_EXT, a);
}

bool Framebuffer::check(const char* name) const {
    GLenum s = glCheckNamedFramebufferStatus(id, GL_FRAMEBUFFER);
    if (s != GL_FRAMEBUFFER_COMPLETE) { logError("framebuffer %s incomplete: 0x%x", name, s); return false; }
    return true;
}

static std::string gDir = "shaders";
static bool gFailed = false;
static std::string gLastErr;
void setShaderDir(const std::string& d) { gDir = d; }
bool shadersFailed() { return gFailed; }
const std::string& lastShaderError() { return gLastErr; }

static bool readSource(const std::string& name, std::string& out, int depth = 0) {
    if (depth > 6) return false;
    std::ifstream f(gDir + "/" + name);
    if (!f) { logError("missing shader file: %s/%s", gDir.c_str(), name.c_str()); return false; }
    std::string line;
    while (std::getline(f, line)) {
        if (line.rfind("#include", 0) == 0) {
            auto a = line.find('"'), b = line.rfind('"');
            std::string inc;
            if (a == std::string::npos || b <= a || !readSource(line.substr(a + 1, b - a - 1), inc, depth + 1)) return false;
            out += inc;
        } else {
            out += line;
            out += '\n';
        }
    }
    return true;
}

static GLuint compile(GLenum stage, const std::string& name, const std::vector<std::string>& defines) {
    std::string body;
    if (!readSource(name, body)) { gFailed = true; gLastErr = "missing shader " + name; return 0; }
    std::string src = "#version 450 core\n";
    for (auto& d : defines) src += "#define " + d + "\n";
    src += "#line 1\n" + body;
    const char* p = src.c_str();
    GLuint s = glCreateShader(stage);
    glShaderSource(s, 1, &p, nullptr);
    loadingPulse();   // start-up only: keep the window answering while the driver compiles
    glCompileShader(s);
    GLint ok = 0;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[8192];
        glGetShaderInfoLog(s, sizeof log, nullptr, log);
        logError("shader %s failed:\n%s", name.c_str(), log);
        gFailed = true;
        gLastErr = name + ": " + std::string(log).substr(0, 300);
        glDeleteShader(s);
        return 0;
    }
    return s;
}

static bool linkProgram(GLuint p, const std::string& label) {
    loadingPulse();
    glLinkProgram(p);
    GLint ok = 0;
    glGetProgramiv(p, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[8192];
        glGetProgramInfoLog(p, sizeof log, nullptr, log);
        logError("link %s failed:\n%s", label.c_str(), log);
        gFailed = true;
        gLastErr = label + ": " + std::string(log).substr(0, 300);
    }
    return ok != 0;
}

bool Program::load(const std::string& vs, const std::string& fs, const std::vector<std::string>& defines) {
    destroy();
    GLuint v = compile(GL_VERTEX_SHADER, vs, defines);
    GLuint f = fs.empty() ? 0 : compile(GL_FRAGMENT_SHADER, fs, defines);
    if (!v || (!fs.empty() && !f)) { if (v) glDeleteShader(v); if (f) glDeleteShader(f); return false; }
    id = glCreateProgram();
    glAttachShader(id, v);
    if (f) glAttachShader(id, f);
    bool ok = linkProgram(id, vs + "+" + fs);
    glDeleteShader(v);
    if (f) glDeleteShader(f);
    return ok;
}
bool Program::loadCompute(const std::string& cs, const std::vector<std::string>& defines) {
    destroy();
    GLuint c = compile(GL_COMPUTE_SHADER, cs, defines);
    if (!c) return false;
    id = glCreateProgram();
    glAttachShader(id, c);
    bool ok = linkProgram(id, cs);
    glDeleteShader(c);
    return ok;
}
GLint Program::loc(const char* name) {
    auto it = uniforms.find(name);
    if (it != uniforms.end()) return it->second;
    GLint l = glGetUniformLocation(id, name);
    uniforms.emplace(name, l);
    return l;
}

void GpuTimer::init() {
    glCreateQueries(GL_TIME_ELAPSED, 4, q);
}
void GpuTimer::destroy() { if (q[0]) glDeleteQueries(4, q); q[0] = 0; }
void GpuTimer::begin() {
    if (active) return;
    if (started[idx]) {
        GLint ready = 0;
        glGetQueryObjectiv(q[idx], GL_QUERY_RESULT_AVAILABLE, &ready);
        if (!ready) return;  // never stall; skip this sample
        GLuint64 ns = 0;
        glGetQueryObjectui64v(q[idx], GL_QUERY_RESULT, &ns);
        lastMs = glm::mix(lastMs, float(ns) * 1e-6f, 0.1f);
        started[idx] = false;
    }
    glBeginQuery(GL_TIME_ELAPSED, q[idx]);
    active = true;
}
void GpuTimer::end() {
    if (!active) return;
    glEndQuery(GL_TIME_ELAPSED);
    started[idx] = true;
    idx = (idx + 1) % 4;
    active = false;
}

static void GLAD_API_PTR debugCb(GLenum, GLenum type, GLuint id, GLenum severity, GLsizei, const GLchar* msg, const void*) {
    if (severity == GL_DEBUG_SEVERITY_NOTIFICATION) return;
    if (id == 131185 || id == 131204 || id == 131169 || id == 131218) return;  // NVIDIA buffer-info / recompile chatter
    if (type == GL_DEBUG_TYPE_ERROR) logError("GL error %u: %s", id, msg);
    else logInfo("GL: %s", msg);
}
void enableDebugOutput() {
    if (!GLAD_GL_KHR_debug) return;
    glEnable(GL_DEBUG_OUTPUT);
    glEnable(GL_DEBUG_OUTPUT_SYNCHRONOUS);   // messages arrive on the offending call, so the log order matches the frame
    glDebugMessageCallback(debugCb, nullptr);
}

static GLuint gFsVao = 0;
void bindFullscreenVao() {
    if (!gFsVao) glCreateVertexArrays(1, &gFsVao);
    glBindVertexArray(gFsVao);
}
void drawFullscreen() {
    bindFullscreenVao();
    glDrawArrays(GL_TRIANGLES, 0, 3);
}

}  // namespace wl::gl
