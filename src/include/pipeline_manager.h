#ifndef PIPELINE_MANAGER_H
#define PIPELINE_MANAGER_H

#include <iostream>
#include <chrono>
#include <queue>
#include <vector>
#include <stdexcept>
#include <thread>
#include <mutex>
#include <condition_variable>
#include <memory>
#include <atomic>
#include <algorithm>
#include <cstring> // For std::memcpy

#include <GL/glew.h>
#include <GLFW/glfw3.h>

#include "thread_safe_queue.h"
#include "receiver_node.h"
#include "spx_decoder_node.h"
#include "glsl_util.h"

// --- Configuration Constants & Types (Must be consistent across all files) ---
const int WIDTH = 2048;
const int HEIGHT = 2048;
const int CHANNELS = 1; // RGB
const size_t IMAGE_SIZE = WIDTH * HEIGHT * CHANNELS;
const GLsizeiptr BUFFER_SIZE = WIDTH * HEIGHT * CHANNELS;

class PipelineManager
{
private:
  // Queues linking the stages
  ThreadSafeQueue<RawPacket> q12_;
  ThreadSafeQueue<VideoRadarData> q23_;

  // Worker Stages
  // UdpReceiver receiver_;
  // DecoderNode decoder_;
  ReceiverNode receiver_;
  SpxDecoderNode decoder_;
  // RendererNode renderer_;

  const size_t TOTAL_RANGE_BINS = 2048;
  const size_t TOTAL_AZIMUTHS = 2048;

  // GLFW/OpenGL members for T3 (Renderer)
  GLFWwindow *window_ = nullptr;
  int window_width_ = 2048;
  int window_height_ = 2048;

  // GLuint texture_id_ = 0;
  // GLuint pbo_ids_[2] = {0, 0}; // PBO handles for double-buffering
  // int pbo_index_ = 0;          // Current PBO index for upload

  // // Rendering Geometry and Shaders
  // GLuint quad_vao_ = 0;
  // GLuint quad_vbo_ = 0;
  // GLuint shader_program_ = 0;

  GLuint shader_program_ = 0;
  GLuint vao_ = 0;
  GLuint vbo_ = 0;
  GLuint texture_id_ = 0;

  bool initialize_renderer()
  {
    if (!glfwInit())
    {
      throw std::runtime_error("Failed to initialize GLFW");
    }

    // Request Modern OpenGL Context (Core Profile 3.3 is a safe modern minimum)
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);

    window_ = glfwCreateWindow(window_width_, window_height_, "PPI Radar Display", NULL, NULL);
    if (!window_)
    {
      glfwTerminate();
      throw std::runtime_error("Failed to create GLFW window");
    }

    glfwMakeContextCurrent(window_);

    // Load OpenGL function pointers (GLAD/GLEW)
    if (glewInit() != GLEW_OK)
    {
      std::cerr << "Failed to initialize GLEW\n";
      return false;
    }

    glViewport(0, 0, window_width_, window_height_);
    glfwSetFramebufferSizeCallback(window_, PipelineManager::framebuffer_size_callback);

    return true;
  }

  void setup_opengl_resources()
  {
    // --- 1. Quad Geometry Setup (Draw a single quad that covers the screen)
    float vertices[] = {
        // Coords (-1 to 1) // TexCoords (0 to 1)
        -1.0f, 1.0f, 0.0f, 1.0f,  // Top Left
        -1.0f, -1.0f, 0.0f, 0.0f, // Bottom Left
        1.0f, -1.0f, 1.0f, 0.0f,  // Bottom Right

        -1.0f, 1.0f, 0.0f, 1.0f, // Top Left
        1.0f, -1.0f, 1.0f, 0.0f, // Bottom Right
        1.0f, 1.0f, 1.0f, 1.0f   // Top Right
    };

    glGenVertexArrays(1, &vao_);
    glGenBuffers(1, &vbo_);
    glBindVertexArray(vao_);
    glBindBuffer(GL_ARRAY_BUFFER, vbo_);
    glBufferData(GL_ARRAY_BUFFER, sizeof(vertices), vertices, GL_STATIC_DRAW);

    // Position attribute
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), (void *)0);
    glEnableVertexAttribArray(0);
    // Texture coord attribute
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), (void *)(2 * sizeof(float)));
    glEnableVertexAttribArray(1);

    // --- 2. Shader Program Setup
    shader_program_ = create_shader_program(vertex_shader_source, fragment_shader_source);
    glUseProgram(shader_program_);

    // Set static uniforms
    glUniform1i(glGetUniformLocation(shader_program_, "radarData"), 0); // Texture unit 0
    glUniform1f(glGetUniformLocation(shader_program_, "texture_width"), (float)TOTAL_RANGE_BINS);
    glUniform1f(glGetUniformLocation(shader_program_, "texture_height"), (float)TOTAL_AZIMUTHS);
    glUniform1f(glGetUniformLocation(shader_program_, "max_range_px"), 1.0f); // Display to full circle

    // --- 3. Radar Texture Setup (The persistent 360-degree buffer)
    glGenTextures(1, &texture_id_);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, texture_id_);

    // Allocate immutable memory for the full 360-degree texture
    glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, TOTAL_RANGE_BINS, TOTAL_AZIMUTHS, 0, GL_RED, GL_UNSIGNED_BYTE, NULL);

    // Set texture parameters for smooth interpolation in the shader
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    glBindTexture(GL_TEXTURE_2D, 0); // Unbind texture
    glBindVertexArray(0);            // Unbind VAO
  }

  void handle_phosphor_decay()
  {
    // GPU-efficient phosphor decay simulation using blending.
    glEnable(GL_BLEND);
    // Setup blending: Destination color = (Source color * Source Alpha) + (Destination color * One Minus Source Alpha)
    // We set the source color to black (0,0,0,0.05)
    glBlendFunc(GL_CONSTANT_ALPHA, GL_ONE_MINUS_CONSTANT_ALPHA);

    // Set blend color: black (0,0,0) with 5% alpha. This means 95% of the existing
    // color will remain (decay rate), and 5% will be black.
    float decay_rate = 0.95f; // Keep 95% of old color (less decay)
    glBlendColor(0.0f, 0.0f, 0.0f, decay_rate);

    // Draw the screen quad using a simple color shader (or no shader) to apply the blend
    // For simplicity, we just clear the screen with the blend function enabled:
    glClear(GL_COLOR_BUFFER_BIT);

    // Alternatively, draw the quad with no shader:
    // glUseProgram(0);
    // glDrawArrays(GL_TRIANGLES, 0, 6); // Requires binding VAO here

    glDisable(GL_BLEND);
  }

  void update_texture(VideoRadarData vdr)
  {
    // 1. Efficient Texture Update (The key performance step for sectors)
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, texture_id_);

    // Use the frame's metadata to upload the sector data to the correct rows (y-offset)
    // in the full 360-degree texture.
    glTexSubImage2D(
        GL_TEXTURE_2D,
        0,
        0,                         // xoffset: 0 (Always start at range cell 0)
        (GLint)vdr.azimuth_idx,    // yoffset: The start row index
        (GLsizei)TOTAL_RANGE_BINS, // width: The total number of range bins
        1,                         // height: Number of rows in this update
        GL_RED,
        GL_UNSIGNED_BYTE,
        vdr.cells.data());

    // 2. Draw the Quad with the PPI Shader
    glUseProgram(shader_program_);
    // Update dynamic uniforms here if needed (e.g., bow angle, zoom)
    // glUniform1f(glGetUniformLocation(shader_program_, "bow_angle"), frame.bow_angle);

    glBindVertexArray(vao_);
    glDrawArrays(GL_TRIANGLES, 0, 6);
    glBindVertexArray(0);
  }

  void draw_scene()
  {
    int display_w, display_h;
    glfwGetFramebufferSize(window_, &display_w, &display_h);
    glViewport(0, 0, display_w, display_h);

    glClearColor(0.1f, 0.1f, 0.1f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);

    // Draw the textured quad
    glUseProgram(shader_program_);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, texture_id_);
    glUniform1i(glGetUniformLocation(shader_program_, "videoTexture"), 0);

    glBindVertexArray(vao_);
    glDrawArrays(GL_TRIANGLES, 0, 6);

    // Cleanup
    glBindTexture(GL_TEXTURE_2D, 0);
    glBindVertexArray(0);
    glUseProgram(0);
  }

  static void framebuffer_size_callback(GLFWwindow *window, int width, int height)
  {
    glViewport(0, 0, width, height);
    // In a production app, you'd store the new width/height here
  }

public:
  // Constructor: Initializes stage references.
  PipelineManager()
      : receiver_(q12_), decoder_(q12_, q23_)
  {
  }

  // Destructor: Cleans up OpenGL resources and terminates GLFW.
  ~PipelineManager()
  {
    stop_pipeline();
    // OpenGL Cleanup
    if (shader_program_)
      glDeleteProgram(shader_program_);
    if (vao_)
      glDeleteVertexArrays(1, &vao_);
    if (vbo_)
      glDeleteBuffers(1, &vbo_);
    if (texture_id_)
      glDeleteTextures(1, &texture_id_);
    // if (pbo_ids_[0] || pbo_ids_[1])
    //   glDeleteBuffers(2, pbo_ids_);
    if (window_)
      glfwDestroyWindow(window_);
    glfwTerminate();
  }

  /**
   * @brief Starts all worker threads (T1, T2) and begins the T3 render loop.
   */
  void start_pipeline()
  {
    if (!initialize_renderer())
    {
      throw std::runtime_error("Renderer initialization failed. Check GLFW/GLEW setup.");
    }

    receiver_.start();
    decoder_.start();

    // T3 Render loop runs on the main thread
    render_loop();
  }

  /**
   * @brief Gracefully shuts down all pipeline stages.
   */
  void stop_pipeline()
  {
    std::cout << "\nInitiating pipeline shutdown...\n";

    // Stop queues/threads in reverse order to drain pipeline safely
    q23_.stop();
    // q23_.stop();
    decoder_.stop();
    receiver_.stop();

    if (window_)
      glfwSetWindowShouldClose(window_, GL_TRUE);

    std::cout << "Pipeline shutdown complete.\n";
  }

  /**
   * @brief The main render loop running on the main thread (T3).
   */
  void render_loop()
  {
    std::cout << "PipelineManager (T3) running GLFW render loop.\n";

    VideoRadarData current_frame;

    while (!glfwWindowShouldClose(window_))
    {
      // --- 1. Poll for data (Blocks until new data is available)
      if (q23_.wait_and_pop(current_frame))
      {
        // --- 2. Start Rendering

        // Clear the screen (required if decay function isn't used, but we use it for decay)
        glClearColor(0.0f, 0.0f, 0.0f, 1.0f);

        // Apply phosphor decay (darkens the previous frame)
        handle_phosphor_decay();

        // Draw the new radar video onto the decayed screen
        update_texture(current_frame);

        // --- 3. Swap buffers and poll events
        glfwSwapBuffers(window_);
      }

      glfwPollEvents();
      // Check for ESC key press (omitted process_input implementation for brevity)
    }
  }
};

#endif // PIPELINE_MANAGER_H