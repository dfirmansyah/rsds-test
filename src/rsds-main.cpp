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

#include "include/byte_decoder.h"
#include "include/thread_safe_queue.h"
#include "include/decoder_node.h"
#include "include/udp_receiver.h"
#include "include/video_radar_data.h"

// --- Configuration Constants & Types (Must be consistent across all files) ---
const int WIDTH = 2048;
const int HEIGHT = 2048;
const int CHANNELS = 1; // RGB
const size_t IMAGE_SIZE = WIDTH * HEIGHT * CHANNELS;
const GLsizeiptr BUFFER_SIZE = WIDTH * HEIGHT * CHANNELS;

// --- IV. Stage 3: Renderer Class & Manager (T3 - Main Thread) ---

class PipelineManager
{
private:
  // Queues linking the stages
  ThreadSafeQueue<RawPacket> q12_;
  ThreadSafeQueue<VideoRadarData> q23_;

  // Worker Stages
  UdpReceiver receiver_;
  DecoderNode decoder_;

  // GLFW/OpenGL members for T3 (Renderer)
  GLFWwindow *window_ = nullptr;
  GLuint texture_id_ = 0;
  GLuint pbo_ids_[2] = {0, 0}; // PBO handles for double-buffering
  int pbo_index_ = 0;          // Current PBO index for upload

  // Rendering Geometry and Shaders
  GLuint quad_vao_ = 0;
  GLuint quad_vbo_ = 0;
  GLuint shader_program_ = 0;

  // Minimal Vertex Data for a full-screen quad (-1 to 1 space)
  const float quad_vertices_[24] = {
      // Positions (X, Y) | Texture Coords (U, V)
      -1.0f, 1.0f, 0.0f, 1.0f,
      -1.0f, -1.0f, 0.0f, 0.0f,
      1.0f, -1.0f, 1.0f, 0.0f,

      -1.0f, 1.0f, 0.0f, 1.0f,
      1.0f, -1.0f, 1.0f, 0.0f,
      1.0f, 1.0f, 1.0f, 1.0f};

  // Simple Vertex Shader Source
  const char *vertex_shader_source = R"(
        #version 330 core
        layout (location = 0) in vec2 aPos;
        layout (location = 1) in vec2 aTexCoord;
        out vec2 TexCoord;
        void main() {
            gl_Position = vec4(aPos.x, aPos.y, 0.0, 1.0);
            TexCoord = aTexCoord;
        }
    )";

  // Simple Fragment Shader Source
  const char *fragment_shader_source = R"(
        #version 330 core
        out vec4 FragColor;
        in vec2 TexCoord;
        uniform sampler2D videoTexture;
        void main() {
            FragColor = texture(videoTexture, TexCoord);
        }
    )";

  // --- Private Helper Methods ---

  GLuint compile_shaders()
  {
    // (Full error checking is recommended for production code)
    GLuint vertex_shader = glCreateShader(GL_VERTEX_SHADER);
    glShaderSource(vertex_shader, 1, &vertex_shader_source, NULL);
    glCompileShader(vertex_shader);

    GLuint fragment_shader = glCreateShader(GL_FRAGMENT_SHADER);
    glShaderSource(fragment_shader, 1, &fragment_shader_source, NULL);
    glCompileShader(fragment_shader);

    GLuint program = glCreateProgram();
    glAttachShader(program, vertex_shader);
    glAttachShader(program, fragment_shader);
    glLinkProgram(program);

    glDeleteShader(vertex_shader);
    glDeleteShader(fragment_shader);
    return program;
  }

  bool initialize_renderer()
  {
    if (!glfwInit())
    {
      std::cerr << "Failed to initialize GLFW\n";
      return false;
    }
    // Use Core Profile for best performance and compatibility
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);

    window_ = glfwCreateWindow(WIDTH, HEIGHT, "High-Performance Pipeline", NULL, NULL);
    if (!window_)
    {
      std::cerr << "Failed to create GLFW window\n";
      glfwTerminate();
      return false;
    }
    glfwMakeContextCurrent(window_);
    glfwSwapInterval(1); // Enable V-Sync to prevent tearing (adjust as needed)

    glewExperimental = GL_TRUE;
    if (glewInit() != GLEW_OK)
    {
      std::cerr << "Failed to initialize GLEW\n";
      return false;
    }

    // 1. Setup Shaders and Geometry (VAO/VBO)
    shader_program_ = compile_shaders();
    glGenVertexArrays(1, &quad_vao_);
    glGenBuffers(1, &quad_vbo_);
    glBindVertexArray(quad_vao_);
    glBindBuffer(GL_ARRAY_BUFFER, quad_vbo_);
    glBufferData(GL_ARRAY_BUFFER, sizeof(quad_vertices_), quad_vertices_, GL_STATIC_DRAW);
    // Position attribute (layout 0)
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), (void *)0);
    glEnableVertexAttribArray(0);
    // Texture coordinate attribute (layout 1)
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), (void *)(2 * sizeof(float)));
    glEnableVertexAttribArray(1);
    glBindVertexArray(0);

    // 2. Generate and Configure Texture
    glGenTextures(1, &texture_id_);
    glBindTexture(GL_TEXTURE_2D, texture_id_);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    // Pre-allocate texture memory
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, WIDTH, HEIGHT, 0, GL_RGB, GL_UNSIGNED_BYTE, NULL);

    // 3. Generate and Allocate PBOs (Double-Buffering)
    glGenBuffers(2, pbo_ids_);
    for (int i = 0; i < 2; i++)
    {
      glBindBuffer(GL_PIXEL_UNPACK_BUFFER, pbo_ids_[i]);
      // Allocate the PBO storage on the GPU
      glBufferData(GL_PIXEL_UNPACK_BUFFER, BUFFER_SIZE, NULL, GL_STREAM_DRAW);
    }

    glBindBuffer(GL_PIXEL_UNPACK_BUFFER, 0);
    glBindTexture(GL_TEXTURE_2D, 0);

    return true;
  }

  void upload_texture_pbo(const DecodedImage &image)
  {
    int current_pbo_index = pbo_index_;
    int next_pbo_index = (pbo_index_ + 1) % 2;

    // --- Stage 1: Asynchronous Upload (Read from PBO index 'current_pbo_index') ---
    glBindTexture(GL_TEXTURE_2D, texture_id_);
    glBindBuffer(GL_PIXEL_UNPACK_BUFFER, pbo_ids_[current_pbo_index]);

    // **Non-Blocking Command:** Tells the GPU to start reading from the bound PBO (offset 0).
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, WIDTH, HEIGHT,
                    GL_RGB, GL_UNSIGNED_BYTE, 0);

    // --- Stage 2: CPU Fill (Prepare PBO index 'next_pbo_index' for the next frame) ---
    glBindBuffer(GL_PIXEL_UNPACK_BUFFER, pbo_ids_[next_pbo_index]);

    // Map the next PBO memory for fast CPU write access.
    void *mapped_buffer = glMapBufferRange(
        GL_PIXEL_UNPACK_BUFFER,
        0,
        BUFFER_SIZE,
        GL_MAP_WRITE_BIT | GL_MAP_INVALIDATE_BUFFER_BIT | GL_MAP_UNSYNCHRONIZED_BIT);

    if (mapped_buffer)
    {
      // High-speed memory copy from CPU RAM (DecodedImage) to GPU-mapped memory (PBO)
      std::memcpy(mapped_buffer, image.data(), BUFFER_SIZE);
      glUnmapBuffer(GL_PIXEL_UNPACK_BUFFER);
    }

    // Advance the PBO index for the next iteration
    pbo_index_ = next_pbo_index;
    glBindBuffer(GL_PIXEL_UNPACK_BUFFER, 0);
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

    glBindVertexArray(quad_vao_);
    glDrawArrays(GL_TRIANGLES, 0, 6);

    // Cleanup
    glBindTexture(GL_TEXTURE_2D, 0);
    glBindVertexArray(0);
    glUseProgram(0);
  }

public:
  // Constructor: Initializes stage references.
  std::unique_ptr<ByteDecoder> byteDecoder_ = std::unique_ptr<ByteDecoder>(new ByteDecoder());
  PipelineManager()
      : receiver_(q12_), decoder_(std::ref(*byteDecoder_), q12_, q23_) {}

  // Destructor: Cleans up OpenGL resources and terminates GLFW.
  ~PipelineManager()
  {
    stop_pipeline();
    // OpenGL Cleanup
    if (shader_program_)
      glDeleteProgram(shader_program_);
    if (quad_vao_)
      glDeleteVertexArrays(1, &quad_vao_);
    if (quad_vbo_)
      glDeleteBuffers(1, &quad_vbo_);
    if (texture_id_)
      glDeleteTextures(1, &texture_id_);
    if (pbo_ids_[0] || pbo_ids_[1])
      glDeleteBuffers(2, pbo_ids_);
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
    bool has_frame_data = false;

    while (!glfwWindowShouldClose(window_))
    {

      // 1. Check for new frame - NON-BLOCKING!
      if (q23_.try_pop(current_frame))
      {
        has_frame_data = true;

        // 2. Frame Skipping: Prioritize the absolute newest frame.
        VideoRadarData skipped_frame;
        while (q23_.try_pop(skipped_frame))
        {
          current_frame = std::move(skipped_frame);
        }
      }

      // 3. GPU Upload
      if (has_frame_data)
      {
        // Execute the ASYNCHRONOUS PBO upload
        upload_texture_pbo(current_frame.cells);
      }

      // 4. Draw and Swap
      draw_scene();
      glfwSwapBuffers(window_);

      // Poll for events (essential for GLFW)
      glfwPollEvents();
    }
  }
};

// --- V. Main Execution ---

int main()
{
  std::cout << "Starting RSDS Pipeline\n";

  PipelineManager manager;

  try
  {
    manager.start_pipeline();
  }
  catch (const std::exception &e)
  {
    std::cerr << "Pipeline Error: " << e.what() << std::endl;
  }

  manager.stop_pipeline();
  std::cout << "Application finished.\n";

  return 0;
}