#pragma once

#include <glad/gl.h>
#include <glm/glm.hpp>

#include <string>
#include <unordered_map>

// A linked program from files under assets/shaders. Files may use
//   #include "name.glsl"
// (each file is pasted once). Do not write #version in any file; it is added here.
class Shader {
public:
    Shader() = default;
    Shader(const std::string& vertexFile, const std::string& fragmentFile); // throws std::runtime_error with the log
    ~Shader();
    Shader(Shader&& other) noexcept;
    Shader& operator=(Shader&& other) noexcept;
    Shader(const Shader&) = delete;
    Shader& operator=(const Shader&) = delete;

    void use() const;
    // Call use() first. Unknown names are ignored, as the compiler drops unused uniforms.
    void set(const char* name, int value) const;
    void set(const char* name, float value) const;
    void set(const char* name, const glm::vec2& value) const;
    void set(const char* name, const glm::ivec2& value) const;
    void set(const char* name, const glm::vec3& value) const;
    void set(const char* name, const glm::vec4& value) const;
    void set(const char* name, const glm::mat4& value) const;

private:
    GLint location(const char* name) const;

    GLuint m_program = 0;
    mutable std::unordered_map<std::string, GLint> m_locations;
};
