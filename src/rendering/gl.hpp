// RAII wrappers over OpenGL 4.5 DSA objects, a shader program type with #include + defines, and GPU timers.
#pragma once
#include <glad/gl.h>

#include <glm/glm.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace wl::gl {

template <class Derived>
class Handle {
public:
    Handle() = default;
    Handle(const Handle&) = delete;
    Handle& operator=(const Handle&) = delete;
    Handle(Handle&& o) noexcept : id(o.id) { o.id = 0; }
    Handle& operator=(Handle&& o) noexcept {
        if (this != &o) { static_cast<Derived*>(this)->destroy(); id = o.id; o.id = 0; }
        return *this;
    }
    GLuint id = 0;
    explicit operator bool() const { return id != 0; }
};

class Buffer : public Handle<Buffer> {
public:
    Buffer() = default;
    Buffer(Buffer&&) noexcept = default;
    Buffer& operator=(Buffer&&) noexcept = default;
    ~Buffer() { destroy(); }
    void destroy() { if (id) { glDeleteBuffers(1, &id); id = 0; } }
    void create(size_t size, const void* data = nullptr, GLbitfield flags = GL_DYNAMIC_STORAGE_BIT) {
        destroy();
        glCreateBuffers(1, &id);
        glNamedBufferStorage(id, GLsizeiptr(size), data, flags);
        this->size = size;
    }
    size_t size = 0;
};

class Texture : public Handle<Texture> {
public:
    Texture() = default;
    Texture(Texture&&) noexcept = default;
    Texture& operator=(Texture&&) noexcept = default;
    ~Texture() { destroy(); }
    void destroy();
    void create2D(GLenum internal, int w, int h, int mips = 1);
    void create2DArray(GLenum internal, int w, int h, int layers, int mips = 1);
    void createCube(GLenum internal, int size, int mips);
    void params(GLenum minF, GLenum magF, GLenum wrap = GL_CLAMP_TO_EDGE) const;
    void anisotropy(float a) const;
    int w = 0, h = 0, layers = 1, mips = 1;
    GLenum internalFormat = 0;
    size_t bytes = 0;
    static size_t totalBytes;
};

class Framebuffer : public Handle<Framebuffer> {
public:
    Framebuffer() = default;
    Framebuffer(Framebuffer&&) noexcept = default;
    Framebuffer& operator=(Framebuffer&&) noexcept = default;
    ~Framebuffer() { destroy(); }
    void destroy() { if (id) { glDeleteFramebuffers(1, &id); id = 0; } }
    void create() { destroy(); glCreateFramebuffers(1, &id); }
    void color(int slot, const Texture& t, int mip = 0) const { glNamedFramebufferTexture(id, GL_COLOR_ATTACHMENT0 + slot, t.id, mip); }
    void depth(const Texture& t, int mip = 0) const { glNamedFramebufferTexture(id, GL_DEPTH_ATTACHMENT, t.id, mip); }
    void depthLayer(const Texture& t, int layer) const { glNamedFramebufferTextureLayer(id, GL_DEPTH_ATTACHMENT, t.id, 0, layer); }
    void colorLayer(int slot, const Texture& t, int mip, int layer) const { glNamedFramebufferTextureLayer(id, GL_COLOR_ATTACHMENT0 + slot, t.id, mip, layer); }
    void drawBuffers(std::initializer_list<GLenum> b) const { glNamedFramebufferDrawBuffers(id, GLsizei(b.size()), b.begin()); }
    bool check(const char* name) const;
};

class VertexArray : public Handle<VertexArray> {
public:
    VertexArray() = default;
    VertexArray(VertexArray&&) noexcept = default;
    VertexArray& operator=(VertexArray&&) noexcept = default;
    ~VertexArray() { destroy(); }
    void destroy() { if (id) { glDeleteVertexArrays(1, &id); id = 0; } }
    void create() { destroy(); glCreateVertexArrays(1, &id); }
};

class Program : public Handle<Program> {
public:
    Program() = default;
    Program(Program&&) noexcept = default;
    Program& operator=(Program&&) noexcept = default;
    ~Program() { destroy(); }
    void destroy() { if (id) { glDeleteProgram(id); id = 0; } uniforms.clear(); }
    // Sources are file names in the shader directory. Empty string = stage omitted.
    bool load(const std::string& vs, const std::string& fs, const std::vector<std::string>& defines = {});
    bool loadCompute(const std::string& cs, const std::vector<std::string>& defines = {});
    void use() const { glUseProgram(id); }
    GLint loc(const char* name);
    void set(const char* n, int v) { glProgramUniform1i(id, loc(n), v); }
    void set(const char* n, float v) { glProgramUniform1f(id, loc(n), v); }
    void set(const char* n, glm::vec2 v) { glProgramUniform2fv(id, loc(n), 1, glm::value_ptr(v)); }
    void set(const char* n, glm::vec3 v) { glProgramUniform3fv(id, loc(n), 1, glm::value_ptr(v)); }
    void set(const char* n, glm::vec4 v) { glProgramUniform4fv(id, loc(n), 1, glm::value_ptr(v)); }
    void set(const char* n, const glm::mat4& v) { glProgramUniformMatrix4fv(id, loc(n), 1, GL_FALSE, glm::value_ptr(v)); }
private:
    std::unordered_map<std::string, GLint> uniforms;
};

void setShaderDir(const std::string& dir);
bool shadersFailed();  // true if any program failed to build (reported to the log and on-screen).
const std::string& lastShaderError();

// Nestable-free GPU timer with a ring of queries so we never stall waiting for results.
class GpuTimer {
public:
    void init();
    void destroy();
    void begin();
    void end();
    float ms() const { return lastMs; }
private:
    GLuint q[4]{};
    int idx = 0;
    bool started[4]{};
    bool active = false;
    float lastMs = 0;
};

void enableDebugOutput();
void bindFullscreenVao();
void drawFullscreen();

}  // namespace wl::gl
