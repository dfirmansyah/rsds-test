#ifndef DECODER_NODE_H
#define DECODER_NODE_H

#include <atomic>
#include <thread>
#include <iostream>
#include <mutex>

#include "byte_decoder.h"
#include "thread_safe_queue.h"
#include "video_radar_data.h"

/**
 * @brief Data decoder node
 */
class DecoderNode
{
private:
  std::unique_ptr<std::thread> thread_;
  std::atomic<bool> running_{false};
  ThreadSafeQueue<RawPacket> &input_queue_;
  ThreadSafeQueue<VideoRadarData> &output_queue_;
  ByteDecoder &byte_decoder_;

  // DecodedImage simulated_decode(const RawPacket &packet)
  // {
  //   // Simulate heavy decoding (the bottleneck)
  //   std::this_thread::sleep_for(std::chrono::milliseconds(8));
  //   DecodedImage image_data(IMAGE_SIZE);

  //   // Fill based on the packet's first byte for simple verification
  //   unsigned char value = static_cast<unsigned char>(packet[0]);
  //   std::fill(image_data.begin(), image_data.end(), value);
  //   return image_data;
  // }

  void thread_loop();

public:
  DecoderNode(ByteDecoder &byte_decoder, ThreadSafeQueue<RawPacket> &input_q, ThreadSafeQueue<VideoRadarData> &output_q);

  virtual ~DecoderNode();

  void start();

  void stop();

};

#endif // DECODER_NODE_H