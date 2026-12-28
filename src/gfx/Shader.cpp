#include "gfx/Shader.h"

#include "core/Assets.h"

#include <glm/gtc/type_ptr.hpp>

#include <fstream>
#include <set>
#include <sstream>
#include <stdexcept>
#include <utility>

namespace {

void appendSource(const std::string& file, std::set<std::string>& included, std::string& out)
{
    if (!included.insert(file).second)
        return;
    std::ifstream in(assetPath("shaders/" + file));
    if (!in)
        throw std::runtime_error("cannot open shader " + file);
    std::string line;
    while (std::getline(in, line)) {
        if (line.rfind("#include", 0) == 0) {
            const size_t begin = line.find('"');
            const size_t end = line.rfind('"');
            if (begin == std::string::npos || end <= begin)
                throw std::runtime_error("bad #include in " + file + ": " + line);
            appendSource(line.substr(begin + 1, end - begin - 1), included, out);
        } else {
            out += line;
            out += '\n';
        }
    }
}

// Error logs give line numbers after #include expansion, so number the failing source.
std::string numbered(const std::string& source)
{
    std::istringstream in(source);
    std::ostringstream out;
    std::string line;
    for (int i = 1; std::getline(in, line); ++i)
        out << i << ": " << line << '\n';
    return out.str();
}

GLuint compile(GLenum type, const std::string& file)
{
    std::string source = "#version 410 core\n";
    std::set<std::string> included;
    appendSource(file, included, source);

    const GLuint shader = glCreateShader(type);
    const char* text = source.c_str();
    glShaderSource(shader, 1, &text, nullptr);
    glCompileShader(shader);
    GLint ok = 0;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[4096] = {};
        glGetShaderInfoLog(shader, sizeof(log), nullptr, log);
        glDeleteShader(shader);
        throw std::runtime_error("cannot compile " + file + ":\n" + log + "\n" + numbered(source));
    }
    return shader;
}

} // namespace

Shader::Shader(const std::string& vertexFile, const std::string& fragmentFile)
{
    const GLuint vertex = compile(GL_VERTEX_SHADER, vertexFile);
    GLuint fragment = 0;
    try {
        fragment = compile(GL_FRAGMENT_SHADER, fragmentFile);
    } catch (...) {
        glDeleteShader(vertex);
        throw;
    }
    m_program = glCreateProgram();
    glAttachShader(m_program, vertex);
    glAttachShader(m_program, fragment);
    glLinkProgram(m_program);
    glDeleteShader(vertex);
    glDeleteShader(fragment);
    GLint ok = 0;
    glGetProgramiv(m_program, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[4096] = {};
        glGetProgramInfoLog(m_program, sizeof(log), nullptr, log);
        glDeleteProgram(m_program);
        throw std::runtime_error("cannot link " + vertexFile + " + " + fragmentFile + ":\n" + log);
    }
}

Shader::~Shader()
{
    if (m_program)
        glDeleteProgram(m_program);
}

Shader::Shader(Shader&& other) noexcept
    : m_program(std::exchange(other.m_program, 0)), m_locations(std::move(other.m_locations))
{
}

Shader& Shader::operator=(Shader&& other) noexcept
{
    std::swap(m_program, other.m_program);
    std::swap(m_locations, other.m_locations);
    return *this;
}

void Shader::use() const
{
    glUseProgram(m_program);
}

GLint Shader::location(const char* name) const
{
    const auto found = m_locations.find(name);
    if (found != m_locations.end())
        return found->second;
    const GLint loc = glGetUniformLocation(m_program, name);
    m_locations.emplace(name, loc);
    return loc;
}

void Shader::set(const char* name, int value) const { glUniform1i(location(name), value); }
void Shader::set(const char* name, float value) const { glUniform1f(location(name), value); }
void Shader::set(const char* name, const glm::vec2& value) const { glUniform2fv(location(name), 1, glm::value_ptr(value)); }
void Shader::set(const char* name, const glm::ivec2& value) const { glUniform2iv(location(name), 1, glm::value_ptr(value)); }
void Shader::set(const char* name, const glm::vec3& value) const { glUniform3fv(location(name), 1, glm::value_ptr(value)); }
void Shader::set(const char* name, const glm::vec4& value) const { glUniform4fv(location(name), 1, glm::value_ptr(value)); }
void Shader::set(const char* name, const glm::mat4& value) const { glUniformMatrix4fv(location(name), 1, GL_FALSE, glm::value_ptr(value)); }
