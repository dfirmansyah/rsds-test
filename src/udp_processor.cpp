#include "include/packet_processor.h"
#include "include/spx_packet_processor.h"
#include <iostream>
#include <cstdlib>
#include <cstring>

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
// ------------------------------------------------------------------------------------

class DebugProcessor : public AbstractPacketProcessor
{
private:
  uint16_t counter = 0;
public:
  DebugProcessor() : AbstractPacketProcessor() {}

  void processPacket(Packet &&p) override
  {
    if (p.data.size() > 0)
    {
      printf("[%d] Processing %d\n", ++counter, p.data.size());
    }
  }
};

// ===================================================
// UDP RECEIVER FUNCTION
// ===================================================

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

// ===================================================
// MAIN
// ===================================================

int main(int argc, char *argv[])
{
  int port = 4378;
  if (argc > 1)
  {
    port = std::atoi(argv[1]);
  }

  std::atomic<bool> system_running{true};

  /**
   * Since std::unique_ptr has an explicit constructor that takes a raw pointer,
   * initializing it this way safely transfers ownership of the newly allocated memory (new DebugProcessor())
   * to the 'unique_ptr' object (processor).
   * When processor goes out of scope, it will correctly call delete on the pointer.
   */

  // Define the alias for clarity
  using ProcessorPtr = std::unique_ptr<AbstractPacketProcessor>;

  // 1. Instantiate the CONCRETE derived class using the C++11 idiom
  // ProcessorPtr processor = ProcessorPtr(new DebugProcessor());
  ProcessorPtr processor = ProcessorPtr(new SpxProcessor());

  // 2. Start Processor
  processor->start();

  // 3. Start Receiver
  std::thread receiver(receiver_thread, port, std::ref(*processor), std::ref(system_running));

  std::cout << "Program running. Press Enter to stop...\n";
  std::cin.get();

  // 4. Stop System Gracefully
  system_running = false;

  if (receiver.joinable())
  {
    receiver.join();
  }

  processor->stop();

  std::cout << "Program terminated.\n";

  return 0;
}