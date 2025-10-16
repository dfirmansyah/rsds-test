#include <iostream>
#include <thread>
#include <mutex>
#include <queue>
#include <condition_variable>
#include <vector>
#include <cstring>
#include <cstdlib>
#include <cmath>
#include <chrono>
#include <atomic>
#include <GL/glew.h>
#include <GLFW/glfw3.h>

#include "include/packet_processor.h"
#include "include/spx_packet_processor.h"

// --- Platform-Specific Socket Includes (Required only here for the receiver_thread) ---
#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#pragma comment(lib, "ws2_32.lib")
using socklen_t = int;
#define CLOSE_SOCKET(s) closesocket(s)
#define PLATFORM_INIT()                            \
  {                                                \
    WSADATA wsaData;                               \
    if (WSAStartup(MAKEWORD(2, 2), &wsaData) != 0) \
    {                                              \
      std::cerr << "WSAStartup failed.\n";         \
      exit(EXIT_FAILURE);                          \
    }                                              \
  }
#define PLATFORM_CLEANUP() WSACleanup()
#else // Linux/POSIX
#include <sys/types.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unistd.h>
#define SOCKET int
#define INVALID_SOCKET -1
#define SOCKET_ERROR -1
#define CLOSE_SOCKET(s) close(s)
#define PLATFORM_INIT()
#define PLATFORM_CLEANUP()
#endif

GLFWwindow *initOpenGL(int width, int height)
{
  if (!glfwInit())
  {
    std::cerr << "GLFW init failed\n";
    return nullptr;
  }

  glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
  glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
  glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);

  GLFWwindow *window = glfwCreateWindow(width, height, "Radar PPI Display", nullptr, nullptr);
  if (!window)
  {
    std::cerr << "GLFW window creation failed\n";
    glfwTerminate();
    return nullptr;
  }

  glfwMakeContextCurrent(window);
  glewExperimental = GL_TRUE;
  if (glewInit() != GLEW_OK)
  {
    std::cerr << "GLEW init failed\n";
    return nullptr;
  }

  glViewport(0, 0, width, height);
  glClearColor(0.0, 0.0, 0.0, 1.0);

  return window;
}

GLuint compileShader(const char *source, GLenum type)
{
  GLuint shader = glCreateShader(type);
  glShaderSource(shader, 1, &source, nullptr);
  glCompileShader(shader);
  GLint success;
  glGetShaderiv(shader, GL_COMPILE_STATUS, &success);
  if (!success)
  {
    char infoLog[512];
    glGetShaderInfoLog(shader, 512, nullptr, infoLog);
    std::cerr << "Shader compile error: " << infoLog << std::endl;
  }
  return shader;
}

GLuint createShaderProgram(const char *vertSrc, const char *fragSrc)
{
  GLuint vertexShader = compileShader(vertSrc, GL_VERTEX_SHADER);
  GLuint fragmentShader = compileShader(fragSrc, GL_FRAGMENT_SHADER);
  GLuint program = glCreateProgram();
  glAttachShader(program, vertexShader);
  glAttachShader(program, fragmentShader);
  glLinkProgram(program);
  glDeleteShader(vertexShader);
  glDeleteShader(fragmentShader);
  return program;
}


void receiver_thread(int port, AbstractPacketProcessor &processor, std::atomic<bool> &running)
{
  PLATFORM_INIT();
  SOCKET sockfd = INVALID_SOCKET;

  // ... (rest of socket setup and binding)

  sockfd = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
  if (sockfd == INVALID_SOCKET)
  {
    PLATFORM_CLEANUP();
    return;
  }

  struct sockaddr_in si_me;
  memset((char *)&si_me, 0, sizeof(si_me));
  si_me.sin_family = AF_INET;
  si_me.sin_port = htons(port);
  si_me.sin_addr.s_addr = INADDR_ANY;

  if (bind(sockfd, (struct sockaddr *)&si_me, sizeof(si_me)) == SOCKET_ERROR)
  {
    std::cerr << "Error: Bind failed.\n";
    CLOSE_SOCKET(sockfd);
    PLATFORM_CLEANUP();
    return;
  }

  std::cout << "UDP Receiver: Listening on port " << port << "...\n";

  // Receive Loop
  struct sockaddr_in si_other;
  socklen_t slen = sizeof(si_other);
  const int MAX_PACKET_SIZE = 1500;
  std::vector<char> buffer(MAX_PACKET_SIZE);

  while (running)
  {
    int recv_len = recvfrom(sockfd, buffer.data(), MAX_PACKET_SIZE, 0, (struct sockaddr *)&si_other, &slen);

    if (recv_len > 0)
    {
      Packet p;
      p.data.assign(buffer.begin(), buffer.begin() + recv_len);

      // Pass the packet to the abstract interface
      processor.enqueuePacket(std::move(p));
    }
  }

  std::cout << "UDP Receiver: Exiting.\n";
  CLOSE_SOCKET(sockfd);
  PLATFORM_CLEANUP();
}


void renderLoop() {
  GLFWwindow* window = initOpenGL(800, 800);
  if (!window) return;

  while (!glfwWindowShouldClose(window)) {
    glfwPollEvents();
  }
}

int main() {
    std::thread renderThread(renderLoop);

    renderThread.join();
    return 0;
}