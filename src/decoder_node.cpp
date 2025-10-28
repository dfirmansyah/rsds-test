#include "include/decoder_node.h"

/** private */
void DecoderNode::thread_loop()
{
  RawPacket packet;
  while (running_)
  {
    // Blocking wait
    if (!input_queue_.wait_and_pop(packet))
    {
      break; // Shutdown signal received
    }

    // DecodedImage image_data = simulated_decode(packet);
    // output_queue_.push(std::move(image_data)); // Use std::move
    // VideoRadarData_ptr videoRadar = byte_decoder_.processPacket(packet);
    VideoRadarData *vdr = byte_decoder_.processPacket(packet);
    if (vdr != NULL) {
      output_queue_.push(*vdr);
    }
  }
}

/** public */
DecoderNode::DecoderNode(ByteDecoder &byte_decoder, ThreadSafeQueue<RawPacket> &input_q, ThreadSafeQueue<VideoRadarData> &output_q)
    : byte_decoder_(byte_decoder), input_queue_(input_q), output_queue_(output_q) {}

DecoderNode::~DecoderNode()
{
  // if (packetProcessor != NULL)
  //   delete packetProcessor;
  stop();
}

void DecoderNode::start()
{
  if (!running_)
  {
    running_ = true;
    thread_.reset(new std::thread(&DecoderNode::thread_loop, this));
    std::cout << "DataDecoder (T2) started.\n";
  }
}

void DecoderNode::stop()
{
  if (running_)
  {
    running_ = false;
    if (thread_ && thread_->joinable())
    {
      // The queue's stop() must be called to unblock wait_and_pop
      input_queue_.stop();
      thread_->join();
    }
    std::cout << "DecoderNode (T2) stopped.\n";
  }
}
