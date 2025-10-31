#ifndef GLSL_UTIL_H
#define GLSL_UTIL_H

#include <iostream>
#include <GL/glew.h>

// --- GLSL Shader Sources ---
// 1. Vertex Shader: Simple quad drawing for full-screen rendering
const char *vertex_shader_source = R"(
#version 330 core
layout (location = 0) in vec2 aPos;
layout (location = 1) in vec2 aTexCoord;

out vec2 TexCoord;

void main()
{
    gl_Position = vec4(aPos, 0.0, 1.0);
    TexCoord = aTexCoord;
}
)";

// 2. Fragment Shader: The core PPI scan converter
const char *fragment_shader_source = R"(
#version 330 core
out vec4 FragColor;

in vec2 TexCoord; 

uniform sampler2D radarData;
uniform float texture_height; 
uniform float texture_width;  
uniform float max_range_px; 
uniform float bow_angle;     

void main()
{
    // 1. Calculate Cartesian coordinates relative to the center (-1 to 1)
    vec2 pos_norm = TexCoord * 2.0 - 1.0; 
    
    // 2. Calculate Polar coordinates (Range and Azimuth)
    float range_px = length(pos_norm);

    // Skip pixels outside the max display range
    if (range_px > max_range_px) {
        FragColor = vec4(0.0, 0.0, 0.0, 1.0); // Black background
        return;
    }

    // Azimuth (angle) from the positive Y-axis (North-up)
    float azimuth_rad = atan(pos_norm.x, pos_norm.y);
    
    // Apply optional bow_angle rotation
    azimuth_rad -= radians(bow_angle); 

    // Normalize azimuth to 0..1 (from 0 to 2*PI)
    float azimuth_norm = azimuth_rad / (2.0 * 3.1415926535);
    if (azimuth_norm < 0.0) {
        azimuth_norm += 1.0;
    }

    // 3. Map Polar Coords to Texture Coords (s, t)
    // t (vertical/azimuth) coordinate: maps angle to one of the TOTAL_AZIMUTHS rows
    float t_coord = azimuth_norm * (texture_height - 1.0) / texture_height;

    // s (horizontal/range) coordinate: maps range to one of the TOTAL_RANGE_BINS columns
    float s_coord = (range_px / max_range_px) * (texture_width - 1.0) / texture_width;

    // 4. Sample the radar data texture
    float raw_value = texture(radarData, vec2(s_coord, t_coord)).r;

    // 5. Apply Color Mapping (e.g., classic green scale)
    vec3 radar_color = vec3(0.0, raw_value, 0.0); 

    FragColor = vec4(radar_color, 1.0);
}
)";

/** Helper function */

/**
 * @brief Utility function to compile a single shader (Vertex or Fragment)
 */
GLuint compile_shader(GLenum type, const std::string &source)
{
  GLuint shader = glCreateShader(type);
  const char *src = source.c_str();
  glShaderSource(shader, 1, &src, nullptr);
  glCompileShader(shader);

  GLint success;
  GLchar infoLog[512];
  glGetShaderiv(shader, GL_COMPILE_STATUS, &success);

  if (!success)
  {
    glGetShaderInfoLog(shader, 512, nullptr, infoLog);
    std::string shader_type = (type == GL_VERTEX_SHADER) ? "VERTEX" : "FRAGMENT";
    std::cerr << "ERROR::SHADER::" << shader_type << "::COMPILATION_FAILED\n"
              << infoLog << std::endl;
    glDeleteShader(shader);
    throw std::runtime_error("Shader compilation failed.");
  }

  return shader;
}

/**
 * @brief Utility function to link Vertex and Fragment shaders into a program
 */
GLuint create_shader_program(const std::string &vs_source, const std::string &fs_source)
{
  GLuint vertex = 0;
  GLuint fragment = 0;
  GLuint program = 0;

  try
  {
    vertex = compile_shader(GL_VERTEX_SHADER, vs_source);
    fragment = compile_shader(GL_FRAGMENT_SHADER, fs_source);

    program = glCreateProgram();
    glAttachShader(program, vertex);
    glAttachShader(program, fragment);
    glLinkProgram(program);

    GLint success;
    GLchar infoLog[512];
    glGetProgramiv(program, GL_LINK_STATUS, &success);

    if (!success)
    {
      glGetProgramInfoLog(program, 512, nullptr, infoLog);
      std::cerr << "ERROR::SHADER::PROGRAM::LINKING_FAILED\n"
                << infoLog << std::endl;
      glDeleteProgram(program);
      throw std::runtime_error("Shader program linking failed.");
    }

    // Clean up shaders after linking; they are now in the program object
    glDeleteShader(vertex);
    glDeleteShader(fragment);
  }
  catch (const std::runtime_error &e)
  {
    std::cerr << "Pipeline Error: " << e.what() << std::endl;
    // Ensure cleanup if an exception occurs during compilation
    if (vertex)
      glDeleteShader(vertex);
    if (fragment)
      glDeleteShader(fragment);
    if (program)
      glDeleteProgram(program);
    throw; // Re-throw the exception
  }

  return program;
}

#endif // GLSL_UTIL_H