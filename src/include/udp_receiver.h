#ifndef UDP_RECEIVER_H
#define UDP_RECEIVER_H

#include <atomic>
#include <iostream>
#include <mutex>
#include <thread>

#include "thread_safe_queue.h"
#include "video_radar_data.h"

/**
 * UDP receiver node
 */
class UdpReceiver
{
private:
  std::unique_ptr<std::thread> thread_;
  std::atomic<bool> running_{false};
  ThreadSafeQueue<RawPacket> &output_queue_;

  RawPacket simulated_receive();

  void thread_loop();

public:
  UdpReceiver(ThreadSafeQueue<RawPacket> &output_q);

  void start();

  void stop();

  ~UdpReceiver();
};

#endif // UDP_RECEIVER_H