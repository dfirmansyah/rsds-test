#include "include/udp_receiver.h"

// --- Platform-Specific Socket Includes ---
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

/** Public */
UdpReceiver::UdpReceiver(ThreadSafeQueue<RawPacket> &output_q) : output_queue_(output_q) {}

UdpReceiver::~UdpReceiver() { stop(); }

void UdpReceiver::start()
{
  if (!running_)
  {
    running_ = true;
    thread_.reset(new std::thread(&UdpReceiver::thread_loop, this));
    std::cout << "UdpReceiver (T1) started.\n";
  }
}

void UdpReceiver::stop()
{
  if (running_)
  {
    running_ = false;
    if (thread_ && thread_->joinable())
    {
      thread_->join();
    }
    std::cout << "UdpReceiver (T1) stopped.\n";
  }
}

/** Private */
RawPacket UdpReceiver::simulated_receive()
{
  // Simulate network latency/wait and packet reception
  std::this_thread::sleep_for(std::chrono::milliseconds(2));
  RawPacket packet(1024);
  static int frame_counter = 0;
  packet[0] = static_cast<char>(frame_counter++ % 256);
  return packet;
}

void UdpReceiver::thread_loop()
{
  PLATFORM_INIT();
  SOCKET sockfd = INVALID_SOCKET;
  sockfd = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
  if (sockfd == INVALID_SOCKET)
  {
    PLATFORM_CLEANUP();
    return;
  }

  struct sockaddr_in si_me;
  memset((char *)&si_me, 0, sizeof(si_me));
  si_me.sin_family = AF_INET;
  si_me.sin_port = htons(4378);
  si_me.sin_addr.s_addr = INADDR_ANY;

  if (bind(sockfd, (struct sockaddr *)&si_me, sizeof(si_me)) == SOCKET_ERROR)
  {
    std::cerr << "Error: Bind failed.\n";
    CLOSE_SOCKET(sockfd);
    PLATFORM_CLEANUP();
    return;
  }

  // Receive Loop
  struct sockaddr_in si_other;
  socklen_t slen = sizeof(si_other);
  const int MAX_PACKET_SIZE = 1500;
  std::vector<char> buffer(MAX_PACKET_SIZE);

  while (running_)
  {
    int recv_len = recvfrom(sockfd, buffer.data(), MAX_PACKET_SIZE, 0, (struct sockaddr *)&si_other, &slen);

    if (recv_len > 0)
    {
      // RawPacket packet = simulated_receive();
      RawPacket packet;
      packet.assign(buffer.begin(), buffer.begin() + recv_len);

      // Frame dropping logic: prioritize low latency
      if (output_queue_.size() > 5)
      {
        // std::cout << "[T1] Dropping packet. Decoder queue full (" << output_queue_.size() << ")\n";
        continue;
      }

      output_queue_.push(std::move(packet)); // Use std::move
    }
  }
}